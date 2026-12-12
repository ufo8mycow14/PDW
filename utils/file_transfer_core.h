#ifndef PDW_FILE_TRANSFER_CORE_H
#define PDW_FILE_TRANSFER_CORE_H

#include <windows.h>
#include <curl/curl.h>
#include <string>
#include <vector>

namespace pdw { namespace transfer {

	class UploadSchedule
	{
		ULONGLONG next_ = 0;
		ULONGLONG interval_ = 60000;
		unsigned generation_ = 0;

	public:
		unsigned Generation() const { return generation_; }
		void Configure(ULONGLONG now, unsigned seconds);
		bool Poll(ULONGLONG now, bool busy);
		void Finish(ULONGLONG now, unsigned generation);
	};

	struct FtpUploadTask
	{
		FtpUploadTask() = default;
		FtpUploadTask(const FtpUploadTask&) = delete;
		FtpUploadTask& operator=(const FtpUploadTask&) = delete;
		~FtpUploadTask() { if (!password.empty()) SecureZeroMemory(&password[0], password.size()); }

		int protocol = -1;
		std::string server;
		unsigned int port = 0;
		std::string username;
		std::string password;
		std::string remoteDirectory;
		std::string sshHostKeySha256;
		bool passive = true;
		unsigned settingsGeneration = 0;
		std::vector<std::string> files;
	};

	struct UploadReport
	{
		unsigned uploaded = 0;
		unsigned failed = 0;
		bool Success() const { return uploaded != 0 && failed == 0; }
	};

	using SessionFactory = decltype(&curl_easy_init);
	const char* ProtocolName(int protocol);
	bool ProtocolIsFtpFamily(int protocol);
	bool NormalizeSshHostKey(const char* source, std::string& normalized, std::string& error);
	std::string BaseName(const std::string& path);
	void AppendFtpLog(const char* directory, const char* format, ...);
	UploadReport RunUpload(const FtpUploadTask& task, volatile LONG& stopping, const char* directory,
		SessionFactory createSession = curl_easy_init);

} }
#endif
