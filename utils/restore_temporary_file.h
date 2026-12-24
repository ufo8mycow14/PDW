#ifndef PDW_RESTORE_TEMPORARY_FILE_H
#define PDW_RESTORE_TEMPORARY_FILE_H
#include <windows.h>

// The restore parser owns this plaintext file only for the duration of parsing.
struct RestoreTemporaryFile
{
	char path[MAX_PATH] = {};
	explicit RestoreTemporaryFile(const char* folder)
	{
		if (!folder || !folder[0] || !GetTempFileNameA(folder, "PDF", 0, path))
			path[0] = '\0';
	}
	~RestoreTemporaryFile()
	{
		if (!path[0]) return;
		HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
			FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
		if (file != INVALID_HANDLE_VALUE)
		{
			LARGE_INTEGER size = {};
			if (GetFileSizeEx(file, &size) && size.QuadPart > 0)
			{
				const char zeros[4096] = {};
				LONGLONG remaining = size.QuadPart;
				while (remaining > 0)
				{
					const DWORD chunk = remaining > static_cast<LONGLONG>(sizeof(zeros)) ?
						static_cast<DWORD>(sizeof(zeros)) : static_cast<DWORD>(remaining);
					DWORD written = 0;
					if (!WriteFile(file, zeros, chunk, &written, nullptr) || !written) break;
					remaining -= written;
				}
				FlushFileBuffers(file);
			}
			CloseHandle(file);
		}
		DeleteFileA(path);
	}
	RestoreTemporaryFile(const RestoreTemporaryFile&) = delete;
	RestoreTemporaryFile& operator=(const RestoreTemporaryFile&) = delete;
};
#endif
