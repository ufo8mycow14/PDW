#include "multipart_message_reassembly_core.h"
#include "flex_fragment_reassembly_core.h"

#include <algorithm>
#include <cctype>
#include <limits>

namespace pdw
{
namespace multipart
{

namespace
{
	const std::size_t kNoSlot = (std::numeric_limits<std::size_t>::max)();

	struct Marker
	{
		unsigned int part;
		unsigned int total;
		std::size_t begin;
		std::size_t end;

		Marker() : part(0), total(0), begin(0), end(0) {}
	};

	bool IsWord(unsigned char value)
	{
		return std::isalnum(value) != 0 || value == '_';
	}

	bool IsOpenBracket(unsigned char value)
	{
		return value == '[' || value == '(' || value == '{';
	}

	bool IsCloseBracket(unsigned char value)
	{
		return value == ']' || value == ')' || value == '}';
	}

	bool MatchingBrackets(unsigned char opening, unsigned char closing)
	{
		return (opening == '[' && closing == ']') || (opening == '(' && closing == ')') ||
			(opening == '{' && closing == '}');
	}

	bool EqualsAscii(const unsigned char* text, std::size_t length,
		std::size_t offset, const char* expected)
	{
		for (std::size_t index = 0; expected[index] != 0; ++index)
		{
			if (offset + index >= length) return false;
			if (std::tolower(text[offset + index]) !=
				std::tolower(static_cast<unsigned char>(expected[index]))) return false;
		}
		return true;
	}

	void SkipSpaces(const unsigned char* text, std::size_t length, std::size_t& offset)
	{
		while (offset < length && std::isspace(text[offset])) ++offset;
	}

	void SkipMarkerGap(const unsigned char* text, std::size_t length, std::size_t& offset)
	{
		// A single bit error on ASCII space (0x20) often produces '?' (<0x20) or '`'(0x60).
		while (offset < length &&
			(std::isspace(text[offset]) || text[offset] == '?' || text[offset] == '`'))
		{
			++offset;
		}
	}

	bool ReadNumber(const unsigned char* text, std::size_t length,
		std::size_t& offset, unsigned int& value)
	{
		const std::size_t start = offset;
		value = 0;
		while (offset < length && std::isdigit(text[offset]))
		{
			if (value > 999) return false;
			value = value * 10 + static_cast<unsigned int>(text[offset] - '0');
			++offset;
		}
		return offset != start;
	}

	bool MatchKeywordPrefix(const unsigned char* text, std::size_t length,
		std::size_t start, std::size_t& afterKeyword)
	{
		static const char* const kKeywords[] = { "part", "page", "msg", "pkt", "pg" };
		for (std::size_t k = 0; k < sizeof(kKeywords) / sizeof(kKeywords[0]); ++k)
		{
			const char* kw = kKeywords[k];
			std::size_t kwLen = 0;
			while (kw[kwLen] != 0) ++kwLen;
			if (start + kwLen > length) continue;
			if (!EqualsAscii(text, length, start, kw)) continue;
			std::size_t next = start + kwLen;
			if (kwLen == 2 && next < length && text[next] == '.') ++next; // "Pg."
			if (next < length && IsWord(text[next]) && !std::isdigit(text[next])) continue;
			afterKeyword = next;
			return true;
		}
		return false;
	}

	bool IsDamagedPartToken(const unsigned char* text, std::size_t tokenLen)
	{
		if (tokenLen < 3 || tokenLen > 4) return false;
		const char* targetA = tokenLen == 4 ? "part" : "prt";
		const char* targetB = tokenLen == 4 ? "page" : "pge";
		unsigned int matchA = 0;
		unsigned int matchB = 0;
		bool hasDamage = false;
		for (std::size_t index = 0; index < tokenLen; ++index)
		{
			if (std::isdigit(text[index])) return false;
			if (std::ispunct(text[index])) hasDamage = true;
			const int lower = std::tolower(text[index]);
			if (lower == targetA[index]) ++matchA;
			if (lower == targetB[index]) ++matchB;
		}
		const auto matches = (std::max)(matchA, matchB);
		return matches == tokenLen || (hasDamage && matches + 1 == tokenLen);
	}

	bool MatchOfConnector(const unsigned char* text, std::size_t length,
		std::size_t& offset, bool allowDamagedInBracket)
	{
		if (offset < length && text[offset] == '/')
		{
			++offset;
			return true;
		}
		const bool validBoundary = offset + 2 >= length || !IsWord(text[offset + 2]) ||
			std::isdigit(text[offset + 2]) ||
			(allowDamagedInBracket && offset + 3 < length &&
				!std::isdigit(text[offset + 2]) && std::isdigit(text[offset + 3]));
		if (EqualsAscii(text, length, offset, "of") && validBoundary)
		{
			offset += 2;
			return true;
		}
		if (allowDamagedInBracket && offset + 2 <= length && validBoundary)
		{
			const int c0 = std::tolower(text[offset]);
			const int c1 = std::tolower(text[offset + 1]);
			const bool nearOf = (c0 == 'o' || c1 == 'f') &&
				!std::isdigit(text[offset]) && !std::isdigit(text[offset + 1]);
			if (nearOf)
			{
				offset += 2;
				return true;
			}
		}
		return false;
	}

	bool SkipCountSuffix(const unsigned char* text, std::size_t length, std::size_t& offset)
	{
		std::size_t word = offset;
		SkipSpaces(text, length, word);
		if (word == offset || (!EqualsAscii(text, length, word, "parts") &&
			!EqualsAscii(text, length, word, "pages"))) return false;
		word += 5;
		if (word < length && IsWord(text[word])) return false;
		offset = word;
		return true;
	}

	bool ParseMarker(const unsigned char* text, std::size_t length, Marker& marker)
	{
		if (text == NULL || length == 0) return false;

		// 1. Explicit keyword markers anywhere in message: "Part 1 of 2", "Page 1/2", "(Part?1 of 2)", etc.
		for (std::size_t start = 0; start + 4 <= length; ++start)
		{
			if (start != 0 && IsWord(text[start - 1])) continue;
			std::size_t offset = 0;
			if (!MatchKeywordPrefix(text, length, start, offset)) continue;

			SkipMarkerGap(text, length, offset);
			if (offset < length && (text[offset] == '#' || text[offset] == ':'))
			{
				++offset;
				SkipMarkerGap(text, length, offset);
			}
			const unsigned char opening = offset < length && IsOpenBracket(text[offset]) ? text[offset] : 0;
			if (opening)
			{
				++offset;
				SkipSpaces(text, length, offset);
			}
			unsigned int part = 0;
			if (!ReadNumber(text, length, offset, part)) continue;
			SkipMarkerGap(text, length, offset);
			if (!MatchOfConnector(text, length, offset, false)) continue;
			SkipMarkerGap(text, length, offset);
			unsigned int total = 0;
			if (!ReadNumber(text, length, offset, total)) continue;
			SkipCountSuffix(text, length, offset);
			if (opening)
			{
				SkipSpaces(text, length, offset);
				if (offset == length || !MatchingBrackets(opening, text[offset])) return false;
				++offset;
			}
			if (offset < length && IsWord(text[offset])) continue;
			if (offset + 1 < length && text[offset] == '/' && std::isdigit(text[offset + 1])) continue;

			marker.part = part;
			marker.total = total;
			marker.begin = start;
			marker.end = offset;

			std::size_t left = start;
			while (left && std::isspace(text[left - 1])) --left;
			SkipSpaces(text, length, offset);
			if (left && IsOpenBracket(text[left - 1]) && offset < length && IsCloseBracket(text[offset]))
			{
				if (!MatchingBrackets(text[left - 1], text[offset])) return false;
				marker.begin = left - 1;
				marker.end = offset + 1;
			}
			return true;
		}

		// 2. Bit-error-damaged bracketed "(Part 1 of 2)" near message start or end
		//    (e.g. "(P)rt 1 of 2)", "(#A? 1 of 2)", "(Part `)of 2)").
		for (std::size_t openPos = 0; openPos + 8 <= length; ++openPos)
		{
			const bool nearEdge = (openPos <= 16) || (openPos + 28 >= length);
			if (!nearEdge || !IsOpenBracket(text[openPos])) continue;

			std::size_t tokStart = openPos + 1;
			SkipSpaces(text, length, tokStart);
			std::size_t tokEnd = tokStart;
			while (tokEnd < length && tokEnd - tokStart < 4 &&
				!std::isspace(text[tokEnd]) && text[tokEnd] != '?' &&
				text[tokEnd] != '`' && text[tokEnd] != '#' && !std::isdigit(text[tokEnd]))
			{
				// Allow corrupted internal ')' like "(P)rt 1 of 2)" when digits + ')' follow
				++tokEnd;
			}
			if (!IsDamagedPartToken(text + tokStart, tokEnd - tokStart)) continue;

			std::size_t offset = tokEnd;
			SkipMarkerGap(text, length, offset);
			if (offset < length && text[offset] == '#')
			{
				++offset;
				SkipMarkerGap(text, length, offset);
			}
			unsigned int part = 0;
			if (!ReadNumber(text, length, offset, part)) continue;
			while (offset < length && (std::isspace(text[offset]) || text[offset] == '?' ||
				text[offset] == '`' || text[offset] == ')'))
			{
				++offset;
			}
			if (!MatchOfConnector(text, length, offset, true)) continue;
			SkipMarkerGap(text, length, offset);
			unsigned int total = 0;
			if (!ReadNumber(text, length, offset, total))
			{
				// Allow a single corrupted non-digit separator byte after "of"
				// when a closing bracket immediately follows the total digit
				// (e.g. "(Part 1 o.a2)" from a 1-bit error on ASCII space).
				if (offset + 2 < length && !std::isdigit(text[offset]) &&
					!IsCloseBracket(text[offset]))
				{
					++offset;
					if (!ReadNumber(text, length, offset, total)) continue;
				}
				else continue;
			}
			SkipSpaces(text, length, offset);
			if (offset >= length || !IsCloseBracket(text[offset])) continue;
			if (!MatchingBrackets(text[openPos], text[offset])) return false;
			if (part == 0 || total < 2 || part > total || total > 32) continue;

			marker.part = part;
			marker.total = total;
			marker.begin = openPos;
			marker.end = offset + 1;
			return true;
		}

		// 3. Anchored bracketed "[1/2]" / "(1/2)" / "(1 of 2)" strictly at trimmed start or end,
		//    plus bit-error-damaged trailing "... 2 of 2)" where the opening "(Part" was corrupted.
		std::size_t trimBegin = 0;
		std::size_t trimEnd = length;
		while (trimBegin < trimEnd && std::isspace(text[trimBegin])) ++trimBegin;
		while (trimEnd > trimBegin && std::isspace(text[trimEnd - 1])) --trimEnd;

		if (trimEnd >= trimBegin + 8 && IsCloseBracket(text[trimEnd - 1]))
		{
			const std::size_t scanFrom = trimEnd > 14 ? trimEnd - 14 : trimBegin;
			for (std::size_t pos = scanFrom; pos + 6 < trimEnd; ++pos)
			{
				if (pos > trimBegin && std::isalnum(text[pos - 1])) continue;
				std::size_t offset = pos;
				unsigned int part = 0;
				if (!ReadNumber(text, trimEnd - 1, offset, part)) continue;
				SkipMarkerGap(text, trimEnd - 1, offset);
				if (!EqualsAscii(text, trimEnd - 1, offset, "of") ||
					(offset + 2 < trimEnd - 1 && IsWord(text[offset + 2]))) continue;
				offset += 2;
				SkipMarkerGap(text, trimEnd - 1, offset);
				unsigned int total = 0;
				if (!ReadNumber(text, trimEnd - 1, offset, total)) continue;
				SkipSpaces(text, trimEnd - 1, offset);
				if (offset != trimEnd - 1) continue;
				if (part == 0 || total < 2 || total > 9 || part > total) continue;

				// Require a damaged prefix marker (e.g. '?' or stray bracket) immediately
				// preceding the trailing " X of Y)" so normal prose never triggers this.
				std::size_t markerStart = pos;
				while (markerStart > trimBegin && std::isspace(text[markerStart - 1])) --markerStart;
				bool sawDamage = false;
				std::size_t probe = markerStart;
				for (int step = 0; step < 8 && probe > trimBegin; ++step)
				{
					const unsigned char ch = text[probe - 1];
					if (std::isspace(ch)) break;
					--probe;
					if (ch == '?' || ch == ']' || ch == '}' || ch == '`')
						sawDamage = true;
				}
				if (sawDamage)
				{
					marker.part = part;
					marker.total = total;
					marker.begin = probe;
					marker.end = trimEnd;
					return true;
				}
			}
		}

		if (trimBegin < trimEnd && std::isdigit(text[trimBegin]))
		{
			std::size_t offset = trimBegin;
			unsigned int part = 0, total = 0;
			if (ReadNumber(text, trimEnd, offset, part))
			{
				SkipSpaces(text, trimEnd, offset);
				if (MatchOfConnector(text, trimEnd, offset, false))
				{
					SkipSpaces(text, trimEnd, offset);
					if (ReadNumber(text, trimEnd, offset, total) && SkipCountSuffix(text, trimEnd, offset) &&
						offset < trimEnd && (text[offset] == ':' || text[offset] == '-' || text[offset] == '|'))
					{
						marker.begin = trimBegin;
						marker.end = offset + 1;
						marker.part = part;
						marker.total = total;
						return true;
					}
				}
			}
		}
		std::size_t trailing = trimEnd;
		if (trimEnd > trimBegin && IsCloseBracket(text[trimEnd - 1]))
			while (trailing > trimBegin && !IsOpenBracket(text[--trailing])) {}
		for (const std::size_t pos : {trimBegin, trailing})
		{
			if (pos >= trimEnd || !IsOpenBracket(text[pos])) continue;
			std::size_t offset = pos + 1;
			SkipSpaces(text, trimEnd, offset);
			unsigned int part = 0;
			if (!ReadNumber(text, trimEnd, offset, part)) continue;
			SkipSpaces(text, trimEnd, offset);
			if (!MatchOfConnector(text, trimEnd, offset, false)) continue;
			SkipSpaces(text, trimEnd, offset);
			unsigned int total = 0;
			if (!ReadNumber(text, trimEnd, offset, total)) continue;
			SkipCountSuffix(text, trimEnd, offset);
			SkipSpaces(text, trimEnd, offset);
			if (offset >= trimEnd || !MatchingBrackets(text[pos], text[offset])) continue;
			const std::size_t closeEnd = offset + 1;
			if (pos != trimBegin && closeEnd != trimEnd) continue;
			if (part == 0 || total < 2 || total > 32 || part > total) continue;

			marker.part = part;
			marker.total = total;
			marker.begin = pos;
			marker.end = closeEnd;
			return true;
		}

		return false;
	}

	bool IsSeparator(unsigned char value)
	{
		return value == ':' || value == '-' || value == '|' || value == '/';
	}

	void TrimRange(const unsigned char* text, std::size_t& begin, std::size_t& end)
	{
		while (begin < end && std::isspace(text[begin])) ++begin;
		while (end > begin && std::isspace(text[end - 1])) --end;
	}

	std::string NormalizeProtocolKey(const std::string& protocol)
	{
		// Group FLEX phase labels (FLEX-A/B/C/D and FLEX) together so multi-phase
		// FLEX transmissions reassemble cleanly while keeping other protocols isolated.
		if (protocol.size() == 4 &&
			std::toupper(static_cast<unsigned char>(protocol[0])) == 'F' &&
			std::toupper(static_cast<unsigned char>(protocol[1])) == 'L' &&
			std::toupper(static_cast<unsigned char>(protocol[2])) == 'E' &&
			std::toupper(static_cast<unsigned char>(protocol[3])) == 'X')
		{
			return "FLEX";
		}
		if (protocol.size() == 6 &&
			std::toupper(static_cast<unsigned char>(protocol[0])) == 'F' &&
			std::toupper(static_cast<unsigned char>(protocol[1])) == 'L' &&
			std::toupper(static_cast<unsigned char>(protocol[2])) == 'E' &&
			std::toupper(static_cast<unsigned char>(protocol[3])) == 'X' &&
			protocol[4] == '-')
		{
			const int phase = std::toupper(static_cast<unsigned char>(protocol[5]));
			if (phase >= 'A' && phase <= 'D') return "FLEX";
		}
		return protocol;
	}

	void PreparePart(const MultipartObservation& observation, const Marker& marker,
		std::string& preparedText, std::vector<std::uint8_t>& preparedColors)
	{
		std::size_t leftBegin = 0;
		std::size_t leftEnd = marker.begin;
		std::size_t rightBegin = marker.end;
		std::size_t rightEnd = observation.length;
		TrimRange(observation.text, leftBegin, leftEnd);
		TrimRange(observation.text, rightBegin, rightEnd);
		while (leftEnd > leftBegin && IsSeparator(observation.text[leftEnd - 1]))
		{
			--leftEnd;
			while (leftEnd > leftBegin && std::isspace(observation.text[leftEnd - 1])) --leftEnd;
		}
		while (rightBegin < rightEnd && IsSeparator(observation.text[rightBegin]))
		{
			if (observation.text[rightBegin] == '-' && rightBegin + 1 < rightEnd &&
				std::isdigit(observation.text[rightBegin + 1])) break;
			++rightBegin;
			while (rightBegin < rightEnd && std::isspace(observation.text[rightBegin])) ++rightBegin;
		}

		if (leftEnd > leftBegin)
		{
			preparedText.append(reinterpret_cast<const char*>(observation.text + leftBegin),
				leftEnd - leftBegin);
			if (observation.colors != NULL)
				preparedColors.insert(preparedColors.end(), observation.colors + leftBegin,
					observation.colors + leftEnd);
		}
		if (rightEnd > rightBegin)
		{
			if (!preparedText.empty())
			{
				preparedText.push_back(' ');
				if (observation.colors != NULL)
					preparedColors.push_back(observation.colors[rightBegin]);
			}
			preparedText.append(reinterpret_cast<const char*>(observation.text + rightBegin),
				rightEnd - rightBegin);
			if (observation.colors != NULL)
				preparedColors.insert(preparedColors.end(), observation.colors + rightBegin,
					observation.colors + rightEnd);
		}
	}
}

MultipartObservation::MultipartObservation()
	: observedAtMs(0), text(NULL), colors(NULL), length(0)
{
}

MultipartResult::MultipartResult()
	: status(MULTIPART_NOT_RECOGNIZED), assembled(false), truncated(false),
	  isPartialFlush(false), partNumber(0), totalParts(0)
{
}

bool ShouldHoldOriginalPart(MultipartStatus status)
{
	return status == MULTIPART_BUFFERED ||
		status == MULTIPART_DUPLICATE ||
		status == MULTIPART_ASSEMBLED;
}

MultipartReassembler::Part::Part()
	: present(false), partNumber(0), totalParts(0)
{
}

MultipartReassembler::Slot::Slot()
	: active(false), totalParts(0), observedAtMs(0)
{
}

MultipartReassembler::Completion::Completion()
	: totalParts(0), observedAtMs(0)
{
}

MultipartReassembler::MultipartReassembler(std::size_t maximumSlots,
	std::uint64_t timeoutMs, std::size_t maximumBytes, unsigned int maximumParts,
	std::size_t maximumCompletedChains, std::uint64_t completionTimeoutMs,
	std::uint64_t flexWindowMs)
	: slots_(maximumSlots), maximumCompletedChains_(maximumCompletedChains),
	  timeoutMs_(timeoutMs),
	  completionTimeoutMs_(completionTimeoutMs ? completionTimeoutMs : timeoutMs),
	  flexWindowMs_(flexWindowMs),
	  maximumBytes_(maximumBytes),
	  maximumParts_(maximumParts)
{
}

MultipartReassembler MultipartReassembler::ForPaging(std::size_t maximumBytes)
{
	return MultipartReassembler(128, 180000, maximumBytes, 32, 512,
		flex::FragmentWindowMs, flex::FragmentWindowMs);
}

MultipartResult MultipartReassembler::Observe(const MultipartObservation& observation)
{
	MultipartResult result;
	std::vector<MultipartResult> evicted;
	ExpireInto(observation.observedAtMs, evicted);

	Marker marker;
	if (!ParseMarker(observation.text, observation.length, marker))
	{
		result.evicted.swap(evicted);
		return result;
	}
	result.partNumber = marker.part;
	result.totalParts = marker.total;
	if (marker.total < 2 || marker.total > maximumParts_ || marker.part == 0 ||
		marker.part > marker.total || observation.address.empty() ||
		observation.address.find('?') != std::string::npos)
	{
		result.status = MULTIPART_INVALID;
		result.evicted.swap(evicted);
		return result;
	}

	Part incoming;
	incoming.present = true;
	incoming.partNumber = marker.part;
	incoming.totalParts = marker.total;
	incoming.address = observation.address;
	incoming.protocol = observation.protocol;
	incoming.messageType = observation.messageType;
	incoming.displayTime = observation.displayTime;
	incoming.displayDate = observation.displayDate;
	incoming.displayBitrate = observation.displayBitrate;
	incoming.deliveries = observation.deliveries;
	if (observation.length != 0 && observation.text != NULL)
	{
		incoming.rawText.assign(reinterpret_cast<const char*>(observation.text),
			observation.length);
		if (observation.colors != NULL)
			incoming.rawColors.assign(observation.colors,
				observation.colors + observation.length);
	}
	PreparePart(observation, marker, incoming.text, incoming.colors);
	if (incoming.text.empty())
	{
		result.status = MULTIPART_INVALID;
		result.evicted.swap(evicted);
		return result;
	}

	if (MatchesRecentCompletion(observation, marker.part, marker.total, incoming.text))
	{
		result.status = MULTIPART_DUPLICATE;
		result.evicted.swap(evicted);
		return result;
	}
	std::size_t slotIndex = Find(observation, marker.total);
	if (slotIndex == kNoSlot)
	{
		slotIndex = FindFree();
		if (slotIndex == kNoSlot)
		{
			result.status = MULTIPART_CAPACITY_REACHED;
			result.evicted.swap(evicted);
			return result;
		}
		Slot& slot = slots_[slotIndex];
		slot.active = true;
		slot.address = observation.address;
		slot.protocol = observation.protocol;
		slot.protocolKey = NormalizeProtocolKey(observation.protocol);
		slot.messageType = observation.messageType;
		slot.totalParts = marker.total;
		slot.observedAtMs = observation.observedAtMs;
		slot.parts.assign(marker.total, Part());
	}

	Slot& slot = slots_[slotIndex];
	Part& existing = slot.parts[marker.part - 1];
	if (existing.present)
	{
		if (existing.text == incoming.text)
		{
			result.status = MULTIPART_DUPLICATE;
			result.evicted.swap(evicted);
			return result;
		}
		if (marker.part != 1)
		{
			FlushSlotInto(slotIndex, evicted, FlushCause::Conflict);
			result.status = MULTIPART_CONFLICT;
			result.evicted.swap(evicted);
			return result;
		}
		// A different Part 1 replaces an incomplete chain; flush prior buffered
		// part(s) first so the earlier incomplete message is never lost.
		FlushSlotInto(slotIndex, evicted, FlushCause::Conflict);
		Slot& replacement = slots_[slotIndex];
		replacement.active = true;
		replacement.address = observation.address;
		replacement.protocol = observation.protocol;
		replacement.protocolKey = NormalizeProtocolKey(observation.protocol);
		replacement.messageType = observation.messageType;
		replacement.totalParts = marker.total;
		replacement.observedAtMs = observation.observedAtMs;
		replacement.parts.assign(marker.total, Part());
		replacement.parts[0] = incoming;
		result.status = MULTIPART_BUFFERED;
		result.evicted.swap(evicted);
		return result;
	}

	existing = incoming;
	slot.observedAtMs = observation.observedAtMs;
	for (std::size_t index = 0; index < slot.parts.size(); ++index)
		if (!slot.parts[index].present)
		{
			result.status = MULTIPART_BUFFERED;
			result.evicted.swap(evicted);
			return result;
		}
	MultipartResult completed = Complete(slotIndex);
	completed.partNumber = marker.part;
	completed.evicted.insert(completed.evicted.begin(), evicted.begin(), evicted.end());
	return completed;
}

std::vector<MultipartResult> MultipartReassembler::DrainExpired(std::uint64_t nowMs)
{
	std::vector<MultipartResult> flushed;
	ExpireInto(nowMs, flushed);
	return flushed;
}

std::vector<MultipartResult> MultipartReassembler::DrainAll()
{
	released_.clear();
	std::vector<MultipartResult> flushed;
	for (std::size_t index = 0; index < slots_.size(); ++index)
	{
		if (slots_[index].active) FlushSlotInto(index, flushed, FlushCause::Reset);
	}
	return flushed;
}

void MultipartReassembler::Reset()
{
	for (std::size_t index = 0; index < slots_.size(); ++index) Clear(index);
	completions_.clear();
	released_.clear();
}

std::size_t MultipartReassembler::ActiveCount() const
{
	std::size_t active = 0;
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (slots_[index].active) ++active;
	return active;
}

void MultipartReassembler::ExpireInto(std::uint64_t nowMs,
	std::vector<MultipartResult>& flushed)
{
	released_.erase(std::remove_if(released_.begin(), released_.end(), [nowMs, this](const Released& page) {
		return nowMs < page.releasedAt || nowMs - page.releasedAt >= completionTimeoutMs_;
	}), released_.end());
	for (std::size_t index = 0; index < slots_.size(); ++index)
	{
		if (!slots_[index].active) continue;
		const Slot& slot = slots_[index];
		if (nowMs < slot.observedAtMs) continue;
		const std::uint64_t elapsed = nowMs - slot.observedAtMs;
		const bool flexDeadline = flexWindowMs_ && slot.protocolKey == "FLEX";
		if (flexDeadline ? elapsed > flexWindowMs_ : elapsed >= timeoutMs_)
		{
			FlushSlotInto(index, flushed, FlushCause::Timeout);
		}
	}
	completions_.erase(
		std::remove_if(completions_.begin(), completions_.end(),
			[nowMs, this](const Completion& completion)
			{
				return nowMs >= completion.observedAtMs &&
					nowMs - completion.observedAtMs >= completionTimeoutMs_;
			}),
		completions_.end());
}

void MultipartReassembler::FlushSlotInto(std::size_t index,
	std::vector<MultipartResult>& flushed, FlushCause cause)
{
	if (index >= slots_.size() || !slots_[index].active) return;
	Slot& slot = slots_[index];
	for (std::size_t p = 0; p < slot.parts.size(); ++p)
	{
		const Part& part = slot.parts[p];
		if (!part.present || part.rawText.empty() || !part.deliveries.empty()) continue;
		MultipartResult partial;
		partial.status = MULTIPART_BUFFERED;
		partial.assembled = false;
		partial.truncated = false;
		partial.isPartialFlush = true;
		partial.cause = cause;
		partial.partNumber = part.partNumber;
		partial.totalParts = part.totalParts;
		partial.address = part.address;
		partial.protocol = part.protocol;
		partial.messageType = part.messageType;
		partial.displayTime = part.displayTime;
		partial.displayDate = part.displayDate;
		partial.displayBitrate = part.displayBitrate;
		partial.text = part.rawText;
		partial.colors = part.rawColors;
		if (cause == FlushCause::DisplayJoin || (cause == FlushCause::Timeout && flexWindowMs_ && maximumCompletedChains_))
		{
			partial.delivery = nextDelivery_;
			nextDelivery_ += 2;
		}
		if (partial.delivery && cause == FlushCause::Timeout)
		{
			if (released_.size() >= maximumCompletedChains_) released_.erase(released_.begin());
			const auto limit = slot.protocolKey == "FLEX" ? flexWindowMs_ : timeoutMs_;
			released_.push_back({partial.delivery, slot.observedAtMs + limit, part.address, slot.protocolKey,
				part.messageType, part.text, part.partNumber, part.totalParts});
		}
		flushed.push_back(partial);
	}
	Clear(index);
}

std::size_t MultipartReassembler::Find(const MultipartObservation& observation,
	unsigned int totalParts) const
{
	const std::string protocolKey = NormalizeProtocolKey(observation.protocol);
	for (std::size_t index = 0; index < slots_.size(); ++index)
	{
		const Slot& slot = slots_[index];
		if (slot.active && slot.address == observation.address &&
			slot.protocolKey == protocolKey &&
			slot.messageType == observation.messageType &&
			slot.totalParts == totalParts) return index;
	}
	return kNoSlot;
}

bool MultipartReassembler::MatchesRecentCompletion(
	const MultipartObservation& observation, unsigned int partNumber,
	unsigned int totalParts, const std::string& preparedText) const
{
	if (partNumber == 0 || partNumber > totalParts) return false;
	const std::string protocolKey = NormalizeProtocolKey(observation.protocol);
	for (std::size_t index = 0; index < completions_.size(); ++index)
	{
		const Completion& completion = completions_[index];
		if (completion.address == observation.address &&
			completion.protocolKey == protocolKey &&
			completion.messageType == observation.messageType &&
			completion.totalParts == totalParts &&
			partNumber <= completion.partTexts.size() &&
			completion.partTexts[partNumber - 1] == preparedText)
		{
			return true;
		}
	}
	return false;
}

void MultipartReassembler::RememberCompletion(const Slot& slot)
{
	if (maximumCompletedChains_ == 0) return;
	if (completions_.size() >= maximumCompletedChains_)
	{
		completions_.erase(completions_.begin());
	}
	Completion completion;
	completion.address = slot.address;
	completion.protocolKey = slot.protocolKey;
	completion.messageType = slot.messageType;
	completion.totalParts = slot.totalParts;
	completion.observedAtMs = slot.observedAtMs;
	completion.partTexts.reserve(slot.parts.size());
	for (std::size_t index = 0; index < slot.parts.size(); ++index)
		completion.partTexts.push_back(slot.parts[index].text);
	completions_.push_back(completion);
}

std::size_t MultipartReassembler::FindFree() const
{
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (!slots_[index].active) return index;
	return kNoSlot;
}

void MultipartReassembler::Clear(std::size_t index)
{
	if (index < slots_.size()) slots_[index] = Slot();
}

MultipartResult MultipartReassembler::Complete(std::size_t index)
{
	MultipartResult result;
	if (index >= slots_.size() || !slots_[index].active)
	{
		result.status = MULTIPART_INVALID;
		return result;
	}
	const Slot& slot = slots_[index];
	result.totalParts = slot.totalParts;
	const Part& source = slot.parts[0];
	result.address = source.address;
	result.protocol = source.protocol;
	result.messageType = source.messageType;
	result.displayTime = source.displayTime;
	result.displayDate = source.displayDate;
	result.displayBitrate = source.displayBitrate;
	for (std::size_t partIndex = 0; partIndex < slot.parts.size(); ++partIndex)
	{
		const Part& part = slot.parts[partIndex];
		result.replaced.insert(result.replaced.end(), part.deliveries.begin(), part.deliveries.end());
		if (!result.text.empty() && !part.text.empty())
		{
			if (result.text.size() < maximumBytes_)
			{
				result.text.push_back(' ');
				const std::uint8_t color = !part.colors.empty() ? part.colors.front() :
					(!result.colors.empty() ? result.colors.back() : 0);
				result.colors.push_back(color);
			}
			else result.truncated = true;
		}
		const std::size_t available = result.text.size() < maximumBytes_ ?
			maximumBytes_ - result.text.size() : 0;
		const std::size_t copyLength = (std::min)(available, part.text.size());
		result.text.append(part.text.data(), copyLength);
		if (!part.colors.empty())
			result.colors.insert(result.colors.end(), part.colors.begin(),
				part.colors.begin() + (std::min)(copyLength, part.colors.size()));
		while (result.colors.size() < result.text.size())
			result.colors.push_back(result.colors.empty() ? 0 : result.colors.back());
		if (copyLength != part.text.size()) result.truncated = true;
	}
	result.displayOnly = !result.replaced.empty();
	if (!result.truncated && !result.displayOnly)
	{
		released_.erase(std::remove_if(released_.begin(), released_.end(), [&](const Released& page) {
			if (page.address != slot.address || page.protocolKey != slot.protocolKey ||
				page.messageType != slot.messageType || page.total != slot.totalParts ||
				page.text != slot.parts[page.number - 1].text) return false;
			result.replaced.push_back(page.delivery);
			return true;
		}), released_.end());
	}
	RememberCompletion(slot);
	if (result.displayOnly)
	{
		FlushSlotInto(index, result.evicted, FlushCause::DisplayJoin);
		for (const auto& page : result.evicted) result.replaced.push_back(page.delivery);
	}
	else Clear(index);
	result.status = MULTIPART_ASSEMBLED;
	result.assembled = true;
	return result;
}

} // namespace multipart
} // namespace pdw
