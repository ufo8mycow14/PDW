#ifndef PDW_WORKSPACE_LAYOUT_H
#define PDW_WORKSPACE_LAYOUT_H

#include <algorithm>
#include <array>
#include <cstdint>

namespace pdw { namespace display {

enum class View { Split, Monitor, Filtered };

struct MessageColumns
{
	std::array<int, 7> fields{};
	std::array<int, 8> widths{};
	std::array<int, 8> offsets{};

	static MessageColumns Measure(const int (&order)[7], bool group, bool acars, bool ermes, bool mobitex)
	{
		MessageColumns columns;
		columns.widths = {0, group || ermes || mobitex ? 9 : 10, 9, 9, 9, acars ? 5 : 8, 7, 0};
		const int padding[] = {0, acars || group ? 1 : 0, 0, 0, acars ? 2 : ermes || mobitex ? 1 : 0,
			acars ? 2 : mobitex ? 1 : 0, acars ? 2 : 0, 1};
		int column = 1;
		for (std::size_t index = 0; index < columns.fields.size(); ++index)
		{
			const int field = order[index];
			if (field < 1 || field > 7) break;
			columns.fields[index] = field;
			columns.offsets[field] = column + padding[field];
			if (field == 7) break;
			column += columns.widths[field];
		}
		return columns;
	}
};

struct PaneLayout
{
	int monitorTop, monitorHeight, filteredTop, filteredHeight;

	static PaneLayout Measure(int top, int bottom, int header, int row, int percent, View view)
	{
		const int available = (std::max)(0, bottom - top - header);
		if (view == View::Filtered) return {top, 0, top + header, available};
		if (view == View::Monitor || available < 2 * row + header)
			return {top + header, available, bottom, 0};
		const int body = available - header;
		const int target = body * (std::min)(100, (std::max)(0, percent)) / 100;
		const int monitor = (std::min)(body - row, (std::max)(row, target - target % row));
		return {top + header, monitor, top + 2 * header + monitor, body - monitor};
	}
};

struct ActivityWindow
{
	std::array<unsigned long, 60> seconds{};
	std::uint64_t lastSecond = 0;
	unsigned long previous = 0;
	bool initialized = false;

	void Observe(std::uint64_t second, unsigned long total)
	{
		if (!initialized || second < lastSecond || total < previous || second - lastSecond >= seconds.size())
			seconds.fill(0);
		else
		{
			const auto elapsed = static_cast<std::size_t>(second - lastSecond);
			if (elapsed)
			{
				std::move(seconds.begin() + elapsed, seconds.end(), seconds.begin());
				std::fill(seconds.end() - elapsed, seconds.end(), 0UL);
			}
			seconds.back() += total - previous;
		}
		initialized = true;
		lastSecond = second;
		previous = total;
	}
};

} }
#endif
