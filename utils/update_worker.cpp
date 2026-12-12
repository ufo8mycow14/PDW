#include "update_install.h"
#include "Headers/version.h"
#include <winrt/base.h>
#include <shlobj.h>
#include <fstream>
#include <memory>

namespace {
using namespace pdw::updates;
namespace fs = std::filesystem;
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
#ifdef _WIN64
constexpr auto platform = "x64";
constexpr auto architecture = L"x64";
#else
constexpr auto platform = "Win32";
constexpr auto architecture = L"win32";
#endif

bool SameArchitecture(const fs::path& directory)
{
	const auto file = directory / L"installation-architecture.txt";
	if (!fs::is_regular_file(file) || fs::file_size(file) > 16) return false;
	std::ifstream input(file);
	std::string line;
	return std::getline(input, line) && _stricmp(line.c_str(), platform) == 0;
}

Handle Launch(const fs::path& image, const std::wstring& options)
{
	std::wstring command = L"\"" + image.native() + L"\" " + options;
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION child{};
	if (!CreateProcessW(image.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
		image.parent_path().c_str(), &startup, &child)) return Handle(nullptr, CloseHandle);
	CloseHandle(child.hThread);
	return Handle(child.hProcess, CloseHandle);
}

bool RunSetup(const fs::path& setup, const fs::path& folder, const Candidate& target)
{
	const std::wstring options = std::wstring(L"/VERYSILENT /SUPPRESSMSGBOXES /SP- /NORESTART /NOCLOSEAPPLICATIONS /ARCH=") +
		architecture + L" /DIR=\"" + folder.native() + L"\"";
	const auto installer = Launch(setup, options);
	DWORD code = 1;
	return installer && WaitForSingleObject(installer.get(), INFINITE) == WAIT_OBJECT_0 &&
		GetExitCodeProcess(installer.get(), &code) && code == 0 && SameArchitecture(folder) &&
		MatchesBuild(folder, target.commit) && Registered((folder / target.executable).c_str());
}

bool PreserveStartup(const fs::path& current, const fs::path& replacement)
{
	if (current == replacement) return true;
	constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
	wchar_t existing[MAX_PATH + 32]{};
	DWORD bytes = sizeof(existing);
	const auto status = RegGetValueW(HKEY_CURRENT_USER, runKey, L"PDW", RRF_RT_REG_SZ, nullptr, existing, &bytes);
	const auto previous = L"\"" + current.native() + L"\" /startup";
	if (status != ERROR_SUCCESS || _wcsicmp(existing, previous.c_str()) != 0) return true;
	const auto next = L"\"" + replacement.native() + L"\" /startup";
	return RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"PDW", REG_SZ, next.c_str(),
		static_cast<DWORD>((next.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

struct TemporarySetup
{
	fs::path path;
	fs::path directory;
	~TemporarySetup()
	{
		if (!path.empty()) DeleteFileW(path.c_str());
		if (!directory.empty()) RemoveDirectoryW(directory.c_str());
	}
};

Handle StageSetup(const Payload& payload, TemporarySetup& setup)
{
	wchar_t local[MAX_PATH]{};
	if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local))) throw Result::Unavailable;
	const auto workspace = fs::path(local) / L"PDW-Updates" / L"Automatic";
	if (!SafeDirectory(workspace)) throw Result::Unavailable;
	GUID id{};
	wchar_t unique[48]{};
	if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, unique, _countof(unique))) throw Result::Unavailable;
	const auto directory = workspace / unique;
	if (!fs::create_directory(directory) || !SafeDirectory(directory)) throw Result::Unavailable;
	setup.directory = directory;
	const auto name = directory / L"Setup.exe";
	Handle output(CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr), CloseHandle);
	if (output.get() == INVALID_HANDLE_VALUE) { output.release(); throw Result::InvalidDownload; }
	setup.path = name;
	DWORD written = 0;
	if (!WriteFile(output.get(), payload.setup.data(), static_cast<DWORD>(payload.setup.size()), &written, nullptr) ||
		written != payload.setup.size() || !FlushFileBuffers(output.get())) throw Result::InvalidDownload;
	output.reset();
	Handle locked(CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr), CloseHandle);
	if (locked.get() == INVALID_HANDLE_VALUE) { locked.release(); throw Result::InvalidDownload; }
	if (HashFile(name) != payload.digest) throw Result::InvalidDownload;
	return locked;
}

Result Run(HANDLE parent, HANDLE ready, HANDLE approve, HANDLE cancel, HANDLE verified, bool automatic)
{
	wchar_t image[MAX_PATH]{};
	DWORD length = _countof(image);
	if (!QueryFullProcessImageNameW(parent, 0, image, &length) || !Registered(image)) return Result::Unavailable;
	const fs::path current(image), folder = current.parent_path();
	if (!SafeDirectory(folder) || !SameArchitecture(folder) || !MatchesBuild(folder, PDW_BASE_COMMIT) ||
		current.filename() != PDW_EXECUTABLE_NAME) return Result::Unavailable;
	const auto cancelled = [&]() {
		return WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT || WaitForSingleObject(parent, 0) != WAIT_TIMEOUT ||
			(automatic && !Enabled());
	};
	const auto fetch = [&](const std::wstring& path) {
		if (cancelled()) throw Result::Cancelled;
		return Api(path);
	};
	const auto target = FindCandidate(PDW_BASE_COMMIT, fetch);
	if (!automatic) return Result::Available;
	if (cancelled()) return Result::Cancelled;
	const auto data = Download(target);
	const auto payload = VerifyArchive(target, data, platform);
	TemporarySetup setup;
	const auto locked = StageSetup(payload, setup);
	if (cancelled() || !SetEvent(ready)) return Result::Cancelled;
	const HANDLE signals[] = { cancel, approve, parent };
	if (WaitForMultipleObjects(_countof(signals), signals, FALSE, 12 * 60 * 60 * 1000) != WAIT_OBJECT_0 + 1)
		return Result::Cancelled;
	if (Head(fetch) != target.commit) return Result::Pending;
	Handle guard(CreateMutexW(nullptr, FALSE, applyingMutex), CloseHandle);
	if (!guard || GetLastError() == ERROR_ALREADY_EXISTS || cancelled() || !SetEvent(verified)) return Result::Cancelled;
	const HANDLE closing[] = { cancel, parent };
	if (WaitForMultipleObjects(_countof(closing), closing, FALSE, 120000) != WAIT_OBJECT_0 + 1) return Result::Cancelled;
	DWORD code = 1;
	if (!GetExitCodeProcess(parent, &code) || code != 0) return Result::Cancelled;
	Result result = Result::BackupFailed;
	try
	{
		if (Enabled() && Registered(image) && MatchesBuild(folder, PDW_BASE_COMMIT) && SameArchitecture(folder) &&
			HashFile(setup.path) == payload.digest)
		{
			result = InstallWithBackup(current, setup.directory / L"rollback", payload.files,
				[&]() { return RunSetup(setup.path, folder, target); }, [&]() {
					const auto replacement = folder / target.executable;
					if (!PreserveStartup(current, replacement)) return false;
					SaveResult(Result::Installed);
					guard.reset();
					const auto child = Launch(replacement, L"");
					return child && WaitForSingleObject(child.get(), 5000) == WAIT_TIMEOUT;
				});
		}
	}
	catch (...) { result = Result::BackupFailed; }
	SaveResult(result);
	guard.reset();
	if (result != Result::Installed)
	{
		const DWORD off = 0;
		RegSetKeyValueW(HKEY_CURRENT_USER, preferences, L"Daily", REG_DWORD, &off, sizeof(off));
	}
	if ((result == Result::Restored || result == Result::BackupFailed) && !Launch(current, L""))
	{
		result = Result::RestartFailed;
		SaveResult(result);
	}
	if (result == Result::RecoveryNeeded || result == Result::RestartFailed)
		MessageBoxW(nullptr, L"PDW could not restart safely. Check the backup under %LOCALAPPDATA%\\PDW-Updates\\Automatic before running Setup again.",
			L"PDW automatic update", MB_ICONERROR | MB_OK);
	return result;
}
}

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR command, _In_ int)
{
	using namespace pdw::updates;
	SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
	try
	{
		winrt::init_apartment();
		unsigned long long parent = 0, ready = 0, approve = 0, cancel = 0, verified = 0;
		unsigned automatic = 0;
		wchar_t extra = 0;
		if (swscanf_s(command, L"%llu %llu %llu %llu %llu %u%lc", &parent, &ready, &approve, &cancel, &verified, &automatic, &extra, 1u) != 6 ||
			!parent || !ready || !approve || !cancel || parent > UINTPTR_MAX || ready > UINTPTR_MAX || approve > UINTPTR_MAX ||
			cancel > UINTPTR_MAX || !verified || verified > UINTPTR_MAX || automatic > 1) return static_cast<int>(Result::Unavailable);
		const auto handle = [](uint64_t value) { return reinterpret_cast<HANDLE>(static_cast<uintptr_t>(value)); };
		return static_cast<int>(Run(handle(parent), handle(ready), handle(approve), handle(cancel), handle(verified), automatic != 0));
	}
	catch (Result result) { return static_cast<int>(result); }
	catch (...) { return static_cast<int>(Result::Untrusted); }
}
