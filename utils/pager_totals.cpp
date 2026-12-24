#include "pager_totals.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>
#include <limits>
#include <memory>
#include <mutex>
#include <new>

namespace pdw { namespace pagers {
namespace {
	constexpr ULONGLONG Epoch = 116444736000000000ULL;
	constexpr ULONGLONG MinuteTicks = 600000000ULL;
	Minute Now() { return static_cast<Minute>(std::time(nullptr) / 60); }

	bool Calendar(const TIME_ZONE_INFORMATION& zone, Minute now, Minute (&days)[3])
	{
		ULARGE_INTEGER ticks{};
		ticks.QuadPart = Epoch + now * MinuteTicks;
		FILETIME stamp{ticks.LowPart, ticks.HighPart};
		SYSTEMTIME utc{}, local{};
		if (!FileTimeToSystemTime(&stamp, &utc) || !SystemTimeToTzSpecificLocalTime(&zone, &utc, &local)) return false;
		local.wHour = local.wMinute = local.wSecond = local.wMilliseconds = 0;
		if (!SystemTimeToFileTime(&local, &stamp)) return false;
		ticks.LowPart = stamp.dwLowDateTime;
		ticks.HighPart = stamp.dwHighDateTime;
		for (auto& day : days)
		{
			stamp = {ticks.LowPart, ticks.HighPart};
			if (!FileTimeToSystemTime(&stamp, &local)) return false;
			if (!TzSpecificLocalTimeToSystemTime(&zone, &local, &utc))
			{
				// Midnight itself may fall inside a spring-forward DST gap; step to 01:00 local.
				local.wHour = 1;
				if (!TzSpecificLocalTimeToSystemTime(&zone, &local, &utc)) return false;
			}
			if (!SystemTimeToFileTime(&utc, &stamp)) return false;
			ULARGE_INTEGER boundary{};
			boundary.LowPart = stamp.dwLowDateTime;
			boundary.HighPart = stamp.dwHighDateTime;
			if (boundary.QuadPart < Epoch) return false;
			day = static_cast<Minute>((boundary.QuadPart - Epoch) / MinuteTicks);
			if (ticks.QuadPart < Day * MinuteTicks) return false;
			ticks.QuadPart -= Day * MinuteTicks;
		}
		return days[0] <= now && days[2] < days[1] && days[1] < days[0] && now - days[2] < Capacity;
	}

	struct File
	{
		std::uint32_t version = 0x50445701;
		Ledger ledger;
		std::uint32_t check = 0;
		std::uint32_t Checksum() const
		{
			std::uint32_t hash = version;
			const auto* bytes = reinterpret_cast<const unsigned char*>(&ledger);
			for (std::size_t index = 0; index < sizeof(ledger); ++index) hash = (hash ^ bytes[index]) * 16777619u;
			return hash;
		}
	};
	static_assert(sizeof(File) == (Capacity + 5) * sizeof(std::uint32_t), "Fixed count file layout");

	std::string Number(std::uint64_t count)
	{
		std::string text = std::to_string(count);
		for (std::size_t index = text.size(); index > 3; index -= 3) text.insert(index - 3, ",");
		return text;
	}

	std::string Value(const Period& period)
	{
		if (!period.available) return "No data";
		auto text = (period.archived ? "~" : "") + Number(period.count);
		if (period.partialMinutes)
		{
			const auto hours = period.partialMinutes / 60;
			const auto minutes = period.partialMinutes % 60;
			text += " in ";
			if (hours) text += std::to_string(hours) + "h";
			if (minutes) text += std::to_string(minutes) + (hours ? "m" : " min");
		}
		return text;
	}

	std::mutex guard;
	std::mutex refreshGuard;
	Ledger ledger;
	std::string path;
	bool dirty = false, saved = true;
	ULONGLONG nextSave = 0;
}

bool Eligible(const char* mode, const char* type, bool incomplete, bool replay)
{
	if (!mode || !type || incomplete || replay || std::strstr(type, "INSTR") || std::strstr(type, "GROUP")) return false;
	for (const char* name : {"FLEX", "POCSAG", "ERMES"})
	{
		const auto size = std::strlen(name);
		if (!std::strncmp(mode, name, size) && (!mode[size] || mode[size] == '-')) return true;
	}
	return false;
}

void Ledger::Start(Minute now, const Counts& seed)
{
	counts.fill(0);
	first = live = newest = now;
	for (const auto& bucket : seed)
	{
		if (bucket.first > now || now - bucket.first >= Capacity || !bucket.second) continue;
		counts[bucket.first % Capacity] = bucket.second;
		first = (std::min)(first, bucket.first);
	}
}

void Ledger::Advance(Minute now)
{
	if (now < newest || !first) { Start(now, {}); return; }
	if (now - newest >= Capacity) counts.fill(0);
	else while (newest < now) counts[++newest % Capacity] = 0;
	newest = now;
}

void Ledger::Record(Minute now)
{
	Advance(now);
	auto& count = counts[now % Capacity];
	if (count != (std::numeric_limits<std::uint32_t>::max)()) ++count;
}

Totals Ledger::Read(const TIME_ZONE_INFORMATION& zone) const
{
	Totals totals;
	if (newest < Capacity || !first) return totals;
	const auto period = [&](Minute begin, Minute end) {
		Period value;
		value.available = first < end;
		if (value.available && first > begin) value.partialMinutes = end - first;
		value.archived = first < live && begin < live;
		for (Minute minute = (std::max)(first, begin); minute < end; ++minute) value.count += counts[minute % Capacity];
		return value;
	};
	totals.rolling = period(newest - Day + 1, newest + 1);
	Minute days[3]{};
	if (Calendar(zone, newest, days))
	{
		totals.yesterday = period(days[1], days[0]);
		totals.prior = period(days[2], days[1]);
	}
	return totals;
}

bool Ledger::Load(const std::string& location, Minute now)
{
	const std::unique_ptr<File> buffer(new (std::nothrow) File);
	if (!buffer) return false;
	auto& file = *buffer;
	HANDLE input = CreateFileA(location.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
		FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
	if (input == INVALID_HANDLE_VALUE) return false;
	DWORD bytes = 0;
	LARGE_INTEGER length{};
	const bool read = GetFileSizeEx(input, &length) && length.QuadPart == sizeof(file) &&
		ReadFile(input, &file, sizeof(file), &bytes, nullptr) && bytes == sizeof(file);
	CloseHandle(input);
	if (!read || file.version != 0x50445701 || file.check != file.Checksum() || !file.ledger.first ||
		file.ledger.first > file.ledger.live || file.ledger.live > file.ledger.newest || file.ledger.newest > now) return false;
	*this = file.ledger;
	Advance(now);
	return true;
}

bool Ledger::Save(const std::string& location) const
{
	const std::unique_ptr<File> buffer(new (std::nothrow) File);
	if (!buffer) return false;
	auto& file = *buffer;
	const DWORD attributes = GetFileAttributesA(location.c_str());
	const bool replacing = attributes != INVALID_FILE_ATTRIBUTES;
	if (!replacing && GetLastError() != ERROR_FILE_NOT_FOUND) return false;
	if (replacing)
	{
		if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)) return false;
		HANDLE prior = CreateFileA(location.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
			FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
		if (prior == INVALID_HANDLE_VALUE) return false;
		LARGE_INTEGER size{};
		DWORD bytes = 0, version = 0;
		const bool owned = GetFileSizeEx(prior, &size) && size.QuadPart == sizeof(file) &&
			ReadFile(prior, &version, sizeof(version), &bytes, nullptr) && bytes == sizeof(version) && version == file.version;
		CloseHandle(prior);
		if (!owned) return false;
	}
	file.ledger = *this;
	file.check = file.Checksum();
	static std::atomic<unsigned long> tempSequence{0};
	std::string temporary;
	HANDLE output = INVALID_HANDLE_VALUE;
	const DWORD pid = GetCurrentProcessId();
	const ULONGLONG tick = GetTickCount64();
	for (int attempt = 0; attempt < 8 && output == INVALID_HANDLE_VALUE; ++attempt)
	{
		const unsigned long seq = tempSequence.fetch_add(1, std::memory_order_relaxed);
		temporary = location + "." + std::to_string(pid) + "." +
			std::to_string(tick) + "." + std::to_string(seq) + ".tmp";
		output = CreateFileA(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (output == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_EXISTS) break;
	}
	if (output == INVALID_HANDLE_VALUE) return false;
	DWORD bytes = 0;
	const bool written = WriteFile(output, &file, sizeof(file), &bytes, nullptr) && bytes == sizeof(file);
	CloseHandle(output);
	if (written && MoveFileExA(temporary.c_str(), location.c_str(), replacing ? MOVEFILE_REPLACE_EXISTING : 0)) return true;
	DeleteFileA(temporary.c_str());
	return false;
}

Captions Describe(const Totals& totals)
{
	Captions labels{Value(totals.rolling), Value(totals.yesterday), "No data", {}};
	const auto& yesterday = totals.yesterday;
	const auto& prior = totals.prior;
	if (yesterday.available && prior.available && !yesterday.partialMinutes && !prior.partialMinutes)
	{
		labels.change = yesterday.count == prior.count ? "No change" : yesterday.count > prior.count ?
			"Up " + Number(yesterday.count - prior.count) : "Down " + Number(prior.count - yesterday.count);
		if (prior.archived || yesterday.archived) labels.change.insert(0, "~");
	}
	labels.summary = "Pagers in last 24 hours: " + labels.rolling + ". Yesterday: " + labels.yesterday +
		". Yesterday vs day before: " + labels.change + ". Day before: " + Value(prior) + ".";
	if (totals.rolling.archived || yesterday.archived || prior.archived) labels.summary += " ~ includes saved History estimates.";
	if (!totals.saved) labels.summary += " Counts not saved.";
	return labels;
}

void Initialise(const char* folder, unsigned channel, ReadHistory history)
{
	path = std::string(folder) + "\\pdw-pager-counts" + (channel ? "-" + std::to_string(channel) : "") + ".dat";
	const auto now = Now();
	if (!ledger.Load(path, now))
	{
		Counts seed;
		if (history && !history(now - Capacity + 1, now, seed)) seed.clear();
		ledger.Start(now, seed);
	}
	dirty = true;
}

void Record()
{
	std::lock_guard<std::mutex> lock(guard);
	ledger.Record(Now());
	dirty = true;
}

Totals Refresh(bool closing)
{
	if (path.empty()) return {};
	std::lock_guard<std::mutex> refreshLock(refreshGuard);
	static Ledger snapshot;
	bool persist = false;
	{
		std::lock_guard<std::mutex> lock(guard);
		const auto now = Now();
		dirty = dirty || ledger.newest != now;
		ledger.Advance(now);
		snapshot = ledger;
		persist = dirty && (closing || GetTickCount64() >= nextSave);
		if (persist) dirty = false;
	}
	if (persist)
	{
		saved = snapshot.Save(path);
		nextSave = GetTickCount64() + (saved ? 5000 : 60000);
		if (!saved) { std::lock_guard<std::mutex> lock(guard); dirty = true; }
	}
	TIME_ZONE_INFORMATION zone{};
	GetTimeZoneInformation(&zone);
	auto totals = snapshot.Read(zone);
	totals.saved = saved;
	return totals;
}

} }
