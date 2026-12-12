#pragma once

#include <windows.h>
#include <cstdint>
#include <string>

namespace pdw { namespace updates {

enum class Result : DWORD
{
	Never, Current, Available, Pending, Untrusted, Offline, InvalidDownload, Preparing,
	Cancelled, BackupFailed, Restored, RecoveryNeeded, Installed, RestartFailed, Unavailable
};

constexpr wchar_t preferences[] = L"Software\\PDW\\Updates";
constexpr wchar_t registration[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{15A49948-1DBB-4F13-95C1-CB5CEB390E8B}_is1";
constexpr wchar_t applyingMutex[] = L"Local\\PDW.Update.15A49948-1DBB-4F13-95C1-CB5CEB390E8B";
constexpr unsigned long long day = 86400ULL * 10000000;
constexpr int workerResource = 30001;

inline bool Due(bool enabled, bool busy, unsigned long long last, unsigned long long now)
{
	return enabled && !busy && now && (!last || (now >= last ? now - last >= day : last - now > day));
}

inline bool Enabled()
{
	DWORD value = 0, size = sizeof(value);
	return RegGetValueW(HKEY_CURRENT_USER, preferences, L"Daily", RRF_RT_REG_DWORD,
		nullptr, &value, &size) == ERROR_SUCCESS && value == 1;
}

inline bool SaveResult(Result result)
{
	return RegSetKeyValueW(HKEY_CURRENT_USER, preferences, L"LastResult", REG_DWORD,
		&result, sizeof(result)) == ERROR_SUCCESS;
}

inline bool Registered(const wchar_t* image)
{
	wchar_t location[MAX_PATH]{}, icon[MAX_PATH]{};
	DWORD size = sizeof(icon);
	if (RegGetValueW(HKEY_CURRENT_USER, registration, L"DisplayIcon", RRF_RT_REG_SZ,
		nullptr, icon, &size) != ERROR_SUCCESS || _wcsicmp(image, icon) != 0) return false;
	size = sizeof(location);
	if (RegGetValueW(HKEY_CURRENT_USER, registration, L"InstallLocation", RRF_RT_REG_SZ,
		nullptr, location, &size) != ERROR_SUCCESS) return false;
	const auto slash = wcsrchr(image, L'\\');
	return slash && slash - image > 3 && image[1] == L':' && image[2] == L'\\' &&
		wcslen(location) == static_cast<size_t>(slash + 1 - image) &&
		_wcsnicmp(location, image, wcslen(location)) == 0;
}

} }
