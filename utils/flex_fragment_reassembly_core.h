#ifndef PDW_FLEX_FRAGMENT_REASSEMBLY_CORE_H
#define PDW_FLEX_FRAGMENT_REASSEMBLY_CORE_H

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pdw
{
namespace flex
{

constexpr std::uint64_t FragmentWindowMs = 240000;
constexpr std::uint64_t DamagedHeaderWindowMs = 12000;

enum FragmentStatus
{
	FRAGMENT_INVALID = 0,
	FRAGMENT_STANDALONE,
	FRAGMENT_BUFFERED_START,
	FRAGMENT_BUFFERED_CONTINUATION,
	FRAGMENT_BUFFERED_OUT_OF_ORDER,
	FRAGMENT_ASSEMBLED,
	FRAGMENT_DUPLICATE,
	FRAGMENT_CONFLICT,
	FRAGMENT_ORPHAN,
	FRAGMENT_SEQUENCE_ERROR,
	FRAGMENT_CAPACITY_REACHED
};

struct PairEvidence
{
	int frame = -1;
	int check = -1;
	int signature = -1;
	unsigned long discontinuities = 0;
	bool verifiedThreeFrameRun = false;
};

struct FragmentObservation
{
	std::uint32_t address;
	unsigned int messageNumber;
	unsigned int messageType;
	unsigned int fragmentNumber;
	bool continuation;
	std::uint64_t observedAtMs;
	std::string displayAddress;
	std::string displayTime;
	std::string displayDate;
	std::string displayMode;
	std::string displayMessageType;
	std::string displayBitrate;
	const unsigned char* text;
	const std::uint8_t* colors;
	std::size_t length;
	int alphaSum = -1;
	PairEvidence evidence;
	std::uint64_t delivery = 0;

	FragmentObservation();
};

enum class ReleaseCause { Other, Expired, Gap, Reset };

struct FragmentResult
{
	FragmentStatus status;
	ReleaseCause release = ReleaseCause::Other;
	bool assembled;
	bool truncated;
	bool heldInBuffer;
	bool isPartialFlush;
	bool unmatchedContinuation;
	bool changedStart = false;
	bool rechecked = false;
	std::uint64_t repeatOf = 0;
	unsigned int fragmentNumber = 3;
	std::string displayAddress;
	std::string displayTime;
	std::string displayDate;
	std::string displayMode;
	std::string displayMessageType;
	std::string displayBitrate;
	std::string text;
	std::vector<std::uint8_t> colors;
	std::vector<FragmentResult> evicted;
	std::vector<std::uint64_t> deliveries;

	FragmentResult();
};

// When reassembly is enabled, buffered parts, duplicates, and completed chains
// hold the raw fragment so only one assembled message is emitted on completion,
// while incomplete chains are flushed losslessly on expiry, conflict, or reset.
bool ShouldHoldOriginalFragment(FragmentStatus status);

class FragmentReassembler
{
public:
	explicit FragmentReassembler(
		std::size_t maximumSlots = 16,
		std::uint64_t timeoutMs = FragmentWindowMs,
		std::size_t maximumBytes = 5119,
		std::size_t maximumCompletedIdentities = 256,
		std::uint64_t completionTimeoutMs = 0);

	FragmentResult Observe(const FragmentObservation& observation);
	FragmentResult ObserveDamagedHeaderCandidate(const FragmentObservation& observation,
		std::uint64_t holdWindowMs = DamagedHeaderWindowMs);
	bool FindSingleActiveChainForAddress(std::uint32_t address,
		unsigned int messageType, std::uint64_t nowMs,
		unsigned int& outMessageNumber, unsigned int& outNextFragment) const;
	std::vector<FragmentResult> DrainExpired(std::uint64_t nowMs);
	std::vector<FragmentResult> DrainAll();
	void Reset();
	std::size_t ActiveCount() const;
	bool HasPending(std::uint32_t address) const;
	int VerifiedPrefix(std::uint32_t address, unsigned int messageNumber, unsigned int messageType,
		unsigned int next, std::uint64_t nowMs) const;

private:
	struct Slot
	{
		bool active;
		bool tentativeDamagedStart;
		std::uint64_t customTimeoutMs;
		struct Part
		{
			bool present;
			int alphaSum = -1;
			PairEvidence evidence;
			std::uint64_t delivery = 0;
			unsigned int fragmentNumber;
			bool continuation;
			std::uint64_t observedAtMs;
			std::string displayAddress;
			std::string displayTime;
			std::string displayDate;
			std::string displayMode;
			std::string displayMessageType;
			std::string displayBitrate;
			std::string text;
			std::vector<std::uint8_t> colors;

			Part();
		};

		std::uint32_t address;
		unsigned int messageNumber;
		unsigned int messageType;
		std::uint64_t observedAtMs;
		bool hasStart;
		int alphaSum = -1;
		unsigned int nextExpectedFragment;
		bool truncated;
		std::string displayAddress;
		std::string displayTime;
		std::string displayDate;
		std::string displayMode;
		std::string displayMessageType;
		std::string displayBitrate;
		std::string text;
		std::vector<std::uint8_t> colors;
		Part start;
		Part accepted[3];
		Part pending[3];
		Part wrappedEnd;
		std::vector<std::uint64_t> deliveries;

		Slot();
	};
	struct Completion
	{
		std::uint32_t address;
		unsigned int messageNumber;
		unsigned int messageType;
		std::uint64_t observedAtMs;
		int startCheck = -1;
		int endCheck = -1;
		int signature = -1;
		int prefixSum = -1;

		Completion();
	};
	struct Recheck
	{
		std::uint32_t address;
		unsigned int messageNumber;
		unsigned int messageType;
		Slot::Part start;
		std::bitset<1024> previousEndChecks;
	};

	void ExpireInto(std::uint64_t nowMs, std::vector<FragmentResult>& flushed);
	void FlushSlotInto(std::size_t index, std::vector<FragmentResult>& flushed, ReleaseCause cause = ReleaseCause::Other);
	std::size_t Find(std::uint32_t address, unsigned int messageNumber,
		unsigned int messageType) const;
	std::size_t FindTentativeStartForAddress(std::uint32_t address,
		unsigned int messageType) const;
	std::size_t FindFree() const;
	void Clear(std::size_t index);
	void Append(Slot& slot, const Slot::Part& part);
	static Slot::Part MakePart(const FragmentObservation& observation);
	static FragmentResult MakePartFlushResult(const Slot::Part& part);
	static bool Matches(const Slot::Part& part,
		const FragmentObservation& observation);
	static std::uint64_t SameDelivery(const Slot::Part& part, const FragmentObservation& observation);
	static bool HasPendingParts(const Slot& slot);
	static bool WasAccepted(const Slot& slot,
		const FragmentObservation& observation);
	void BeginSlot(Slot& slot, const FragmentObservation& observation, const Slot::Part& start);
	bool CheckCompletion(const FragmentObservation& observation, FragmentResult& result);
	static bool VerifiedPair(const Slot::Part& start, const Slot::Part& end, bool earlierCompletion);
	static bool SuspectWrappedEnd(const Slot& slot, const FragmentObservation& observation);
	bool ConsistentCycle(const Slot& slot) const;
	FragmentResult ObserveCycle(std::size_t slotIndex, const FragmentObservation& observation);
	bool RememberCompletion(const Slot& slot);
	FragmentResult AcceptAndDrain(std::size_t slotIndex,
		const FragmentObservation& observation);
	FragmentResult Complete(std::size_t slotIndex);

	std::vector<Slot> slots_;
	std::vector<Completion> completions_;
	std::vector<Recheck> rechecks_;
	bool completionQuarantineSaturated_;
	std::size_t maximumCompletedIdentities_;
	std::uint64_t timeoutMs_;
	std::uint64_t completionTimeoutMs_;
	std::size_t maximumBytes_;
};

} // namespace flex
} // namespace pdw

#endif
