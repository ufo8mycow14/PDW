#ifndef PDW_PANE_HISTORY_H
#define PDW_PANE_HISTORY_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace pdw { namespace display {

inline std::string MessageSummary(const std::string& message)
{
	std::string summary;
	summary.reserve(message.size());
	bool space = false;
	for (char character : message)
	{
		if (character == ' ' || character == '\r' || character == '\n' || character == '\t')
		{
			space = !summary.empty();
			continue;
		}
		if (space) summary.push_back(' ');
		summary.push_back(character);
		space = false;
	}
	return summary;
}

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
		bool endsMessage = false;
	};
	struct Row { const Line* line; int begin, end, indent; };
	struct Anchor { std::uint64_t id; int offset; };

	Line pending_;
	std::vector<Line> message_;
	bool batching_ = false;
	bool separator_ = false;
	std::deque<Line> lines_;
	std::deque<Anchor> visible_;
	std::size_t retainedCells_ = 0;
	std::uint64_t sequence_ = 0;
	int columns_ = 0;
	int head_ = 0;

	static int Indent(int desired, int width)
	{
		return desired <= width - 8 && (desired < 16 || desired <= width - 24) ? desired : 0;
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
				for (int pos = end - 1; pos > begin; --pos)
					if (line.cells[pos].text == ' ') { end = pos; break; }
			}
			rows.push_back({&line, begin, end, indent});
			begin = end;
			if (line.wrapWords)
				while (begin < length && line.cells[begin].text == ' ') ++begin;
		} while (begin < length);
	}

	void Write(const PaneSurface& surface, int index, const Row& row)
	{
		const auto offset = static_cast<std::size_t>(Slot(index, surface.capacity)) * surface.stride;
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
	}

public:
	std::vector<std::string> RecentMessages(std::size_t limit, std::size_t byteBudget) const
	{
		std::vector<std::string> snapshot;
		snapshot.reserve((std::min)(limit, lines_.size()));
		std::string message;
		for (auto line = lines_.begin(); line != lines_.end() && limit; ++line)
		{
			const auto bytes = line->cells.size() + (line->endsMessage ? 0u : 2u);
			if (bytes > byteBudget) break;
			byteBudget -= bytes;
			for (const auto& cell : line->cells) message.push_back(cell.text);
			if (!line->endsMessage)
			{
				message += "\r\n";
				continue;
			}
			if (message.empty()) continue;
			snapshot.push_back(std::move(message));
			message.clear();
			--limit;
		}
		return snapshot;
	}

	int Columns() const { return columns_; }
	int Slot(int row, int capacity) const { return capacity > 0 && row >= 0 ? (head_ + row) % capacity : 0; }
	int Rows() const { return static_cast<int>(visible_.size()); }
	int Position() const { return pending_.firstIndent + static_cast<int>(pending_.cells.size()); }
	void Append(char text, unsigned char color) { pending_.cells.push_back({text, color}); }
	void BeginIndented(int indent) { pending_.firstIndent = (std::max)(0, indent); }
	void ClearPending() { pending_ = Line{}; }
	void BeginMessage() { batching_ = true; separator_ = false; }
	void Separate() { separator_ = !lines_.empty(); }

	int Resize(const PaneSurface& surface, int columns, int top)
	{
		columns = (std::max)(1, (std::min)(columns, surface.stride - 1));
		if (columns == columns_) return top;
		const Anchor anchor = top >= 0 && top < Rows() ? visible_[top] : Anchor{};
		columns_ = columns;
		head_ = 0;
		visible_.clear();
		int mapped = top > 0 ? surface.capacity - 1 : 0;
		std::vector<Row> rows;
		for (const auto& line : lines_)
		{
			rows.clear();
			Wrap(line, columns_, rows);
			for (const auto& row : rows)
			{
				if (line.id == anchor.id && row.begin <= anchor.offset) mapped = Rows();
				Write(surface, Rows(), row);
				visible_.push_back({line.id, row.begin});
				if (Rows() == surface.capacity) break;
			}
			if (Rows() == surface.capacity) break;
		}
		return top < 0 ? top : (std::min)(mapped, (std::max)(0, Rows() - 1));
	}

	int Finish(const PaneSurface& surface, int bodyColumn, int extraIndent, bool wrapWords)
	{
		if (!columns_) columns_ = surface.stride - 1;
		pending_.bodyStart = (std::max)(0, bodyColumn - pending_.firstIndent);
		pending_.wrapIndent = (std::max)(0, bodyColumn + extraIndent);
		pending_.wrapWords = wrapWords;
		message_.push_back(std::move(pending_));
		pending_ = Line{};
		return batching_ ? 0 : EndMessage(surface);
	}

	int EndMessage(const PaneSurface& surface)
	{
		batching_ = false;
		if (message_.empty()) return 0;
		message_.back().endsMessage = true;
		if (separator_)
		{
			message_.emplace_back();
			message_.back().endsMessage = true;
		}
		separator_ = false;
		const auto previous = sequence_;
		for (auto part = message_.rbegin(); part != message_.rend(); ++part)
		{
			part->id = ++sequence_;
			retainedCells_ += part->cells.size();
			lines_.push_front(std::move(*part));
		}
		message_.clear();
		const auto budget = static_cast<std::size_t>(surface.capacity) * (surface.stride - 1);
		while (lines_.size() > static_cast<std::size_t>(surface.capacity) ||
			(lines_.size() > 1 && retainedCells_ - lines_.back().cells.size() >= budget))
		{
			retainedCells_ -= lines_.back().cells.size();
			lines_.pop_back();
		}
		std::vector<Row> rows;
		for (const auto& line : lines_)
		{
			if (line.id <= previous || static_cast<int>(rows.size()) >= surface.capacity) break;
			Wrap(line, columns_, rows);
		}
		const int added = (std::min)(surface.capacity, static_cast<int>(rows.size()));
		while (!visible_.empty() && (Rows() + added > surface.capacity || visible_.back().id < lines_.back().id))
			visible_.pop_back();
		head_ = (head_ + surface.capacity - added) % surface.capacity;
		for (int index = added - 1; index >= 0; --index)
		{
			Write(surface, index, rows[index]);
			visible_.push_front({rows[index].line->id, rows[index].begin});
		}
		return added;
	}
};

} }
#endif
