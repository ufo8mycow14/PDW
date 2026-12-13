#include "flex_fragment_reassembly_core.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
	void Expect(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << "FAILED: " << message << '\n';
		std::exit(1);
	}

	pdw::flex::FragmentResult Observe(
		pdw::flex::FragmentReassembler& reassembler,
		std::uint32_t address,
		unsigned int fragment,
		bool continuation,
		std::uint64_t time,
		const std::string& text,
		std::uint8_t color = 5,
		unsigned int messageNumber = 0,
		unsigned int messageType = 5,
		const char* displayAddress = NULL)
	{
		std::vector<std::uint8_t> colors(text.size(), color);
		pdw::flex::FragmentObservation observation;
		observation.address = address;
		observation.messageNumber = messageNumber;
		observation.messageType = messageType;
		observation.fragmentNumber = fragment;
		observation.continuation = continuation;
		observation.observedAtMs = time;
		observation.displayAddress = displayAddress != NULL ? displayAddress :
			std::to_string(address);
		observation.displayTime = std::to_string(time);
		observation.displayDate = "test-date";
		observation.displayMode = "FLEX-A";
		observation.displayMessageType = "ALPHA";
		observation.displayBitrate = "1600";
		observation.text = reinterpret_cast<const unsigned char*>(text.data());
		observation.colors = colors.empty() ? NULL : &colors[0];
		observation.length = text.size();
		return reassembler.Observe(observation);
	}

	pdw::flex::FragmentObservation CyclePart(unsigned position, unsigned offset, int firstFrame = 1917)
	{
		static const unsigned char letters[] = "ABCDE";
		static const std::uint8_t colors[] = {2, 4, 6, 8, 10};
		pdw::flex::FragmentObservation observation;
		observation.address = 53010;
		observation.messageNumber = 23;
		observation.messageType = 5;
		observation.fragmentNumber = position ? (position - 1) % 3 : 3;
		observation.continuation = position != 4;
		observation.observedAtMs = 10000 + 1875 * offset;
		observation.text = letters + position;
		observation.length = 1;
		observation.colors = colors + position;
		observation.displayTime = std::to_string(observation.observedAtMs);
		observation.evidence.frame = (firstFrame + offset) % 1920;
		observation.evidence.discontinuities = offset ? 12 : 11;
		observation.evidence.check = 50 + position;
		observation.evidence.signature = position ? -1 : 48;
		observation.alphaSum = (letters[position] + (position ? 0 : 48)) & 127;
		return observation;
	}

	void CheckRecheckDeadline()
	{
		using namespace pdw::flex;
		const auto pairPart = [](unsigned generation, bool start, std::uint64_t observed)
		{
			static const unsigned char text[] = "ABCDEF";
			static const int checks[] = {11, 0, 18, 1023, 24, 42};
			const unsigned offset = 2 * generation + (start ? 0 : 1);
			auto item = CyclePart(start ? 0 : 4, start ? 0 : 1, 1919);
			item.observedAtMs = observed;
			item.text = text + offset;
			item.evidence.signature = start ? 124 - 4 * static_cast<int>(generation) : -1;
			item.evidence.check = checks[offset];
			item.alphaSum = (text[offset] + (start ? item.evidence.signature : 0)) & 127;
			return item;
		};
		for (bool multiple : { false, true }) for (int trial = 0; trial < 10; ++trial)
		{
			FragmentReassembler receiver;
			receiver.Observe(pairPart(0, true, 1000));
			Expect(receiver.Observe(pairPart(0, false, 2875)).text == "AB", "initial pair missing");
			if (multiple)
			{
				receiver.Observe(pairPart(1, true, 3500));
				Expect(receiver.Observe(pairPart(1, false, 5375)).text == "CD", "second pair missing");
			}
			const auto boundary = 2875 + FragmentWindowMs;
			auto start = pairPart(2, true, boundary);
			Expect(receiver.Observe(start).rechecked && receiver.ActiveCount() == 1, "candidate not held at expiry");
			Expect(receiver.DrainExpired(boundary + 1).empty(), "expiry flushed a pending pair");
			start.observedAtMs += 2;
			Expect(receiver.Observe(start).status == FRAGMENT_DUPLICATE && receiver.ActiveCount() == 1,
				"an exact repeat cancelled the pending pair");
			auto end = pairPart(2, false, boundary + (trial == 9 ? 4001 : 4000));
			switch (trial)
			{
			case 1: end.evidence.check = 0; break;
			case 2: end.evidence.check = multiple ? 1023 : 0; break;
			case 3: end.evidence.check = -1; break;
			case 4: end.evidence.check = 1024; break;
			case 5: end.evidence.frame = 1; break;
			case 6: ++end.alphaSum; break;
			case 7: receiver.Reset(); break;
			case 8: ++end.address; break;
			}
			const auto result = receiver.Observe(end);
			if (trial == 0)
			{
				Expect(result.assembled && result.rechecked && result.text == "EF" && !receiver.ActiveCount(),
					"an intact pair must survive expiry through its four-second deadline");
			}
			else if (trial <= 6)
			{
				Expect(result.status == FRAGMENT_DUPLICATE && !result.assembled && !receiver.ActiveCount() &&
					result.evicted.empty(), "a rejected ending escaped its original replay checks");
			}
			else Expect(!result.assembled && !result.rechecked, "expired, reset or unrelated ending was accepted");
		}
	}

	void CheckCycleLimits()
	{
		using namespace pdw::flex;
		for (int control = 0; control < 8; ++control)
		{
			FragmentReassembler receiver;
			auto start = CyclePart(0, 0);
			auto end = CyclePart(4, 4);
			switch (control)
			{
			case 0: start.evidence.signature = 121; start.alphaSum = 58; break;
			case 1: end.evidence.discontinuities = start.evidence.discontinuities; break;
			case 2: end = CyclePart(4, 3); break;
			case 3: end = CyclePart(4, 7); break;
			case 4: start.evidence.signature = 0; break;
			case 5: end.evidence.frame = -1; break;
			case 6: start.alphaSum = -1; break;
			case 7: end.evidence.check = -1; break;
			}
			receiver.Observe(start);
			const auto pair = receiver.Observe(end);
			Expect(pair.assembled && pair.text == "AE", "ordinary pairs retain the legacy delivery path");
		}
		for (int control = 0; control < 9; ++control)
		{
			FragmentReassembler receiver;
			receiver.Observe(CyclePart(0, 0));
			receiver.Observe(CyclePart(4, 4));
			receiver.Observe(CyclePart(1, 5));
			receiver.Observe(CyclePart(2, 6));
			auto last = CyclePart(3, 7);
			switch (control)
			{
			case 0: ++last.alphaSum; break;
			case 1: last.alphaSum = -1; break;
			case 2: last.evidence.check = -1; break;
			case 3: last.evidence.frame = -1; break;
			case 4: last.evidence.frame = CyclePart(2, 6).evidence.frame; break;
			case 5: last = CyclePart(3, 9); break;
			case 6: ++last.evidence.discontinuities; break;
			case 7: last.observedAtMs = 12000; break;
			case 8: last.evidence.frame = 1919; break;
			}
			const auto rejected = receiver.Observe(last);
			Expect(!rejected.assembled && rejected.heldInBuffer && rejected.status == FRAGMENT_CONFLICT &&
				rejected.evicted.size() == 5 && !receiver.ActiveCount(), "invalid wrapped evidence cannot certify a join");
			std::string released;
			for (const auto& piece : rejected.evicted)
			{
				Expect(piece.isPartialFlush && !piece.assembled, "each unverified piece stays incomplete");
				released += piece.text;
			}
			Expect(released == "ABCDE", "a disputed assembly retains all five original fragments once");
		}
		FragmentReassembler missing;
		missing.Observe(CyclePart(0, 0));
		missing.Observe(CyclePart(4, 4));
		missing.Observe(CyclePart(2, 5));
		Expect(missing.Observe(CyclePart(2, 6)).status == FRAGMENT_DUPLICATE && missing.DrainExpired(29500).empty(),
			"a repeat does not fill a different position");
		const auto stale = missing.DrainExpired(29501);
		Expect(stale.size() == 3 && stale[0].release == ReleaseCause::Gap && stale[0].text == "A" &&
			stale[1].text == "C" && stale[2].text == "E" && !missing.ActiveCount(),
			"the deadline stays anchored to the ending and a missing middle is never invented");
		FragmentReassembler reset;
		reset.Observe(CyclePart(0, 0));
		reset.Observe(CyclePart(4, 4));
		auto different = CyclePart(1, 5);
		++different.address;
		reset.Observe(different);
		const auto cleared = reset.DrainAll();
		Expect(cleared.size() == 3 && cleared[1].text == "E" && cleared[1].release == ReleaseCause::Reset &&
			cleared[2].text == "B" && !reset.ActiveCount(), "different recipients stay separate across a reset");
		FragmentReassembler bounded(1, FragmentWindowMs, 4);
		bounded.Observe(CyclePart(0, 0));
		bounded.Observe(CyclePart(4, 4));
		bounded.Observe(CyclePart(1, 5));
		bounded.Observe(CyclePart(2, 6));
		const auto oversized = bounded.Observe(CyclePart(3, 7));
		Expect(!oversized.assembled && oversized.evicted.size() == 5, "oversize cycles cannot certify truncated text");
		FragmentReassembler conflict;
		conflict.Observe(CyclePart(0, 0));
		conflict.Observe(CyclePart(4, 4));
		conflict.Observe(CyclePart(1, 5));
		auto competing = CyclePart(1, 6);
		++competing.evidence.check;
		const auto disputed = conflict.Observe(competing);
		Expect(disputed.status == FRAGMENT_CONFLICT && !disputed.heldInBuffer && disputed.evicted.size() == 3 &&
			!conflict.ActiveCount(), "a competing check cannot replace a buffered fragment with identical visible text");
	}

	void CheckDelayedCycle()
	{
		using namespace pdw::flex;
		std::array<unsigned, 3> order = {1, 2, 3};
		do
		{
			FragmentReassembler receiver;
			receiver.Observe(CyclePart(0, 0));
			const auto early = receiver.Observe(CyclePart(4, 4));
			Expect(early.heldInBuffer && !early.assembled && early.evicted.empty(),
				"an ending across a lost cycle cannot complete a shorter message with the wrong sum");
			unsigned number = 0, position = 0;
			Expect(receiver.VerifiedPrefix(53010, 23, 5, 0, 18000) < 0 &&
				!receiver.FindSingleActiveChainForAddress(53010, 5, 18000, number, position),
				"a disputed cycle cannot supply missing header or body evidence");
			Expect(receiver.Observe(CyclePart(4, 4)).status == FRAGMENT_DUPLICATE,
				"the same early ending is not a second piece");
			for (unsigned index = 0; index < 3; ++index)
			{
				const auto result = receiver.Observe(CyclePart(order[index], index + 5));
				Expect(result.evicted.empty() && result.assembled == (index == 2),
					"all three verified continuation positions are needed in every arrival order");
				if (result.assembled)
					Expect(result.text == "ABCDE" && result.displayTime == "10000" &&
						result.colors == std::vector<std::uint8_t>({2, 4, 6, 8, 10}),
						"wrapped recovery preserves exact order, colour and the original start");
			}
			Expect(receiver.Observe(CyclePart(4, 8)).status == FRAGMENT_DUPLICATE && !receiver.ActiveCount(),
				"the transmitted final copy stays suppressed after recovery");
		} while (std::next_permutation(order.begin(), order.end()));

		for (bool reverse : {false, true})
		{
			FragmentReassembler receiver;
			receiver.Observe(CyclePart(0, 0));
			receiver.Observe(CyclePart(reverse ? 3 : 2, 2));
			receiver.Observe(CyclePart(reverse ? 2 : 3, 3));
			const auto held = receiver.Observe(CyclePart(4, 4));
			Expect(held.heldInBuffer && held.evicted.empty() && !held.assembled,
				"a final zero does not eject pending one and two");
			const auto joined = receiver.Observe(CyclePart(1, 5));
			Expect(joined.assembled && joined.text == "ABCDE", "the missing zero can arrive last");
		}
	}
}

int main()
{
	using namespace pdw::flex;
	CheckDelayedCycle();
	CheckCycleLimits();
	CheckRecheckDeadline();
	{
		FragmentReassembler displayed;
		auto first = CyclePart(0, 0);
		first.delivery = 2;
		displayed.Observe(first);
		first.delivery = 4;
		Expect(displayed.Observe(first).repeatOf == 2, "an exact repeated start shares its pending row identity");
		++first.evidence.signature;
		Expect(!displayed.Observe(first).repeatOf, "a changed signature cannot retire a delivered copy");
		auto last = CyclePart(4, 4);
		last.delivery = 6;
		displayed.Reset();
		displayed.Observe(last);
		last.delivery = 8;
		Expect(displayed.Observe(last).repeatOf == 6, "reordered duplicate endings keep their identity");
		++last.evidence.check;
		Expect(!displayed.Observe(last).repeatOf, "a different checked ending must stay visible");
	}
	for (unsigned count = 2; count <= 32; ++count)
	{
		for (bool damaged : {false, true})
		{
			pdw::flex::FragmentReassembler displayed;
			pdw::flex::FragmentResult result;
			std::vector<std::uint64_t> deliveries;
			for (unsigned index = 0; index < count; ++index)
			{
				auto page = CyclePart(index % 5, index);
				page.fragmentNumber = index ? (index - 1) % 3 : 3;
				page.continuation = index + 1 < count;
				page.alphaSum = index == 0 ? 128 - static_cast<int>(count) - (damaged ? 1 : 0) : 1;
				page.evidence.signature = index ? -1 : 12;
				page.delivery = 2 * (index + 1);
				deliveries.push_back(page.delivery);
				result = displayed.Observe(page);
			}
			Expect(result.assembled && (damaged ? result.deliveries.empty() : result.deliveries == deliveries),
				"replace displayed fragments only when the complete sequence passes the whole-message check");
		}
	}

	Expect(!pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_STANDALONE),
		"standalone FLEX messages retain the direct display path");
	Expect(pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_BUFFERED_START) &&
		pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_BUFFERED_CONTINUATION) &&
		pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_BUFFERED_OUT_OF_ORDER) &&
		pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_DUPLICATE) &&
		pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_ASSEMBLED),
		"buffered FLEX parts, duplicates, and completed originals are held so split fragments are not emitted");
	Expect(!pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_CONFLICT) &&
		!pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_CAPACITY_REACHED) &&
		!pdw::flex::ShouldHoldOriginalFragment(FRAGMENT_INVALID),
		"unsafe FLEX states fall back to the direct display path");

	FragmentReassembler normal;
	FragmentReassembler delayed;
	Observe(delayed, 100, 3, true, 5000, "late-", 5, 63);
	unsigned int delayedNumber = 0, delayedPosition = 0;
	Expect(!delayed.FindSingleActiveChainForAddress(100, 5, 17001, delayedNumber, delayedPosition),
		"a damaged header must not be guessed from a stale start");
	Expect(delayed.DrainExpired(65001).empty(), "a clean chain must survive a gap longer than a minute");
	Expect(Observe(delayed, 100, 0, true, 245000, "middle-", 5, 63).heldInBuffer,
		"matching continuation at four minutes refreshes the chain");
	const auto atDeadline = Observe(delayed, 100, 1, false, 485000, "end", 5, 63);
	Expect(atDeadline.assembled && atDeadline.text == "late-middle-end", "exact joins allow a full FLEX cycle per part");
	Observe(delayed, 101, 0, false, 500000, "end");
	const auto reverse = Observe(delayed, 101, 3, true, 739999, "start-");
	Expect(reverse.assembled && reverse.text == "start-end", "a late retransmitted start can close a reordered gap");
	Observe(delayed, 102, 3, true, 750000, "old-");
	const auto afterDeadline = Observe(delayed, 102, 0, false, 990001, "tail");
	Expect(!afterDeadline.assembled && afterDeadline.evicted.size() == 1 &&
		afterDeadline.evicted[0].text == "old-", "a stale clean chain is released rather than joined");
	Expect(Observe(normal, 1234567, 3, false, 100, "standalone").status ==
		FRAGMENT_STANDALONE, "K-type message remains standalone");
	Expect(normal.ActiveCount() == 0, "standalone message creates no chain");
	Expect(Observe(normal, 1234567, 3, true, 200, "one-").status ==
		FRAGMENT_BUFFERED_START, "F=11 starts a chain");
	Expect(Observe(normal, 1234567, 0, true, 210, "two-").status ==
		FRAGMENT_BUFFERED_CONTINUATION, "expected continuation is buffered");
	FragmentResult assembled = Observe(normal, 1234567, 1, false, 220, "three", 8);
	Expect(assembled.assembled && assembled.status == FRAGMENT_ASSEMBLED,
		"expected C-type fragment completes a chain");
	Expect(assembled.text == "one-two-three", "fragment text retains order");
	Expect(assembled.colors.size() == assembled.text.size(), "color data follows text");
	Expect(assembled.colors.back() == 8, "final fragment colors are retained");
	Expect(assembled.displayAddress == "1234567" && assembled.displayTime == "200",
		"assembled identity comes from the starting fragment");
	Expect(normal.ActiveCount() == 0, "completed chain releases its slot");

	FragmentReassembler reordered;
	Observe(reordered, 42, 3, true, 1000, "start-");
	Expect(Observe(reordered, 42, 1, false, 1001, "last").status ==
		FRAGMENT_BUFFERED_OUT_OF_ORDER, "early final fragment is buffered");
	FragmentResult reorderedResult = Observe(reordered, 42, 0, true, 1002, "middle-");
	Expect(reorderedResult.assembled && reorderedResult.text == "start-middle-last",
		"out-of-order fragments assemble after the gap arrives");

	FragmentReassembler startLast;
	Expect(Observe(startLast, 43, 0, true, 1100, "middle-").status ==
		FRAGMENT_BUFFERED_OUT_OF_ORDER, "continuation may arrive before start");
	Expect(Observe(startLast, 43, 1, false, 1101, "last").status ==
		FRAGMENT_BUFFERED_OUT_OF_ORDER, "final may arrive before start");
	FragmentResult startLastResult = Observe(startLast, 43, 3, true, 1102, "start-");
	Expect(startLastResult.assembled && startLastResult.text == "start-middle-last",
		"late start drains a complete unambiguous sequence");

	FragmentReassembler restart;
	Observe(restart, 77, 3, true, 2000, "old-");
	Expect(Observe(restart, 77, 3, true, 2001, "new-").status == FRAGMENT_CONFLICT,
		"conflicting start replaces incomplete state without emitting it");
	FragmentResult restarted = Observe(restart, 77, 0, false, 2002, "last");
	Expect(restarted.text == "new-last", "new F=11 cleanly restarts the same address");
	Expect(restarted.displayTime == "2001",
		"a replacement start also replaces the assembled identity metadata");

	FragmentReassembler displayIdentity;
	Observe(displayIdentity, 900, 3, true, 2100, "first-", 5, 2, 5, "1930428");
	FragmentResult displayIdentityResult =
		Observe(displayIdentity, 900, 0, false, 2101, "last", 5, 2, 5, "1931424");
	Expect(displayIdentityResult.assembled &&
		displayIdentityResult.displayAddress == "1930428" &&
		displayIdentityResult.displayTime == "2100",
		"completing fragment cannot replace the original displayed capcode or time");

	FragmentReassembler timeout(16, 100, 5119);
	Observe(timeout, 88, 3, true, 3000, "old");
	FragmentResult late = Observe(timeout, 88, 0, false, 3101, "late");
	Expect(!late.assembled && late.status == FRAGMENT_BUFFERED_OUT_OF_ORDER,
		"expired state cannot create a stale assembly");

	FragmentReassembler capacity(2, 120000, 5119);
	Observe(capacity, 1, 3, true, 4000, "a");
	Observe(capacity, 2, 3, true, 4000, "b");
	Expect(Observe(capacity, 3, 3, true, 4000, "c").status ==
		FRAGMENT_CAPACITY_REACHED, "bounded capacity fails without evicting valid chains");
	Expect(capacity.ActiveCount() == 2 && capacity.HasPending(1) && capacity.HasPending(2),
		"capacity pressure preserves existing chains");

	FragmentReassembler truncated(16, 120000, 5);
	Observe(truncated, 99, 3, true, 5000, "abc");
	FragmentResult shortResult = Observe(truncated, 99, 0, false, 5001, "def");
	Expect(shortResult.assembled && shortResult.truncated, "oversized assembly is marked truncated");
	Expect(shortResult.text == "abcde" && shortResult.colors.size() == 5,
		"oversized assembly stays within the configured bound");

	FragmentReassembler independent;
	Observe(independent, 100, 3, true, 6000, "first-");
	Observe(independent, 200, 3, true, 6000, "other-");
	FragmentResult first = Observe(independent, 100, 0, false, 6001, "done");
	FragmentResult second = Observe(independent, 200, 0, false, 6002, "done");
	Expect(first.text == "first-done" && second.text == "other-done",
		"different addresses remain independent");

	FragmentReassembler interleaved;
	Observe(interleaved, 500, 3, true, 6100, "page-a-", 5, 10);
	Observe(interleaved, 500, 3, true, 6101, "page-b-", 5, 11);
	FragmentResult pageB = Observe(interleaved, 500, 0, false, 6102, "done", 5, 11);
	FragmentResult pageA = Observe(interleaved, 500, 0, false, 6103, "done", 5, 10);
	Expect(pageA.text == "page-a-done" && pageB.text == "page-b-done",
		"message numbers isolate interleaved pages for one capcode");

	FragmentReassembler typed;
	Observe(typed, 501, 3, true, 6200, "alpha-", 5, 12, 5);
	Observe(typed, 501, 3, true, 6201, "secure-", 5, 12, 0);
	FragmentResult alpha = Observe(typed, 501, 0, false, 6202, "done", 5, 12, 5);
	FragmentResult secure = Observe(typed, 501, 0, false, 6203, "done", 5, 12, 0);
	Expect(alpha.text == "alpha-done" && secure.text == "secure-done",
		"message type participates in fragment identity");

	FragmentReassembler duplicate;
	Observe(duplicate, 600, 3, true, 6300, "start-", 5, 3);
	Expect(Observe(duplicate, 600, 3, true, 6301, "start-", 5, 3).status ==
		FRAGMENT_DUPLICATE, "duplicate start does not restart the page");
	Observe(duplicate, 600, 1, false, 6302, "last", 5, 3);
	Expect(Observe(duplicate, 600, 1, false, 6303, "last", 5, 3).status ==
		FRAGMENT_DUPLICATE, "duplicate buffered fragment is ignored");
	FragmentResult duplicateResult = Observe(duplicate, 600, 0, true, 6304, "middle-", 5, 3);
	Expect(duplicateResult.text == "start-middle-last",
		"duplicates cannot corrupt the final assembly");

	FragmentReassembler wrapped;
	Observe(wrapped, 650, 3, true, 6350, "start-", 5, 7);
	Expect(Observe(wrapped, 650, 0, true, 6351, "same-", 5, 7).status ==
		FRAGMENT_BUFFERED_CONTINUATION, "first wrapped position is accepted");
	Expect(Observe(wrapped, 650, 0, true, 6352, "same-", 5, 7).status ==
		FRAGMENT_DUPLICATE, "replayed part outside the expected position is ignored");
	Observe(wrapped, 650, 1, true, 6353, "one-", 5, 7);
	Observe(wrapped, 650, 2, true, 6354, "two-", 5, 7);
	Expect(Observe(wrapped, 650, 0, true, 6355, "same-", 9, 7).status ==
		FRAGMENT_BUFFERED_CONTINUATION,
		"wrapped fragment with repeated payload is not mistaken for a duplicate");
	FragmentResult wrappedResult = Observe(wrapped, 650, 1, false, 6356, "done", 5, 7);
	Expect(wrappedResult.assembled &&
		wrappedResult.text == "start-same-one-two-same-done",
		"long page assembles through a repeated 0,1,2 fragment cycle");
	Expect(wrappedResult.colors.size() == wrappedResult.text.size() &&
		wrappedResult.colors[19] == 9,
		"color alignment survives a repeated wrapped fragment position");

	FragmentReassembler ambiguousWrap;
	Observe(ambiguousWrap, 651, 3, true, 6360, "start-", 5, 8);
	Observe(ambiguousWrap, 651, 0, true, 6361, "same-", 5, 8);
	Expect(Observe(ambiguousWrap, 651, 0, true, 6362, "same-", 5, 8).status ==
		FRAGMENT_DUPLICATE,
		"identical cross-cycle part received early is handled fail-closed");
	Observe(ambiguousWrap, 651, 1, true, 6363, "one-", 5, 8);
	Observe(ambiguousWrap, 651, 2, true, 6364, "two-", 5, 8);
	Expect(ambiguousWrap.HasPending(651),
		"ambiguous future-cycle part cannot create a guessed assembly");
	Expect(Observe(ambiguousWrap, 651, 0, true, 6365, "same-", 5, 8).status ==
		FRAGMENT_BUFFERED_CONTINUATION,
		"ambiguous wrapped part is accepted only when seen again in sequence");
	FragmentResult recoveredWrap =
		Observe(ambiguousWrap, 651, 1, false, 6366, "done", 5, 8);
	Expect(recoveredWrap.assembled &&
		recoveredWrap.text == "start-same-one-two-same-done",
		"fail-closed wrapped sequence recovers without guessing content");

	FragmentReassembler boundedWrap(1, 120000, 64);
	Observe(boundedWrap, 654, 3, true, 6600, "start-", 5, 11);
	std::uint64_t boundedTime = 6601;
	for (unsigned int cycle = 0; cycle < 2048; ++cycle)
	{
		Expect(Observe(boundedWrap, 654, 0, true, boundedTime++, "x", 5, 11).status ==
			FRAGMENT_BUFFERED_CONTINUATION, "long wrapped chain accepts position 0");
		Expect(Observe(boundedWrap, 654, 1, true, boundedTime++, "y", 5, 11).status ==
			FRAGMENT_BUFFERED_CONTINUATION, "long wrapped chain accepts position 1");
		Expect(Observe(boundedWrap, 654, 2, true, boundedTime++, "z", 5, 11).status ==
			FRAGMENT_BUFFERED_CONTINUATION, "long wrapped chain accepts position 2");
	}
	FragmentResult boundedWrapResult =
		Observe(boundedWrap, 654, 0, false, boundedTime, "end", 5, 11);
	Expect(boundedWrapResult.assembled && boundedWrapResult.truncated &&
		boundedWrapResult.text.size() == 64 && boundedWrapResult.colors.size() == 64,
		"very long wrapped chain retains bounded assembled text and color state");
	Expect(!boundedWrap.HasPending(654),
		"very long wrapped chain releases its fixed duplicate state");

	FragmentReassembler completedDuplicate;
	Observe(completedDuplicate, 652, 3, true, 6370, "start-", 5, 9);
	Expect(Observe(completedDuplicate, 652, 0, false, 6371, "done", 5, 9).assembled,
		"first complete chain is emitted");
	Expect(Observe(completedDuplicate, 652, 3, true, 6372, "start-", 5, 9).status ==
		FRAGMENT_DUPLICATE, "completed identity quarantines a replayed start");
	FragmentResult replayedCompletion =
		Observe(completedDuplicate, 652, 0, false, 6373, "done", 5, 9);
	Expect(!replayedCompletion.assembled &&
		replayedCompletion.status == FRAGMENT_DUPLICATE,
		"replayed complete chain does not emit a second assembled event");
	Expect(!completedDuplicate.HasPending(652),
		"replayed completion releases transient chain state");

	FragmentReassembler changedColorReplay;
	Observe(changedColorReplay, 655, 3, true, 6380, "start-", 5, 12);
	Expect(Observe(changedColorReplay, 655, 0, false, 6381, "done", 5, 12).assembled,
		"baseline chain for changed-color replay is emitted");
	Expect(Observe(changedColorReplay, 655, 3, true, 6382, "start-", 9, 12).status ==
		FRAGMENT_DUPLICATE,
		"rendering color changes cannot bypass completed-identity quarantine");
	Expect(Observe(changedColorReplay, 655, 0, false, 6383, "done", 9, 12).status ==
		FRAGMENT_DUPLICATE,
		"changed-color final cannot emit a second assembled event");

	FragmentReassembler changedContentReplay;
	Observe(changedContentReplay, 656, 3, true, 6390, "old-", 5, 13);
	Expect(Observe(changedContentReplay, 656, 0, false, 6391, "done", 5, 13).assembled,
		"baseline identity for changed-content replay is emitted");
	Expect(Observe(changedContentReplay, 656, 3, true, 6392, "new-", 5, 13).status ==
		FRAGMENT_DUPLICATE,
		"same identity with changed content remains quarantined before expiry");
	Expect(Observe(changedContentReplay, 656, 0, false, 6393, "other", 5, 13).status ==
		FRAGMENT_DUPLICATE,
		"changed-content final cannot bypass identity quarantine");
	Expect(!changedContentReplay.HasPending(656),
		"changed-content replay creates no speculative chain");

	FragmentReassembler lateFinal;
	Observe(lateFinal, 657, 3, true, 6400, "old-", 5, 14);
	Expect(Observe(lateFinal, 657, 0, false, 6401, "tail", 5, 14).assembled,
		"baseline identity for late-final regression is emitted");
	Expect(Observe(lateFinal, 657, 0, false, 6402, "tail", 5, 14).status ==
		FRAGMENT_DUPLICATE,
		"late final is quarantined instead of buffered before a start");
	Expect(!lateFinal.HasPending(657),
		"late final cannot poison pre-start fragment state");
	Expect(Observe(lateFinal, 657, 3, true, 6403, "new-", 5, 14).status ==
		FRAGMENT_DUPLICATE,
		"late-final identity cannot be reopened before quarantine expiry");
	Expect(Observe(lateFinal, 657, 0, false, 6404, "other", 5, 14).status ==
		FRAGMENT_DUPLICATE,
		"late final cannot be mixed with a different start into guessed output");

	FragmentReassembler reusedIdentity(16, 100, 5119);
	Observe(reusedIdentity, 653, 3, true, 6500, "same-", 5, 10);
	Expect(Observe(reusedIdentity, 653, 0, false, 6501, "done", 5, 10).assembled,
		"initial identity completes inside the reuse window");
	Observe(reusedIdentity, 653, 3, true, 6602, "new-", 9, 10);
	FragmentResult reusedIdentityResult =
		Observe(reusedIdentity, 653, 0, false, 6603, "content", 9, 10);
	Expect(reusedIdentityResult.assembled &&
		reusedIdentityResult.text == "new-content",
		"expired completion history permits clean identity reuse");

	FragmentReassembler completionCapacity(1, 100, 5119, 1);
	Observe(completionCapacity, 658, 3, true, 6700, "one-", 5, 15);
	Expect(Observe(completionCapacity, 658, 0, false, 6701, "done", 5, 15).assembled,
		"first completion occupies the bounded identity quarantine");
	Observe(completionCapacity, 659, 3, true, 6702, "two-", 5, 16);
	FragmentResult capacityCompletion =
		Observe(completionCapacity, 659, 0, false, 6703, "done", 5, 16);
	Expect(!capacityCompletion.assembled &&
		capacityCompletion.status == FRAGMENT_CAPACITY_REACHED,
		"full completion quarantine fails closed without evicting an identity");
	Observe(completionCapacity, 659, 3, true, 6802, "two-", 5, 16);
	Expect(Observe(completionCapacity, 659, 0, false, 6803, "done", 5, 16).assembled,
		"completion proceeds after the bounded quarantine entry expires");

	FragmentReassembler completionScale(1, 240000, 5119, 96);
	for (std::uint32_t index = 0; index < 96; ++index)
	{
		const std::uint32_t address = 7000 + index;
		Observe(completionScale, address, 3, true, 7000 + index * 2,
			"part-", 5, index % 32);
		Expect(Observe(completionScale, address, 0, false,
			7001 + index * 2, "done", 5, index % 32).assembled,
			"completion quarantine capacity is independent of active slots");
	}

	FragmentReassembler conflict;
	Observe(conflict, 700, 3, true, 6400, "start-", 5, 4);
	Observe(conflict, 700, 1, false, 6401, "last-a", 5, 4);
	Expect(Observe(conflict, 700, 1, false, 6402, "last-b", 5, 4).status ==
		FRAGMENT_CONFLICT, "conflicting copies are rejected as ambiguous");
	Expect(!conflict.HasPending(700), "ambiguous chain is discarded without output");

	FragmentReassembler preserved;
	Observe(preserved, 300, 3, true, 7000, "pending-");
	Observe(preserved, 300, 3, false, 7001, "separate");
	Expect(preserved.HasPending(300), "standalone traffic does not erase a valid chain");
	Expect(Observe(preserved, 300, 0, false, 7002, "done").text == "pending-done",
		"pending chain can finish after unrelated standalone traffic");

	preserved.Reset();
	Expect(preserved.ActiveCount() == 0, "reset clears every pending chain");
	Expect(Observe(preserved, 1, 3, true, 8000, "bad", 5, 64).status == FRAGMENT_INVALID,
		"message numbers outside the six-bit identity are not candidates");
	{
		FragmentReassembler incomplete(8, 60000, 5119, 32, 240000);
		Observe(incomplete, 123, 3, true, 1, "start ");
		Observe(incomplete, 123, 0, true, 2, "middle");
		const auto partial = incomplete.DrainExpired(60003);
		Expect(partial.size() == 1 && partial.front().text == "start middle" &&
			partial.front().isPartialFlush && !partial.front().assembled && !partial.front().unmatchedContinuation,
			"a missing end is not a completed assembly even with a contiguous prefix");
		for (bool deliverStartLast : {false, true})
		{
			incomplete.Reset();
			if (!deliverStartLast) Observe(incomplete, 123, 3, true, 1, "start ");
			Observe(incomplete, 123, 2, false, 2, "unexpected");
			FragmentResult observed = Observe(incomplete, 123, 0, false, 3, "end");
			if (deliverStartLast) observed = Observe(incomplete, 123, 3, true, 4, "start ");
			Expect(observed.status == FRAGMENT_CONFLICT && observed.heldInBuffer &&
				observed.evicted.size() == 2 && observed.evicted[0].text == "start end" &&
				observed.evicted[1].text == "unexpected" && observed.evicted[1].unmatchedContinuation &&
				observed.evicted[1].fragmentNumber == 2 && observed.evicted[1].displayBitrate == "1600" &&
				incomplete.DrainAll().empty(),
				"conflict flush includes the triggering input once, never again as a raw fragment");
		}
	}
	Expect(Observe(preserved, 1, 4, true, 8000, "bad").status == FRAGMENT_INVALID,
		"out-of-range fragment number is rejected");

	// Lossless expiry & conflict eviction tests: held incomplete fragments must never be dropped.
	{
		FragmentReassembler lossGuard(16, 500, 5119, 256, 5000);
		Expect(Observe(lossGuard, 801, 3, true, 1000, "partial-start-").heldInBuffer,
			"buffered start is marked heldInBuffer");
		std::vector<FragmentResult> expired = lossGuard.DrainExpired(1501);
		Expect(expired.size() == 1 && expired[0].isPartialFlush && expired[0].release == ReleaseCause::Expired &&
			!expired[0].assembled && expired[0].text == "partial-start-",
			"expired incomplete start flushes losslessly via DrainExpired");
		Observe(lossGuard, 805, 0, false, 1502, "orphan");
		Observe(lossGuard, 806, 3, true, 1503, "prefix");
		Observe(lossGuard, 806, 1, false, 1504, "late");
		expired = lossGuard.DrainExpired(2005);
		Expect(expired.size() == 3 && expired[0].release == ReleaseCause::Expired && expired[0].unmatchedContinuation &&
			expired[1].release == ReleaseCause::Gap && !expired[1].unmatchedContinuation &&
			expired[2].release == ReleaseCause::Gap && expired[2].unmatchedContinuation,
			"a missing start and missing middle must not be attributed to the same cause");
		Observe(lossGuard, 807, 3, true, 2006, "reset");
		expired = lossGuard.DrainAll();
		Expect(expired.size() == 1 && expired[0].release == ReleaseCause::Reset, "reset is not a timeout");

		// Conflict replacement flushes the evicted incomplete chain while holding the new start.
		Observe(lossGuard, 802, 3, true, 2000, "evicted-old-", 5, 4);
		FragmentResult conflictStart = Observe(lossGuard, 802, 3, true, 2100, "kept-new-", 5, 4);
		Expect(conflictStart.status == FRAGMENT_CONFLICT && conflictStart.heldInBuffer &&
			conflictStart.evicted.size() == 1 && conflictStart.evicted[0].text == "evicted-old-",
			"replacement start flushes old incomplete chain in evicted while holding new start");
		FragmentResult conflictDone = Observe(lossGuard, 802, 0, false, 2200, "end", 5, 4);
		Expect(conflictDone.assembled && conflictDone.text == "kept-new-end",
			"replacement start completes cleanly into one assembled message");
		// Completion quarantine (5000ms) outlives the short slot hold window (500ms).
		Expect(Observe(lossGuard, 802, 3, true, 3000, "kept-new-", 5, 4).status == FRAGMENT_DUPLICATE,
			"separate completionTimeoutMs quarantines replays beyond slot hold timeout");

		// Damaged-header start candidate recovery & standalone timeout fallback.
		pdw::flex::FragmentObservation dmgObs;
		const std::string dmgTxt = "damaged-hdr-start-";
		dmgObs.address = 803;
		dmgObs.messageType = 5;
		dmgObs.observedAtMs = 4000;
		dmgObs.displayAddress = "0803000";
		dmgObs.displayBitrate = "1600";
		dmgObs.text = reinterpret_cast<const unsigned char*>(dmgTxt.data());
		dmgObs.length = dmgTxt.size();
		Expect(lossGuard.ObserveDamagedHeaderCandidate(dmgObs, 6000).heldInBuffer,
			"damaged-header candidate is held briefly");
		FragmentResult adopted = Observe(lossGuard, 803, 0, false, 5800, "clean-f0-tail", 5, 19);
		Expect(adopted.assembled && adopted.text == "damaged-hdr-start-clean-f0-tail",
			"clean F=0 continuation adopts and completes damaged-header start candidate");

		// Damaged-header continuation recovery via FindSingleActiveChainForAddress.
		Observe(lossGuard, 804, 3, true, 7000, "clean-start-", 5, 27);
		unsigned int recMsgNo = 0, recNextFrag = 3;
		Expect(lossGuard.FindSingleActiveChainForAddress(804, 5, 7200, recMsgNo, recNextFrag) &&
			recMsgNo == 27 && recNextFrag == 0,
			"single active chain lookup recovers messageNumber and nextExpectedFragment");
	}

	std::cout << "FLEX fragment reassembly core tests passed\n";
	return 0;
}
