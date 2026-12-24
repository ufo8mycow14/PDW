#include "Headers/updates.h"
#include "Headers/Resource.h"
#include "Headers/startup.h"
#include "utils/update_policy.h"
#include <shlobj.h>
#include <cstdio>
#include <vector>

namespace pdw { namespace updates {
namespace {
bool installed = false, approved = false, approvalRequested = false, restartCheck = false;
HANDLE process = nullptr, ready = nullptr, approve = nullptr, cancel = nullptr, verified = nullptr;
ULONGLONG preparedAt = 0;
wchar_t workerPath[MAX_PATH]{};
Result lastResult = Result::Never;

ULONGLONG TimeNow()
{
	FILETIME now{};
	GetSystemTimeAsFileTime(&now);
	return static_cast<ULONGLONG>(now.dwHighDateTime) << 32 | now.dwLowDateTime;
}

ULONGLONG LastAttempt()
{
	ULONGLONG value = 0;
	DWORD size = sizeof(value);
	return RegGetValueW(HKEY_CURRENT_USER, preferences, L"LastAttempt", RRF_RT_REG_QWORD,
		nullptr, &value, &size) == ERROR_SUCCESS ? value : 0;
}

void Close(HANDLE& handle)
{
	if (handle) CloseHandle(handle);
	handle = nullptr;
}

void Collect()
{
	if (!process || WaitForSingleObject(process, 0) != WAIT_OBJECT_0) return;
	DWORD code = 0;
	if (!GetExitCodeProcess(process, &code) || !code || code > static_cast<DWORD>(Result::Unavailable))
		lastResult = Result::Unavailable;
	else lastResult = static_cast<Result>(code);
	SaveResult(lastResult);
	Stop();
	DeleteFileW(workerPath);
	if (restartCheck && Enabled()) CheckNow();
	restartCheck = false;
}

bool EnsureFolder(const wchar_t* path)
{
	if (!CreateDirectoryW(path, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	const auto attributes = GetFileAttributesW(path);
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool StartWorker(const wchar_t* options, HANDLE* handles, size_t count)
{
	wchar_t local[MAX_PATH]{}, root[MAX_PATH]{}, folder[MAX_PATH]{}, temporary[MAX_PATH]{};
	if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local)) ||
		wcslen(local) > MAX_PATH - 80 || swprintf_s(root, L"%ls\\PDW-Updates", local) < 0 ||
		swprintf_s(folder, L"%ls\\Automatic", root) < 0 || !EnsureFolder(root) || !EnsureFolder(folder) ||
		swprintf_s(workerPath, L"%ls\\PDWUpdate.exe", folder) < 0) return false;
	const auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(workerResource), MAKEINTRESOURCEW(10));
	if (!resource) return false;
	const auto size = SizeofResource(nullptr, resource);
	const auto loaded = LoadResource(nullptr, resource);
	if (!loaded) return false;
	const auto bytes = LockResource(loaded);
	if (!bytes || !size || size > 8 * 1024 * 1024) return false;
	std::vector<unsigned char> verify(size);
	GUID id{};
	wchar_t unique[48]{};
	if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, unique, _countof(unique)) ||
		swprintf_s(temporary, L"%ls\\%ls.tmp", folder, unique) < 0) return false;
	HANDLE output = CreateFileW(temporary, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (output == INVALID_HANDLE_VALUE) return false;
	DWORD written = 0;
	const bool staged = WriteFile(output, bytes, size, &written, nullptr) && written == size;
	CloseHandle(output);
	if (!staged || !MoveFileExW(temporary, workerPath, MOVEFILE_REPLACE_EXISTING))
	{
		DeleteFileW(temporary);
		return false;
	}
	HANDLE input = CreateFileW(workerPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
	if (input == INVALID_HANDLE_VALUE) return false;
	DWORD read = 0;
	LARGE_INTEGER actual{};
	const bool launched = GetFileSizeEx(input, &actual) && actual.QuadPart == size &&
		ReadFile(input, verify.data(), size, &read, nullptr) && read == size && !memcmp(bytes, verify.data(), size) &&
		LaunchRestrictedChild(workerPath, options, handles, count, &process);
	CloseHandle(input);
	return launched;
}

bool Start()
{
	const auto now = TimeNow();
	if (RegSetKeyValueW(HKEY_CURRENT_USER, preferences, L"LastAttempt", REG_QWORD, &now, sizeof(now)) != ERROR_SUCCESS) return false;
	ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	approve = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	cancel = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	verified = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (!ready || !approve || !cancel || !verified) return false;
	const HANDLE current = GetCurrentProcess();
	HANDLE inherited[5]{};
	bool started = false;
	if (DuplicateHandle(current, current, current, &inherited[0], SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, TRUE, 0) &&
		DuplicateHandle(current, ready, current, &inherited[1], EVENT_MODIFY_STATE, TRUE, 0) &&
		DuplicateHandle(current, approve, current, &inherited[2], SYNCHRONIZE, TRUE, 0) &&
		DuplicateHandle(current, cancel, current, &inherited[3], SYNCHRONIZE, TRUE, 0) &&
		DuplicateHandle(current, verified, current, &inherited[4], EVENT_MODIFY_STATE, TRUE, 0))
	{
		const auto number = [](HANDLE handle) { return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(handle)); };
		wchar_t options[120]{};
		swprintf_s(options, L"%llu %llu %llu %llu %llu %u", number(inherited[0]), number(inherited[1]),
			number(inherited[2]), number(inherited[3]), number(inherited[4]), Enabled() ? 1u : 0u);
		try { started = StartWorker(options, inherited, _countof(inherited)); } catch (...) {}
	}
	for (auto handle : inherited) if (handle) CloseHandle(handle);
	return started;
}

const char* Summary()
{
	if (!installed) return "Automatic updates require the registered Setup installation. Portable copies stay offline.";
	if (process)
	{
		if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) return "Cancelling the check...";
		if (approvalRequested && WaitForSingleObject(verified, 0) != WAIT_OBJECT_0)
			return "Confirming the latest build before restarting...";
		return WaitForSingleObject(ready, 0) == WAIT_OBJECT_0 ?
			"Verified. Close dialogs and finish recording or playback. PDW will restart when idle." :
			"Checking GitHub and verifying the build...";
	}
	switch (lastResult)
	{
		case Result::Never: return "Not checked yet.";
		case Result::Current: return "Up to date with the latest push to master.";
		case Result::Available: return "A newer build is available. Enable daily updates to install it automatically.";
		case Result::Pending: return "Waiting for a successful build and security checks on the latest push.";
		case Result::Offline: return "Could not reach GitHub or the download service. No changes made.";
		case Result::Untrusted: return "Update blocked. The repository, workflow or version did not match.";
		case Result::InvalidDownload: return "Download failed verification. Nothing was installed.";
		case Result::Cancelled: return "Update cancelled. No changes made.";
		case Result::BackupFailed: return "Update paused. Check disk space and access to all files, then re-enable updates.";
		case Result::Restored: return "Setup failed. Original files restored. Check the installation before re-enabling.";
		case Result::RecoveryNeeded: return "Recovery needed. Check the backup in Local AppData > PDW-Updates > Automatic.";
		case Result::Installed: return "Update installed and verified.";
		case Result::RestartFailed: return "PDW could not restart automatically.";
		case Result::Preparing: return "Last check interrupted. Use Check now to try again.";
		default: return "Cannot check this installation. Verify the Setup folder and clean build marker.";
	}
}
}

bool Applying()
{
	const auto guard = OpenMutexW(SYNCHRONIZE, FALSE, applyingMutex);
	if (!guard) return false;
	CloseHandle(guard);
	wchar_t image[MAX_PATH]{};
	const DWORD length = GetModuleFileNameW(nullptr, image, _countof(image));
	return length && length < _countof(image) && Registered(image);
}

void Initialize()
{
	wchar_t image[MAX_PATH]{};
	const DWORD length = GetModuleFileNameW(nullptr, image, _countof(image));
	installed = length && length < _countof(image) && Registered(image);
	if (!installed) return;
	DWORD size = sizeof(lastResult);
	RegGetValueW(HKEY_CURRENT_USER, preferences, L"LastResult", RRF_RT_REG_DWORD, nullptr, &lastResult, &size);
	Schedule();
}

void Schedule()
{
	Collect();
	if (installed && Due(Enabled(), process != nullptr, LastAttempt(), TimeNow())) CheckNow();
}

void CheckNow()
{
	if (!installed || process || approved) return;
	if (!Start())
	{
		Stop();
		lastResult = Result::Unavailable;
	}
	else lastResult = Result::Preparing;
	SaveResult(lastResult);
}

void RefreshDialog(HWND window)
{
	Collect();
	const bool enabled = installed && Enabled();
	CheckDlgButton(window, IDC_UPDATE_DAILY, enabled ? BST_CHECKED : BST_UNCHECKED);
	EnableWindow(GetDlgItem(window, IDC_UPDATE_DAILY), installed);
	EnableWindow(GetDlgItem(window, IDC_UPDATE_NOW), installed && !process);
	char status[512]{}, previous[512]{};
	const auto attempt = installed ? LastAttempt() : 0;
	const FILETIME utc{ static_cast<DWORD>(attempt), static_cast<DWORD>(attempt >> 32) };
	FILETIME local{};
	SYSTEMTIME date{};
	if (attempt && FileTimeToLocalFileTime(&utc, &local) && FileTimeToSystemTime(&local, &date))
		sprintf_s(status, "%s\r\nLast check: %04u-%02u-%02u %02u:%02u (local)", Summary(),
			date.wYear, date.wMonth, date.wDay, date.wHour, date.wMinute);
	else strcpy_s(status, Summary());
	GetDlgItemTextA(window, IDC_UPDATE_STATUS, previous, _countof(previous));
	if (strcmp(status, previous)) SetDlgItemTextA(window, IDC_UPDATE_STATUS, status);
}

void SetDaily(HWND window)
{
	if (!installed) return;
	const DWORD value = IsDlgButtonChecked(window, IDC_UPDATE_DAILY) == BST_CHECKED ? 1 : 0;
	if (RegSetKeyValueW(HKEY_CURRENT_USER, preferences, L"Daily", REG_DWORD, &value, sizeof(value)) != ERROR_SUCCESS)
		MessageBoxA(window, "Could not save the daily update preference.", "PDW updates", MB_OK | MB_ICONERROR);
	else if (process)
	{
		restartCheck = value != 0;
		SetEvent(cancel);
	}
	else if (value) CheckNow();
	RefreshDialog(window);
}

bool Staged()
{
	Collect();
	if (!process || approved || WaitForSingleObject(ready, 0) != WAIT_OBJECT_0 ||
		WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT || !Enabled()) return false;
	if (!preparedAt) preparedAt = GetTickCount64();
	return true;
}

bool Ready()
{
	if (!Staged()) return false;
	LASTINPUTINFO input{sizeof(input), 0};
	if (GetTickCount64() - preparedAt < 30000 || !GetLastInputInfo(&input) ||
		static_cast<DWORD>(GetTickCount64()) - input.dwTime < 30000) return false;
	if (!approvalRequested)
	{
		if (!SetEvent(approve)) return false;
		approvalRequested = true;
	}
	return WaitForSingleObject(verified, 0) == WAIT_OBJECT_0;
}

bool Approve(bool saved)
{
	if (!saved && cancel) SetEvent(cancel);
	approved = saved && Ready();
	return approved;
}

void Stop()
{
	if (cancel && !approved) SetEvent(cancel);
	Close(process);
	Close(ready);
	Close(approve);
	Close(cancel);
	Close(verified);
	approvalRequested = false;
	preparedAt = 0;
}

} }
