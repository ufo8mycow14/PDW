# Dependency and security review

Reviewed: 23 December 2026 (v6.0.0 security & audit remediation)

This record must be refreshed from official upstream release and security
pages before each PDW release. A newer version is not adopted until it passes
the complete Win32 and x64 gates and preserves legacy support.

## 23 December 2026 security and advisory remediation

- **`libssh2 1.11.1` (WinCNG backend):** Previous prose stating `"no published advisories"` was inaccurate because upstream commits fixed pre-auth and SFTP vulnerabilities on `master` without publishing a new tagged release. `scripts/build-dependencies.ps1` now verifies SHA-256 digests and applies four minimal, pinned `1.11.1` security backports (`scripts/patches/libssh2/`) before building both `Win32` and `x64`:
  - `CVE-2026-55200` (upstream `97acf3dfda80c91c3a8c9f2372546301d4a1a7a8`): `src/transport.c` upper-bounds check `packet_length > LIBSSH2_PACKET_MAXPAYLOAD` in the full-packet decrypt branch.
  - `CVE-2026-66035` (upstream `42e33d81577ed4b95d4b4f6f845e5ee8efe5eeb4`): `src/transport.c` EtM `total_num < mac_len + 4 + blocksize` guard preventing heap underflow/overflow.
  - `CVE-2025-15661` (upstream `2dae3024897e1898d389835151f4e9606227721d`): `src/sftp.c` `sftp_symlink()` bounds check `link_len > data_len - 13`.
  - `CVE-2026-66032` (upstream `5e4776146552d898b9c0e1b313cd093fa8dc92d0`): `src/sftp.c` `sftp_open()` nullifying `data` after `LIBSSH2_FREE` to prevent dangling-pointer double-free.
  - `CVE-2026-66033` (upstream `a2ed82d40964bbc0d64cd717aa0a5a892117d2e6`): affects the OpenSSL AES-GCM backend only; PDW compiles `libssh2` with `-DCRYPTO_BACKEND=WinCNG`.
  - Replace these backports once an official `libssh2` release tag containing them ships.
- **`OpenSSL 3.5.10` LTS:** Remains the latest published 3.5 LTS tarball as of 23 December 2026 (`3.5.11` is planned for January 2027). `CVE-2026-120664` (quadratic X.509 path-validation DoS, fixed in `3.5.11`) is not reachable through PDW's SMTP TLS client (`utils/smtp.cpp` calls `SSL_CTX_set_verify(..., SSL_VERIFY_PEER, NULL)` with no custom path callback / untrusted server-side chain validation). Upgrade immediately upon `3.5.11` publication.
- **`curl 8.24.0` (Schannel):** Fixed stale `THIRD_PARTY_NOTICES.md` release link (`curl-8_23_0` -> `curl-8_24_0`).
- **GitHub Actions supply chain:** `.github/workflows/build.yml` now pins `actions/checkout`, `actions/cache`, `actions/upload-artifact`, and `actions/download-artifact` to exact 40-character commit SHAs (`CMakeLists.txt` recomputes `PDW_WORKFLOW_HASH` from the committed workflow file).
- **Test count & legacy formatters correction:** `CMakeLists.txt` registers 65+ CTest targets (not 48 as stated in earlier December notes). The 3 December claim of having `"eliminated remaining unbounded sprintf/wsprintf/wvsprintf formatters"` overstated scope; legacy C string calls remain in non-hot paths and are being hardened incrementally (`utils/Ostype.cpp`, `decode.cpp`, etc.).
- **User filters & database exclusion:** `Test-PdwForbiddenPackageArtifact` in `scripts/release-provenance.ps1` now blocks `filters.ini`, `*.filters.ini`, `*.sqlite*`, `*.db*`, `*.log`, `*.bak`, `*.iq`, `*.sigmf-data`, `Logfiles/`, `backups/`, `Published/`, `PublishQueue/`, `DeadLetter/`, and unexpected `*.df` files across staging, portable packaging, Setup compilation, and `installer/PDW.iss`. Historical commit `80fd35d` (`packaging/filters.ini`, removed in `21308a2` on 11 August 2026) was confirmed to be an empty 23-byte stub (`[Filter] FilterCount=0`) containing zero user filters.
- **RTL-SDR Blog V4L / `V1.4.1`:** Catalog and `Receivers/RTL-SDR/receiver.ini` now distinguish V4 (`R828D`) from V4L (`R828S`); `V1.4.1` binary upgrade remains deferred pending dedicated hardware soak and GPLv2 companion check.
- **Code signing:** Public stable releases remain blocked pending Authenticode signing (follow up on the 12 August 2026 SignPath Foundation submission, or evaluate Azure Artifact Signing).

## 13 December 2026 supplemental CodeQL check

The GitHub API reported a `Scheduled` CodeQL run in addition to a successful
owner push and its CodeQL run on the same revision. The supplemental check
requires the pinned scan workflow, path, event, repository, branch and commit,
and GitHub Advanced Security bot ID `62310815` as both actor and trigger.
It must succeed but cannot authorise an update. Owner identities, uniqueness,
build workflow hash, package digest and install checks are unchanged. No new
dependency, network origin or delivery channel is involved.

## 13 December 2026 pager display and counts

No new supplier, driver, network, runtime or public API. The same-day review
below applies to this source candidate. Optional History seeding uses a
deadline and a bound, limited time range. Only aggregate counts persist in
the new versioned file. The checksum detects corruption, not tampering. The
writer refuses an unrelated file format or reparse point and uses a same-folder
temporary file. Release checks exclude these files. Short-lived matching
buffers use received data locally; no new export is enabled. The final pane
check cannot grant access to a fragment rejected by an earlier filter.

## 13 December 2026 interleaved history follow-up

The decoder tracks the preceding verified frame position and sequence
continuity. It retains no extra message text or recipient identifier, does
not extend either deadline and adds no dependency, setting, output or API.
Checksums remain integrity checks, not sender authentication. The same-day
supplier review below applies. Both native targets still require separate
build, replay, packaging and installation checks.

## 13 December 2026 replay-expiry follow-up

The pending number check retains a fixed 1,024-bit set of earlier ending
checks per candidate (128 candidates maximum). The decoder bounds the
checksum before indexing the set. Neither the four-second candidate lifetime
nor the four-minute completion lifetime increases. No additional payload,
address, persistent state, dependency or external interface is introduced.
This is replay suppression, not authentication.

## 13 December 2026 late-cycle follow-up

One extra ending per existing FLEX slot, no new queue, service, dependency,
driver or setting. The recovery uses the existing verified frame and fragment
checks and a numeric discontinuity counter. Checksums are not authentication.
An incomplete chain cannot provide repair evidence. No additional traffic or
identifiers leave the decoder. The operator-managed integration and supplier
checks below still apply; no ODBC driver is bundled or installed.

## 13 December 2026 address-boundary follow-up

Rechecked the official releases and advisory listings linked below. Retain
curl 8.24.0, OpenSSL 3.5.10 LTS and libssh2 1.11.1. The curl page lists zero
published issues for this version, the reviewed OpenSSL 3.5 ranges end before
3.5.10, and the libssh2 repository lists no published advisories. The SQLite
release history lists 3.55.0; this does not determine Windows SQLite servicing.
The Oracle December page was a **pre-release announcement** for 15 December,
not a completed patch review. Both Connector/ODBC pages still returned 403.
Keep the operator-managed service, driver and hardware checks separate.

The extra control check uses existing fixed buffers and only the existing
bounded candidate set. The vector extent is validated before reading the
signature. Neither K nor S authenticates a sender. No extra logging, network
request, runtime dependency or change to receiver settings is introduced.

## 13 December 2026 History and competing-vector follow-up

Rechecked cached curl 8.24.0, libssh2 1.11.1 and OpenSSL 3.5.10 source
digests against the pinned build recipe. No new dependency, driver, output,
archive schema or HTTP route. The optional `review` value is untrusted:
the parser rejects duplicate, empty, malformed and overflowing fields.
Row boundaries use bound SQLite parameters. The non-secret 64-bit event ID
fingerprint detects ordinary row-number reuse, not malicious tampering. The
marker also reveals an insertion position and review time. No account,
authentication or additional access control is implied. The user must still
trust local applications. The additional FLEX check reuses the bounded
candidate list, accepts no corrected evidence elsewhere in the phase and
does not restore disputed header bits. No new traffic fields are logged.

## 13 December 2026 reader follow-up

Find and Message reader use the same bounded in-memory pane snapshot and
standard Windows edit, list and button controls. There is no new endpoint,
retention setting, external dependency or clipboard automation. As with Find,
local accessibility clients can read visible text. The main-window cover
blocks opening either view; it does not secure the Windows account. Rechecked
all three cached source archive digests against `scripts/build-dependencies.ps1`.
No pin, credential, integration or driver change.

## 13 December 2026 decoder follow-up

The control-field overlap check uses the existing bounded three-bit list.
It does not introduce another decoder, driver, runtime or network service.
The supported address and vector domains are checked before array access;
no full header is reconstructed from multiple checksum matches.

Paired-ending recovery and timed checks require no new runtime or endpoint.
The bounded 1,024-entry syndrome lookup rejects duplicate and out-of-range
masks before indexing. Timed comparisons retain numeric snapshots only for
the current process. Rechecked the three cached source hashes against the
build recipe and the linked curl, OpenSSL 3.5 and libssh2 notices. No change
to the pins or the outstanding integration checks below.

Layout-only recovery retains the existing bounded three-bit candidate list,
native decoder and read-only numeric diagnostics. It adds no dependency,
service, control endpoint, driver or stored message field. The whole header
is not reconstructed when only its layout can be established.

The pane-routing follow-up adds two numeric health counters and a read-only
test of the existing Windows SQLite History database in a synthetic profile.
No new service, external integration, stored field or runtime was introduced.
Rechecked the cached curl, OpenSSL and libssh2 source archive digests against
the build pins. The existing blocked-duplicate Gateway policy is unchanged.

The final-word check and its counters use the existing decoder, C++ standard
library and Windows controls. No new dependency, distribution host, service,
permission or stored message field was introduced. Rechecked the official
release and security references linked in the candidate review below. The
curl 8.24.0 page listed no published vulnerabilities. The OpenSSL 3.5 notices
reviewed name affected ranges ending before 3.5.10. The libssh2 repository
listed 1.11.1 and no published advisories. Retain the existing pins. These
are supplier observations, not proof of no vulnerabilities.

Keep the Windows-serviced APIs, v145 CI, Inno 6.7.4 and existing external
integration boundaries. The VS December update page lists 18.13.0; a local
v143 analysis does not establish the CI image patch level. Keep the separate
receiver 1.4.1 hardware review and the operator-managed Apprise and ODBC
checks open. No live accounts or receiver drivers were changed. Both native
targets passed the local transfer fixture, including revoked certificates,
incorrect hostnames and mismatched SSH keys.

## 12 December 2026 candidate review

The optional updater uses the Windows WinHTTP, BCrypt and Windows.Data.Json
APIs, with a statically linked worker built separately for Win32 and x64. It
does not deploy the Windows App SDK, a scripting engine or a third-party ZIP
library. Reviewed the [WinHTTP controls](https://learn.microsoft.com/en-us/windows/win32/winhttp/option-flags),
GitHub [comparisons](https://docs.github.com/en/rest/commits/commits),
[runs](https://docs.github.com/en/rest/actions/workflow-runs) and
[artifact metadata](https://docs.github.com/en/rest/actions/artifacts).
WinHTTP uses certificate validation with automatic redirects, cookies and
credentials disabled. Repository and run IDs, actor, exact commit, branch,
workflow content, archive size and SHA-256 are checked independently of the
delivery relay. Only the four expected stored ZIP entries are read in memory.

The optional [nightly.link](https://github.com/oprypin/nightly.link) relay
is an external availability and privacy dependency, not a signing authority.
Reviewed its [release](https://github.com/oprypin/nightly.link/releases) and
[security](https://github.com/oprypin/nightly.link/security) pages. No project
security policy was listed at review time. The service receives the public
artifact path and client connection metadata. No relay code is bundled.
Reject non-HTTPS, non-Actions storage and invalid downloads. An expired
artifact or a change to the host format can prevent updates. Recheck these
services before release. The test channel is not a stable distribution path.

This is a source and supplier review, not a penetration test, blanket finding
of safety or release approval. The dashboard uses bundled project assets and
browser APIs, not a new web server, CDN, telemetry client or script runtime.
Playwright is an optional development test tool, not installed by Setup.

| Component | Evidence checked | Decision and remaining risks |
| --- | --- | --- |
| curl/libcurl | [8.23.0](https://curl.se/docs/vuln-8.23.0.html) lists 19 published issues; [8.24.0](https://curl.se/docs/vuln-8.24.0.html), released 9 December, lists none at review. | Pin 8.24.0 for both targets. Matched the [upstream release asset digest](https://api.github.com/repos/curl/curl/releases/tags/curl-8_24_0) to the [tar.xz](https://curl.se/download/curl-8.24.0.tar.xz) SHA-256 `FC2186817A3966CC99567DA5D7284BCD5ED0538D654A634F666EBEEEEBE4B174`. Keep Schannel, libssh2 and the existing protocol gates. The upstream count is not a count of reachable PDW issues. |
| OpenSSL and libssh2 | [OpenSSL releases](https://github.com/openssl/openssl/releases) and [3.5 notices](https://openssl-library.org/news/vulnerabilities-3.5/); [libssh2 releases](https://github.com/libssh2/libssh2/releases) and [advisories](https://github.com/libssh2/libssh2/security/advisories). | Retain the 3.5.10 LTS and 1.11.1 pins. Both cached archives matched the recipe SHA-256 values. Keep certificate and SSH host-key checks mandatory. Live services require separate acceptance. |
| Platform and build | [SQLite changes](https://sqlite.org/changes.html), [defensive guidance](https://sqlite.org/security.html), [Windows API list](https://learn.microsoft.com/en-us/uwp/win32-and-com/win32-extension-apis), [VS servicing](https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-notes), [CMake VS 18](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2018%202026.html), [Inno 6 revisions](https://jrsoftware.org/files/is6-whatsnew.htm). | Keep OS-serviced Windows SQLite, VS 2026/v145 release CI and Inno 6.7.4. Developer v143 runs do not qualify the VC145 runtime, Setup or installed OS patch level. Do not switch installer major versions without upgrade tests. |
| Apprise | [API](https://github.com/caronc/apprise-api/releases), [library](https://github.com/caronc/apprise/releases) and [library advisories](https://github.com/caronc/apprise/security/advisories). Both projects published 2.4.0 on 6 December. | The prior API 2.2.0 / library 2.3.0 compatibility evidence is not a deployment recommendation. The library fix for GHSA-rmjg-h4cf-m74j is in 2.3.0. Validate current operator-managed versions against both notify routes before use. No service contacted. |
| Receiver and audio integrations | [Airspy](https://airspy.com/download/), [VB-Audio](https://vb-audio.com/Cable/), [RTL-SDR Blog](https://github.com/rtlsdrblog/rtl-sdr-blog/releases), [Zadig](https://zadig.akeo.ie/) and [libwdi](https://github.com/pbatard/libwdi/releases). | SDR# production 1921, beta 1922; VB-CABLE Windows Pack 46 is now listed. No automatic driver change. Keep Pack 45 as the previous test reference. Retain the x86 receiver 1.4.0 with matching source and Zadig 2.9/libwdi 1.5.1 until refreshed hardware, licensing and packaging acceptance, including receiver 1.4.1. |
| MySQL ODBC | [Official tags](https://github.com/mysql/mysql-connector-odbc/tags) list 26.10.0. Checked [Oracle security notices](https://www.oracle.com/security-alerts/) and [December update](https://www.oracle.com/security-alerts/cspudec2026.html). The download and release-note pages returned HTTP 403 to the reviewer. | No driver shipped. Verify current vendor remediation, architecture, credentials and a disposable DSN before enabling. No claim about the installed driver. |

The native monitor, search, Settings, reception diagnostics and reassembly
changes use existing C++ and Windows APIs, including Common Controls and
UxTheme. No new runtime, web font, CDN, service or receiver DLL is needed.
The empty shipped INI is checked again on the immutable package input; no
alternate tuned profile is staged. The browser fixture and Node.js are test
tools only. Legacy operator SMTP credentials remain a compatibility exception
under [the secure engineering rule](PROJECT_RULES.md#secure-engineering-rule).

Remaining gates: exact-commit dual CI, source and package integrity, supported
Windows servicing, Setup, signatures, Defender, live integrations and physical
device checks. See `HANDOVER.md` for observed builds and tests.

### File-transfer test tools

The optional loopback fixture ran with CPython 3.12.14,
[cryptography 50.0.2](https://pypi.org/pypi/cryptography/50.0.2/json)
(Apache-2.0 OR BSD-3-Clause) and
[AsyncSSH 2.24.2](https://pypi.org/pypi/asyncssh/2.24.2/json)
(EPL-2.0 OR GPL-2.0-or-later). Both PyPI version records returned empty
vulnerability lists on 12 December 2026. That is not an independent security
assessment of the interpreter or packages. The fixture checks the AsyncSSH
wheel SHA-256 `2e580c8a03a39f1d0e02b29b9cfd0a26ef8f0fd1c262dc5305ecd0e9a80d7db8`
against the distribution digest before importing. Neither package, the wheel,
nor a Python interpreter is installed by PDW or linked into the native targets.
Use an isolated test environment. The test driver uses the same libcurl
upload implementation and trust checks as the application.

## Historical 5 December 2026 review table (v5.5.7)

| Component | Pinned | Official status reviewed | Decision |
| --- | --- | --- | --- |
| OpenSSL | 3.5.10 | Current 3.5 LTS release, published 1 December 2026; supported through 8 April 2030; resolves the 17 November / 1 December 2026 Low-severity advisory batch | Update from 3.5.9 with the official upstream SHA-256 (`809C73022DFBDA5DC7C6C6908CB838D59CBBACE61C02F4E6B5CBF0B3C456CA03`) and verify on both Win32 and x64 |
| curl/libcurl | 8.23.0 | Current stable release, 14 October 2026; version-specific vulnerability page (`vuln-8.23.0.html`) lists zero published problems at review time | Retain 8.23.0 (Schannel TLS + libssh2 WinCNG SFTP) with its verified official SHA-256 |
| libssh2 | 1.11.1 | Newest archive on the official download index | Retain 1.11.1 and its verified source hash |
| Windows SQLite | Operating-system component | Uses the supported Windows `winsqlite3` API; no bundled SQLite DLL | Retain the platform binding; require fully patched Windows and fail closed when archive connection protections are unavailable |
| MySQL | Operator-installed ODBC driver | Official download lists Windows x64 26.10.0; November CSPU lists CVE-2026-101806 affecting Connector/ODBC 26.7.1 | Do not rely on the former 26.7.1 reference; require current vendor remediation, a secured DSN and matching-bitness driver; no driver is installed or bundled by PDW |
| Inno Setup | 6.7.4 | Current 6.x patch release, 28 October 2026 | Retain 6.7.4 in CI with pinned SHA-256 and Pyrsys B.V. Authenticode verification; evaluate major-version 7 separately |
| Visual Studio / MSVC | Visual Studio 2026 / v145 | Current maintained Windows release toolchain; v145 targets Windows 10/Server 2016 and newer | Build and test both architectures on the explicit VS 2026 runner; distribute only the reviewed architecture-matched app-local Microsoft Visual C++ runtime DLLs; record the exact compiler, generator and CMake version in each dependency lock |
| SDR# | Production revision 1921 | External Windows SDR application used only by the named local-audio profile; the official x86/x64 revision 1922 downloads remain labelled beta | Retain 1921 as the reviewed stable integration target; operator installs, configures, updates, and supports it; PDW does not bundle or control it |
| VB-CABLE | Package 45 | External VB-Audio virtual driver for Windows 32/64/Arm64; published October 2024 | Operator installs and licenses it directly; PDW does not bundle the driver and uses only the selected Windows recording endpoint |
| RTL-SDR Blog / Zadig | V1.4.0 / 2.9 (libwdi 1.5.1) | Zadig/libwdi remains at 1.5.1; RTL-SDR Blog published V1.4.1 recently | Retain verified V1.4.0 x86 DLL + GPL source companion for v5.5.7 while scheduling dedicated x86/x64 V1.4.1 hardware soak testing separately; do not install or change a USB driver automatically |
| Apprise | External HTTPS service; client contract verified through API 2.2.0 / library 2.3.0 | Upstream lists `apprise-api` v2.2.0 and `apprise` v2.3.0; `/notify` and `/notify/{key}` JSON payload schema (`urls`, `body`, `title`, `type`, `format`) is unchanged | Refresh UI/documentation compatibility note to Apprise API v2.2.0 / Apprise v2.3.0; operators host, patch, and secure their own Apprise instance |

## 5 December 2026 v5.5.7 dependency and security review

Rechecking official upstream release and security advisory pages on 5 December
2026 before the v5.5.7 release confirmed that all pinned native dependencies and
external integration boundaries remain current:

- `OpenSSL` `3.5.10` (1 December 2026 LTS release, supported through 8 April
  2030) remains the latest 3.5 LTS release (`809C73022DFBDA5DC7C6C6908CB838D59CBBACE61C02F4E6B5CBF0B3C456CA03`).
- `curl` `8.23.0` (14 October 2026) remains the latest stable release with zero
  published vulnerabilities on `https://curl.se/docs/vuln-8.23.0.html`.
- `libssh2` `1.11.1`, `Inno Setup` `6.7.4`, `RTL-SDR Blog` `V1.4.0` (bundled
  optional x86 receiver DLL + GPL source archive), `libwdi` `1.5.1` (Zadig
  `2.9`), and `Apprise API` `v2.2.0` / `Apprise` `v2.3.0` remain unchanged.

The v5.5.7 rate-scaled RTL-SDR async transfer ring, deep-null zero-attenuation,
exact zero-crossing slicer timing, and FLEX/multipart edge hardening add zero
third-party native or runtime dependencies and use only existing C++
standard-library and Windows APIs. Optional `rtlsdr_set_agc_mode` resolution in
`utils/rtl_tcp_source.cpp` uses the existing architecture-checked receiver
`HMODULE` already loaded by `LoadRtlLibrary`, and `reserve()` calculations use
64-bit arithmetic to prevent 32-bit `size_t` overflow on Win32. Both `x64` and
`Win32` Release builds and all 48 CTest suites pass.

## 4 December 2026 v5.5.6 dependency and security review

Rechecking official upstream release and security advisory pages on 4 December
2026 before the v5.5.6 release confirmed that all pinned native dependencies and
external integration boundaries remain current:

- `OpenSSL` `3.5.10` (1 December 2026 LTS release, supported through 8 April
  2030) remains the latest 3.5 LTS release (`809C73022DFBDA5DC7C6C6908CB838D59CBBACE61C02F4E6B5CBF0B3C456CA03`).
- `curl` `8.23.0` (14 October 2026) remains the latest stable release with zero
  published vulnerabilities on `https://curl.se/docs/vuln-8.23.0.html`.
- `libssh2` `1.11.1`, `Inno Setup` `6.7.4`, `RTL-SDR Blog` `V1.4.0` (bundled
  optional x86 receiver DLL + GPL source archive), `libwdi` `1.5.1` (Zadig
  `2.9`), and `Apprise API` `v2.2.0` / `Apprise` `v2.3.0` remain unchanged.

The v5.5.6 simulcast RF/DSP conditioning, Chase-ML `BCH(32,21,6)` soft-decision
recovery, control-character normalization, and lossless FLEX/multipart
hold-and-reassemble changes add zero third-party native or runtime dependencies
and use only existing C++ standard-library and Windows APIs. Optional
`rtlsdr_set_tuner_bandwidth` resolution in `utils/rtl_tcp_source.cpp` uses the
existing architecture-checked receiver `HMODULE` already loaded by
`LoadRtlLibrary`. Both `x64` and `Win32` Release builds and all 48 CTest suites
pass.

## 3 December 2026 v5.5.5 dependency and defensive security refresh

OpenSSL 3.5.10 was published on 1 December 2026 as the latest 3.5 LTS release
(supported through 8 April 2030), resolving the 17 November / 1 December 2026
advisory batch (including CVE-2026-35190, CVE-2026-107493, CVE-2026-124709 and
ten additional Low-severity fixes across CMS, PKCS#12, ASN.1, X.509 and TLS/QUIC
edge cases). PDW v5.5.5 updates `scripts/build-dependencies.ps1`,
`CMakeLists.txt`, and `THIRD_PARTY_NOTICES.md` to OpenSSL `3.5.10` using the
official `openssl-3.5.10.tar.gz.sha256` sidecar digest
(`809C73022DFBDA5DC7C6C6908CB838D59CBBACE61C02F4E6B5CBF0B3C456CA03`), and
verifies static `x64` and `x86` builds plus all 48 CTest suites on both
architectures.

Rechecking official upstream release and vulnerability pages on 3 December 2026
confirmed:

- `curl` `8.23.0` remains the latest stable release with zero listed
  vulnerabilities on `https://curl.se/docs/vuln-8.23.0.html`.
- `libssh2` `1.11.1` remains the latest official release archive (used with
  Windows CNG for optional SFTP).
- `Inno Setup` `6.7.4` remains the latest 6.x compiler revision (Inno Setup 7
  remains a separate major-version evaluation).
- `libwdi` `1.5.1` (Zadig `2.9`) remains the latest upstream release.
- `RTL-SDR Blog` `V1.4.0` is retained for the bundled optional x86 receiver
  package so existing field-soaked RTL-SDR Blog V4 direct reception is not
  perturbed without a separate hardware soak pass on `V1.4.1`.
- `Apprise API` `v2.2.0` and `Apprise` `v2.3.0` preserve the stateless `/notify`
  and stateful `/notify/{key}` JSON request schema used by PDW.

In addition, the v5.5.5 codebase security audit hardened `WindowsToast::Initialize`
(`utils/windows_toast.cpp`) to load `runtimeobject.dll` exclusively from
`System32` (`LOAD_LIBRARY_SEARCH_SYSTEM32`, mitigating CWE-427 untrusted DLL
search order), eliminated remaining unbounded `sprintf`/`wsprintf`/`wvsprintf`
formatters in legacy modules (`PDW.cpp`, `Misc.cpp`, `decode.cpp`,
`language.cpp`, `utils/Debug.cpp`), fixed an unsigned `strlen` underflow and
unchecked `INVALID_HANDLE_VALUE` in `PlayWaveFile` (`Misc.cpp`), and hardened
`LocalDashboardServer` (`utils/local_dashboard_server.cpp`) to flush HTTP `431`
responses cleanly before closing oversized request sockets.

## November applicability and validation

Inno Setup 6.7.4 is not yet present in the WinGet catalogue. CI downloads the
official `jrsoftware/issrc` release asset directly and checks its pinned SHA-256
and trusted Authenticode signer before executing it. The archive hash
`A549929319F9120716677C685535CA4671E4B937B5FDC87E2585F32D8EB30E8C` matched the
official GitHub asset digest and release attestation; Windows verified publisher
Pyrsys B.V. (`E0AB19C8D38CBF9C44709925122A7A02F8C70CB7`). No compiler installation
was performed on the development host for this check.

The OpenSSL 17 November advisory schedules fixed releases for 1 December 2026;
3.5.10 is not yet downloadable. The reviewed affected paths are:

- CVE-2026-35190: TLS 1.3 servers using the specified Suite B certificate flag.
  PDW SMTP uses `TLS_client_method`; no such flag is set.
- CVE-2026-107493: `PEM_X509_INFO_read*` callers supplying an existing non-null
  stack and using it after a failed parse. PDW does not call those APIs.
- CVE-2026-124709: QUIC servers rejecting peer streams. PDW has no QUIC server;
  its curl build uses Schannel and disables QUICHE.

These paths were not found reachable through the reviewed PDW integrations.
This is a source-level applicability assessment, not a claim that OpenSSL 3.5.9
contains the fixes. SMTP still uses OpenSSL TLS; backup uses EVP crypto.
Repeat the review when the fixed LTS release is available or these integrations
change. curl 8.23.0 supersedes the five advisories fixed after 8.22.0
(CVE-2026-87862, CVE-2026-86415, CVE-2026-94266, CVE-2026-86414 and
CVE-2026-87863); Schannel excludes OpenSSL-backend-specific paths, but no blanket
non-applicability claim is made for the others.

OpenSSL's archive digest was matched to its official SHA-256 sidecar. curl's
digest was calculated from its official HTTPS archive and its detached signature
was verified against Daniel Stenberg's key from the official verification page,
using an isolated keyring. Every build
still verifies the pinned SHA-256 before extraction. The source changes add no
new native library or runtime. Full local v143 builds and 38/38 tests passed
on both architectures before this dependency refresh. Final VS2026/v145 builds,
tests, portable/source-archive checks and Setup checks must pass on the exact
release commit before adoption. The local rebuild of the refreshed dependency
set is unavailable because the required Perl module is missing.

libssh2's official download index still lists 1.11.1 and its upstream Security
page lists no published advisory. The GitHub Advisory Database also contains
unreviewed reports, including CVE-2026-66032, CVE-2026-66033, CVE-2026-66035 and
CVE-2025-15661, claiming issues in that version. These were not confirmed by an
upstream release/advisory in this review; they remain an unresolved review item
for PDW's optional SFTP path. Retaining the latest official pin is not a claim
that these reports are false or that libssh2 is vulnerability-free.

Windows SQLite is serviced by Windows, so upstream SQLite 3.54.1 and its CVE
list do not establish this host's runtime version or patch status. The current
API floor remains build 10586; require a supported, patched Windows installation.
MQTT uses the same libcurl build with peer and hostname verification, rather
than a separate bundled MQTT library; no broker version is imposed or certified.
Connector/ODBC 26.10.0 is not listed in the current Oracle affected-version row,
but its release notes do not explicitly identify CVE-2026-101806 as fixed.

Additional official review sources:

- OpenSSL 17 November advisory: <https://openssl-library.org/news/secadv/20261117.txt>
- curl 8.23.0 security status: <https://curl.se/docs/vuln-8.23.0.html>
- curl archive verification: <https://curl.se/docs/verify.html>
- Oracle November CSPU: <https://www.oracle.com/security-alerts/cspunov2026.html>
- Inno Setup downloads and verification: <https://jrsoftware.org/inno-setup/downloads>
  and <https://jrsoftware.org/inno-setup/downloads/verify>
- Apprise API and library releases: <https://github.com/caronc/apprise-api/releases>
  and <https://github.com/caronc/apprise/releases>
- RTL-SDR Blog and libwdi releases: <https://github.com/rtlsdrblog/rtl-sdr-blog/releases>
  and <https://github.com/pbatard/libwdi/releases>

## Retained earlier review context

Operator-installed MySQL Connector/ODBC 9.0.0 through 9.5.0 must not be used;
Oracle's January 2026 Critical Patch Update lists CVE-2025-9230 for those
versions. Operators must use an actively supported, matching-bitness driver
and apply current Oracle CPU updates.

Oracle's July 2026 Critical Patch Update lists affected Connector/NET,
Connector/J and Connector/C++ components in the 9.7 line; it does not identify
Connector/ODBC as an affected component in that risk matrix. The August-reviewed
Connector/ODBC 9.7.0 GA download remains the historical PDW x64 integration
reference. PDW does not install the driver, and operators must still repeat the
vendor-advisory review before deployment rather than relying indefinitely on
this release record.

Official review sources:

- OpenSSL releases: <https://openssl-library.org/source/>
- OpenSSL advisories: <https://openssl-library.org/news/secadv/>
- curl releases: <https://curl.se/docs/releases.html>
- curl vulnerabilities: <https://curl.se/docs/vulnerabilities.html>
- curl 8.21.0 security status: <https://curl.se/docs/vuln-8.21.0.html>
- curl 8.22.0 security status: <https://curl.se/docs/vuln-8.22.0.html>
- OpenSSL August advisories: <https://openssl-library.org/news/secadv/20260813.txt>
  and <https://openssl-library.org/news/secadv/20260825.txt>
- libssh2 downloads: <https://libssh2.org/download/>
- libssh2 security advisories: <https://github.com/libssh2/libssh2/security>
- SQLite releases and security guidance: <https://sqlite.org/changes.html> and
  <https://sqlite.org/security.html>
- Windows `winsqlite3` API availability:
  <https://learn.microsoft.com/en-us/uwp/win32-and-com/win32-extension-apis>
- MySQL Connector/ODBC downloads and Oracle CPU advisories:
  <https://dev.mysql.com/downloads/connector/odbc/> and
  <https://www.oracle.com/security-alerts/>
- Oracle January 2026 Critical Patch Update:
  <https://www.oracle.com/security-alerts/cpujan2026.html>
- Oracle July 2026 Critical Patch Update:
  <https://www.oracle.com/security-alerts/cpujul2026.html>
- Inno Setup releases: <https://jrsoftware.org/isinfo.php>
- Inno Setup downloads, including 6.7.3 and 7.0.2:
  <https://jrsoftware.org/isdl.php>
- Inno Setup 6 revision history: <https://jrsoftware.org/files/is6-whatsnew.htm>
- Visual Studio 2026/MSVC v145 support boundary:
  <https://learn.microsoft.com/cpp/overview/what-s-new-for-msvc?view=msvc-150>
- CMake Visual Studio 18 2026 generator:
  <https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2018%202026.html>
- GitHub Windows runner images:
  <https://github.com/actions/runner-images>
- SDR# production and beta downloads: <https://airspy.com/download/>
- VB-CABLE Package 45 and platform support: <https://vb-audio.com/Cable/>
- VB-Audio donationware, professional-use, and distribution licensing:
  <https://vb-audio.com/Services/licensing.htm>

Repository checks confirmed that SQLite and MySQL event values use prepared
statements with bound parameters. Dynamic table names are accepted only after
`IsSafeSqlIdentifier` validation. Credentials are not embedded in SQL and the
ODBC connection buffer is cleared after use.

The 10 August 2026 v5.1 refresh rechecked the OpenSSL 3.5.7, curl 8.21.0,
and libssh2 1.11.1 archive SHA-256 values against their official release
artifacts; all repository pins matched. The official OpenSSL release and
advisory pages list 3.5.7 as the current 3.5 LTS maintenance release. curl
8.21.0 has no published security problems, and libssh2's official repository
lists no published advisories.

The v5.1 feature bundle introduces no new third-party native or runtime
dependency. Message Archive reuses the Windows `winsqlite3` binding already
linked by SQLite Output; the local dashboard, multi-channel receiver, and
signal conditioner use existing project or Windows APIs. Because Message
Archive can open an operator-selected database, required connection defenses
and its first-on-open bounded quick integrity check must succeed before schema
or message SQL runs. Files that fail are preserved unchanged for external
recovery.

The 11 August 2026 v5.2 refresh rechecked the official upstream release and
security pages. OpenSSL 3.5.7 remains the current 3.5 LTS maintenance release,
curl 8.21.0 remains the current published curl release with no published
security problems, libssh2 1.11.1 remains the latest official archive with no
published security advisories, and Inno Setup 6.7.3 remains the current 6.x
compiler revision. The Message History CSV export introduces no third-party
native or runtime dependency; it uses the existing Windows SQLite binding and
C++/Windows file APIs. The repository pins and decisions therefore remain
unchanged for v5.2.

The 11 August 2026 v5.3 refresh rechecked the same official release and
security sources. OpenSSL 3.5.7 remains the current supported 3.5 LTS release
through 8 April 2030; curl 8.21.0 remains the current published release with
zero listed vulnerabilities; libssh2 1.11.1 remains the newest official
archive; and Inno Setup 6.7.3 remains the current 6.x compiler revision. The
Capcode Directory filtering work introduces no new native or runtime
dependency and reuses the existing Windows SQLite binding and project code.
All repository pins and release decisions therefore remain unchanged for
v5.3.

The 11 August 2026 v5.4 refresh again checked the official upstream release
and security sources. OpenSSL 3.5.7 remains the current supported 3.5 LTS
release through 8 April 2030; curl 8.21.0 remains the current published
release with zero listed vulnerabilities; libssh2 1.11.1 remains the newest
official archive and has no published security advisory; and Inno Setup 6.7.3
remains the current 6.x compiler revision. FLEX shadow reassembly and display
layout introduce no third-party native or runtime dependency and use only
existing project and C++ standard-library code. Repository pins and release
decisions therefore remain unchanged for v5.4.

The 11 August 2026 v5.5 refresh checked the same native-dependency sources and
the new documented external integrations. OpenSSL 3.5.7 remains the current
3.5 LTS maintenance release; the 5 August 2026 low-severity OCSP advisory
explicitly states that OpenSSL 3.5 is not affected. curl 8.21.0 still lists
zero published vulnerabilities, and libssh2 1.11.1 remains the newest official
archive with no published advisory. Repository source versions and SHA-256
pins therefore remain unchanged.

Inno Setup 7.0.2 is available, while 6.7.3 remains the latest 6.x compiler.
PDW v5.5 deliberately retains pinned 6.7.3: changing the installer compiler's
major version while also changing clean-install profile and upgrade behavior
would broaden the release surface. Inno 7 evaluation remains a separate task
requiring Win32/x64 staging, build, metadata, install, upgrade, uninstall,
Defender, and signature verification before adoption.

The named profile was reviewed against SDR# production revision 1921 and
VB-CABLE Package 45. Both are external/operator-installed and no vendor binary,
driver, license key, or installer is downloaded or packaged by PDW. VB-CABLE is
donationware and its vendor requires licensing for professional use. PDW uses
existing Windows MMDevice/WASAPI APIs only, stores no real machine endpoint ID
in release defaults, and fails closed if the saved exact endpoint is missing.
The profile does not create or modify Capcode Directory data or `filters.ini`
and introduces no new linked native dependency. Fresh dual builds, tests,
package/source-tamper checks, combined installer smoke, CI/CodeQL and Defender
pass for Public Beta 1. Physical audio acceptance and trusted Authenticode
signing remain open; the maintainer-approved public beta must stay visibly
unsigned and hardware-unverified until those gates are completed.

The 11 August 2026 v5.5.1 Public Beta 2 refresh rechecked the official OpenSSL,
curl, libssh2, Inno Setup, SDR#, and VB-CABLE release/security sources. OpenSSL
3.5.7 remains the current supported 3.5 LTS release through 8 April 2030; curl
8.21.0 remains the current published release with zero listed vulnerabilities;
libssh2 1.11.1 remains the newest official archive with no published advisory;
Inno Setup 6.7.3 remains the current 6.x compiler while 7.0.2 is a separate
major-version migration; SDR# production revision 1921 and VB-CABLE Package 45
remain the external integration references. Capcode filtering, routing, label,
and migration changes add no third-party native/runtime dependency and reuse
existing Windows, SQLite, and project code. Repository pins and security
decisions therefore remain unchanged for v5.5.1.

The 12 August 2026 v5.5.2 release refresh again checked the official
OpenSSL, curl, libssh2, Inno Setup, MySQL Connector/ODBC, SDR#, and VB-CABLE
release and security pages. OpenSSL 3.5.7 remains the supported 3.5 LTS
release through 8 April 2030; curl 8.21.0 remains the current published
release with zero listed vulnerabilities; libssh2 1.11.1 remains the newest
official archive; Inno Setup 6.7.3 remains the latest 6.x compiler while 7.0.2
is a separate major-version migration; Connector/ODBC 9.7.0 is the current GA
release reviewed for the optional x64 DSN integration; and the external
profile references
remain SDR# production revision 1921 and VB-CABLE Package 45. Rejected-message
discarding, multipart presentation, pane repainting, Capcode CSV upsert, and
the Local Gateway Outbox add no bundled third-party native or runtime
dependency; the outbox uses the existing Windows `winsqlite3` binding.
Repository pins and security decisions therefore remain unchanged for v5.5.2.

The v5.5 distribution makes PDW's existing `/MD` compiler-runtime dependency
explicit by placing the architecture-matched Microsoft Visual C++ runtime DLLs
beside PDW. CMake's `InstallRequiredSystemLibraries` selects the current target
architecture, after which a repository allowlist limits output to
`concrt140.dll`, the reviewed `msvcp140` family, `vcruntime140.dll`, and x64
`vcruntime140_1.dll`. Package and installer staging require the exact expected
set, validate PE machine type, original filename, and the VC145 14.5x version
family. The Win32 set intentionally omits `vcruntime140_1.dll` because the
reviewed VC145 x86 redistributable directory does not supply it; Setup deletes
the complete cross-architecture allowlist before copying the chosen set.

PDW does not change to `/MT`, invoke or carry a `VC_redist` installer, or bundle
the UCRT, debug CRT, MFC, OpenMP, `vccorlib`, or unreviewed runtime DLLs. The
supported Windows floor provides the serviced UCRT. Microsoft runtime files
remain governed by Microsoft's Visual Studio licensing and redistributable-code
terms as recorded in `THIRD_PARTY_NOTICES.md`; PDW's GPL license does not
relicense those Microsoft binaries.

Build provenance is re-evaluated after the executable links. A Git checkout
must still have the configured commit and a clean status; a packaged `Source`
folder must still match its package-generated SHA-256 manifest and clean
Git-archive commit metadata. Configure-only `pending` markers and dirty or
changed trees cannot enter portable or installer staging. A pre-link step first
invalidates the marker beside the executable, and post-build validation alone
can promote it, closing the failed-validation/stale-marker path. Release staging
copies tracked inputs from one immutable archive of the accepted commit,
hash-checks mutable build outputs across each copy, and rechecks exact clean
`HEAD` after staging. `PDW_INSTALLER_INPUT_SHA256SUMS.txt` binds every staged
installer-input byte and rejects missing or unlisted files before and after
Setup compilation. Inno writes to a unique temporary output and the build moves
the executable to its public Setup filename only after postcompile provenance,
signature-policy, and optional Defender checks pass. The release package's
outer `SHA256SUMS.txt` also binds the inner source provenance and manifest;
Authenticode remains the separate public-release authenticity gate.

## 16 September 2026 development refresh

I found that the August security assessment no longer describes the pinned
dependencies: curl 8.21.0 now lists nine published issues, and OpenSSL's August
advisories recommend 3.5.8 for 3.5 users. I downloaded OpenSSL 3.5.8 and curl
8.22.0 from their official release locations and verified each archive against
the SHA-256 digest in the publisher's GitHub release metadata. The exact pins
are recorded in `THIRD_PARTY_NOTICES.md` and `scripts/build-dependencies.ps1`.

I retained the TLS backends and feature choices: SMTP uses OpenSSL's TLS client,
curl uses Windows Schannel, and libssh2 uses Windows CNG. The curl OpenSSL-provider
and pinning advisories therefore do not describe this curl build. The source
review found no QUIC, DTLS, CMP, CMS or raw-public-key use in PDW's SMTP client.
This is an applicability observation, not a claim that all dependency issues
are unreachable or that native integration testing can be skipped.

I rechecked libssh2's download and advisory pages (1.11.1; no published GitHub
advisories), SQLite's release/security guidance, MSVC 14.51/v145 guidance,
Inno Setup's download and 6.x history, SDR# production 1921/beta 1922, VB-CABLE
Package 45, RTL-SDR Blog V1.4.0 and libwdi v1.5.1 release metadata. Those pins
and external integration boundaries remain unchanged. Windows SQLite remains
an OS-serviced dependency; its upstream release number is not the version of
the installed Windows binding.

I also opened Oracle's July CPU and September Critical Security Patch Update.
Neither retrieved page identified Connector/ODBC, but the Connector/ODBC
download and release-note pages returned HTTP 403. I have not established the
current binary distribution from that partial review. I then checked Oracle's
official `mysql/mysql-connector-odbc` source repository: tag `26.7.1`, commit
`0c93eb7c94abbc5aa4c1118c4b2ce16e3bd0afd7`, declares version 26.7.1 and quality
`GA` in `version.cmake`. That establishes newer released source, not Windows
driver availability or local compatibility. The driver is optional and
operator-managed; its enabled use requires a completed vendor review. Source:
<https://github.com/mysql/mysql-connector-odbc/blob/26.7.1/version.cmake>.

The new dependencies are locally built development candidates: both architectures
build, pass 37/37 CTest tests and execute the WASAPI/WinMM smoke programs. These
results do not replace transfer/SMTP acceptance or release staging. Clean source provenance,
both architecture build/test/device-smoke gates, package/source-tamper and Setup
gates, native startup, signing and physical acceptance must be satisfied before
release adoption. Current execution evidence belongs in `HANDOVER.md` and the
direct-source review handoff; the dated August paragraphs above remain historical.

## Required review procedure

1. Check every official release and advisory page above.
2. Compare the pinned version, support lifetime, fixes, and published security
   impact; add new dependencies and external integrations to this table.
3. Update source URLs and SHA-256 pins only from official upstream material.
4. Build and test the candidate for x86 and x64.
5. Re-run SQL, transfer, notification, package, and native UI smoke relevant to
   the update.
6. Record the review date and outcome here, including why an available update
   was adopted or deferred.

This file records a point-in-time review. It is not evidence that a dependency
will remain current after the review date.
