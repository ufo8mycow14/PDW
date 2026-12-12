#ifndef PDW_MONITOR_STATISTICS_H
#define PDW_MONITOR_STATISTICS_H

#include <cstdio>
#include "headers/pdw.h"

namespace pdw { namespace display {

inline bool WriteStatistics(FILE* output, const unsigned long (&messages)[NUM_STAT][2],
	const unsigned long (&characters)[NUM_STAT][2], bool daily)
{
	struct Protocol { int index; const char* label; };
	static const Protocol protocols[] = {
		{STAT_POCSAG512, "POCSAG-512"}, {STAT_POCSAG1200, "POCSAG-1200"}, {STAT_POCSAG2400, "POCSAG-2400"},
		{STAT_FLEX1600, "FLEX-1600"}, {STAT_FLEX3200, "FLEX-3200"}, {STAT_FLEX6400, "FLEX-6400"},
		{STAT_ACARS2400, "ACARS-2400"}, {STAT_MOBITEX, "MOBITEX"}, {STAT_ERMES, "ERMES"}
	};
	static_assert(sizeof(protocols) / sizeof(protocols[0]) == NUM_STAT, "Statistics require all protocols");
	if (!output || std::fputs("              Numeric   Numeric      Alpha     Alpha\n"
		"                 Msgs     Chars       Msgs     Chars\n", output) < 0) return false;
	unsigned long long totals[4] = {};
	for (const auto& protocol : protocols)
	{
		const auto& rows = messages[protocol.index];
		const auto& bytes = characters[protocol.index];
		if (std::fprintf(output, "%-13s%8lu %9lu   %8lu %9lu\n", protocol.label,
			rows[STAT_NUMERIC], bytes[STAT_NUMERIC], rows[STAT_ALPHA], bytes[STAT_ALPHA]) < 0) return false;
		totals[0] += rows[STAT_NUMERIC];
		totals[1] += bytes[STAT_NUMERIC];
		totals[2] += rows[STAT_ALPHA];
		totals[3] += bytes[STAT_ALPHA];
	}
	return std::fprintf(output, "             -------- ---------   -------- ---------\n"
		"%-13s%8llu %9llu   %8llu %9llu\n%s", daily ? "  Totals" : " Totals",
		totals[0], totals[1], totals[2], totals[3], daily ? "" : "\n") >= 0;
}

} }

#endif
