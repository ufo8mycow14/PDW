#ifndef PDW_PANE_HISTORY_H
#define PDW_PANE_HISTORY_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <utility>
#include <vector>

namespace pdw { namespace display {

struct PaneSurface
{
	char* text;
	unsigned char* colors;
	int capacity, stride;
	unsigned char indentColor, endColor;
};

class PaneHistory
{
	struct Cell { char text; unsigned char color; };
	struct Line
	{
		std::vector<Cell> cells;
		std::uint64_t id = 0;
		int firstIndent = 0, bodyStart = 0, wrapIndent = 0;
		bool wrapWords = false;
	};
	struct Row { const Line* line; int begin, end, indent; };
	struct Anchor { std::uint64_t id; int offset; };

	Line pending_;
	std::deque<Line> lines_;
	std::deque<Anchor> visible_;
	std::size_t retainedCells_ = 0;
	std::uint64_t sequence_ = 0;
	int columns_ = 0;

	static int Indent(int desired, int width)
	{
		return desired <= width - 8 ? desired : 0;
	}

	static void Wrap(const Line& line, int width, std::vector<Row>& rows)
	{
		const int length = static_cast<int>(line.cells.size());
		int begin = 0;
		do
		{
			const int desired = !begin ? line.firstIndent : (begin >= line.bodyStart ? line.wrapIndent : 0);
			const int indent = Indent(desired, width);
			int end = (std::min)(length, begin + width - indent);
			if (end < length && line.wrapWords && line.cells[end].text != ' ')
			{
				for (int pos = end - 1; pos > begin && pos >= line.bodyStart; --pos)
					if (line.cells[pos].text == ' ') { end = pos; break; }
			}
			rows.push_back({&line, begin, end, indent});
			begin = end;
			if (line.wrapWords && begin >= line.bodyStart)
				while (begin < length && line.cells[begin].text == ' ') ++begin;
		} while (begin < length);
	}

	std::vector<Row> Tail(int width, int capacity) const
	{
		std::vector<Row> result, parts;
		for (auto line = lines_.rbegin(); line != lines_.rend() && static_cast<int>(result.size()) < capacity; ++line)
		{
			parts.clear();
			Wrap(*line, width, parts);
			const auto take = (std::min)(parts.size(), static_cast<std::size_t>(capacity) - result.size());
			result.insert(result.end(), parts.rbegin(), parts.rbegin() + take);
		}
		std::reverse(result.begin(), result.end());
		return result;
	}

	void Write(const PaneSurface& surface, int index, const Row& row)
	{
		const auto offset = static_cast<std::size_t>(index) * surface.stride;
		char* text = surface.text + offset;
		unsigned char* colors = surface.colors + offset;
		std::fill_n(text, row.indent, ' ');
		std::fill_n(colors, row.indent, surface.indentColor);
		int dest = row.indent;
		for (int pos = row.begin; pos < row.end; ++pos, ++dest)
		{
			text[dest] = row.line->cells[pos].text;
			colors[dest] = row.line->cells[pos].color;
		}
		text[dest] = '\0';
		colors[dest] = surface.endColor;
		visible_.push_back({row.line->id, row.begin});
	}

public:
	int Columns() const { return columns_; }
	int Rows() const { return static_cast<int>(visible_.size()); }
	int Position() const { return pending_.firstIndent + static_cast<int>(pending_.cells.size()); }
	void Append(char text, unsigned char color) { pending_.cells.push_back({text, color}); }
	void BeginIndented(int indent) { pending_.firstIndent = (std::max)(0, indent); }
	void ClearPending() { pending_ = Line{}; }

	int Resize(const PaneSurface& surface, int columns, int top)
	{
		columns = (std::max)(1, (std::min)(columns, surface.stride - 1));
		if (columns == columns_) return top;
		const Anchor anchor = top >= 0 && top < Rows() ? visible_[top] : Anchor{};
		columns_ = columns;
		const auto rows = Tail(columns_, surface.capacity);
		visible_.clear();
		int mapped = 0;
		for (int index = 0; index < static_cast<int>(rows.size()); ++index)
		{
			const Row& row = rows[index];
			Write(surface, index, row);
			if (row.line->id < anchor.id || (row.line->id == anchor.id && row.begin <= anchor.offset)) mapped = index;
		}
		return top < 0 ? top : mapped;
	}

	int Finish(const PaneSurface& surface, int bodyColumn, int extraIndent, bool wrapWords)
	{
		if (!columns_) columns_ = surface.stride - 1;
		pending_.id = ++sequence_;
		pending_.bodyStart = (std::max)(0, bodyColumn - pending_.firstIndent);
		pending_.wrapIndent = (std::max)(0, bodyColumn + extraIndent);
		pending_.wrapWords = wrapWords;
		retainedCells_ += pending_.cells.size();
		lines_.push_back(std::move(pending_));
		pending_ = Line{};
		const auto budget = static_cast<std::size_t>(surface.capacity) * (surface.stride - 1);
		while (lines_.size() > static_cast<std::size_t>(surface.capacity) ||
			(lines_.size() > 1 && retainedCells_ - lines_.front().cells.size() >= budget))
		{
			retainedCells_ -= lines_.front().cells.size();
			lines_.pop_front();
		}
		std::vector<Row> rows;
		Wrap(lines_.back(), columns_, rows);
		const int added = (std::min)(surface.capacity, static_cast<int>(rows.size()));
		int removed = (std::max)(0, Rows() - (surface.capacity - added));
		while (removed < Rows() && visible_[removed].id < lines_.front().id) ++removed;
		const int keep = Rows() - removed;
		if (removed && keep)
		{
			const auto from = static_cast<std::size_t>(removed) * surface.stride;
			const auto bytes = static_cast<std::size_t>(keep) * surface.stride;
			std::memmove(surface.text, surface.text + from, bytes);
			std::memmove(surface.colors, surface.colors + from, bytes);
		}
		for (int index = 0; index < removed; ++index) visible_.pop_front();
		for (int index = 0; index < added; ++index)
			Write(surface, keep + index, rows[rows.size() - added + index]);
		return removed;
	}
};

} }
#endif
