#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "file_transfer_core.h"
#include "transfer_snapshot.h"
#include "curl_runtime.h"
#include "headers/pdw.h"

using namespace pdw::transfer;

namespace fs = std::filesystem;

void Require(bool passed, const char* detail)
{
	if (!passed) throw std::runtime_error(detail);
}

struct Fixture
{
	fs::path root = fs::temp_directory_path() / ("pdw-transfer-" + std::to_string(GetCurrentProcessId()) +
		"-" + std::to_string(GetTickCount64()));
	fs::path source = root / "synthetic #private.dat";
	fs::path log = root / "FileTransfer.log";
	fs::path scratch = root / "temp";

	Fixture()
	{
		Require(fs::create_directory(root) && fs::create_directory(scratch), "Could not isolate test folder");
		Require(SetEnvironmentVariableW(L"TMP", scratch.c_str()) && fs::equivalent(fs::temp_directory_path(), scratch),
			"Could not isolate temporary files");
	}

	~Fixture()
	{
		std::error_code ignored;
		SetFileAttributesW(source.c_str(), FILE_ATTRIBUTE_NORMAL);
		fs::remove(source, ignored);
		fs::remove(log, ignored);
		for (const auto& entry : fs::directory_iterator(scratch, ignored))
		{
			SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
			fs::remove(entry.path(), ignored);
		}
		fs::remove(scratch, ignored);
		fs::remove(root, ignored);
	}
};

void CheckSchedule()
{
	UploadSchedule schedule;
	constexpr ULONGLONG start = 0xffffffffULL - 4000;
	schedule.Configure(start, 10);
	const auto generation = schedule.Generation();
	Require(!schedule.Poll(start + 9999, false) && schedule.Poll(start + 10000, false), "Timer rollover failed");
	Require(!schedule.Poll(start + 21000, true), "Concurrent upload allowed");
	schedule.Finish(start + 24000, generation);
	Require(!schedule.Poll(start + 33999, false) && schedule.Poll(start + 34000, false), "Wrong completion interval");
	schedule.Configure(start + 35000, 86400);
	schedule.Finish(start + 36000, generation);
	Require(!schedule.Poll(start + 86434999, false) && schedule.Poll(start + 86435000, false), "Old task moved deadline");
	schedule.Configure(start, 0);
	Require(!schedule.Poll(start + 59999, false) && schedule.Poll(start + 60000, false), "Invalid interval fallback");
}

void CheckCopies(const Fixture& fixture)
{
	const auto source = fixture.source.string();
	volatile LONG stop = 0;
	for (const auto size : {0, 1, 65535, 65536, 65537, 300001})
	{
		std::string expected(size, '\0');
		for (int index = 0; index < size; ++index) expected[index] = static_cast<char>(index % 251);
		std::ofstream(fixture.source, std::ios::binary).write(expected.data(), size);
		{
			pdw::transfer::Snapshot snapshot;
			Require(snapshot.Capture(source.c_str(), stop) && snapshot.Size() == size, "Snapshot size mismatch");
			Require(!fs::is_empty(fixture.scratch), "Missing temporary handle");
			const auto entry = fs::directory_iterator(fixture.scratch)->path();
			std::ifstream otherReader(entry, std::ios::binary);
			Require(!otherReader, "A second reader could open the private snapshot");
			std::ofstream(fixture.source, std::ios::binary | std::ios::app) << "later";
			std::string result;
			char block[4093];
			while (snapshot.Remaining())
			{
				const auto count = pdw::transfer::Snapshot::Read(block, 1, sizeof(block), &snapshot);
				Require(count && count <= sizeof(block), "Snapshot read failed");
				result.append(block, count);
			}
			Require(result == expected && pdw::transfer::Snapshot::Read(block, 1, 1, &snapshot) == 0,
				"Appends changed the fixed upload or EOF");
		}
		Require(fs::is_empty(fixture.scratch) && fs::file_size(fixture.source) == expected.size() + 5,
			"Wrong lifetime or source modified");
	}
	Require(!pdw::transfer::Snapshot().Capture(fixture.log.string().c_str(), stop), "Missing source accepted");
	stop = 1;
	Require(!pdw::transfer::Snapshot().Capture(source.c_str(), stop) && fs::is_empty(fixture.scratch),
		"Cancelled upload retained a snapshot");
}

std::string testAuthority;

CURL* TestSession()
{
	CURL* session = curl_easy_init();
	if (!session) return nullptr;
	curl_blob authority{testAuthority.data(), testAuthority.size(), CURL_BLOB_COPY};
	if (curl_easy_setopt(session, CURLOPT_PROXY, "") != CURLE_OK ||
		curl_easy_setopt(session, CURLOPT_TIMEOUT_MS, 15000L) != CURLE_OK ||
		(!testAuthority.empty() && curl_easy_setopt(session, CURLOPT_CAINFO_BLOB, &authority) != CURLE_OK))
	{
		curl_easy_cleanup(session);
		return nullptr;
	}
	return session;
}

void CheckLoopback(const Fixture& fixture, char** arguments)
{
	FtpUploadTask task{};
	task.protocol = std::stoi(arguments[2]);
	task.server = "127.0.0.1";
	task.port = std::stoul(arguments[3]);
	Require(task.protocol >= FTP_PROTOCOL_FTP && task.protocol <= FTP_PROTOCOL_SFTP && task.port > 1023 &&
		task.port < 65536, "Invalid test arguments");
	task.username = "fixture";
	task.passive = std::string(arguments[1]) == "--loopback";
	Require(task.passive || task.protocol != FTP_PROTOCOL_SFTP, "Invalid active transfer protocol");
	Require(std::getline(std::cin, task.password) && task.password.size() == 48, "Missing ephemeral input");
	if (task.protocol == FTP_PROTOCOL_SFTP)
	{
		std::string error;
		Require(NormalizeSshHostKey(arguments[4], task.sshHostKeySha256, error), "Invalid synthetic pin");
	}
	else if (task.protocol != FTP_PROTOCOL_FTP && std::string(arguments[4]) != "-")
	{
		std::ifstream input(arguments[4], std::ios::binary);
		testAuthority.assign(std::istreambuf_iterator<char>(input), {});
		Require(!testAuthority.empty(), "Missing ephemeral root");
	}
	{
		std::ofstream source(fixture.source, std::ios::binary);
		for (unsigned index = 0; index < 131329; ++index) source.put(static_cast<char>(index % 251));
		Require(source.good(), "Synthetic transfer source failed");
	}
	Require(SetFileAttributesW(fixture.source.c_str(), FILE_ATTRIBUTE_READONLY), "Read-only fixture failed");
	task.files.push_back(fixture.source.string());
	volatile LONG stop = 0;
	const auto report = RunUpload(task, stop, fixture.root.string().c_str(), TestSession);
	std::ifstream stream(fixture.log);
	const std::string log(std::istreambuf_iterator<char>(stream), {});
	Require(!log.empty() && log.find("synthetic") == std::string::npos && log.find(task.password) == std::string::npos &&
		log.find("fixture") == std::string::npos && log.find(task.server) == std::string::npos &&
		log.find("private-reply") == std::string::npos, "Private data reached transfer log");
	Require(fs::is_empty(fixture.scratch), "Snapshot left after transfer");
	const std::string expected(arguments[5]);
	if (expected == "success") Require(report.Success() && report.uploaded == 1, log.c_str());
	else
	{
		Require(!report.Success() && report.failed == 1 && !report.uploaded, "Negative control not rejected");
		if (expected == "untrusted") Require(log.find("(60)") != std::string::npos, log.c_str());
	}
}

int main(int argc, char** argv) try
{
	Fixture fixture;
	Require(CurlRuntimeAcquire(), "libcurl unavailable");
	if (argc == 6 && (std::string(argv[1]) == "--loopback" || std::string(argv[1]) == "--active-loopback"))
	{
		CheckLoopback(fixture, argv);
		CurlRuntimeRelease();
		return 0;
	}
	Require(argc == 1, "Unexpected test arguments");
	CheckSchedule();
	CheckCopies(fixture);
	std::ofstream(fixture.source, std::ios::binary) << "synthetic data";
	Require(SetFileAttributesW(fixture.source.c_str(), FILE_ATTRIBUTE_READONLY), "Source must be read-only");
	FtpUploadTask task{};
	task.protocol = FTP_PROTOCOL_FTP;
	task.server = "bad/host";
	task.port = 21;
	task.files.push_back(fixture.source.string());
	volatile LONG stop = 0;
	const auto report = RunUpload(task, stop, fixture.root.string().c_str());
	Require(!report.Success() && report.failed == 1 && !report.uploaded, "Invalid endpoint accepted");
	std::ifstream stream(fixture.log);
	std::string line;
	std::getline(stream, line);
	const bool privateLog = !line.empty() && line.find("synthetic") == std::string::npos;
	const bool cleaned = fs::is_empty(fixture.scratch);
	std::cout << "No temporary snapshot left: " << cleaned << "; filename absent from log: " << privateLog << '\n';
	CurlRuntimeRelease();
	Require(cleaned && privateLog, "An upload failure retained source data or disclosed the filename");
	return 0;
}
catch (const std::exception& error)
{
	std::cerr << error.what() << '\n';
	return 1;
}
