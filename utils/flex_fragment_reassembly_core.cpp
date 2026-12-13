#include "flex_fragment_reassembly_core.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace pdw
{
namespace flex
{

namespace
{
	const std::size_t kNoSlot = (std::numeric_limits<std::size_t>::max)();
	constexpr std::uint64_t RecheckWindowMs = 4000;
	constexpr std::uint64_t CycleWindowMs = 12000;

	bool VerifiedPart(const PairEvidence& evidence, int sum)
	{
		return evidence.frame >= 0 && evidence.frame < 1920 && evidence.check >= 0 &&
			evidence.check < 1024 && sum >= 0 && sum < 128;
	}

	int FrameDistance(const PairEvidence& start, const PairEvidence& end)
	{
		return (end.frame + 1920 - start.frame) % 1920;
	}
}

FragmentObservation::FragmentObservation()
	: address(0), messageNumber(0), messageType(0), fragmentNumber(3),
	  continuation(false), observedAtMs(0),
	  text(NULL), colors(NULL), length(0)
{
}

FragmentResult::FragmentResult()
	: status(FRAGMENT_INVALID), assembled(false), truncated(false),
	  heldInBuffer(false), isPartialFlush(false), unmatchedContinuation(false)
{
}

bool ShouldHoldOriginalFragment(FragmentStatus status)
{
	// Hold buffered parts while an active chain is assembling; incomplete slots
	// flush losslessly on expiry, conflict eviction, capacity pressure, or reset.
	return status == FRAGMENT_BUFFERED_START ||
		status == FRAGMENT_BUFFERED_CONTINUATION ||
		status == FRAGMENT_BUFFERED_OUT_OF_ORDER ||
		status == FRAGMENT_DUPLICATE ||
		status == FRAGMENT_ASSEMBLED;
}

FragmentReassembler::Slot::Part::Part()
	: present(false), fragmentNumber(3), continuation(false), observedAtMs(0)
{
}

FragmentReassembler::Slot::Slot()
	: active(false), tentativeDamagedStart(false), customTimeoutMs(0),
	  address(0), messageNumber(0), messageType(0),
	  observedAtMs(0), hasStart(false), nextExpectedFragment(0), truncated(false)
{
}

FragmentReassembler::Completion::Completion()
	: address(0), messageNumber(0), messageType(0), observedAtMs(0)
{
}

FragmentReassembler::FragmentReassembler(
	std::size_t maximumSlots,
	std::uint64_t timeoutMs,
	std::size_t maximumBytes,
	std::size_t maximumCompletedIdentities,
	std::uint64_t completionTimeoutMs)
	: slots_(maximumSlots), completionQuarantineSaturated_(false),
	  maximumCompletedIdentities_(maximumCompletedIdentities),
	  timeoutMs_(timeoutMs),
	  completionTimeoutMs_(completionTimeoutMs ? completionTimeoutMs : timeoutMs),
	  maximumBytes_(maximumBytes)
{
}

FragmentResult FragmentReassembler::Observe(const FragmentObservation& observation)
{
	FragmentResult result;
	if (observation.fragmentNumber > 3 || observation.messageNumber > 63 ||
		(observation.length != 0 && observation.text == NULL))
	{
		return result;
	}

	std::vector<FragmentResult> evicted;
	ExpireInto(observation.observedAtMs, evicted);

	// K: a complete standalone message. If a tentative damaged-header candidate
	// was waiting for a F=0 continuation on this address, flush it first in order.
	if (!observation.continuation && observation.fragmentNumber == 3)
	{
		const std::size_t tentativeIdx = FindTentativeStartForAddress(
			observation.address, observation.messageType);
		if (tentativeIdx != kNoSlot)
		{
			FlushSlotInto(tentativeIdx, evicted);
		}
		result.status = FRAGMENT_STANDALONE;
		result.evicted.swap(evicted);
		return result;
	}

	if (CheckCompletion(observation, result))
	{
		result.evicted.swap(evicted);
		return result;
	}

	if (completionQuarantineSaturated_)
	{
		result.status = FRAGMENT_CAPACITY_REACHED;
		result.evicted.swap(evicted);
		return result;
	}

	std::size_t slotIndex = Find(observation.address, observation.messageNumber,
		observation.messageType);

	// F=11,C=1 is the standard start. Message number N is the protocol's
	// fragment identity, so interleaved traffic for an address cannot collide.
	if (observation.continuation && observation.fragmentNumber == 3)
	{
		const std::size_t tentativeIdx = FindTentativeStartForAddress(
			observation.address, observation.messageType);
		if (tentativeIdx != kNoSlot && tentativeIdx != slotIndex)
		{
			FlushSlotInto(tentativeIdx, evicted);
		}
		if (slotIndex == kNoSlot) slotIndex = FindFree();
		if (slotIndex == kNoSlot)
		{
			result.status = FRAGMENT_CAPACITY_REACHED;
			result.evicted.swap(evicted);
			return result;
		}

		Slot& slot = slots_[slotIndex];
		if (slot.active && slot.hasStart)
		{
			if (Matches(slot.start, observation) && (!slot.wrappedEnd.present ||
				(slot.start.evidence.signature == observation.evidence.signature &&
				 slot.start.evidence.check == observation.evidence.check)))
			{
				result.status = FRAGMENT_DUPLICATE;
				result.repeatOf = SameDelivery(slot.start, observation);
				result.heldInBuffer = true;
				result.evicted.swap(evicted);
				return result;
			}
			FlushSlotInto(slotIndex, evicted);
			BeginSlot(slot, observation, MakePart(observation));
			result.status = FRAGMENT_CONFLICT;
			result.heldInBuffer = true;
			result.evicted.swap(evicted);
			return result;
		}

		BeginSlot(slot, observation, MakePart(observation));

		while (slot.pending[slot.nextExpectedFragment].present)
		{
			const Slot::Part pending = slot.pending[slot.nextExpectedFragment];
			slot.pending[slot.nextExpectedFragment] = Slot::Part();
			slot.accepted[pending.fragmentNumber] = pending;
			Append(slot, pending);
			slot.observedAtMs = (std::max)(slot.observedAtMs, pending.observedAtMs);
			if (!pending.continuation)
			{
				if (HasPendingParts(slot))
				{
					FlushSlotInto(slotIndex, evicted);
					result.status = FRAGMENT_CONFLICT;
					result.heldInBuffer = true;
					result.evicted.swap(evicted);
					return result;
				}
				FragmentResult completed = Complete(slotIndex);
				completed.evicted.insert(completed.evicted.begin(), evicted.begin(), evicted.end());
				return completed;
			}
			slot.nextExpectedFragment = (pending.fragmentNumber + 1) % 3;
		}
		result.status = FRAGMENT_BUFFERED_START;
		result.heldInBuffer = true;
		result.truncated = slot.truncated;
		result.evicted.swap(evicted);
		return result;
	}

	// If no exact messageNumber match exists and this is an initial continuation
	// (F=0), check whether a recent damaged-header candidate start is waiting for
	// this exact (address, messageType) and adopt its messageNumber.
	const bool exactIdentity = slotIndex != kNoSlot;
	if (slotIndex == kNoSlot && observation.fragmentNumber == 0)
	{
		const std::size_t tentativeIdx = FindTentativeStartForAddress(
			observation.address, observation.messageType);
		if (tentativeIdx != kNoSlot)
		{
			Slot& adopted = slots_[tentativeIdx];
			adopted.messageNumber = observation.messageNumber;
			adopted.tentativeDamagedStart = false;
			adopted.customTimeoutMs = 0;
			slotIndex = tentativeIdx;
		}
	}

	if (slotIndex == kNoSlot)
	{
		slotIndex = FindFree();
		if (slotIndex == kNoSlot)
		{
			result.status = FRAGMENT_CAPACITY_REACHED;
			result.evicted.swap(evicted);
			return result;
		}
		Slot& orphan = slots_[slotIndex];
		orphan.active = true;
		orphan.address = observation.address;
		orphan.messageNumber = observation.messageNumber;
		orphan.messageType = observation.messageType;
		orphan.observedAtMs = observation.observedAtMs;
		orphan.pending[observation.fragmentNumber] = MakePart(observation);
		result.status = FRAGMENT_BUFFERED_OUT_OF_ORDER;
		result.heldInBuffer = true;
		result.evicted.swap(evicted);
		return result;
	}

	Slot& slot = slots_[slotIndex];
	if (slot.wrappedEnd.present || (exactIdentity && SuspectWrappedEnd(slot, observation)))
	{
		FragmentResult cycle = ObserveCycle(slotIndex, observation);
		cycle.evicted.insert(cycle.evicted.begin(), evicted.begin(), evicted.end());
		return cycle;
	}
	if (Matches(slot.pending[observation.fragmentNumber], observation))
	{
		result.repeatOf = SameDelivery(slot.pending[observation.fragmentNumber], observation);
		result.status = FRAGMENT_DUPLICATE;
		result.heldInBuffer = true;
		result.evicted.swap(evicted);
		return result;
	}

	if (slot.pending[observation.fragmentNumber].present)
	{
		FlushSlotInto(slotIndex, evicted);
		result.status = FRAGMENT_CONFLICT;
		result.evicted.swap(evicted);
		return result;
	}

	if (slot.hasStart && observation.fragmentNumber == slot.nextExpectedFragment)
	{
		FragmentResult accepted = AcceptAndDrain(slotIndex, observation);
		accepted.evicted.insert(accepted.evicted.begin(), evicted.begin(), evicted.end());
		return accepted;
	}

	if (WasAccepted(slot, observation))
	{
		result.repeatOf = SameDelivery(slot.accepted[observation.fragmentNumber], observation);
		result.status = FRAGMENT_DUPLICATE;
		result.heldInBuffer = true;
		result.evicted.swap(evicted);
		return result;
	}

	slot.pending[observation.fragmentNumber] = MakePart(observation);
	slot.observedAtMs = (std::max)(slot.observedAtMs, observation.observedAtMs);
	result.status = FRAGMENT_BUFFERED_OUT_OF_ORDER;
	result.heldInBuffer = true;
	result.evicted.swap(evicted);
	return result;
}

FragmentResult FragmentReassembler::ObserveDamagedHeaderCandidate(
	const FragmentObservation& observation, std::uint64_t holdWindowMs)
{
	FragmentResult result;
	if (observation.length != 0 && observation.text == NULL) return result;

	std::vector<FragmentResult> evicted;
	ExpireInto(observation.observedAtMs, evicted);

	const std::size_t existingTentative = FindTentativeStartForAddress(
		observation.address, observation.messageType);
	if (existingTentative != kNoSlot)
	{
		FlushSlotInto(existingTentative, evicted);
	}

	const std::size_t slotIndex = FindFree();
	if (slotIndex == kNoSlot || completionQuarantineSaturated_)
	{
		result.status = FRAGMENT_CAPACITY_REACHED;
		result.evicted.swap(evicted);
		return result;
	}

	Slot& slot = slots_[slotIndex];
	slot.active = true;
	slot.tentativeDamagedStart = true;
	slot.customTimeoutMs = holdWindowMs ? holdWindowMs : DamagedHeaderWindowMs;
	slot.address = observation.address;
	slot.messageNumber = 0xFFFFu; // wildcard until adopted by a clean F=0 continuation
	slot.messageType = observation.messageType;
	slot.observedAtMs = observation.observedAtMs;
	slot.hasStart = true;
	slot.nextExpectedFragment = 0;
	slot.displayAddress = observation.displayAddress;
	slot.displayTime = observation.displayTime;
	slot.displayDate = observation.displayDate;
	slot.displayMode = observation.displayMode;
	slot.displayMessageType = observation.displayMessageType;
	slot.displayBitrate = observation.displayBitrate;

	FragmentObservation normalized = observation;
	normalized.fragmentNumber = 3;
	normalized.continuation = true;
	const Slot::Part start = MakePart(normalized);
	slot.start = start;
	Append(slot, start);

	result.status = FRAGMENT_BUFFERED_START;
	result.heldInBuffer = true;
	result.truncated = slot.truncated;
	result.evicted.swap(evicted);
	return result;
}

bool FragmentReassembler::FindSingleActiveChainForAddress(std::uint32_t address,
	unsigned int messageType, std::uint64_t nowMs,
	unsigned int& outMessageNumber, unsigned int& outNextFragment) const
{
	std::size_t foundIndex = kNoSlot;
	for (std::size_t index = 0; index < slots_.size(); ++index)
	{
		const Slot& slot = slots_[index];
		if (!slot.active || slot.tentativeDamagedStart || !slot.hasStart) continue;
		if (slot.address != address || slot.messageType != messageType) continue;
		if (slot.wrappedEnd.present) return false;
		const std::uint64_t limit = slot.customTimeoutMs ? slot.customTimeoutMs : timeoutMs_;
		if (nowMs >= slot.observedAtMs && nowMs - slot.observedAtMs > limit) continue;
		if (foundIndex != kNoSlot) return false; // ambiguous interleaved chains
		foundIndex = index;
	}
	if (foundIndex == kNoSlot) return false;
	const auto observed = slots_[foundIndex].observedAtMs;
	if (nowMs < observed || nowMs - observed > DamagedHeaderWindowMs) return false;
	outMessageNumber = slots_[foundIndex].messageNumber;
	outNextFragment = slots_[foundIndex].nextExpectedFragment;
	return true;
}

std::vector<FragmentResult> FragmentReassembler::DrainExpired(std::uint64_t nowMs)
{
	std::vector<FragmentResult> flushed;
	ExpireInto(nowMs, flushed);
	return flushed;
}

std::vector<FragmentResult> FragmentReassembler::DrainAll()
{
	rechecks_.clear();
	std::vector<FragmentResult> flushed;
	for (std::size_t index = 0; index < slots_.size(); ++index)
	{
		if (slots_[index].active) FlushSlotInto(index, flushed, ReleaseCause::Reset);
	}
	return flushed;
}

void FragmentReassembler::Reset()
{
	for (std::size_t index = 0; index < slots_.size(); ++index) Clear(index);
	completions_.clear();
	rechecks_.clear();
	completionQuarantineSaturated_ = false;
}

std::size_t FragmentReassembler::ActiveCount() const
{
	std::size_t active = rechecks_.size();
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (slots_[index].active) ++active;
	return active;
}

bool FragmentReassembler::HasPending(std::uint32_t address) const
{
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (slots_[index].active && slots_[index].address == address) return true;
	return false;
}

void FragmentReassembler::ExpireInto(std::uint64_t nowMs,
	std::vector<FragmentResult>& flushed)
{
	rechecks_.erase(std::remove_if(rechecks_.begin(), rechecks_.end(), [nowMs](const Recheck& candidate)
	{
		return nowMs < candidate.start.observedAtMs || nowMs - candidate.start.observedAtMs > RecheckWindowMs;
	}), rechecks_.end());
	for (std::size_t index = 0; index < slots_.size(); ++index)
	{
		const Slot& slot = slots_[index];
		if (!slot.active) continue;
		const std::uint64_t limit = slot.customTimeoutMs ? slot.customTimeoutMs : timeoutMs_;
		if (nowMs >= slot.observedAtMs && nowMs - slot.observedAtMs > limit)
		{
			FlushSlotInto(index, flushed, slot.hasStart && HasPendingParts(slot) ? ReleaseCause::Gap : ReleaseCause::Expired);
		}
	}
	completions_.erase(
		std::remove_if(completions_.begin(), completions_.end(),
			[nowMs, this](const Completion& completion)
			{
				return nowMs >= completion.observedAtMs &&
					nowMs - completion.observedAtMs > completionTimeoutMs_;
			}),
		completions_.end());
	if (completions_.size() < maximumCompletedIdentities_)
		completionQuarantineSaturated_ = false;
}

void FragmentReassembler::FlushSlotInto(std::size_t index,
	std::vector<FragmentResult>& flushed, ReleaseCause cause)
{
	if (index >= slots_.size() || !slots_[index].active) return;
	Slot& slot = slots_[index];
	if (slot.hasStart && !slot.text.empty())
	{
		FragmentResult partial;
		partial.status = slot.tentativeDamagedStart ? FRAGMENT_STANDALONE : FRAGMENT_ORPHAN;
		partial.assembled = false;
		partial.truncated = slot.truncated;
		partial.isPartialFlush = true;
		partial.release = cause;
		partial.displayAddress = slot.displayAddress;
		partial.displayTime = slot.displayTime;
		partial.displayDate = slot.displayDate;
		partial.displayMode = slot.displayMode;
		partial.displayMessageType = slot.displayMessageType;
		partial.displayBitrate = slot.displayBitrate;
		partial.text.swap(slot.text);
		partial.colors.swap(slot.colors);
		flushed.push_back(partial);
	}
	for (unsigned int f = 0; f < 3; ++f)
	{
		if (slot.pending[f].present && !slot.pending[f].text.empty())
		{
			flushed.push_back(MakePartFlushResult(slot.pending[f]));
			flushed.back().release = cause;
		}
	}
	if (slot.wrappedEnd.present)
	{
		flushed.push_back(MakePartFlushResult(slot.wrappedEnd));
		flushed.back().release = cause;
	}
	Clear(index);
}

FragmentResult FragmentReassembler::MakePartFlushResult(const Slot::Part& part)
{
	FragmentResult item;
	item.status = FRAGMENT_ORPHAN;
	item.assembled = false;
	item.truncated = false;
	item.isPartialFlush = true;
	item.unmatchedContinuation = true;
	item.displayAddress = part.displayAddress;
	item.displayTime = part.displayTime;
	item.displayDate = part.displayDate;
	item.displayMode = part.displayMode;
	item.displayMessageType = part.displayMessageType;
	item.displayBitrate = part.displayBitrate;
	item.fragmentNumber = part.fragmentNumber;
	item.text = part.text;
	item.colors = part.colors;
	return item;
}

std::size_t FragmentReassembler::Find(std::uint32_t address,
	unsigned int messageNumber, unsigned int messageType) const
{
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (slots_[index].active && !slots_[index].tentativeDamagedStart &&
			slots_[index].address == address &&
			slots_[index].messageNumber == messageNumber &&
			slots_[index].messageType == messageType) return index;
	return kNoSlot;
}

std::size_t FragmentReassembler::FindTentativeStartForAddress(
	std::uint32_t address, unsigned int messageType) const
{
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (slots_[index].active && slots_[index].tentativeDamagedStart &&
			slots_[index].address == address &&
			slots_[index].messageType == messageType) return index;
	return kNoSlot;
}

std::size_t FragmentReassembler::FindFree() const
{
	for (std::size_t index = 0; index < slots_.size(); ++index)
		if (!slots_[index].active) return index;
	return kNoSlot;
}

void FragmentReassembler::Clear(std::size_t index)
{
	if (index >= slots_.size()) return;
	slots_[index] = Slot();
}

int FragmentReassembler::VerifiedPrefix(std::uint32_t address, unsigned int messageNumber,
	unsigned int messageType, unsigned int next, std::uint64_t nowMs) const
{
	const auto index = Find(address, messageNumber, messageType);
	if (index == kNoSlot) return -1;
	const Slot& slot = slots_[index];
	if (!slot.hasStart || slot.truncated || slot.nextExpectedFragment != next || HasPendingParts(slot) ||
		nowMs < slot.observedAtMs || nowMs - slot.observedAtMs > timeoutMs_) return -1;
	return slot.alphaSum;
}

void FragmentReassembler::Append(Slot& slot, const Slot::Part& part)
{
	if (part.delivery && slot.deliveries.size() < 33) slot.deliveries.push_back(part.delivery);
	if (part.fragmentNumber == 3) slot.alphaSum = part.alphaSum;
	else if (slot.alphaSum < 0 || part.alphaSum < 0) slot.alphaSum = -1;
	else slot.alphaSum = (slot.alphaSum + part.alphaSum) & 127;
	const std::size_t remaining = slot.text.size() < maximumBytes_
		? maximumBytes_ - slot.text.size()
		: 0;
	const std::size_t appendLength = (std::min)(remaining, part.text.size());
	if (appendLength != 0)
	{
		slot.text.append(part.text.data(), appendLength);
		if (!part.colors.empty())
		{
			slot.colors.insert(slot.colors.end(), part.colors.begin(),
				part.colors.begin() + appendLength);
		}
		else
		{
			slot.colors.insert(slot.colors.end(), appendLength, 0);
		}
	}
	if (appendLength < part.text.size()) slot.truncated = true;
}

FragmentReassembler::Slot::Part FragmentReassembler::MakePart(
	const FragmentObservation& observation)
{
	Slot::Part part;
	part.present = true;
	part.alphaSum = observation.alphaSum;
	part.evidence = observation.evidence;
	part.delivery = observation.delivery;
	part.fragmentNumber = observation.fragmentNumber;
	part.continuation = observation.continuation;
	part.observedAtMs = observation.observedAtMs;
	part.displayAddress = observation.displayAddress;
	part.displayTime = observation.displayTime;
	part.displayDate = observation.displayDate;
	part.displayMode = observation.displayMode;
	part.displayMessageType = observation.displayMessageType;
	part.displayBitrate = observation.displayBitrate;
	if (observation.length != 0)
	{
		part.text.assign(reinterpret_cast<const char*>(observation.text), observation.length);
		if (observation.colors != NULL)
			part.colors.assign(observation.colors, observation.colors + observation.length);
	}
	return part;
}

bool FragmentReassembler::Matches(const Slot::Part& part,
	const FragmentObservation& observation)
{
	if (!part.present || part.fragmentNumber != observation.fragmentNumber ||
		part.continuation != observation.continuation ||
		part.text.size() != observation.length) return false;
	return observation.length == 0 ||
		std::equal(part.text.begin(), part.text.end(),
			reinterpret_cast<const char*>(observation.text));
}

std::uint64_t FragmentReassembler::SameDelivery(const Slot::Part& part, const FragmentObservation& observation)
{
	return part.delivery && observation.delivery && part.evidence.check >= 0 &&
		part.evidence.check == observation.evidence.check && part.evidence.signature == observation.evidence.signature &&
		part.alphaSum >= 0 && part.alphaSum == observation.alphaSum ? part.delivery : 0;
}

bool FragmentReassembler::HasPendingParts(const Slot& slot)
{
	return slot.pending[0].present || slot.pending[1].present ||
		slot.pending[2].present || slot.wrappedEnd.present;
}

bool FragmentReassembler::WasAccepted(const Slot& slot,
	const FragmentObservation& observation)
{
	return observation.fragmentNumber < 3 &&
		Matches(slot.accepted[observation.fragmentNumber], observation);
}

void FragmentReassembler::BeginSlot(Slot& slot, const FragmentObservation& observation, const Slot::Part& start)
{
	slot.active = true;
	slot.tentativeDamagedStart = false;
	slot.customTimeoutMs = 0;
	slot.address = observation.address;
	slot.messageNumber = observation.messageNumber;
	slot.messageType = observation.messageType;
	slot.observedAtMs = start.observedAtMs;
	slot.hasStart = true;
	slot.nextExpectedFragment = 0;
	slot.displayAddress = start.displayAddress;
	slot.displayTime = start.displayTime;
	slot.displayDate = start.displayDate;
	slot.displayMode = start.displayMode;
	slot.displayMessageType = start.displayMessageType;
	slot.displayBitrate = start.displayBitrate;
	slot.start = start;
	Append(slot, start);
}

bool FragmentReassembler::VerifiedPair(const Slot::Part& start, const Slot::Part& end, bool earlierCompletion)
{
	if (start.fragmentNumber != 3 || !start.continuation || end.fragmentNumber || end.continuation ||
		start.text.empty() || end.text.empty() || !VerifiedPart(start.evidence, start.alphaSum) ||
		!VerifiedPart(end.evidence, end.alphaSum) || end.observedAtMs < start.observedAtMs ||
		end.observedAtMs - start.observedAtMs > RecheckWindowMs || start.evidence.signature <= 0 ||
		start.evidence.signature > 127 || start.alphaSum + end.alphaSum != 127) return false;
	const int distance = FrameDistance(start.evidence, end.evidence);
	return distance == 1 || (earlierCompletion && distance == 2 && end.evidence.verifiedThreeFrameRun &&
		start.evidence.discontinuities == end.evidence.discontinuities);
}

bool FragmentReassembler::SuspectWrappedEnd(const Slot& slot, const FragmentObservation& observation)
{
	const auto& start = slot.start;
	if (observation.continuation || observation.fragmentNumber || !slot.hasStart ||
		slot.truncated || slot.accepted[0].present || start.text.empty() || !observation.length ||
		!VerifiedPart(start.evidence, start.alphaSum) || !VerifiedPart(observation.evidence, observation.alphaSum) ||
		start.evidence.signature <= 0 || start.evidence.signature > 127 ||
		start.evidence.discontinuities == observation.evidence.discontinuities ||
		start.alphaSum + observation.alphaSum == 127 || observation.observedAtMs < start.observedAtMs ||
		observation.observedAtMs - start.observedAtMs > CycleWindowMs) return false;
	const int distance = FrameDistance(start.evidence, observation.evidence);
	return distance >= 4 && distance < 7;
}

bool FragmentReassembler::ConsistentCycle(const Slot& slot) const
{
	const auto& start = slot.start;
	const auto& end = slot.wrappedEnd;
	const int last = FrameDistance(start.evidence, end.evidence);
	if (last < 4 || last >= 7) return false;
	unsigned frames = 1u | (1u << last);
	std::size_t remaining = maximumBytes_ - slot.text.size();
	if (end.text.size() > remaining) return false;
	remaining -= end.text.size();
	int sum = start.alphaSum + end.alphaSum;
	bool complete = true;
	for (const auto& part : slot.pending)
	{
		if (!part.present)
		{
			complete = false;
			continue;
		}
		if (!part.continuation || part.text.empty() || part.text.size() > remaining ||
			!VerifiedPart(part.evidence, part.alphaSum) || part.observedAtMs < start.observedAtMs) return false;
		const int distance = FrameDistance(start.evidence, part.evidence);
		if (distance > last + 4 || (frames & (1u << distance)) ||
			(distance < last && part.observedAtMs > end.observedAtMs) ||
			(distance > last && (part.observedAtMs < end.observedAtMs ||
				part.evidence.discontinuities != end.evidence.discontinuities))) return false;
		frames |= 1u << distance;
		remaining -= part.text.size();
		sum += part.alphaSum;
	}
	return !complete || (sum & 127) == 127;
}

FragmentResult FragmentReassembler::ObserveCycle(std::size_t slotIndex, const FragmentObservation& observation)
{
	Slot& slot = slots_[slotIndex];
	FragmentResult result;
	auto& destination = observation.continuation ? slot.pending[observation.fragmentNumber] : slot.wrappedEnd;
	if (destination.present)
	{
		if (Matches(destination, observation) && destination.evidence.check == observation.evidence.check)
		{
			result.repeatOf = SameDelivery(destination, observation);
			result.heldInBuffer = true;
			result.status = FRAGMENT_DUPLICATE;
			return result;
		}
		FlushSlotInto(slotIndex, result.evicted);
		result.status = FRAGMENT_CONFLICT;
		return result;
	}
	destination = MakePart(observation);
	result.heldInBuffer = true;
	if (!observation.continuation)
	{
		slot.observedAtMs = observation.observedAtMs;
		slot.customTimeoutMs = (std::min)(timeoutMs_, CycleWindowMs);
	}
	if (observation.observedAtMs < slot.observedAtMs || !ConsistentCycle(slot))
	{
		FlushSlotInto(slotIndex, result.evicted);
		result.status = FRAGMENT_CONFLICT;
		return result;
	}
	if (!slot.pending[0].present || !slot.pending[1].present || !slot.pending[2].present)
	{
		result.status = FRAGMENT_BUFFERED_OUT_OF_ORDER;
		return result;
	}
	for (auto& part : slot.pending)
	{
		Append(slot, part);
		slot.accepted[part.fragmentNumber] = std::move(part);
		part = Slot::Part();
	}
	Append(slot, slot.wrappedEnd);
	slot.wrappedEnd = Slot::Part();
	slot.observedAtMs = observation.observedAtMs;
	return Complete(slotIndex);
}

bool FragmentReassembler::CheckCompletion(const FragmentObservation& observation, FragmentResult& result)
{
	const bool initial = observation.fragmentNumber == 3 && observation.continuation;
	const bool ending = observation.fragmentNumber == 0 && !observation.continuation;
	const auto& evidence = observation.evidence;
	const auto pending = std::find_if(rechecks_.begin(), rechecks_.end(), [&](const Recheck& candidate)
	{
		return candidate.address == observation.address && candidate.messageNumber == observation.messageNumber &&
			candidate.messageType == observation.messageType;
	});
	if (pending != rechecks_.end() && initial && Matches(pending->start, observation) &&
		pending->start.alphaSum == observation.alphaSum && pending->start.evidence.frame == evidence.frame &&
		pending->start.evidence.check == evidence.check && pending->start.evidence.signature == evidence.signature)
	{
		result.repeatOf = SameDelivery(pending->start, observation);
		result.status = FRAGMENT_DUPLICATE;
		result.heldInBuffer = true;
		return true;
	}
	bool eligible = VerifiedPart(evidence, observation.alphaSum) &&
		observation.length && observation.length <= maximumBytes_ && completions_.size() < maximumCompletedIdentities_;
	if (pending != rechecks_.end() && ending)
	{
		result.status = FRAGMENT_DUPLICATE;
		result.heldInBuffer = true;
		if (eligible && !pending->previousEndChecks.test(evidence.check) &&
			pending->start.text.size() <= maximumBytes_ - observation.length &&
			VerifiedPair(pending->start, MakePart(observation), false))
		{
			const auto slot = FindFree();
			if (slot != kNoSlot)
			{
				BeginSlot(slots_[slot], observation, pending->start);
				result = AcceptAndDrain(slot, observation);
				result.rechecked = true;
			}
		}
		rechecks_.erase(pending);
		return true;
	}
	if (pending != rechecks_.end())
	{
		rechecks_.erase(pending);
		eligible = false;
	}
	bool changed = initial && evidence.check >= 0;
	std::bitset<1024> previousEndChecks;
	bool found = false;
	for (const auto& prior : completions_)
	{
		if (prior.address != observation.address || prior.messageNumber != observation.messageNumber ||
			prior.messageType != observation.messageType) continue;
		found = true;
		if (prior.startCheck < 0 || prior.startCheck == evidence.check) changed = false;
		if (prior.signature <= 0 || observation.observedAtMs < prior.observedAtMs) eligible = false;
		if (initial && eligible)
		{
			if (prior.endCheck >= 0) previousEndChecks.set(prior.endCheck);
			if (evidence.signature <= 0 || evidence.signature > 127 || evidence.signature == prior.signature ||
				observation.alphaSum == prior.prefixSum ||
				((observation.alphaSum + 128 - evidence.signature) & 127) == ((prior.prefixSum + 128 - prior.signature) & 127))
				eligible = false;
		}
	}
	if (!found) return false;
	result.status = FRAGMENT_DUPLICATE;
	result.heldInBuffer = true;
	result.changedStart = changed;
	if (eligible && changed && rechecks_.size() < slots_.size())
	{
		rechecks_.push_back({observation.address, observation.messageNumber, observation.messageType,
			MakePart(observation), previousEndChecks});
		result.status = FRAGMENT_BUFFERED_START;
		result.rechecked = true;
	}
	return true;
}

bool FragmentReassembler::RememberCompletion(const Slot& slot)
{
	if (completions_.size() >= maximumCompletedIdentities_)
	{
		completionQuarantineSaturated_ = true;
		return false;
	}

	Completion completion;
	completion.address = slot.address;
	completion.messageNumber = slot.messageNumber;
	completion.messageType = slot.messageType;
	completion.observedAtMs = slot.observedAtMs;
	completion.startCheck = slot.start.evidence.check;
	if (!slot.truncated && !slot.accepted[1].present && !slot.accepted[2].present &&
		VerifiedPair(slot.start, slot.accepted[0], true))
	{
		completion.endCheck = slot.accepted[0].evidence.check;
		completion.signature = slot.start.evidence.signature;
		completion.prefixSum = slot.start.alphaSum;
	}
	completions_.push_back(completion);
	return true;
}

FragmentResult FragmentReassembler::AcceptAndDrain(std::size_t slotIndex,
	const FragmentObservation& observation)
{
	FragmentResult result;
	Slot& slot = slots_[slotIndex];
	Slot::Part part = MakePart(observation);
	for (;;)
	{
		slot.accepted[part.fragmentNumber] = part;
		Append(slot, part);
		slot.observedAtMs = (std::max)(slot.observedAtMs, part.observedAtMs);
		if (!part.continuation)
		{
			if (HasPendingParts(slot))
			{
				FlushSlotInto(slotIndex, result.evicted);
				result.status = FRAGMENT_CONFLICT;
				result.heldInBuffer = true;
				return result;
			}
			return Complete(slotIndex);
		}

		slot.nextExpectedFragment = (part.fragmentNumber + 1) % 3;
		if (!slot.pending[slot.nextExpectedFragment].present) break;
		part = slot.pending[slot.nextExpectedFragment];
		slot.pending[slot.nextExpectedFragment] = Slot::Part();
	}

	result.status = FRAGMENT_BUFFERED_CONTINUATION;
	result.heldInBuffer = true;
	result.truncated = slot.truncated;
	return result;
}

FragmentResult FragmentReassembler::Complete(std::size_t slotIndex)
{
	FragmentResult result;
	Slot& slot = slots_[slotIndex];
	if (!RememberCompletion(slot))
	{
		for (std::size_t index = 0; index < slots_.size(); ++index)
		{
			if (index != slotIndex && slots_[index].active)
				FlushSlotInto(index, result.evicted);
		}
		// Keep the newly completed text only via fallback of current fragment + prior evicted start
		if (slot.hasStart && !slot.text.empty())
		{
			FlushSlotInto(slotIndex, result.evicted);
		}
		else
		{
			Clear(slotIndex);
		}
		result.status = FRAGMENT_CAPACITY_REACHED;
		result.heldInBuffer = true;
		return result;
	}
	result.status = FRAGMENT_ASSEMBLED;
	if (!slot.truncated && slot.alphaSum == 127 && slot.start.evidence.signature > 0 &&
		slot.deliveries.size() >= 2 && slot.deliveries.size() <= 32)
		result.deliveries.swap(slot.deliveries);
	result.assembled = true;
	result.heldInBuffer = true;
	result.truncated = slot.truncated;
	result.displayAddress = slot.displayAddress;
	result.displayTime = slot.displayTime;
	result.displayDate = slot.displayDate;
	result.displayMode = slot.displayMode;
	result.displayMessageType = slot.displayMessageType;
	result.displayBitrate = slot.displayBitrate;
	result.text.swap(slot.text);
	result.colors.swap(slot.colors);
	Clear(slotIndex);
	return result;
}

} // namespace flex
} // namespace pdw
