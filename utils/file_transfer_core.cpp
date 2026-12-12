#include "file_transfer_core.h"
#include "transfer_snapshot.h"
#include "headers/pdw.h"
#include <wincrypt.h>
#include <cstdarg>
#include <cstdio>
#include <memory>

namespace pdw { namespace transfer {
	using namespace std;
	constexpr long FTP_CONNECT_TIMEOUT_MS = 15000L;
	constexpr long FTP_LOW_SPEED_SECONDS = 30L;

	void UploadSchedule::Configure(ULONGLONG now, unsigned seconds)
	{
		++generation_;
		interval_ = (seconds >= FTP_MIN_INTERVAL && seconds <= FTP_MAX_INTERVAL ? seconds : 60u) * 1000ULL;
		next_ = now + interval_;
	}

	bool UploadSchedule::Poll(ULONGLONG now, bool busy)
	{
		if (busy || now < next_) return false;
		next_ = now + interval_;
		return true;
	}

	void UploadSchedule::Finish(ULONGLONG now, unsigned generation)
	{
		if (generation_ == generation) next_ = now + interval_;
	}

	void AppendFtpLog(const char *directory, const char *format, ...)
	{
		char logPath[MAX_PATH];
		const int written = snprintf(logPath, sizeof(logPath), "%s\\FileTransfer.log", directory);
		if (written < 0 || static_cast<size_t>(written) >= sizeof(logPath)) return;

		FILE *logFile = fopen(logPath, "a");
		if (logFile == NULL) return;

		SYSTEMTIME now;
		GetLocalTime(&now);
		fprintf(logFile, "%04u-%02u-%02u %02u:%02u:%02u  ",
			(unsigned int) now.wYear, (unsigned int) now.wMonth, (unsigned int) now.wDay,
			(unsigned int) now.wHour, (unsigned int) now.wMinute, (unsigned int) now.wSecond);

		va_list arguments;
		va_start(arguments, format);
		vfprintf(logFile, format, arguments);
		va_end(arguments);

		fprintf(logFile, "\n");
		fclose(logFile);
	}

	const char *ProtocolName(int protocol)
	{
		switch (protocol)
		{
			case FTP_PROTOCOL_FTP: return "FTP";
			case FTP_PROTOCOL_FTPS_EXPLICIT: return "FTPS (explicit TLS)";
			case FTP_PROTOCOL_FTPS_IMPLICIT: return "FTPS (implicit TLS)";
			case FTP_PROTOCOL_SFTP: return "SFTP";
		}
		return "Unknown protocol";
	}

	static const char *ProtocolScheme(int protocol)
	{
		if (protocol == FTP_PROTOCOL_FTPS_IMPLICIT) return "ftps";
		if (protocol == FTP_PROTOCOL_SFTP) return "sftp";
		return "ftp";
	}

	bool ProtocolIsFtpFamily(int protocol)
	{
		return protocol == FTP_PROTOCOL_FTP ||
			protocol == FTP_PROTOCOL_FTPS_EXPLICIT ||
			protocol == FTP_PROTOCOL_FTPS_IMPLICIT;
	}

	bool NormalizeSshHostKey(const char *source, string &normalized, string &error)
	{
		normalized = source == NULL ? "" : source;
		size_t first = normalized.find_first_not_of(" \t\r\n");
		size_t last = normalized.find_last_not_of(" \t\r\n");
		if (first == string::npos)
		{
			normalized.clear();
			error = "Enter the SFTP server's SHA256 host-key fingerprint.";
			return false;
		}
		normalized = normalized.substr(first, last-first+1);
		if (normalized.size() >= 7 && _strnicmp(normalized.c_str(), "SHA256:", 7) == 0)
			normalized.erase(0, 7);

		if ((normalized.size() != 43 && normalized.size() != 44) ||
			normalized.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") < 43 ||
			(normalized.size() == 44 && normalized[43] != '='))
		{
			error = "The SFTP host-key fingerprint is not a valid SHA256 Base64 value.";
			return false;
		}
		if (normalized.size() == 43) normalized += "=";

		DWORD decodedSize = 0;
		if (!CryptStringToBinaryA(normalized.c_str(), (DWORD) normalized.size(), CRYPT_STRING_BASE64,
			NULL, &decodedSize, NULL, NULL) || decodedSize != 32)
		{
			error = "The SFTP host-key fingerprint must be a SHA256 fingerprint copied from the hosting provider.";
			return false;
		}
		return true;
	}

	static bool BuildRemoteUrl(int protocol, const string &server, unsigned int port,
		const string &remoteDirectory, const string &remoteName, string &urlText)
	{
		unique_ptr<CURLU, decltype(&curl_url_cleanup)> resource(curl_url(), curl_url_cleanup);
		CURLU *url = resource.get();
		if (!url) return false;

		char portText[16];
		snprintf(portText, sizeof(portText), "%u", port);
		portText[sizeof(portText)-1] = '\0';

		string path = remoteDirectory;
		for (size_t index = 0; index < path.size(); index++)
			if (path[index] == '\\') path[index] = '/';

		if (protocol == FTP_PROTOCOL_SFTP)
		{
			if (path.empty()) path = "/~/";
			else if (path[0] == '~') path.insert(path.begin(), '/');
			else if (path[0] != '/') path = "/~/" + path;
		}
		else if (path.empty() || path[0] != '/') path.insert(path.begin(), '/');

		if (path[path.size()-1] != '/') path += "/";
		path += remoteName;

		CURLUcode result = curl_url_set(url, CURLUPART_SCHEME, ProtocolScheme(protocol), 0);
		if (result == CURLUE_OK) result = curl_url_set(url, CURLUPART_HOST, server.c_str(), 0);
		if (result == CURLUE_OK) result = curl_url_set(url, CURLUPART_PORT, portText, 0);
		if (result == CURLUE_OK) result = curl_url_set(url, CURLUPART_PATH, path.c_str(), CURLU_URLENCODE);

		char *generatedUrl = NULL;
		if (result == CURLUE_OK) result = curl_url_get(url, CURLUPART_URL, &generatedUrl, 0);
		unique_ptr<char, decltype(&curl_free)> generated(generatedUrl, curl_free);
		if (result == CURLUE_OK && generatedUrl != NULL) urlText = generatedUrl;

		return result == CURLUE_OK && !urlText.empty();
	}

	static int TransferProgress(void *context, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
	{
		return InterlockedCompareExchange(static_cast<volatile LONG*>(context), 0, 0) != 0 ? 1 : 0;
	}

	string BaseName(const string &path)
	{
		size_t slash = path.find_last_of("\\/");
		if (slash == string::npos) return path;
		return path.substr(slash+1);
	}

	UploadReport RunUpload(const FtpUploadTask &task, volatile LONG &stopping, const char *directory, SessionFactory createSession)
	{
		UploadReport report;
		if (task.protocol < FTP_PROTOCOL_FTP || task.protocol > FTP_PROTOCOL_SFTP ||
			task.server.empty() || !task.port || task.port > 65535 || !createSession)
		{
			report.failed = static_cast<unsigned>(task.files.size());
			AppendFtpLog(directory, "ERROR: Invalid transfer settings.");
			return report;
		}

		for (size_t index = 0; index < task.files.size(); index++)
		{
			if (InterlockedCompareExchange(&stopping, 0, 0) != 0)
			{
				report.failed += (unsigned int) (task.files.size()-index);
				break;
			}

			const unsigned position = static_cast<unsigned>(index + 1);
			pdw::transfer::Snapshot snapshot;
			if (!snapshot.Capture(task.files[index].c_str(), stopping))
			{
				AppendFtpLog(directory, "ERROR: File %u: could not create a private snapshot.", position);
				++report.failed;
				continue;
			}

			string remoteUrl;
			if (!BuildRemoteUrl(task.protocol, task.server, task.port, task.remoteDirectory,
				BaseName(task.files[index]), remoteUrl))
			{
				AppendFtpLog(directory, "ERROR: File %u: invalid upload destination.", position);
				++report.failed;
				continue;
			}

			unique_ptr<CURL, decltype(&curl_easy_cleanup)> session(createSession(), curl_easy_cleanup);
			CURL *curl = session.get();
			if (!curl)
			{
				AppendFtpLog(directory, "ERROR: File %u: session unavailable.", position);
				++report.failed;
				continue;
			}
			CURLcode result = CURLE_OK;

#define PDW_CURL_SETOPT(option, value) \
			do { if (result == CURLE_OK) result = curl_easy_setopt(curl, option, value); } while (0)
			PDW_CURL_SETOPT(CURLOPT_URL, remoteUrl.c_str());
			PDW_CURL_SETOPT(CURLOPT_PROTOCOLS_STR, ProtocolScheme(task.protocol));
			PDW_CURL_SETOPT(CURLOPT_USERNAME, task.username.c_str());
			PDW_CURL_SETOPT(CURLOPT_PASSWORD, task.password.c_str());
			PDW_CURL_SETOPT(CURLOPT_UPLOAD, 1L);
			PDW_CURL_SETOPT(CURLOPT_READFUNCTION, pdw::transfer::Snapshot::Read);
			PDW_CURL_SETOPT(CURLOPT_READDATA, &snapshot);
			PDW_CURL_SETOPT(CURLOPT_INFILESIZE_LARGE, snapshot.Size());
			PDW_CURL_SETOPT(CURLOPT_CONNECTTIMEOUT_MS, FTP_CONNECT_TIMEOUT_MS);
			PDW_CURL_SETOPT(CURLOPT_LOW_SPEED_LIMIT, 1L);
			PDW_CURL_SETOPT(CURLOPT_LOW_SPEED_TIME, FTP_LOW_SPEED_SECONDS);
			PDW_CURL_SETOPT(CURLOPT_NOSIGNAL, 1L);
			PDW_CURL_SETOPT(CURLOPT_NOPROGRESS, 0L);
			PDW_CURL_SETOPT(CURLOPT_XFERINFOFUNCTION, TransferProgress);
			PDW_CURL_SETOPT(CURLOPT_XFERINFODATA, const_cast<LONG*>(&stopping));
			PDW_CURL_SETOPT(CURLOPT_SSL_VERIFYPEER, 1L);
			PDW_CURL_SETOPT(CURLOPT_SSL_VERIFYHOST, 2L);
			PDW_CURL_SETOPT(CURLOPT_TCP_KEEPALIVE, 1L);

			if (task.protocol == FTP_PROTOCOL_FTPS_EXPLICIT || task.protocol == FTP_PROTOCOL_FTPS_IMPLICIT)
			{
				PDW_CURL_SETOPT(CURLOPT_USE_SSL, CURLUSESSL_ALL);
				PDW_CURL_SETOPT(CURLOPT_FTPSSLAUTH, CURLFTPAUTH_TLS);
				PDW_CURL_SETOPT(CURLOPT_SSLVERSION, CURL_SSLVERSION_TLSv1_2);
			}

			if (ProtocolIsFtpFamily(task.protocol) && !task.passive)
				PDW_CURL_SETOPT(CURLOPT_FTPPORT, "-");

			if (task.protocol == FTP_PROTOCOL_SFTP)
			{
				if (task.sshHostKeySha256.empty()) result = CURLE_PEER_FAILED_VERIFICATION;
				PDW_CURL_SETOPT(CURLOPT_SSH_AUTH_TYPES,
					CURLSSH_AUTH_PASSWORD | CURLSSH_AUTH_KEYBOARD);
				PDW_CURL_SETOPT(CURLOPT_SSH_HOST_PUBLIC_KEY_SHA256, task.sshHostKeySha256.c_str());
			}
#undef PDW_CURL_SETOPT

			if (result == CURLE_OK) result = curl_easy_perform(curl);
			if (result == CURLE_OK && snapshot.Remaining()) result = CURLE_PARTIAL_FILE;

			if (result == CURLE_OK)
			{
				AppendFtpLog(directory, "Uploaded file %u using %s", position, ProtocolName(task.protocol));
				++report.uploaded;
			}
			else
			{
				AppendFtpLog(directory, "ERROR: File %u: %s (%d)", position, curl_easy_strerror(result), static_cast<int>(result));
				++report.failed;
			}
		}

		return report;
	}

} }
