#ifndef PDW_FLEX_FRAGMENT_INTEGRITY_H
#define PDW_FLEX_FRAGMENT_INTEGRITY_H

#include "flex_frame_tracking.h"

namespace pdw { namespace flex {

enum class CheckResult { Unchecked, Matched, Repaired, Failed, Ambiguous };

struct FragmentCheck
{
	CheckResult result = CheckResult::Unchecked;
	int position = -1;
	long replacement = 0;
	int secondPosition = -1;
	long secondReplacement = 0;

	long Read(const long* frame, int index) const
	{
		if (position == index) return replacement;
		return secondPosition == index ? secondReplacement : frame[index];
	}
};

inline unsigned CheckContribution(unsigned word, bool header)
{
	const unsigned check = header ? word & 1023u : 0u;
	word -= check;
	return check + (word & 255u) + ((word >> 8) & 255u) + ((word >> 16) & 31u);
}

struct TripleCandidates
{
	static constexpr unsigned capacity = 32 / 3;
	unsigned words[capacity]{};
	unsigned count = 0;
};

inline TripleCandidates FindTripleCandidates(unsigned received, const unsigned (&parityMasks)[25])
{
	unsigned masks[32]{};
	unsigned syndrome = 0;
	bool oddParity = false;
	for (unsigned bit = 0; bit < 32; ++bit)
	{
		if (bit < 21) masks[bit] = parityMasks[bit];
		else if (bit < 31) masks[bit] = 1u << (30 - bit);
		if (received & (1u << bit))
		{
			syndrome ^= masks[bit];
			oddParity = !oddParity;
		}
	}
	if (!oddParity) return {};

	TripleCandidates candidates;
	for (unsigned low = 0; low < 30; ++low)
	{
		for (unsigned middle = low + 1; middle < 31; ++middle)
		{
			const unsigned required = syndrome ^ masks[low] ^ masks[middle];
			for (unsigned high = middle + 1; high < 32; ++high)
			{
				if (masks[high] != required) continue;
				const unsigned corrected = received ^ (1u << low) ^ (1u << middle) ^ (1u << high);
				if (candidates.count >= TripleCandidates::capacity) return {};
				candidates.words[candidates.count++] = (~corrected) & 0x1fffffu;
			}
		}
	}
	return candidates;
}

inline FragmentCheck CheckAlphaFragment(const long (&frame)[200], const unsigned (&damaged)[88],
	int header, int first, int last, const unsigned (&parityMasks)[25])
{
	if (header < 0 || header >= first || first > last || last >= 88) return {};
	int missing = -1, second = -1;
	unsigned sum = 0;
	for (int index = header; index <= last; index = index == header ? first : index + 1)
	{
		const auto word = static_cast<unsigned>(frame[index]);
		if (word <= 0x1fffffu) sum += CheckContribution(word, index == header);
		else if (missing < 0) missing = index;
		else if (second < 0) second = index;
		else return {CheckResult::Failed};
	}
	if (missing < 0) return {(sum & 1023u) == 1023u ? CheckResult::Matched : CheckResult::Failed};
	const auto primary = FindTripleCandidates(damaged[missing], parityMasks);
	if (!primary.count) return {CheckResult::Failed};
	TripleCandidates secondary;
	if (second >= 0) secondary = FindTripleCandidates(damaged[second], parityMasks);
	else secondary.count = 1;
	FragmentCheck match{CheckResult::Failed};
	for (unsigned left = 0; left < primary.count; ++left)
	{
		const unsigned subtotal = sum + CheckContribution(primary.words[left], missing == header);
		for (unsigned right = 0; right < secondary.count; ++right)
		{
			if (((subtotal + CheckContribution(secondary.words[right], false)) & 1023u) != 1023u) continue;
			if (match.position >= 0) return {CheckResult::Ambiguous};
			match = {CheckResult::Repaired, missing, static_cast<long>(primary.words[left]),
				second, static_cast<long>(secondary.words[right])};
		}
	}
	return match;
}

inline long RecoverAlphaBlock(const long (&frame)[200], const unsigned (&damaged)[88],
	const unsigned (&parityMasks)[25], int alphaType)
{
	if (frame[0] <= 0x3fffffL) return -1;
	const auto candidates = FindTripleCandidates(damaged[0], parityMasks);
	long block = -1;
	for (unsigned index = 0; index < candidates.count; ++index)
	{
		const long candidate = static_cast<long>(candidates.words[index]);
		if (!ValidControlWord(candidate)) continue;
		if (block >= 0) return -1;
		block = candidate;
	}
	if (block < 0) return -1;
	const int addressStart = ((block >> 8) & 3) + 1;
	const int vectorStart = (block >> 10) & 63;
	const int bodyStart = 2 * vectorStart - addressStart;
	if (vectorStart <= addressStart || bodyStart > 86) return -1;
	for (int index = 1; index < addressStart; ++index)
		if (!ValidControlWord(frame[index])) return -1;
	for (int index = addressStart; index < vectorStart; ++index)
	{
		if (frame[index] < 0x8001L || frame[index] > 0x1e0000L) return -1;
		const long vector = frame[vectorStart + index - addressStart];
		if (!ValidControlWord(vector) || ((vector >> 4) & 7) != alphaType) return -1;
		const int header = (vector >> 7) & 127;
		const int length = (vector >> 14) & 127;
		if (header < bodyStart || length < 2 || header + length > 88) return -1;
		const auto check = CheckAlphaFragment(frame, damaged, header, header + 1, header + length - 1, parityMasks);
		if (check.result != CheckResult::Matched) return -1;
	}
	return block;
}

} }
#endif
