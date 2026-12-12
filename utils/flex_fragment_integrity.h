#ifndef PDW_FLEX_FRAGMENT_INTEGRITY_H
#define PDW_FLEX_FRAGMENT_INTEGRITY_H

#include "flex_frame_tracking.h"

namespace pdw { namespace flex {

enum class CheckResult { Unchecked, Matched, Repaired, RepairedFour, Failed, Ambiguous };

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

struct ReceivedPattern
{
	unsigned masks[32]{};
	unsigned syndrome = 0;
	bool oddParity = false;

	ReceivedPattern(unsigned received, const unsigned (&parityMasks)[25])
	{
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
	}

	bool IndexLaterBits(unsigned char (&positions)[1024]) const
	{
		if (masks[0] >= 1024) return false;
		for (unsigned bit = 1; bit < 32; ++bit)
		{
			const unsigned mask = masks[bit];
			if (mask >= 1024 || mask == masks[0] || positions[mask]) return false;
			positions[mask] = static_cast<unsigned char>(bit);
		}
		return true;
	}
};

inline TripleCandidates FindTripleCandidates(unsigned received, const unsigned (&parityMasks)[25])
{
	const ReceivedPattern pattern(received, parityMasks);
	if (!pattern.oddParity) return {};
	unsigned char positions[1024]{};
	if (!pattern.IndexLaterBits(positions)) return {};

	TripleCandidates candidates;
	for (unsigned low = 0; low < 30; ++low)
	{
		for (unsigned middle = low + 1; middle < 31; ++middle)
		{
			const unsigned required = pattern.syndrome ^ pattern.masks[low] ^ pattern.masks[middle];
			const unsigned high = positions[required];
			if (high <= middle) continue;
			const unsigned corrected = received ^ (1u << low) ^ (1u << middle) ^ (1u << high);
			if (candidates.count >= TripleCandidates::capacity) return {};
			candidates.words[candidates.count++] = (~corrected) & 0x1fffffu;
		}
	}
	return candidates;
}

inline int AlphaWordSum(unsigned word, bool signature, bool finalWord)
{
	if (word > 0x1fffffu) return -1;
	unsigned sum = 0;
	bool padding = false;
	for (unsigned shift = 0; shift <= 14; shift += 7)
	{
		const unsigned character = (word >> shift) & 127u;
		if (signature && !shift)
		{
			if (!character) return -1;
		}
		else if (finalWord && (character == 0 || character == 3))
		{
			padding = true;
			continue;
		}
		else if (padding || character < 32 || character > 126) return -1;
		sum += character;
	}
	return static_cast<int>(sum & 127u);
}

inline int AlphaSum(const long (&frame)[200], int first, int last, bool initial, int skip = -1, int skipSecond = -1)
{
	if (first < 0 || first > last || last >= 88) return -1;
	int sum = 0;
	for (int index = first; index <= last; ++index)
	{
		if (index == skip || index == skipSecond) continue;
		const int contribution = AlphaWordSum(static_cast<unsigned>(frame[index]), initial && index == first, index == last);
		if (contribution < 0) return -1;
		sum += contribution;
	}
	return sum & 127;
}

inline FragmentCheck CheckFourBitBody(unsigned received, const unsigned (&parityMasks)[25], int position,
	unsigned sum, int signatureTarget = -1, bool finalWord = false)
{
	const ReceivedPattern pattern(received, parityMasks);
	if (pattern.oddParity || !pattern.syndrome) return {CheckResult::Failed};
	unsigned char positions[1024]{};
	if (!pattern.IndexLaterBits(positions)) return {CheckResult::Failed};
	if (signatureTarget < 0)
		for (unsigned bit = 0; bit < 31; ++bit)
			if (positions[pattern.syndrome ^ pattern.masks[bit]] > bit) return {CheckResult::Failed};
	FragmentCheck match{CheckResult::Failed};
	for (unsigned first = 0; first < 29; ++first)
	{
		for (unsigned second = first + 1; second < 30; ++second)
		{
			const unsigned required = pattern.syndrome ^ pattern.masks[first] ^ pattern.masks[second];
			for (unsigned third = second + 1; third < 31; ++third)
			{
				const unsigned fourth = positions[required ^ pattern.masks[third]];
				if (fourth <= third) continue;
				const unsigned corrected = received ^ (1u << first) ^ (1u << second) ^ (1u << third) ^ (1u << fourth);
				const unsigned body = (~corrected) & 0x1fffffu;
				if (((sum + CheckContribution(body, false)) & 1023u) != 1023u) continue;
				if (signatureTarget >= 0 && AlphaWordSum(body, false, finalWord) != signatureTarget) continue;
				if (match.position >= 0) return {CheckResult::Ambiguous};
				match = {CheckResult::RepairedFour, position, static_cast<long>(body)};
			}
		}
	}
	return match;
}

inline FragmentCheck MatchTriples(const TripleCandidates& primary, const TripleCandidates& secondary,
	unsigned sum, bool header, int position, int second, int signatureTarget = -1, bool includesEnding = false)
{
	FragmentCheck match{CheckResult::Failed};
	for (unsigned left = 0; left < primary.count; ++left)
	{
		const unsigned subtotal = sum + CheckContribution(primary.words[left], header);
		for (unsigned right = 0; right < secondary.count; ++right)
		{
			if (((subtotal + CheckContribution(secondary.words[right], false)) & 1023u) != 1023u) continue;
			if (signatureTarget >= 0)
			{
				const int leftSum = AlphaWordSum(primary.words[left], false, includesEnding && second < 0);
				const int rightSum = second < 0 ? 0 : AlphaWordSum(secondary.words[right], false, includesEnding);
				if (leftSum < 0 || rightSum < 0 || ((leftSum + rightSum) & 127) != signatureTarget) continue;
			}
			if (match.position >= 0) return {CheckResult::Ambiguous};
			match = {CheckResult::Repaired, position, static_cast<long>(primary.words[left]),
				second, static_cast<long>(secondary.words[right])};
		}
	}
	return match;
}

inline FragmentCheck CheckSignedBody(const long (&frame)[200], const unsigned (&damaged)[88],
	int header, int first, int last, int position, int prefix, const unsigned (&parityMasks)[25], int second = -1)
{
	if (header < 0 || header >= first || first > position || position > last || last >= 88 ||
		prefix < 0 || prefix > 127 || frame[header] < 0 || frame[header] > 0x1fffffL || (frame[header] & 1024)) return {};
	const bool initial = ((frame[header] >> 11) & 3) == 3;
	if (initial && (position == first || prefix)) return {};
	if (second >= 0 && (second <= position || second > last ||
		frame[position] <= 0x3fffffL || frame[second] <= 0x3fffffL)) return {};
	const int rest = AlphaSum(frame, first, last, initial, position, second);
	if (rest < 0) return {};
	const int target = 127 - ((prefix + rest) & 127);
	const bool finalWord = position == last;
	if (AlphaWordSum(static_cast<unsigned>(frame[position]), false, finalWord) == target) return {};
	unsigned sum = CheckContribution(static_cast<unsigned>(frame[header]), true);
	for (int index = first; index <= last; ++index)
		if (index != position && index != second) sum += CheckContribution(static_cast<unsigned>(frame[index]), false);
	if (second >= 0 || (frame[position] > 0x3fffffL && ReceivedPattern(damaged[position], parityMasks).oddParity))
	{
		TripleCandidates secondary;
		if (second >= 0) secondary = FindTripleCandidates(damaged[second], parityMasks);
		else secondary.count = 1;
		return MatchTriples(FindTripleCandidates(damaged[position], parityMasks), secondary,
			sum, false, position, second, target, finalWord || second == last);
	}
	return CheckFourBitBody(damaged[position], parityMasks, position, sum, target, finalWord);
}

inline FragmentCheck CheckAlphaFragment(const long (&frame)[200], const unsigned (&damaged)[88],
	int header, int first, int last, const unsigned (&parityMasks)[25], bool allowFour = false)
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
	if (!primary.count && allowFour && missing != header && second < 0)
		return CheckFourBitBody(damaged[missing], parityMasks, missing, sum);
	if (!primary.count) return {CheckResult::Failed};
	TripleCandidates secondary;
	if (second >= 0) secondary = FindTripleCandidates(damaged[second], parityMasks);
	else secondary.count = 1;
	return MatchTriples(primary, secondary, sum, missing == header, missing, second);
}

struct AlphaDelivery
{
	FragmentCheck check;
	int alphaSum = -1;
	bool incomplete = false;
	bool suspect = false;
	bool signatureRepair = false;
	bool endingRepair = false;
	bool signatureConflict = false;

	void Record(ReceptionCounters& counts) const
	{
		if (check.result == CheckResult::Matched) ++counts.kMatched;
		else if (check.result == CheckResult::Repaired || check.result == CheckResult::RepairedFour)
		{
			++counts.kRepaired;
			if (check.result == CheckResult::RepairedFour) ++counts.kFourBit;
		}
		else if (check.result != CheckResult::Unchecked) ++counts.kFailed;
		if (suspect) ++counts.kSuspect;
		if (signatureRepair) ++counts.signatureRepairs;
		if (signatureRepair && check.secondPosition >= 0) ++counts.signaturePairs;
		if (endingRepair) ++counts.signatureEndings;
		if (signatureConflict) ++counts.signatureConflicts;
	}
};

template<class PrefixLookup>
inline AlphaDelivery InspectAlpha(const long (&frame)[200], const unsigned (&damaged)[88],
	const bool (&correctedTwice)[88], int headerIndex, int first, int last, const unsigned (&parityMasks)[25],
	bool verified, PrefixLookup prefixFor)
{
	AlphaDelivery delivery;
	if (headerIndex < 0 || headerIndex >= first || first > last || last >= 88) return delivery;
	bool corrected = correctedTwice[headerIndex];
	int candidate = -1, second = -1;
	unsigned affected = 0;
	for (int index = first; index <= last; ++index)
	{
		if (correctedTwice[index]) corrected = true;
		if (!correctedTwice[index] && frame[index] <= 0x3fffffL) continue;
		if (candidate < 0) candidate = index;
		else second = index;
		++affected;
	}
	auto& check = delivery.check;
	check = CheckAlphaFragment(frame, damaged, headerIndex, first, last, parityMasks, verified && !corrected);
	const long header = frame[headerIndex];
	const unsigned fragment = (header >> 11) & 3;
	const bool trusted = verified && !correctedTwice[headerIndex] && header >= 0 && header <= 0x1fffffL;
	if (trusted && ((header & 1024) || fragment == 0) && !corrected && check.result == CheckResult::Matched)
		delivery.alphaSum = AlphaSum(frame, first, last, fragment == 3);
	const bool pairedTie = affected == 2 && !corrected && check.result == CheckResult::Ambiguous;
	if (trusted && !(header & 1024) && (affected == 1 || pairedTie) && check.position < 0)
	{
		const int prefix = fragment == 3 ? 0 : prefixFor((header >> 13) & 63, fragment);
		const auto stronger = CheckSignedBody(frame, damaged, headerIndex, first, last, candidate, prefix, parityMasks, second);
		if (check.result == CheckResult::Matched)
			delivery.signatureConflict = stronger.position >= 0 || stronger.result == CheckResult::Ambiguous;
		else if (stronger.position >= 0)
		{
			check = stronger;
			delivery.signatureRepair = true;
			delivery.endingRepair = candidate == last || second == last;
		}
	}
	delivery.suspect = check.result == CheckResult::Failed && corrected;
	delivery.incomplete = delivery.signatureConflict || delivery.suspect || check.result == CheckResult::Ambiguous ||
		(check.result == CheckResult::Failed && affected != 0);
	return delivery;
}

inline long UniqueControlWord(unsigned received, const unsigned (&parityMasks)[25])
{
	const auto candidates = FindTripleCandidates(received, parityMasks);
	long control = -1;
	for (unsigned index = 0; index < candidates.count; ++index)
	{
		const long candidate = static_cast<long>(candidates.words[index]);
		if (!ValidControlWord(candidate)) continue;
		if (control >= 0) return -1;
		control = candidate;
	}
	return control;
}

inline bool VerifiedAlphaVector(long vector, int bodyStart, int alphaType, const long (&frame)[200],
	const unsigned (&damaged)[88], const unsigned (&parityMasks)[25], bool requireWholeMessage = false)
{
	if (!ValidControlWord(vector) || ((vector >> 4) & 7) != alphaType) return false;
	const int header = (vector >> 7) & 127;
	const int length = (vector >> 14) & 127;
	if (header < bodyStart || length < 2 || header + length > 88) return false;
	const int last = header + length - 1;
	if (CheckAlphaFragment(frame, damaged, header, header + 1, last, parityMasks).result != CheckResult::Matched) return false;
	if (!requireWholeMessage) return true;
	const bool standalone = !(frame[header] & 1024) && ((frame[header] >> 11) & 3) == 3;
	const long firstCharacter = (frame[header + 1] >> 7) & 127;
	return standalone && firstCharacter >= 32 && AlphaSum(frame, header + 1, last, true) == 127;
}

inline long RecoverSingleAlphaVector(const long (&frame)[200], const unsigned (&damaged)[88],
	const unsigned (&parityMasks)[25], int alphaType)
{
	if (!ValidControlWord(frame[0])) return -1;
	const int address = ((frame[0] >> 8) & 3) + 1;
	const int vector = (frame[0] >> 10) & 63;
	if (vector != address + 1 || frame[vector] <= 0x3fffffL ||
		frame[address] < 0x8001L || frame[address] > 0x1e0000L) return -1;
	for (int index = 1; index < address; ++index)
		if (!ValidControlWord(frame[index])) return -1;
	const long candidate = UniqueControlWord(damaged[vector], parityMasks);
	return VerifiedAlphaVector(candidate, vector + 1, alphaType, frame, damaged, parityMasks) ? candidate : -1;
}

struct AlphaBlockLayout
{
	int addressStart = 0;
	int vectorStart = 0;
	long control = -1;

	bool Valid() const { return addressStart > 0; }
	bool LayoutOnly() const { return Valid() && control < 0; }
};

inline AlphaBlockLayout ResolveAlphaLayout(const TripleCandidates& candidates)
{
	AlphaBlockLayout layout;
	unsigned checksumMatches = 0;
	if (candidates.count > TripleCandidates::capacity) return {};
	for (unsigned index = 0; index < candidates.count; ++index)
	{
		const long candidate = static_cast<long>(candidates.words[index]);
		if (!ValidControlWord(candidate)) continue;
		++checksumMatches;
		const int addressStart = ((candidate >> 8) & 3) + 1;
		const int vectorStart = (candidate >> 10) & 63;
		if (vectorStart > 0 && vectorStart < addressStart) continue;
		if (!layout.Valid()) layout = {addressStart, vectorStart, candidate};
		else if (layout.addressStart != addressStart || layout.vectorStart != vectorStart) return {};
	}
	if (checksumMatches > 1) layout.control = -1;
	return layout;
}

inline AlphaBlockLayout ResolveSingleAlphaLayout(const TripleCandidates& candidates, const long (&frame)[200])
{
	if (candidates.count > TripleCandidates::capacity) return {};
	int address = 0;
	bool single = false, competing = false;
	for (unsigned index = 0; index < candidates.count; ++index)
	{
		const long candidate = static_cast<long>(candidates.words[index]);
		if (!ValidControlWord(candidate)) continue;
		const int start = ((candidate >> 8) & 3) + 1;
		const int vector = (candidate >> 10) & 63;
		if (vector > 0 && vector < start) continue;
		if (vector <= start || (address && address != start)) return {};
		address = start;
		if (vector == address + 1)
		{
			single = true;
			continue;
		}
		const long pointer = frame[address + 1];
		if (!ValidControlWord(pointer)) return {};
		const int header = (pointer >> 7) & 127;
		const int end = header + ((pointer >> 14) & 127);
		if (vector < header || vector >= end || end > 88 || 2 * vector - address > 88) return {};
		const long rival = frame[vector];
		if (rival <= 0 || rival >= 0x1fffffL || ValidControlWord(rival)) return {};
		competing = true;
	}
	if (!single || !competing) return {};
	return {address, address + 1, -1};
}

inline AlphaBlockLayout ResolveExtraControlConflict(const TripleCandidates& candidates, const long (&frame)[200])
{
	if (candidates.count > TripleCandidates::capacity) return {};
	int address = 1;
	while (address < 4 && ValidControlWord(frame[address])) ++address;
	if (address == 4 || frame[address] < 0x8001L || frame[address] > 0x1e0000L) return {};
	bool single = false, extraControl = false;
	for (unsigned index = 0; index < candidates.count; ++index)
	{
		const long candidate = static_cast<long>(candidates.words[index]);
		if (!ValidControlWord(candidate)) continue;
		const int start = ((candidate >> 8) & 3) + 1;
		const int vector = (candidate >> 10) & 63;
		if (!vector || 2 * vector - start > 88) return {};
		if (vector < start) continue;
		if (start > address) extraControl = true;
		else if (start == address && vector == address + 1) single = true;
		else return {};
	}
	if (!single || !extraControl) return {};
	return {address, address + 1, -1};
}

inline AlphaBlockLayout RecoverAlphaBlock(const long (&frame)[200], const unsigned (&damaged)[88],
	const unsigned (&parityMasks)[25], int alphaType, bool otherWordsClean = false)
{
	if (frame[0] <= 0x3fffffL) return {};
	const auto candidates = FindTripleCandidates(damaged[0], parityMasks);
	auto layout = ResolveAlphaLayout(candidates);
	if (!layout.Valid() && otherWordsClean) layout = ResolveSingleAlphaLayout(candidates, frame);
	const bool requireWholeMessage = !layout.Valid() && otherWordsClean;
	if (requireWholeMessage) layout = ResolveExtraControlConflict(candidates, frame);
	const auto address = static_cast<unsigned>(layout.addressStart);
	const auto vectors = static_cast<unsigned>(layout.vectorStart);
	if (address < 1 || address > 4 || vectors <= address || vectors > 63) return {};
	const unsigned bodyStart = 2 * vectors - address;
	if (bodyStart > 86) return {};
	for (unsigned index = 1; index < address; ++index)
		if (!ValidControlWord(frame[index])) return {};
	for (unsigned index = address; index < vectors; ++index)
	{
		if (frame[index] < 0x8001L || frame[index] > 0x1e0000L) return {};
		const long vector = frame[vectors + index - address];
		if (!VerifiedAlphaVector(vector, bodyStart, alphaType, frame, damaged, parityMasks, requireWholeMessage)) return {};
	}
	return layout;
}

} }
#endif
