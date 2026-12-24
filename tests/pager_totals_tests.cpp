#include "pager_totals.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>

namespace {
	using namespace pdw::pagers;
	void Check(bool condition, const char* reason)
	{
		if (condition) return;
		std::cerr << "FAILED: " << reason << '\n';
		std::exit(1);
	}

	void CheckClock()
	{
		TIME_ZONE_INFORMATION utc{};
		const auto storage = std::make_unique<Ledger>();
		auto& ledger = *storage;
		constexpr Minute today = 20000 * Day;
		ledger.Start(today, {});
		ledger.Record(today);
		auto labels = Describe(ledger.Read(utc));
		Check(labels.rolling == "1 in 1 min" && labels.yesterday == "No data" && labels.change == "No data",
			"no fabricated baseline");
		ledger.Advance(today + 59);
		Check(Describe(ledger.Read(utc)).rolling == "1 in 1h", "whole hour of coverage");
		ledger.Advance(today + 64);
		Check(Describe(ledger.Read(utc)).rolling == "1 in 1h5m", "distinguish partial coverage from incomplete messages");
		ledger.Advance(today + Day - 1);
		Check(Describe(ledger.Read(utc)).rolling == "1", "last included minute");
		ledger.Advance(today + Day);
		labels = Describe(ledger.Read(utc));
		Check(labels.rolling == "0" && labels.yesterday == "1" && labels.change == "No data", "midnight expiry while idle");
		ledger.Advance(today + 2 * Day);
		Check(Describe(ledger.Read(utc)).change == "Down 1", "down to zero");
		for (int index = 0; index < 1234; ++index) ledger.Record(today + 2 * Day);
		ledger.Advance(today + 3 * Day);
		Check(Describe(ledger.Read(utc)).change == "Up 1,234", "up from zero without dividing");
		ledger.Advance(today + 8 * Day);
		Check(Describe(ledger.Read(utc)).change == "No change", "expired buckets never return after wrap");
		ledger.Record(today);
		Check(!ledger.Read(utc).yesterday.available, "backwards jump does not reuse future buckets");
		ledger.Start(today - 65, {});
		ledger.Advance(today);
		Check(Describe(ledger.Read(utc)).yesterday == "0 in 1h5m", "yesterday is labelled with recorded coverage");
		ledger.Start(today, {{today - 3 * Day, 1}, {today - Day, UINT32_MAX}, {today - 1, 2}, {today + 1, 7}});
		Check(Describe(ledger.Read(utc)).change == "~Up 4,294,967,297", "archive estimate uses wide totals");
		TIME_ZONE_INFORMATION east{};
		east.Bias = -630;
		ledger.Start(today, {{today - 3 * Day, 1}, {today - 631, 3}, {today - 630, 2}});
		Check(ledger.Read(east).yesterday.count == 3 && ledger.Read(east).rolling.count == 5,
			"half-hour offset changes only calendar boundaries");
	}

	void CheckSeasonalDays()
	{
		TIME_ZONE_INFORMATION zone{};
		zone.Bias = 300;
		zone.DaylightBias = -60;
		zone.StandardDate = {0, 11, 0, 1, 2, 0, 0, 0};
		zone.DaylightDate = {0, 3, 0, 2, 2, 0, 0, 0};
		for (bool spring : {true, false})
		{
			SYSTEMTIME date{2026, static_cast<WORD>(spring ? 3 : 11), 0, static_cast<WORD>(spring ? 9 : 2), 12, 0, 0, 0};
			FILETIME stamp{};
			Check(SystemTimeToFileTime(&date, &stamp) != 0, "fixture date");
			const Minute now = static_cast<Minute>((((static_cast<ULONGLONG>(stamp.dwHighDateTime) << 32) |
				stamp.dwLowDateTime) - 116444736000000000ULL) / 600000000ULL);
			const auto storage = std::make_unique<Ledger>();
			auto& ledger = *storage;
			ledger.Start(now - Capacity, {});
			for (Minute minute = now - Capacity; minute <= now; ++minute) ledger.Record(minute);
			const auto totals = ledger.Read(zone);
			Check(totals.rolling.count == 1440 && totals.prior.count == 1440 &&
				totals.yesterday.count == (spring ? 1380u : 1500u), "calendar days can be 23 or 25 hours");
		}
	}

	void CheckModel()
	{
		TIME_ZONE_INFORMATION zone{};
		const auto storage = std::make_unique<Ledger>();
		auto& ledger = *storage;
		Minute now = 20000 * Day;
		ledger.Start(now - 3 * Day, {});
		std::vector<Minute> events;
		unsigned seed = 5370834;
		for (int step = 0; step < 20000; ++step)
		{
			seed = seed * 1664525u + 1013904223u;
			now += seed % 8;
			if (seed % 3) { events.push_back(now); ledger.Record(now); }
			else ledger.Advance(now);
			if (step % 37) continue;
			const auto totals = ledger.Read(zone);
			unsigned rolling = 0, yesterday = 0, prior = 0;
			for (const auto event : events)
			{
				if (now - event < Day) ++rolling;
				if (now / Day - event / Day == 1) ++yesterday;
				if (now / Day - event / Day == 2) ++prior;
			}
			Check(totals.rolling.count == rolling && totals.yesterday.count == yesterday && totals.prior.count == prior,
				"independent event list disagrees with wrapped counts");
		}
		char directory[MAX_PATH]{}, path[MAX_PATH]{};
		Check(GetTempPathA(MAX_PATH, directory) && GetTempFileNameA(directory, "pgt", 0, path), "test file");
		Check(!ledger.Save(path) && DeleteFileA(path), "do not replace a file owned by another application");
		Check(ledger.Save(path) && ledger.Save(path), "atomic create and update");
		for (int i = 0; i < 4; ++i)
			Check(ledger.Save(path), "rapid repeated saves do not collide on PID temp filename");
		const auto next = std::make_unique<Ledger>();
		Check(next->Load(path, now) && ledger.counts == next->counts && ledger.first == next->first, "restart retains counts");
		Check(!next->Load(path, now - 1), "reject future checkpoint");
		FILE* output = nullptr;
		if (fopen_s(&output, path, "r+b") || !output) throw std::runtime_error("open synthetic checkpoint");
		const bool changed = std::fseek(output, 100, SEEK_SET) == 0 && std::fputc(254, output) != EOF;
		Check(std::fclose(output) == 0 && changed, "alter synthetic count");
		Check(!next->Load(path, now) && DeleteFileA(path), "corrupt checkpoint is not a baseline");
	}
}

int main()
{
	for (const char* mode : {"POCSAG-1", "FLEX-B", "ERMES-3"})
		Check(Eligible(mode, " ALPHA ", false, false) && !Eligible(mode, " INSTR ", false, false) &&
			!Eligible(mode, "GROUP", false, false) && !Eligible(mode, "ALPHA", true, false) &&
			!Eligible(mode, "ALPHA", false, true), "exclude incomplete, group, control and playback rows");
	for (const char* mode : {"ACARS", "MOBITEX", "FLEXIBLE", "TEST"})
		Check(!Eligible(mode, "ALPHA", false, false), "exclude non-pagers");
	CheckClock();
	CheckSeasonalDays();
	CheckModel();
	std::cout << "Pager totals passed: 20000 model actions, clock, restart, eligibility and DST\n";
}
