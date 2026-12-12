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
	std::atomic<unsigned long> weakSync{0}, recoveredBurst{0}, recoveredBlocks{0};
	std::atomic<unsigned long> kMatched{0}, kRepaired{0}, kFailed{0};
	std::atomic<unsigned long> badBlocks{0}, badVectors{0}, badAddresses{0}, badHeaders{0};
	std::atomic<unsigned long> starts{0}, continuations{0}, completed{0}, conflicts{0}, duplicates{0};
	std::atomic<unsigned long> pending{0}, pendingText{0};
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
		elapsed_ = recovered ? infoDelay : 0;
		countdown_ = 0;
		confirmed_ = false;
		verifiedInfo_ = false;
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

	bool VerifyNext(const unsigned short (&words)[4], const unsigned int* parityMasks, char* output, bool& inverted)
	{
		if (countdown_ != 1) return false;
		countdown_ = 0;
		if (!adjacent_)
		{
			unsigned int difference = words[1] ^ (inverted_ ? 0xa6c6u : 0x5939u);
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
		const int number = static_cast<int>(((info >> 4) & 15u) * 128u + ((info >> 8) & 127u));
		if (parity || check != ((raw >> 1) & 1023u) || number >= 15 * 128 || !ValidControlWord(info)) return false;
		if (adjacent_ && number != expected_) return false;
		inverted = inverted_;
		for (unsigned int index = 0; index < 32; ++index)
			output[index] = static_cast<char>((raw >> (31 - index)) & 1u);
		if (adjacent_) ++Reception().recoveredSync;
		else ++Reception().recoveredBurst;
		return true;
	}

private:
	static constexpr int frameSymbols = 3000;
	static constexpr int infoDelay = 48;
	int expected_ = -1, elapsed_ = 0, countdown_ = 0, syncErrors_ = 0;
	bool confirmed_ = false, adjacent_ = false, inverted_ = false, verifiedInfo_ = false;
};

} }
#endif
