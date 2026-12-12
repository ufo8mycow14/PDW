#ifndef PDW_HISTORY_WINDOW_H
#define PDW_HISTORY_WINDOW_H

#include <windows.h>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace pdw { namespace archive {

inline ULONGLONG HistoryNow()
{
	FILETIME clock{};
	GetSystemTimeAsFileTime(&clock);
	ULARGE_INTEGER instant{};
	instant.LowPart = clock.dwLowDateTime;
	instant.HighPart = clock.dwHighDateTime;
	return instant.QuadPart;
}

inline std::string HistorySinceHours(unsigned int hours, ULONGLONG at = HistoryNow())
{
	if (hours != 1 && hours != 24 && hours != 168) return {};
	const ULONGLONG span = hours * 36000000000ULL;
	if (at < span) return {};
	ULARGE_INTEGER instant{};
	instant.QuadPart = at - span;
	const FILETIME clock = {instant.LowPart, instant.HighPart};
	SYSTEMTIME start{};
	if (!FileTimeToSystemTime(&clock, &start) || start.wYear > 9999) return {};
	char value[32]{};
	snprintf(value, sizeof(value), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", start.wYear, start.wMonth,
		start.wDay, start.wHour, start.wMinute, start.wSecond, start.wMilliseconds);
	return value;
}

struct HistoryReview
{
	long long through = -1;
	ULONGLONG revision = 0;
	ULONGLONG at = HistoryNow();

	std::string Token() const
	{
		return std::to_string(through) + "." + std::to_string(revision) + "." + std::to_string(at);
	}

	bool Parse(const std::string& token)
	{
		if (token.size() > 61 || token.find_first_not_of("0123456789.") != std::string::npos) return false;
		ULONGLONG components[3]{};
		const char* next = token.c_str();
		for (int index = 0; index < 3; ++index)
		{
			char* end = nullptr;
			errno = 0;
			components[index] = std::strtoull(next, &end, 10);
			if (errno == ERANGE || next == end || *end != (index == 2 ? '\0' : '.')) return false;
			if (index < 2) next = end + 1;
		}
		if (components[0] > LLONG_MAX || (!components[0] && components[1]) ||
			HistorySinceHours(168, components[2]).empty()) return false;
		through = static_cast<long long>(components[0]);
		revision = components[1];
		at = components[2];
		return true;
	}
};

} }
#endif
