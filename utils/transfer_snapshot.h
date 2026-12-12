#ifndef PDW_TRANSFER_SNAPSHOT_H
#define PDW_TRANSFER_SNAPSHOT_H

#include <windows.h>
#include <objbase.h>
#include <curl/curl.h>
#include <algorithm>
#include <string>
#include <vector>

namespace pdw { namespace transfer {

class Snapshot
{
	struct File
	{
		HANDLE handle = INVALID_HANDLE_VALUE;
		File() = default;
		File(const File&) = delete;
		File& operator=(const File&) = delete;
		~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
	};

	File temporary_;
	curl_off_t length_ = 0;
	curl_off_t remaining_ = 0;

	bool Create()
	{
		wchar_t directory[MAX_PATH + 1]{};
		const DWORD size = GetTempPathW(MAX_PATH + 1, directory);
		GUID id{};
		wchar_t name[40]{};
		if (!size || size > MAX_PATH || FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, name, 40)) return false;
		const auto path = std::wstring(directory) + L"PDW-" + name + L".tmp";
		temporary_.handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
			FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		return temporary_.handle != INVALID_HANDLE_VALUE;
	}

public:
	bool Capture(const char* path, volatile LONG& stopping)
	{
		if (temporary_.handle != INVALID_HANDLE_VALUE || InterlockedCompareExchange(&stopping, 0, 0)) return false;
		File source;
		source.handle = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		LARGE_INTEGER size{};
		if (source.handle == INVALID_HANDLE_VALUE || GetFileType(source.handle) != FILE_TYPE_DISK ||
			!GetFileSizeEx(source.handle, &size) || size.QuadPart < 0 || !Create()) return false;
		std::vector<unsigned char> buffer(static_cast<size_t>((std::min<LONGLONG>)(size.QuadPart, 65536)));
		for (LONGLONG left = size.QuadPart; left > 0; )
		{
			if (InterlockedCompareExchange(&stopping, 0, 0)) return false;
			const DWORD count = static_cast<DWORD>((std::min<LONGLONG>)(left, static_cast<LONGLONG>(buffer.size())));
			DWORD received = 0, written = 0;
			if (!ReadFile(source.handle, buffer.data(), count, &received, nullptr) || received != count ||
				!WriteFile(temporary_.handle, buffer.data(), received, &written, nullptr) || written != received) return false;
			left -= received;
		}
		if (!SetFilePointerEx(temporary_.handle, LARGE_INTEGER{}, nullptr, FILE_BEGIN)) return false;
		length_ = remaining_ = size.QuadPart;
		return !InterlockedCompareExchange(&stopping, 0, 0);
	}

	curl_off_t Size() const { return length_; }
	curl_off_t Remaining() const { return remaining_; }

	static size_t Read(char* buffer, size_t size, size_t count, void* context) noexcept
	{
		auto& file = *static_cast<Snapshot*>(context);
		if (!file.remaining_) return 0;
		if (size != 1 || !count) return CURL_READFUNC_ABORT;
		const auto wanted = static_cast<DWORD>((std::min<size_t>)(count,
			static_cast<size_t>((std::min<curl_off_t>)(file.remaining_, 65536))));
		DWORD received = 0;
		if (!ReadFile(file.temporary_.handle, buffer, wanted, &received, nullptr) || received != wanted)
			return CURL_READFUNC_ABORT;
		file.remaining_ -= received;
		return received;
	}
};

} }
#endif
