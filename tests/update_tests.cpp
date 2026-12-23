#include "utils/update_feed.h"
#include "utils/update_install.h"
#include "Headers/version.h"
#include <winrt/base.h>
#include <iostream>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
using namespace pdw::updates;
const std::string base(40, 'a'), head(40, 'b');

void Expect(bool valid, const char* failure)
{
	if (!valid) throw std::runtime_error(failure);
}

template<class Operation> void Reject(Result reason, Operation operation)
{
	try { operation(); }
	catch (Result actual) { Expect(actual == reason, "wrong failure category"); return; }
	throw std::runtime_error("unsafe input was accepted");
}

std::string Fixture(const std::wstring& path, const std::string& workflow, const std::string& extra = {}, bool ownerScan = true)
{
	if (path.find(L"/git/ref/") == 0)
		return R"({"ref":"refs/heads/master","object":{"type":"commit","sha":")" + head + R"("}})";
	if (path.find(L"/compare/") == 0)
		return R"({"status":"ahead","ahead_by":1,"behind_by":0,"base_commit":{"sha":")" + base + R"("}})";
	if (path.find(L"/actions/runs?") == 0)
	{
		const auto common = R"(,"actor":{"id":301272714},"triggering_actor":{"id":301272714},"head_sha":")" + head +
			R"(","repository":{"id":1329372675},"head_repository":{"id":1329372675},"head_branch":"master","status":"completed","conclusion":"success"})";
		const auto scan = R"(,{"workflow_id":330847327,"id":48949518591,"path":"dynamic/github-code-scanning/codeql","event":"dynamic")" + common;
		return R"({"workflow_runs":[)" + extra + R"({"workflow_id":330800294,"id":48949519621,"path":".github/workflows/build.yml","event":"push")" +
			common + (ownerScan ? scan : "") + "]}";
	}
	if (path == L"/actions/runs/48949519621/artifacts?per_page=100")
		return R"({"total_count":1,"artifacts":[{"id":16606582150,"name":")" PDW_PACKAGE_BASENAME R"(-Setup-Unsigned-CI","size_in_bytes":1234,"expired":false,"digest":"sha256:)" +
			std::string(64, 'f') + R"(","workflow_run":{"id":48949519621,"repository_id":1329372675,"head_repository_id":1329372675,"head_sha":")" + head + R"(","head_branch":"master"}}]})";
	if (path.find(L"/contents/") == 0) return workflow;
	throw std::runtime_error("unexpected API request");
}

void Append(std::string& output, size_t value, unsigned width)
{
	for (unsigned index = 0; index < width; ++index)
	{
		output += static_cast<char>(value & 255);
		value >>= 8;
	}
}

std::string Archive(const std::map<std::string, std::string>& entries)
{
	std::string data, directory;
	for (const auto& entry : entries)
	{
		const auto offset = data.size();
		Append(data, 0x04034b50, 4);
		data.append(22, '\0');
		Append(data, entry.first.size(), 2);
		Append(data, 0, 2);
		data += entry.first + entry.second;
		Append(directory, 0x02014b50, 4);
		directory.append(16, '\0');
		Append(directory, entry.second.size(), 4);
		Append(directory, entry.second.size(), 4);
		Append(directory, entry.first.size(), 2);
		directory.append(12, '\0');
		Append(directory, offset, 4);
		directory += entry.first;
	}
	std::string end;
	Append(end, 0x06054b50, 4);
	Append(end, 0, 4);
	Append(end, entries.size(), 2);
	Append(end, entries.size(), 2);
	Append(end, directory.size(), 4);
	Append(end, data.size(), 4);
	Append(end, 0, 2);
	return data + directory + end;
}

void TestArchive(Candidate target)
{
	const auto name = target.package + "-Setup.exe";
	std::map<std::string, std::string> files{{name, "test"}, {name + ".sha256", Hash("test") + "  " + name + "\r\n"}};
	for (const std::string platform : {"Win32", "x64"})
		files["PDW-" + platform + ".sha256"] = "PDW-INSTALLER-INPUT-MANIFEST v1\r\ncommit=" + target.commit +
			"\r\narchitecture=" + platform + "\r\n" + Hash(platform) + "  " + target.executable + "\r\n" +
			Hash("marker") + "  PDW_BUILD_COMMIT.txt\r\n" + Hash("profile") + "  PDW.INI\r\n";
	auto data = Archive(files);
	const auto bind = [&]() { target.digest = Hash(data); target.bytes = data.size(); };
	bind();
	Expect(VerifyArchive(target, data, "Win32").files.at(target.executable) == Hash("Win32"), "Win32 selection");
	Expect(VerifyArchive(target, data, "x64").files.at(target.executable) == Hash("x64"), "x64 selection");
	const auto reject = [&]() { Reject(Result::InvalidDownload, [&] { VerifyArchive(target, data, "Win32"); }); };
	data[5] ^= 1;
	reject();
	data.resize(data.size() - 3);
	bind(); reject();
	data = Archive(files);
	data[data.size() - 5] = static_cast<char>(0xff);
	bind(); reject();
	for (const std::string unsafe : {"../outside", "file:stream", "C:/outside", "//host/path", "pdw.ini", "dir./file"})
	{
		auto changed = files;
		changed["PDW-Win32.sha256"] += Hash("file") + "  " + unsafe + "\r\n";
		data = Archive(changed);
		bind(); reject();
	}
	files[name] = "altered";
	data = Archive(files);
	bind(); reject();
	files[name] = "test";
	files["PDW-x64.sha256"] = files["PDW-Win32.sha256"];
	data = Archive(files);
	bind(); reject();
}

void TestBackup()
{
	namespace fs = std::filesystem;
	const auto root = fs::temp_directory_path() / ("pdw-update-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
	const auto app = root / L"program";
	const auto current = app / L"test.exe";
	const auto marker = app / L"PDW_BUILD_COMMIT.txt";
	const auto profile = app / L"PDW.INI";
	const auto data = app / L"operator" / L"sample.txt";
	Expect(fs::create_directory(root) && fs::create_directories(data.parent_path()), "fixture directory");
	const auto write = [](const fs::path& path, const std::string& content) {
		std::ofstream output(path, std::ios::binary);
		Expect(static_cast<bool>(output << content), "write fixture");
	};
	write(current, "old");
	write(marker, "commit=" + base + "\nstate=clean\n");
	write(profile, "synthetic settings");
	write(data, "synthetic data");
	const Manifest files{{"test.exe", Hash("new")}, {"PDW.INI", Hash("empty")}};
	Expect(MatchesBuild(app, base) && !MatchesBuild(app, head), "installed provenance");
	Expect(InstallWithBackup(current, app / L"nested", files, [] { return true; }) == Result::BackupFailed, "nested backup rejected");
	auto extra = files;
	extra["new.exe"] = Hash("new launcher");
	Expect(InstallWithBackup(current, root / L"failed", extra, [&] {
		write(current, "wrong"); write(app / L"new.exe", "new launcher"); return false;
	}) == Result::Restored && HashFile(current) == Hash("old") && !fs::exists(app / L"new.exe"), "failed installer rollback");
	Expect(InstallWithBackup(current, root / L"changed", files, [&] {
		write(current, "new"); write(data, "wrong"); write(profile, "lost"); return true;
	}) == Result::Restored && HashFile(data) == Hash("synthetic data") && HashFile(profile) == Hash("synthetic settings"), "operator rollback");
	Expect(InstallWithBackup(current, root / L"tampered", files, [&] {
		write(current, "not the new build"); return true;
	}) == Result::Restored && HashFile(current) == Hash("old"), "post-install mismatch rollback");
	Expect(InstallWithBackup(current, root / L"success", files, [&] {
		write(current, "new"); return true;
	}) == Result::Installed && HashFile(current) == Hash("new") && !fs::exists(root / L"success"), "verified successful upgrade");
	Expect(InstallWithBackup(current, root / L"restart", files, [] { return true; }, [] { return false; }) == Result::RestartFailed &&
		HashFile(root / L"restart" / L"PDW.INI") == Hash("synthetic settings"), "keep backup on restart failure");
	for (const auto* folder : {L"program", L"changed", L"failed", L"tampered", L"restart"})
	{
		for (const auto& item : {current, marker, profile, data}) fs::remove(root / folder / item.lexically_relative(app));
		fs::remove(root / folder / L"operator");
		fs::remove(root / folder);
	}
	fs::remove(root);
}

void TestMutableRuntimeExclusion()
{
	namespace fs = std::filesystem;
	const auto root = fs::temp_directory_path() / ("pdw-update-mutable-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
	const auto app = root / L"program";
	const auto current = app / L"test.exe";
	const auto marker = app / L"PDW_BUILD_COMMIT.txt";
	const auto write = [](const fs::path& path, const std::string& content) {
		fs::create_directories(path.parent_path());
		std::ofstream output(path, std::ios::binary);
		Expect(static_cast<bool>(output << content), "write mutable fixture");
	};
	write(current, "old");
	write(marker, "commit=" + base + "\nstate=clean\n");
	const std::vector<fs::path> mutableFiles = {
		app / L"pdw-history.sqlite3",
		app / L"pdw-history.sqlite3-wal",
		app / L"pdw-history.sqlite3-shm",
		app / L"pdw-history.sqlite3-journal",
		app / L"pdw-gateway-outbox.sqlite3",
		app / L"pdw-messages.sqlite3",
		app / L"custom.db",
		app / L"pdw-pager-counts.bin",
		app / L"Logfiles" / L"today.log",
		app / L"PublishQueue" / L"job.pdwjob",
		app / L"Published" / L"messages.json",
		app / L"DeadLetter" / L"bad.pdwjob",
		app / L"backups" / L"old.bak"
	};
	for (const auto& path : mutableFiles) write(path, "before");
	const Manifest files{{"test.exe", Hash("new")}};
	Expect(InstallWithBackup(current, root / L"restart", files, [&] {
		write(current, "new");
		for (const auto& path : mutableFiles) write(path, "after");
		return true;
	}, [] { return false; }) == Result::RestartFailed, "mutable files must not trigger verification rollback");
	for (const auto& path : mutableFiles)
	{
		Expect(HashFile(path) == Hash("after"), "mutable operator file changes are preserved");
		Expect(!fs::exists(root / L"restart" / path.lexically_relative(app)), "mutable operator file is excluded from backup");
	}
	fs::remove_all(root);
}

void TestWorkerResource(const wchar_t* program, const wchar_t* worker)
{
	const std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)> image(
		LoadLibraryExW(program, nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE), FreeLibrary);
	const auto module = image.get();
	if (!module) throw std::runtime_error("open PDW resource image");
	const auto resource = FindResourceW(module, MAKEINTRESOURCEW(workerResource), RT_RCDATA);
	if (!resource) throw std::runtime_error("embedded worker resource");
	const auto loaded = LoadResource(module, resource);
	if (!loaded) throw std::runtime_error("load worker bytes");
	const auto bytes = static_cast<const char*>(LockResource(loaded));
	Expect(bytes && Hash({bytes, SizeofResource(module, resource)}) == HashFile(worker), "embedded worker matches the built binary");
}

void TestPolicy(const std::string& workflow)
{
	Expect(Due(true, false, 0, day) && Due(true, false, 1, day + 1) && !Due(true, false, 1, day), "24-hour boundary");
	Expect(!Due(false, false, 0, day) && !Due(true, true, 0, day), "disabled and concurrent checks");
	Expect(!Due(true, false, day + 1, day) && Due(true, false, day * 3, day), "clock skew");
	Expect(TrustedBlob(L"https://productionresultssa3.blob.core.windows.net/actions-results/test?sig=test"), "approved host");
	for (const auto url : {L"http://productionresultssa3.blob.core.windows.net/actions-results/test",
		L"https://productionresultssa3.blob.core.windows.net.evil.test/actions-results/test",
		L"https://productionresultssa3.blob.core.windows.net@evil.test/actions-results/test",
		L"https://productionresultssa3.blob.core.windows.net/other/", L"https://localhost/"})
		Expect(!TrustedBlob(url), "unsafe download URL");
	const auto fetch = [&](const std::wstring& path) { return Fixture(path, workflow); };
	Reject(Result::Current, [&] { FindCandidate(head, fetch); });
	Reject(Result::Untrusted, [&] { FindCandidate("../", fetch); });
	const auto target = FindCandidate(base, fetch);
	Expect(target.commit == head && target.executable == PDW_EXECUTABLE_NAME && target.artifact == 16606582150ULL,
		"same version, later owner push should update");
	const auto scheduled = R"({"workflow_id":330847327,"id":48949518592,"path":"dynamic/github-code-scanning/codeql","event":"dynamic","name":"Scheduled",)"
		R"("actor":{"id":62310815},"triggering_actor":{"id":62310815},"head_sha":")" + head +
		R"(","repository":{"id":1329372675},"head_repository":{"id":1329372675},"head_branch":"master","status":"completed","conclusion":"success"},)";
	const auto withScan = [&](const std::string& extra, bool ownerScan = true) {
		return FindCandidate(base, [&](const std::wstring& path) { return Fixture(path, workflow, extra, ownerScan); });
	};
	Expect(withScan(scheduled).artifact == target.artifact, "an additional scheduled scan cannot replace or invalidate the owner's successful runs");
	Reject(Result::Pending, [&] { withScan(scheduled, false); });
	const auto alteredScan = [&](const std::string& from, const std::string& to, Result expected = Result::Untrusted) {
		auto changed = scheduled;
		changed.replace(changed.find(from), from.size(), to);
		Reject(expected, [&] { withScan(changed); });
	};
	alteredScan("success", "failure", Result::Pending);
	alteredScan("completed", "in_progress", Result::Pending);
	alteredScan("62310815", "999");
	alteredScan("triggering_actor\":{\"id\":62310815", "triggering_actor\":{\"id\":301272714");
	alteredScan("Scheduled", "Other");
	alteredScan("1329372675", "123");
	alteredScan("master", "other");
	alteredScan(head, base);
	const auto change = [&](const std::string& from, const std::string& to, Result reason = Result::Untrusted) {
		Reject(reason, [&] { FindCandidate(base, [&](const std::wstring& path) {
			auto data = fetch(path);
			const auto index = data.find(from);
			if (index != std::string::npos) data.replace(index, from.size(), to);
			return data;
		}); });
	};
	change("\"ahead\"", "\"diverged\"");
	change("\"behind_by\":0", "\"behind_by\":1");
	change("301272714", "123");
	change("1329372675", "111");
	change("\"push\"", "\"pull_request\"", Result::Pending);
	change("330847327", "0", Result::Pending);
	change("\"success\"", "\"failure\"", Result::Pending);
	change(PDW_PACKAGE_BASENAME, "PDW-v5.9.9-2026-Release");
	change("\"expired\":false", "\"expired\":true");
	change("1234", "999999999");
	change("sha256:", "sha512:");
	change("compression-level: 0", "compression-level: 1");
	Reject(Result::InvalidDownload, [&] { VerifyArchive(target, "tampered", "x64"); });
	// Pagination across multiple /actions/runs pages must succeed and stay bounded.
	{
		unsigned pagesFetched = 0;
		const auto pagedTarget = FindCandidate(base, [&](const std::wstring& path) {
			if (path.find(L"/actions/runs?") == 0)
			{
				++pagesFetched;
				const auto common = R"(,"actor":{"id":301272714},"triggering_actor":{"id":301272714},"head_sha":")" + head +
					R"(","repository":{"id":1329372675},"head_repository":{"id":1329372675},"head_branch":"master","status":"completed","conclusion":"success"})";
				if (path.find(L"&page=1") != std::wstring::npos)
					return R"({"total_count":2,"workflow_runs":[{"workflow_id":330800294,"id":48949519621,"path":".github/workflows/build.yml","event":"push")" + common + "]}";
				if (path.find(L"&page=2") != std::wstring::npos)
					return R"({"total_count":2,"workflow_runs":[{"workflow_id":330847327,"id":48949518591,"path":"dynamic/github-code-scanning/codeql","event":"dynamic")" + common + "]}";
				return std::string(R"({"total_count":2,"workflow_runs":[]})");
			}
			return Fixture(path, workflow);
		});
		Expect(pagedTarget.artifact == target.artifact && pagesFetched == 2, "paginated actions runs finds scan on page 2");
		// Verify pagination stops strictly at the 5-page bound even when total_count stays high.
		unsigned cappedPages = 0;
		Reject(Result::Pending, [&] {
			FindCandidate(base, [&](const std::wstring& path) {
				if (path.find(L"/actions/runs?") == 0)
				{
					++cappedPages;
					return std::string(R"({"total_count":9999,"workflow_runs":[]})");
				}
				return Fixture(path, workflow);
			});
		});
		Expect(cappedPages == 1, "empty page stops pagination immediately");
		cappedPages = 0;
		Reject(Result::Pending, [&] {
			FindCandidate(base, [&](const std::wstring& path) {
				if (path.find(L"/actions/runs?") == 0)
				{
					++cappedPages;
					const auto ignored = R"({"workflow_id":1,"id":)" + std::to_string(cappedPages) +
						R"(,"path":"other.yml","event":"push","actor":{"id":1},"triggering_actor":{"id":1},"head_sha":")" + head +
						R"(","repository":{"id":1329372675},"head_repository":{"id":1329372675},"head_branch":"master","status":"completed","conclusion":"success"})";
					return R"({"total_count":9999,"workflow_runs":[)" + ignored + "]}";
				}
				return Fixture(path, workflow);
			});
		});
		Expect(cappedPages == 5, "pagination is strictly bounded to 5 pages");
	}
	TestArchive(target);
	TestBackup();
	TestMutableRuntimeExclusion();
}
}

int wmain(int count, wchar_t** arguments)
{
	using namespace pdw::updates;
	try
	{
		winrt::init_apartment();
		if (count == 3 && std::wstring(arguments[1]) == L"--verify-public-build")
		{
			const auto target = FindCandidate(winrt::to_string(arguments[2]), Api);
			const auto data = Download(target);
			for (const std::string platform : {"Win32", "x64"})
			{
				const auto payload = VerifyArchive(target, data, platform);
				std::cout << target.commit << " " << platform << " " << payload.files.size() << " files, Setup " << payload.digest << '\n';
			}
			return 0;
		}
		Expect(count == 4, "expected workflow, program and worker paths");
		TestWorkerResource(arguments[2], arguments[3]);
		std::ifstream input(arguments[1], std::ios::binary);
		Expect(input.good(), "missing workflow");
		TestPolicy(std::string(std::istreambuf_iterator<char>(input), {}));
		std::cout << "Update schedule, GitHub policy and transport checks passed\n";
		return 0;
	}
	catch (Result reason) { std::cerr << "Update rejected: " << static_cast<DWORD>(reason) << '\n'; }
	catch (const std::exception& error) { std::cerr << error.what() << '\n'; }
	catch (...) { std::cerr << "Invalid response\n"; }
	return 1;
}
