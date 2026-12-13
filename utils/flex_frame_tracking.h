#ifndef PDW_FLEX_FRAME_TRACKING_H
#define PDW_FLEX_FRAME_TRACKING_H

#include <atomic>
#include <cstdint>

namespace pdw { namespace flex {

inline bool ValidControlWord(long word)
{
	if (word < 0 || word > 0x3fffffL) return false;
	int sum = (word >> 20) & 1;
	for (int shift = 0; shift < 20; shift += 4) sum += (word >> shift) & 15;
	return (sum & 15) == 15;
}

struct ReceptionCounters
{
	std::atomic<unsigned long> frames{0}, discontinuities{0}, recoveredSync{0}, badFrameInfo{0};
	std::atomic<unsigned long> weakSync{0}, recoveredBurst{0}, recoveredBlocks{0}, layoutOnlyBlocks{0}, correctedAdjacent{0};
	std::atomic<unsigned long> kMatched{0}, kRepaired{0}, kFailed{0};
	std::atomic<unsigned long> recoveredVectors{0}, kFourBit{0}, kSuspect{0};
	std::atomic<unsigned long> signatureRepairs{0}, signaturePairs{0}, signatureEndings{0}, signatureConflicts{0};
	std::atomic<unsigned long> badBlocks{0}, badVectors{0}, badAddresses{0}, badHeaders{0};
	std::atomic<unsigned long> starts{0}, continuations{0}, completed{0}, conflicts{0}, duplicates{0};
	std::atomic<unsigned long> changedStarts{0}, reuseCandidates{0}, reusedPairs{0};
	std::atomic<unsigned long> expiredPrefixes{0}, expiredTails{0}, expiredGaps{0}, resetParts{0};
	std::atomic<unsigned long> pending{0}, pendingText{0};
	std::atomic<unsigned long> joinedSuppressed{0}, joinedNewPane{0};
	std::atomic<unsigned long> textStarts{0}, textTails{0}, textCompleted{0}, textDuplicates{0};
	std::atomic<unsigned long> expiredFirst{0}, expiredLater{0}, textConflicts{0}, textResets{0}, textCapacity{0};
};

struct AlphaTotals
{
	unsigned long matched, repaired, failed, conflicts;

	explicit AlphaTotals(const ReceptionCounters& counts)
		: matched(counts.kMatched.load()), repaired(counts.kRepaired.load()),
		  failed(counts.kFailed.load()), conflicts(counts.signatureConflicts.load()) {}

	std::uint64_t Checked() const { return static_cast<std::uint64_t>(matched) + repaired + failed; }
	std::uint64_t Passed() const { return static_cast<std::uint64_t>(matched > conflicts ? matched - conflicts : 0) + repaired; }
};

inline ReceptionCounters& Reception()
{
	static ReceptionCounters counters;
	return counters;
}

class FrameContinuity
{
public:
	void Begin(bool recovered)
	{
		const int previous = confirmed_ ? VerifiedOrdinal() : -1;
		consecutiveHistory_ = previousOrdinal_ >= 0 && previous == (previousOrdinal_ + 1) % 1920;
		previousOrdinal_ = previous;
		elapsed_ = recovered ? infoDelay : 0;
		countdown_ = 0;
		confirmed_ = false;
		verifiedInfo_ = false;
		restoredLayout_ = false;
	}

	void Advance()
	{
		if (elapsed_ <= frameSymbols + infoDelay + 2) ++elapsed_;
		if (countdown_) --countdown_;
	}

	void Information(int cycle, int frame, bool verified = false)
	{
		verifiedInfo_ = false;
		if (cycle < 0 || cycle >= 15 || frame < 0 || frame >= 128)
		{
			++Reception().badFrameInfo;
			expected_ = -1;
			return;
		}
		++Reception().frames;
		verifiedInfo_ = verified;
		const int number = 128 * cycle + frame;
		if (expected_ >= 0 && number != expected_) ++Reception().discontinuities;
		expected_ = (number + 1) % (15 * 128);
	}

	bool VerifiedInfo() const { return verifiedInfo_; }
	void RestoredLayout() { restoredLayout_ = true; }
	int VerifiedOrdinal() const
	{
		return verifiedInfo_ && !restoredLayout_ && expected_ >= 0 ? (expected_ + 1919) % 1920 : -1;
	}
	bool VerifiedThreeFrameRun() const
	{
		return confirmed_ && consecutiveHistory_ && VerifiedOrdinal() == (previousOrdinal_ + 1) % 1920;
	}

	void ConfirmBlock(bool valid, bool twoLevel1600)
	{
		if (!valid) ++Reception().badBlocks;
		confirmed_ = twoLevel1600 && valid && expected_ >= 0;
	}

	bool Due() const
	{
		return confirmed_ && elapsed_ >= frameSymbols - 2 && elapsed_ <= frameSymbols + 2;
	}

	bool Consider(int errors, bool inverted)
	{
		if (errors < 3 || errors > 6 || countdown_) return false;
		++Reception().weakSync;
		adjacent_ = Due();
		inverted_ = inverted;
		countdown_ = infoDelay + 1;
		syncErrors_ = errors;
		return true;
	}

	bool VerifyNext(const unsigned short (&words)[4], const unsigned int (&parityMasks)[25],
		const unsigned int (&corrections)[1025], char* output, bool& inverted)
	{
		if (countdown_ != 1) return false;
		countdown_ = 0;
		const unsigned int extended = words[1] ^ (inverted_ ? 0xa6c6u : 0x5939u);
		if (!adjacent_)
		{
			unsigned int difference = extended;
			int errors = 0;
			while (difference) { difference &= difference - 1; ++errors; }
			if (errors > 2 || errors + syncErrors_ > 6) return false;
		}
		std::uint32_t raw = (static_cast<std::uint32_t>(words[2]) << 16) | words[3];
		if (inverted_) raw = ~raw;
		unsigned int check = 0, parity = 0, info = 0;
		for (unsigned int index = 0; index < 32; ++index)
		{
			const unsigned int bit = (raw >> (31 - index)) & 1u;
			parity ^= bit;
			if (index >= 21) continue;
			if (bit) check ^= parityMasks[index];
			else info |= 1u << index;
		}
		const unsigned syndrome = check ^ ((raw >> 1) & 1023u);
		if (syndrome || parity)
		{
			if (!adjacent_ || !verifiedInfo_ || extended || elapsed_ != frameSymbols + infoDelay) return false;
			const unsigned entry = syndrome ? corrections[syndrome] : 0;
			if (syndrome && !entry) return false;
			const unsigned errors = entry >> 12;
			const unsigned total = errors + (parity ^ (errors & 1u));
			if (total > 2 || total + static_cast<unsigned>(syncErrors_) > 6) return false;
			const unsigned first = entry & 31u, second = (entry >> 5) & 31u;
			if (entry && first < 21) info ^= 1u << first;
			if (entry && second < 21) info ^= 1u << second;
		}
		const int number = static_cast<int>(((info >> 4) & 15u) * 128u + ((info >> 8) & 127u));
		if (number >= 15 * 128 || !ValidControlWord(info)) return false;
		if (adjacent_ && number != expected_) return false;
		inverted = inverted_;
		for (unsigned int index = 0; index < 32; ++index)
			output[index] = static_cast<char>((raw >> (31 - index)) & 1u);
		if (syndrome || parity) ++Reception().correctedAdjacent;
		if (adjacent_) ++Reception().recoveredSync;
		else ++Reception().recoveredBurst;
		return true;
	}

private:
	static constexpr int frameSymbols = 3000;
	static constexpr int infoDelay = 48;
	int previousOrdinal_ = -1;
	bool consecutiveHistory_ = false;
	int expected_ = -1, elapsed_ = 0, countdown_ = 0, syncErrors_ = 0;
	bool confirmed_ = false, adjacent_ = false, inverted_ = false, verifiedInfo_ = false;
	bool restoredLayout_ = false;
};

} }
#endif
