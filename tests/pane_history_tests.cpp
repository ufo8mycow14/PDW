#define NOMINMAX
#include <windows.h>
#include "pane_history.h"
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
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
		std::string Row(int index) const { return surface.text + index * stride; }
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
				Check(surface.colors[index * stride + length] == 0, "row has a color terminator");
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
	Fixture monitor(16, 42), filtered(16, 42);
	monitor.Append("T=0 "); monitor.Append("alpha bravo charlie delta", 7); monitor.Finish(4);
	filtered.Append("only the filtered pane"); filtered.Finish();
	const auto wide = monitor.Rows();
	const auto widePixels = Render(monitor);
	monitor.history.Resize(monitor.surface, 14, -1);
	Check(monitor.Rows() == std::vector<std::string>{"T=0 alpha", "    bravo", "    charlie", "    delta"}, "existing monitor text rewraps between words");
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
	Check(hard.history.Position() > 0, "pending text recorded before ClearPending");
	hard.history.ClearPending();
	Check(hard.history.Position() == 0 && hard.history.Rows() == 0, "ClearPending discards unfinished pending buffer without adding a row");
	hard.Append("ABCDEFGHIJ", 8); hard.Finish(); hard.Finish();
	hard.history.BeginIndented(5); hard.Append("KLMNOP");
	hard.history.Resize(hard.surface, 3, -1);
	Check(hard.history.Rows() == 5 && hard.history.Position() == 11, "an unfinished line is neither lost nor displayed on resize");
	hard.Finish(5, 16, false);
	Check(hard.Rows() == std::vector<std::string>{"ABC", "DEF", "GHI", "J", "", "KLM", "NOP"}, "long tokens, hard breaks and very narrow indents");
	hard.history.Resize(hard.surface, 40, -1);
	Check(hard.Rows() == std::vector<std::string>{"ABCDEFGHIJ", "", "     KLMNOP"}, "explicit linefeeds and indent survive widening");
	hard.Bounds();

	Fixture tail(4, 48);
	tail.Append("first"); tail.Finish(); tail.Append("second"); tail.Finish();
	tail.Append("0123456789ABCDEFGHIJ"); tail.Finish();
	tail.history.Resize(tail.surface, 3, -1);
	Check(tail.Rows() == std::vector<std::string>{"9AB", "CDE", "FGH", "IJ"}, "narrow view shows the newest rows within capacity");
	tail.history.Resize(tail.surface, 48, -1);
	Check(tail.Rows() == std::vector<std::string>{"first", "second", "0123456789ABCDEFGHIJ"}, "shrinking alone does not evict retained messages");
	tail.Append("fourth"); tail.Finish(); tail.Append("fifth"); tail.Finish();
	Check(tail.Rows() == std::vector<std::string>{"second", "0123456789ABCDEFGHIJ", "fourth", "fifth"}, "new arrivals still obey the configured history limit");
	tail.Bounds();

	Fixture bounded(4, 12);
	bounded.Append("old"); bounded.Finish(); bounded.Append("older tail"); bounded.Finish();
	bounded.Append(std::string(400, ' ')); bounded.Finish();
	Check(bounded.history.Rows() == 1, "source budget eviction also removes stale screen rows");
	bounded.Append("new"); bounded.Finish();
	Check(bounded.history.Resize(bounded.surface, 18, 1) == 1 && bounded.Row(1) == "new", "anchor remains valid after source budget eviction");
	bounded.Bounds();

	Fixture reading(24, 8);
	reading.Append("first"); reading.Finish(); reading.Append("0123456789ABCDEFGHIJ"); reading.Finish();
	int mapped = reading.history.Resize(reading.surface, 4, 2);
	Check(mapped == 4 && reading.Row(mapped) == "89AB", "scrolled top follows the same message and character offset");
	Check(reading.history.Resize(reading.surface, 4, mapped) == mapped, "height-only resize leaves the reading anchor alone");
	for (int width = 1; width <= 90; ++width) { reading.history.Resize(reading.surface, width, -1); reading.Bounds(); }
	std::cout << "Message pane reflow, individual colors, bounded history, viewport anchors and GDI rendering passed\n";
}
