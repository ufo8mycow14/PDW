import argparse
import asyncio
import hashlib
import ipaddress
import secrets
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
from contextlib import contextmanager
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa


HOST = '127.0.0.1'
NAME = 'synthetic #private.dat'
PAYLOAD = bytes(index % 251 for index in range(131329))
WHEEL_SHA256 = '2e580c8a03a39f1d0e02b29b9cfd0a26ef8f0fd1c262dc5305ecd0e9a80d7db8'


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def run_client(client, mode, port, trust, expected, password, active=False):
    option = '--active-loopback' if active else '--loopback'
    process = subprocess.run([str(client), option, str(mode), str(port), str(trust), expected],
                             input=password + '\n', text=True, capture_output=True, timeout=24)
    if process.returncode:
        raise RuntimeError(f'Native fixture failed ({mode}, {expected}): {process.stderr.strip()}')


class Revocations(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != '/fixture.crl':
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'application/pkix-crl')
        self.send_header('Content-Length', str(len(self.server.payload)))
        self.end_headers()
        self.wfile.write(self.server.payload)

    def log_message(self, *args):
        return


@contextmanager
def tls_material(folder, revoked=False, wrong_host=False):
    now = datetime.now(timezone.utc)
    start, end = now - timedelta(hours=1), now + timedelta(hours=4)
    server_key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    issuer_key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
    issuer = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, 'PDW synthetic issuer')])
    identity = '127.0.0.2' if wrong_host else HOST
    name = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, identity)])
    builder = (x509.CertificateBuilder().issuer_name(issuer).not_valid_before(start).not_valid_after(end))
    root = (builder.subject_name(issuer).public_key(issuer_key.public_key()).serial_number(x509.random_serial_number())
            .add_extension(x509.BasicConstraints(True, 0), True).sign(issuer_key, hashes.SHA256()))
    authority = folder / 'root.pem'
    authority.write_bytes(root.public_bytes(serialization.Encoding.PEM))
    with ThreadingHTTPServer((HOST, 0), Revocations) as revocations:
        serial = x509.random_serial_number()
        crl = x509.CertificateRevocationListBuilder().issuer_name(issuer).last_update(start).next_update(end)
        if revoked:
            entry = x509.RevokedCertificateBuilder().serial_number(serial).revocation_date(start).build()
            crl = crl.add_revoked_certificate(entry)
        revocations.payload = crl.sign(issuer_key, hashes.SHA256()).public_bytes(serialization.Encoding.DER)
        url = x509.UniformResourceIdentifier(f'http://{HOST}:{revocations.server_port}/fixture.crl')
        locations = x509.CRLDistributionPoints([x509.DistributionPoint([url], None, None, None)])
        leaf = (builder.subject_name(name).public_key(server_key.public_key()).serial_number(serial)
                .add_extension(x509.BasicConstraints(False, None), True)
                .add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address(identity))]), False)
                .add_extension(x509.ExtendedKeyUsage([x509.ExtendedKeyUsageOID.SERVER_AUTH]), False)
                .add_extension(locations, False).sign(issuer_key, hashes.SHA256()))
        chain = folder / 'chain.pem'
        chain.write_bytes(leaf.public_bytes(serialization.Encoding.PEM) + authority.read_bytes())
        key = folder / 'server.pem'
        passphrase = secrets.token_bytes(32).hex().encode('ascii')
        key.write_bytes(server_key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                                 serialization.BestAvailableEncryption(passphrase)))
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        context.load_cert_chain(chain, key, passphrase)
        key.unlink()
        thread = threading.Thread(target=revocations.serve_forever, daemon=True)
        thread.start()
        try:
            yield context, authority
        finally:
            revocations.shutdown()
            thread.join()


def listener():
    server = socket.socket()
    server.bind((HOST, 0))
    server.settimeout(16)
    server.listen(1)
    return server


def connection(server, context=None):
    channel, peer = server.accept()
    require(peer[0] == HOST, 'Non-loopback peer')
    channel.settimeout(12)
    return context.wrap_socket(channel, server_side=True) if context else channel


def ftp_exchange(control, context, mode, password, expected, state, active):
    protected = False
    data_listener = None
    active_port = None
    try:
        control.sendall(b'220 fixture\r\n')
        while True:
            request = bytearray()
            while not request.endswith(b'\n'):
                char = control.recv(1)
                if not char:
                    return
                request.extend(char)
                require(len(request) < 512, 'Unexpected command length')
            verb, _, value = request.rstrip(b'\r\n').decode('ascii').partition(' ')
            reply = '200 OK'
            if verb == 'AUTH':
                require(mode == 1 and value == 'TLS', 'Unexpected TLS upgrade')
                control.sendall(b'234 Start TLS\r\n')
                control = context.wrap_socket(control, server_side=True)
                continue
            if verb == 'USER':
                state['login'] = True
                require(mode == 0 or isinstance(control, ssl.SSLSocket), 'Credentials before TLS')
                require(value == 'fixture', 'Unexpected user')
                reply = '331 Password required'
            elif verb == 'PASS':
                require(state['login'] and secrets.compare_digest(value, password), 'Wrong ephemeral login')
                state['authenticated'] = True
                reply = '230 OK'
            elif verb == 'PWD':
                reply = '257 "/"'
            elif verb == 'PROT':
                require(value == 'P', 'Clear FTP data requested')
                protected = True
            elif verb == 'EPSV':
                require(not active and state['authenticated'] and not data_listener, 'Unexpected passive request')
                data_listener = listener()
                reply = f'229 Entering Extended Passive Mode (|||{data_listener.getsockname()[1]}|)'
            elif verb == 'EPRT':
                require(active and state['authenticated'] and not active_port, 'Unexpected active request')
                fields = value.split('|')
                require(len(fields) == 5 and fields[:3] == ['', '1', HOST] and not fields[4] and
                        fields[3].isdecimal() and 49152 <= int(fields[3]) < 65536, 'Expected local ephemeral port')
                active_port = int(fields[3])
            elif verb == 'STOR':
                require(state['authenticated'] and value == NAME and protected == bool(mode), 'Wrong upload contract')
                require(active_port if active else data_listener, 'Missing data connection negotiation')
                state['requested'] = True
                if expected == 'denied':
                    control.sendall(b'550 private-reply\r\n')
                    return
                control.sendall(b'150 Send file\r\n')
                channel = socket.create_connection((HOST, active_port), 12) if active else connection(data_listener)
                with channel, context.wrap_socket(channel, server_side=True) if protected else channel as data:
                    while chunk := data.recv(16384):
                        state['received'].extend(chunk)
                        require(len(state['received']) <= len(PAYLOAD), 'Oversized upload')
                    if protected:
                        data.unwrap().close()
                reply = '226 OK'
            elif verb == 'QUIT':
                control.sendall(b'221 done\r\n')
                return
            elif verb not in ('TYPE', 'PBSZ'):
                reply = '502 Unsupported'
            control.sendall((reply + '\r\n').encode('ascii'))
    finally:
        if data_listener:
            data_listener.close()
        control.close()


def check_ftp(client, context, mode, authority, expected, active=False):
    password = secrets.token_hex(24)
    state = dict(received=bytearray(), login=False, authenticated=False, requested=False)
    errors = []
    with listener() as server:
        def serve():
            try:
                channel = connection(server, context if mode == 2 else None)
                ftp_exchange(channel, context, mode, password, expected, state, active)
            except (ConnectionError, ssl.SSLError) as error:
                if expected != 'untrusted':
                    errors.append(error)
            except Exception as error:
                errors.append(error)

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        run_client(client, mode, server.getsockname()[1], authority, expected, password, active)
        thread.join(18)
        require(not thread.is_alive(), 'FTP fixture did not finish')
    if errors:
        raise errors[0]
    require(state['login'] == (expected != 'untrusted'), 'Unexpected authentication attempt')
    require(state['requested'] == (expected != 'untrusted'), 'Unexpected file request')
    require(state['received'] == (PAYLOAD if expected == 'success' else b''), 'Incorrect FTP transfer')
    print('Active' if active else 'Passive', ('FTP', 'explicit FTPS', 'implicit FTPS')[mode], expected, 'passed', flush=True)


async def check_sftp(client, destination, ssh, trusted):
    password = secrets.token_hex(24)
    key = ssh.generate_private_key('ssh-rsa', key_size=2048)
    fingerprint = (key if trusted else ssh.generate_private_key('ssh-rsa', key_size=2048)).get_fingerprint()
    attempts = []

    class Login(ssh.SSHServer):
        def password_auth_supported(self):
            return True

        def validate_password(self, username, supplied):
            attempts.append(True)
            return username == 'fixture' and secrets.compare_digest(password, supplied)

    def restricted(channel):
        return ssh.SFTPServer(channel, chroot=str(destination))

    expected = 'success' if trusted else 'untrusted'
    async with await ssh.create_server(Login, HOST, 0, server_host_keys=[key], sftp_factory=restricted) as server:
        await asyncio.to_thread(run_client, client, 3, server.get_port(), fingerprint, expected, password)
    require(bool(attempts) == trusted, 'SFTP host verification did not precede authentication')
    if trusted:
        require((destination / NAME).read_bytes() == PAYLOAD, 'Incorrect SFTP transfer')
    else:
        require(not any(destination.iterdir()), 'Rejected SFTP wrote data')
    print('SFTP', expected, 'passed', flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('client', type=Path)
    parser.add_argument('wheel', type=Path)
    options = parser.parse_args()
    require(hashlib.sha256(options.wheel.read_bytes()).hexdigest() == WHEEL_SHA256, 'Wrong AsyncSSH test wheel')
    sys.path.insert(0, str(options.wheel.resolve(strict=True)))
    import asyncssh
    client = options.client.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix='pdw-transfer-') as directory:
        folder = Path(directory)
        with tls_material(folder) as (context, authority):
            check_ftp(client, context, 0, '-', 'success')
            check_ftp(client, context, 0, '-', 'denied')
            for mode in (1, 2):
                check_ftp(client, context, mode, '-', 'untrusted')
                check_ftp(client, context, mode, authority, 'success')
            for mode in (0, 1, 2):
                for expected in ('success', 'denied'):
                    check_ftp(client, context, mode, authority if mode else '-', expected, active=True)
        for failure in ('revoked', 'wrong_host'):
            with tls_material(folder, **{failure: True}) as (context, authority):
                print(failure, flush=True)
                for mode in (1, 2):
                    check_ftp(client, context, mode, authority, 'untrusted')
        destination = folder / 'sftp'
        destination.mkdir()
        for trusted in (False, True):
            asyncio.run(check_sftp(client, destination, asyncssh, trusted))


if __name__ == '__main__':
    main()
