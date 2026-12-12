#ifndef PDW_HISTORY_WINDOW_H
#define PDW_HISTORY_WINDOW_H

#include <windows.h>
#include <cstdio>
#include <string>

namespace pdw { namespace archive {

inline std::string HistorySinceHours(unsigned int hours)
{
	if (hours != 1 && hours != 24 && hours != 168) return {};
	FILETIME clock{};
	GetSystemTimeAsFileTime(&clock);
	ULARGE_INTEGER instant{};
	instant.LowPart = clock.dwLowDateTime;
	instant.HighPart = clock.dwHighDateTime;
	const ULONGLONG span = hours * 36000000000ULL;
	if (instant.QuadPart < span) return {};
	instant.QuadPart -= span;
	clock = {instant.LowPart, instant.HighPart};
	SYSTEMTIME start{};
	if (!FileTimeToSystemTime(&clock, &start)) return {};
	char value[32]{};
	snprintf(value, sizeof(value), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", start.wYear, start.wMonth,
		start.wDay, start.wHour, start.wMinute, start.wSecond, start.wMilliseconds);
	return value;
}

} }
#endif
