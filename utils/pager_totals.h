#ifndef PDW_PAGER_TOTALS_H
#define PDW_PAGER_TOTALS_H

#include <windows.h>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace pdw { namespace pagers {

using Minute = std::uint32_t;
using Counts = std::vector<std::pair<Minute, std::uint32_t>>;
constexpr Minute Day = 1440;
constexpr Minute Capacity = 4 * Day;

struct Period
{
	std::uint64_t count = 0;
	bool available = false;
	Minute partialMinutes = 0;
	bool archived = false;
};

struct Totals
{
	Period rolling, yesterday, prior;
	bool saved = true;
};

struct Captions
{
	std::string rolling, yesterday, change, summary;
};

struct Ledger
{
	Minute first = 0, live = 0, newest = 0;
	std::array<std::uint32_t, Capacity> counts{};
	void Start(Minute now, const Counts& seed);
	void Advance(Minute now);
	void Record(Minute now);
	Totals Read(const TIME_ZONE_INFORMATION& zone) const;
	bool Load(const std::string& path, Minute now);
	bool Save(const std::string& path) const;
};

bool Eligible(const char* mode, const char* type, bool incomplete, bool replay);
Captions Describe(const Totals& totals);
using ReadHistory = bool (*)(Minute, Minute, Counts&);
void Initialise(const char* folder, unsigned channel, ReadHistory history);
void Record();
Totals Refresh(bool closing = false);

} }
#endif
