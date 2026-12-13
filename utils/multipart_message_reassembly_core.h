#ifndef PDW_MULTIPART_MESSAGE_REASSEMBLY_CORE_H
#define PDW_MULTIPART_MESSAGE_REASSEMBLY_CORE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pdw
{
namespace multipart
{

enum MultipartStatus
{
	MULTIPART_NOT_RECOGNIZED = 0,
	MULTIPART_BUFFERED,
	MULTIPART_ASSEMBLED,
	MULTIPART_DUPLICATE,
	MULTIPART_CONFLICT,
	MULTIPART_CAPACITY_REACHED,
	MULTIPART_INVALID
};

struct MultipartObservation
{
	std::string address;
	std::string protocol;
	std::string messageType;
	std::string displayTime;
	std::string displayDate;
	std::string displayBitrate;
	std::uint64_t observedAtMs;
	const unsigned char* text;
	const std::uint8_t* colors;
	std::size_t length;
	std::vector<std::uint64_t> deliveries;

	MultipartObservation();
};

enum class FlushCause { None, Timeout, Conflict, Reset, DisplayJoin };

struct MultipartResult
{
	MultipartStatus status;
	FlushCause cause = FlushCause::None;
	bool assembled;
	bool truncated;
	bool isPartialFlush;
	bool displayOnly = false;
	unsigned int partNumber;
	unsigned int totalParts;
	std::string address;
	std::string protocol;
	std::string messageType;
	std::string displayTime;
	std::string displayDate;
	std::string displayBitrate;
	std::string text;
	std::vector<std::uint8_t> colors;
	std::vector<MultipartResult> evicted;
	std::uint64_t delivery = 0;
	std::vector<std::uint64_t> replaced;

	MultipartResult();
};

// Buffered parts and duplicates are held while waiting for completion; any
// incomplete chain is flushed with its original marker text on expiry, conflict,
// or reset so received pages are neither split prematurely nor lost.
bool ShouldHoldOriginalPart(MultipartStatus status);

class MultipartReassembler
{
public:
	explicit MultipartReassembler(
		std::size_t maximumSlots = 64,
		std::uint64_t timeoutMs = 600000,
		std::size_t maximumBytes = 5119,
		unsigned int maximumParts = 32,
		std::size_t maximumCompletedChains = 256,
		std::uint64_t completionTimeoutMs = 0,
		std::uint64_t flexWindowMs = 0);
	static MultipartReassembler ForPaging(std::size_t maximumBytes);

	MultipartResult Observe(const MultipartObservation& observation);
	std::vector<MultipartResult> DrainExpired(std::uint64_t nowMs);
	std::vector<MultipartResult> DrainAll();
	void Reset();
	std::size_t ActiveCount() const;

private:
	struct Part
	{
		bool present;
		unsigned int partNumber;
		unsigned int totalParts;
		std::string text;
		std::vector<std::uint8_t> colors;
		std::string rawText;
		std::vector<std::uint8_t> rawColors;
		std::vector<std::uint64_t> deliveries;
		std::string address;
		std::string protocol;
		std::string messageType;
		std::string displayTime;
		std::string displayDate;
		std::string displayBitrate;

		Part();
	};

	struct Slot
	{
		bool active;
		std::string address;
		std::string protocol;
		std::string protocolKey;
		std::string messageType;
		unsigned int totalParts;
		std::uint64_t observedAtMs;
		std::vector<Part> parts;

		Slot();
	};

	struct Completion
	{
		std::string address;
		std::string protocolKey;
		std::string messageType;
		unsigned int totalParts;
		std::uint64_t observedAtMs;
		std::vector<std::string> partTexts;

		Completion();
	};
	struct Released
	{
		std::uint64_t delivery, releasedAt;
		std::string address, protocolKey, messageType, text;
		unsigned int number, total;
	};

	void ExpireInto(std::uint64_t nowMs, std::vector<MultipartResult>& flushed);
	void FlushSlotInto(std::size_t index, std::vector<MultipartResult>& flushed, FlushCause cause);
	std::size_t Find(const MultipartObservation& observation,
		unsigned int totalParts) const;
	bool MatchesRecentCompletion(const MultipartObservation& observation,
		unsigned int partNumber, unsigned int totalParts,
		const std::string& preparedText) const;
	void RememberCompletion(const Slot& slot);
	std::size_t FindFree() const;
	void Clear(std::size_t index);
	MultipartResult Complete(std::size_t index);

	std::vector<Slot> slots_;
	std::vector<Completion> completions_;
	std::vector<Released> released_;
	std::uint64_t nextDelivery_ = 1;
	std::size_t maximumCompletedChains_;
	std::uint64_t timeoutMs_;
	std::uint64_t completionTimeoutMs_;
	std::uint64_t flexWindowMs_;
	std::size_t maximumBytes_;
	unsigned int maximumParts_;
};

} // namespace multipart
} // namespace pdw

#endif
