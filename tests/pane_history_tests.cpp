#define NOMINMAX
#include <windows.h>
#include "pane_history.h"
#include "workspace_layout.h"
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
	_Post_satisfies_(result)
	void Check(bool result, const char* description)
	{
		if (!result) { std::cerr << description << '\n'; std::exit(1); }
	}

	struct Fixture
	{
		static constexpr int stride = 65;
		std::vector<char> text;
		std::vector<unsigned char> colors;
		pdw::display::PaneSurface surface;
		pdw::display::PaneHistory history;

		Fixture(int capacity, int columns) : text(capacity * stride + 2, '#'),
			colors(capacity * stride + 2, 199),
			surface{text.data() + 1, colors.data() + 1, capacity, stride, 2, 0}
		{
			history.Resize(surface, columns, -1);
		}

		void Append(const std::string& value, unsigned char color = 1)
		{
			for (char character : value) history.Append(character, color);
		}
		void Finish(int body = 0, int extra = 0, bool words = true)
		{
			history.Finish(surface, body, extra, words);
		}
		int Offset(int index) const { return history.Slot(index, surface.capacity) * stride; }
		std::string Row(int index) const { return surface.text + Offset(index); }
		std::vector<std::string> Rows() const
		{
			std::vector<std::string> result;
			for (int index = 0; index < history.Rows(); ++index) result.push_back(Row(index));
			return result;
		}
		void Bounds() const
		{
			Check(text.front() == '#' && text.back() == '#' && colors.front() == 199 && colors.back() == 199, "surface guards");
			for (int index = 0; index < history.Rows(); ++index)
			{
				const auto length = Row(index).size();
				Check(length <= static_cast<std::size_t>(history.Columns()), "row fits the new width");
				Check(surface.colors[Offset(index) + length] == 0, "row has a color terminator");
			}
		}
	};

	std::vector<DWORD> Render(const Fixture& fixture)
	{
		HDC dc = CreateCompatibleDC(nullptr);
		Check(dc != nullptr, "off-screen GDI context");
		HGDIOBJ oldFont = SelectObject(dc, GetStockObject(SYSTEM_FIXED_FONT));
		TEXTMETRICA metrics{};
		Check(GetTextMetricsA(dc, &metrics) != 0, "fixed font metrics");
		const int width = fixture.history.Columns() * metrics.tmAveCharWidth;
		const int height = fixture.history.Rows() * metrics.tmHeight;
		BITMAPINFO info{};
		info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		info.bmiHeader.biWidth = width;
		info.bmiHeader.biHeight = -height;
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		void* pixels = nullptr;
		HBITMAP image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
		Check(image && pixels, "off-screen bitmap");
		HGDIOBJ oldImage = SelectObject(dc, image);
		PatBlt(dc, 0, 0, width, height, WHITENESS);
		for (int row = 0; row < fixture.history.Rows(); ++row)
		{
			const auto value = fixture.Row(row);
			SIZE extent{};
			Check(GetTextExtentPoint32A(dc, value.c_str(), static_cast<int>(value.size()), &extent) && extent.cx <= width, "rendered line fits");
			Check(TextOutA(dc, 0, row * metrics.tmHeight, value.c_str(), static_cast<int>(value.size())) != 0, "rendered text");
		}
		GdiFlush();
		const DWORD* first = static_cast<const DWORD*>(pixels);
		std::vector<DWORD> result(first, first + static_cast<std::size_t>(width) * height);
		Check(std::any_of(result.begin(), result.end(), [](DWORD pixel) { return (pixel & 0xffffff) != 0xffffff; }), "visible glyphs");
		SelectObject(dc, oldImage);
		SelectObject(dc, oldFont);
		DeleteObject(image);
		DeleteDC(dc);
		return result;
	}
}

int main()
{
	using namespace pdw::display;
	{
		Fixture feed(48, 13);
		feed.history.BeginMessage(11);
		feed.Append("RX ");
		feed.history.BeginWarning();
		feed.Append("[Missing end] ", 5);
		feed.history.EndWarning();
		feed.Append("[Missing end] literal", 8);
		feed.Finish();
		feed.Append("filter label");
		feed.Finish();
		feed.history.EndMessage(feed.surface);
		feed.history.ShowWarnings(feed.surface, false, 0);
		Check(feed.history.RecentMessages(1, 1024).front() == "RX [Missing end] literal\r\nfilter label" &&
			feed.surface.colors[feed.Offset(0) + 3] == 8, "hide only the generated annotation and preserve payload colours");
		feed.history.ShowWarnings(feed.surface, true, 0);
		Check(feed.history.RecentMessages(1, 1024).front().find("[Missing end] [Missing end]") == 3,
			"warnings can be restored without receiving the page again");
		feed.history.BeginMessage(12);
		feed.history.Separate();
		feed.Append("other");
		feed.Finish();
		feed.history.EndMessage(feed.surface);
		feed.history.BeginMessage(13);
		feed.history.Separate();
		feed.Append("later part");
		feed.Finish();
		feed.history.EndMessage(feed.surface);
		Check(feed.history.Contains(11) && feed.history.Contains(13) && !feed.history.Contains(0), "only identified pages match");
		feed.history.Retire(feed.surface, {11, 13}, 0);
		Check(feed.Rows() == std::vector<std::string>{"other"} && feed.history.Contains(12), "retire just the corrected deliveries, labels and separators");
		feed.history.Resize(feed.surface, 28, 0);
		Check(feed.history.RecentMessages(6, 2048) == feed.Rows(), "retired pages stay gone after reflow");
		feed.Bounds();
	}
	const int standard[] = {1, 2, 3, 4, 5, 6, 7};
	const auto paging = MessageColumns::Measure(standard, false, false, false, false);
	Check(paging.offsets == std::array<int, 8>{0, 1, 11, 20, 29, 38, 46, 54}, "character columns exist before the first paint");
	const int custom[] = {2, 1, 7, 0, 0, 0, 0};
	const auto reordered = MessageColumns::Measure(custom, false, true, false, false);
	Check(reordered.offsets[1] == 11 && reordered.offsets[7] == 21, "custom column order preserves ACARS alignment");
	const int malformed[] = {1, 8, 7, -1, 0, 0, 0};
	const auto sanitized = MessageColumns::Measure(malformed, false, false, false, false);
	Check(!sanitized.offsets[7] && sanitized.fields == std::array<int, 7>{1, 0, 0, 0, 0, 0, 0},
		"invalid fields never reach the decoder or header renderer");
	Fixture compact(12, 50);
	compact.Append(std::string(46, 'a') + "  6400  SAMPLE TEXT"); compact.Finish(54);
	Check(compact.Row(1).find("6400") == 0 && compact.Row(1).find("SAMPLE TEXT") != std::string::npos,
		"compact metadata wraps at spaces instead of splitting the bitrate");
	for (const int row : {12, 18, 27, 36})
		for (int bottom = 240; bottom <= 2300; bottom += 13)
			for (const int ratio : {-1, 0, 5, 50, 65, 99, 100, 121})
			{
				for (const auto mode : {View::Split, View::Monitor, View::Filtered})
				{
					const auto panes = PaneLayout::Measure(120, bottom, 28, row, ratio, mode);
					Check(panes.monitorTop + panes.monitorHeight <= panes.filteredTop &&
						panes.filteredTop + panes.filteredHeight == bottom, "pane layout has no overlap or gap at the bottom");
					Check(mode != View::Monitor || !panes.filteredHeight, "monitor-only mode");
					Check(mode != View::Filtered || !panes.monitorHeight, "filter-only mode");
				}
			}
	ActivityWindow activity;
	activity.Observe(1, 10); activity.Observe(1, 13); activity.Observe(3, 15);
	Check(activity.seconds[57] == 3 && !activity.seconds[58] && activity.seconds.back() == 2,
		"activity preserves same-second updates and fills gaps");
	activity.Observe(80, 20);
	Check(!activity.seconds.back() && !activity.seconds[57], "sleep does not invent a spike");
	activity.Observe(81, 0);
	Check(!activity.seconds.back(), "counter reset never underflows");
	Fixture monitor(16, 42), filtered(16, 42);
	monitor.Append("T=0 "); monitor.Append("alpha bravo charlie delta", 7); monitor.Finish(4);
	filtered.Append("only the filtered pane"); filtered.Finish();
	const auto wide = monitor.Rows();
	const auto widePixels = Render(monitor);
	monitor.history.Resize(monitor.surface, 14, -1);
	Check(monitor.Rows() == std::vector<std::string>{"T=0 alpha", "    bravo", "    charlie", "    delta"}, "existing monitor text rewraps between words");
	Check(monitor.history.RecentMessages(4, 100) == wide, "search snapshot spans soft wraps without duplicate indents");
	Check(monitor.surface.colors[Fixture::stride] == 2 && monitor.surface.colors[Fixture::stride + 4] == 7, "continuation indent and highlighted text keep their colors");
	Render(monitor);
	Check(filtered.history.Rows() == 1, "resizing the monitor does not change the filtered pane");
	filtered.history.Resize(filtered.surface, 10, -1);
	Check(filtered.Rows() == std::vector<std::string>{"only the", "filtered", "pane"}, "filtered messages reflow independently");
	monitor.history.Resize(monitor.surface, 42, -1);
	Check(monitor.Rows() == wide && Render(monitor) == widePixels, "wide-narrow-wide restores original text and pixels");
	monitor.Bounds(); filtered.Bounds();

	Fixture hard(16, 10);
	hard.Append("STALE UNFINISHED");
	Check(hard.history.RecentMessages(2, 100).empty(), "snapshot excludes a pending decoder line");
	Check(hard.history.Position() > 0, "pending text recorded before ClearPending");
	hard.history.ClearPending();
	Check(hard.history.Position() == 0 && hard.history.Rows() == 0, "ClearPending discards unfinished pending buffer without adding a row");
	hard.history.BeginMessage();
	hard.Append("ABCDEFGHIJ", 8); hard.Finish(); hard.Finish();
	hard.history.BeginIndented(5); hard.Append("KLMNOP");
	hard.history.Resize(hard.surface, 3, -1);
	Check(hard.history.Rows() == 0 && hard.history.Position() == 11, "an unfinished message is neither lost nor displayed on resize");
	hard.Finish(5, 16, false);
	Check(hard.history.EndMessage(hard.surface) == 7, "publish all wrapped lines together");
	Check(hard.Rows() == std::vector<std::string>{"ABC", "DEF", "GHI", "J", "", "KLM", "NOP"}, "long tokens, hard breaks and very narrow indents");
	Check(hard.history.RecentMessages(1, 20) == std::vector<std::string>{"ABCDEFGHIJ\r\n\r\nKLMNOP"},
		"search must return a complete message with its explicit line breaks");
	Check(hard.history.RecentMessages(20, 19).empty(), "snapshot budget cannot split a message");
	Check(MessageSummary(hard.history.RecentMessages(1, 20).front()) == "ABCDEFGHIJ KLMNOP" &&
		MessageSummary("   One \r\n  two\tthree  ") == "One two three", "search can span line breaks and padding");
	hard.history.Resize(hard.surface, 40, -1);
	Check(hard.Rows() == std::vector<std::string>{"ABCDEFGHIJ", "", "     KLMNOP"}, "explicit linefeeds and indent survive widening");
	hard.Bounds();

	Fixture tail(4, 48);
	tail.Append("first"); tail.Finish(); tail.Append("second"); tail.Finish();
	Check(tail.history.RecentMessages(1, 20) == std::vector<std::string>{"second"} &&
		tail.history.RecentMessages(2, 10) == std::vector<std::string>{"second"} &&
		tail.history.RecentMessages(2, 5).empty(), "search is newest-first and does not cut a logical line");
	tail.Append("0123456789ABCDEFGHIJ"); tail.Finish();
	tail.history.Resize(tail.surface, 3, -1);
	Check(tail.Rows() == std::vector<std::string>{"012", "345", "678", "9AB"}, "narrow view starts with the first row of the newest message");
	tail.history.Resize(tail.surface, 48, -1);
	Check(tail.Rows() == std::vector<std::string>{"0123456789ABCDEFGHIJ", "second", "first"}, "shrinking alone does not evict retained messages");
	tail.Append("fourth"); tail.Finish(); tail.Append("fifth"); tail.Finish();
	Check(tail.Rows() == std::vector<std::string>{"fifth", "fourth", "0123456789ABCDEFGHIJ", "second"}, "new arrivals still obey the configured history limit");
	for (int sample = 0; sample < 20000; ++sample)
	{
		tail.Append(std::to_string(sample)); tail.Finish();
		Check(tail.Row(0) == std::to_string(sample), "latest arrival starts at the top after ring wrap");
	}
	Check(tail.Row(3) == "19996", "ring preserves prior rows");
	tail.Bounds();
	Fixture clipped(3, 20);
	clipped.history.BeginMessage();
	for (const auto* text : {"start", "middle", "end"}) { clipped.Append(text); clipped.Finish(); }
	clipped.history.EndMessage(clipped.surface);
	clipped.Append("new"); clipped.Finish();
	Check(clipped.history.RecentMessages(4, 200) == std::vector<std::string>{"new"},
		"an evicted message ending must not leave a misleading search result");

	Fixture bounded(4, 12);
	bounded.Append("old"); bounded.Finish(); bounded.Append("older tail"); bounded.Finish();
	bounded.Append(std::string(400, ' ')); bounded.Finish();
	Check(bounded.history.Rows() == 1, "source budget eviction also removes stale screen rows");
	bounded.Append("new"); bounded.Finish();
	Check(bounded.history.Resize(bounded.surface, 18, 1) == 1 && bounded.Row(0) == "new", "anchor remains valid after source budget eviction");
	bounded.Bounds();

	Fixture reading(24, 8);
	reading.Append("first"); reading.Finish(); reading.Append("0123456789ABCDEFGHIJ"); reading.Finish();
	int mapped = reading.history.Resize(reading.surface, 4, 1);
	Check(mapped == 2 && reading.Row(mapped) == "89AB", "scrolled top follows the same message and character offset");
	Check(reading.history.Resize(reading.surface, 4, mapped) == mapped, "height-only resize leaves the reading anchor alone");
	for (int width = 1; width <= 90; ++width) { reading.history.Resize(reading.surface, width, -1); reading.Bounds(); }
	for (auto* pane : {&monitor, &filtered})
	{
		pane->history.Resize(pane->surface, 8, -1);
		const auto previous = pane->Row(0);
		pane->history.BeginMessage(); pane->history.Separate();
		pane->Append("abcdefghij", 5); pane->Finish();
		pane->Append("label", 6); pane->Finish();
		Check(pane->Row(0) == previous, "no intermediate fragments or blank rows appear");
		const int added = pane->history.EndMessage(pane->surface);
		Check(pane->history.RecentMessages(1, 17) == std::vector<std::string>{"abcdefghij\r\nlabel"},
			"a filter label belongs to its message, not to a separator or separate result");
		Check(added == 4 && pane->Row(0) == "abcdefgh" && pane->Row(1) == "ij" && pane->Row(2) == "label" &&
			pane->Row(3).empty() && pane->Row(added) == previous, "both panes prepend a complete ordered block before its separator");
		Check(pane->surface.colors[pane->Offset(1)] == 5 && pane->surface.colors[pane->Offset(2)] == 6,
			"ring preserves text and label colors");
		pane->history.Resize(pane->surface, 40, 0);
		Check(pane->Row(0) == "abcdefghij" && pane->Row(1) == "label" && pane->Row(2).empty(), "block order survives reflow");
		pane->Bounds();
	}
	std::cout << "Message pane reflow, individual colors, bounded history, viewport anchors and GDI rendering passed\n";
}
