#ifndef PDW_FLEX_FRAGMENT_INTEGRITY_H
#define PDW_FLEX_FRAGMENT_INTEGRITY_H

namespace pdw { namespace flex {

enum class CheckResult { Unchecked, Matched, Repaired, Failed, Ambiguous };

struct FragmentCheck
{
	CheckResult result = CheckResult::Unchecked;
	int position = -1;
	long replacement = 0;

	long Read(const long* frame, int index) const
	{
		return position == index ? replacement : frame[index];
	}
};

inline unsigned CheckContribution(unsigned word, bool header)
{
	const unsigned check = header ? word & 1023u : 0u;
	word -= check;
	return check + (word & 255u) + ((word >> 8) & 255u) + ((word >> 16) & 31u);
}

inline FragmentCheck CheckAlphaFragment(const long (&frame)[200], const unsigned (&damaged)[88],
	int header, int first, int last, const unsigned (&parityMasks)[25])
{
	if (header < 0 || header >= first || first > last || last >= 88) return {};
	int missing = -1;
	unsigned sum = 0;
	for (int index = header; index <= last; index = index == header ? first : index + 1)
	{
		const auto word = static_cast<unsigned>(frame[index]);
		if (word <= 0x1fffffu) sum += CheckContribution(word, index == header);
		else if (missing < 0) missing = index;
		else return {CheckResult::Failed};
	}
	if (missing < 0) return {(sum & 1023u) == 1023u ? CheckResult::Matched : CheckResult::Failed};

	const unsigned received = damaged[missing];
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
	if (!oddParity) return {CheckResult::Failed};

	FragmentCheck match{CheckResult::Failed};
	for (unsigned low = 0; low < 30; ++low)
	{
		for (unsigned middle = low + 1; middle < 31; ++middle)
		{
			const unsigned required = syndrome ^ masks[low] ^ masks[middle];
			for (unsigned high = middle + 1; high < 32; ++high)
			{
				if (masks[high] != required) continue;
				const unsigned corrected = received ^ (1u << low) ^ (1u << middle) ^ (1u << high);
				const unsigned candidate = (~corrected) & 0x1fffffu;
				if (((sum + CheckContribution(candidate, missing == header)) & 1023u) != 1023u) continue;
				if (match.position >= 0) return {CheckResult::Ambiguous};
				match = {CheckResult::Repaired, missing, static_cast<long>(candidate)};
			}
		}
	}
	return match;
}

} }
#endif
