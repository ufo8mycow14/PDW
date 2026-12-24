#include "multipart_message_reassembly_core.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
	void Expect(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAILED: " << message << "\n";
			std::exit(1);
		}
	}

	pdw::multipart::MultipartResult Observe(
		pdw::multipart::MultipartReassembler& reassembler,
		const char* address,
		const char* protocol,
		const char* type,
		const std::string& text,
		std::uint64_t now,
		std::uint8_t color = 7,
		const std::vector<std::uint64_t>& deliveries = {})
	{
		std::vector<std::uint8_t> colors(text.size(), color);
		pdw::multipart::MultipartObservation observation;
		observation.address = address;
		observation.protocol = protocol;
		observation.messageType = type;
		observation.displayTime = std::to_string(now);
		observation.displayDate = "test-date";
		observation.displayBitrate = "1200";
		observation.observedAtMs = now;
		observation.text = reinterpret_cast<const unsigned char*>(text.data());
		observation.colors = colors.empty() ? NULL : &colors[0];
		observation.length = text.size();
		observation.deliveries = deliveries;
		return reassembler.Observe(observation);
	}
}

int main()
{
	auto pages = pdw::multipart::MultipartReassembler::ForPaging(5119);
	for (bool reversed : {false, true})
	{
		auto mixed = pdw::multipart::MultipartReassembler::ForPaging(5119);
		const auto split = [&](unsigned when) {
			return Observe(mixed, "901", "FLEX-A", "ALPHA", "[1 of 2 parts] first", when, 5, {2, 4});
		};
		const auto plain = [&](unsigned when) {
			return Observe(mixed, "901", "FLEX-B", "ALPHA", "Part 2 of 2: last", when);
		};
		const auto first = reversed ? plain(1) : split(1);
		const auto done = reversed ? split(2) : plain(2);
		Expect(!first.assembled && done.assembled && done.displayOnly && done.text == "first last" &&
			done.evicted.size() == 1 && done.evicted.front().text == "Part 2 of 2: last" &&
			done.evicted.front().delivery && done.replaced == std::vector<std::uint64_t>{2, 4, done.evicted.front().delivery},
			"mixed sets release the held page once and correct only the delivered rows in either order");
		mixed.Reset();
		split(10);
		Expect(mixed.DrainExpired(240011).empty(), "a timed-out page already delivered must never be sent again");
	}
	Observe(pages, "902", "FLEX-B", "ALPHA", "[3 of 3 parts] third", 101);
	Observe(pages, "902", "FLEX-C", "ALPHA", "first (1 of 3 parts)", 102);
	const auto cleaned = Observe(pages, "902", "FLEX-A", "ALPHA", "Part 2 of 3 parts: second", 103);
	Expect(cleaned.assembled && cleaned.text == "first second third" && cleaned.colors.size() == cleaned.text.size(),
		"complete pages lose only the page markers, including the parts suffix");
	for (const char* ordinary : {"Take 1 of 3 parts now", "[1 of 3 parts) test", "Remove 1 of 3 items", "1/3/26 date"})
		Expect(Observe(pages, "903", "FLEX-A", "ALPHA", ordinary, 104).status ==
			pdw::multipart::MULTIPART_NOT_RECOGNIZED, "do not treat quantities or dates as pages");
	auto markers = pdw::multipart::MultipartReassembler::ForPaging(4095);
	Observe(pages, "905", "FLEX-A", "ALPHA", "1 of 3 parts: FIRST", 1000);
	Observe(pages, "905", "FLEX-C", "ALPHA", "[3/3] LAST", 1001);
	const auto split = pages.DrainExpired(241002);
	Expect(split.size() == 2 && split[0].delivery && split[0].delivery != split[1].delivery,
		"timed out pages retain distinct screen identifiers");
	Expect(!Observe(pages, "905", "FLEX-A", "ALPHA", "[2/3] SECOND", 241010).assembled,
		"a missing page alone cannot borrow stale text");
	Observe(pages, "905", "FLEX-B", "ALPHA", "[1/3] FIRST", 241011);
	const auto recovered = Observe(pages, "905", "FLEX-D", "ALPHA", "Page 3/3 LAST", 241012);
	Expect(recovered.assembled && recovered.text == "FIRST SECOND LAST" &&
		recovered.replaced == std::vector<std::uint64_t>{split[0].delivery, split[1].delivery},
		"fresh complete set replaces only its matching previously displayed pages");
	Observe(pages, "906", "POCSAG", "ALPHA", "Part 1/2 A", 242000);
	pages.DrainExpired(422000);
	pages.Reset();
	Observe(pages, "906", "POCSAG", "ALPHA", "Part 2/2 B", 422001);
	Expect(Observe(pages, "906", "POCSAG", "ALPHA", "Part 1/2 A", 422002).replaced.empty(),
		"no corrections cross a receiver reset");
	for (const char* ordinary : {"Part [1 of 2) mismatch", "Page [1/2/2026] sent", "Meet at (1/2 km)",
		"Keep [ 1 / 2 ] inside text", "Part (1/2] mismatch", "Part: [1/2]3 digits"})
		Expect(Observe(markers, "110", "FLEX-A", "ALPHA", ordinary, 1).status ==
			pdw::multipart::MULTIPART_NOT_RECOGNIZED, "bracketed prose and malformed counts stay ordinary");
	Observe(markers, "110b", "FLEX-A", "ALPHA", "Part [1 of 2) mismatch then Part 1 of 2: alpha", 2);
	const auto afterMalformed = Observe(markers, "110b", "FLEX-B", "ALPHA", "Part 2 of 2: beta", 3);
	Expect(afterMalformed.assembled && afterMalformed.text == "Part [1 of 2) mismatch then alpha beta",
		"an earlier malformed bracketed token must not suppress a valid later marker");
	Observe(markers, "111", "FLEX-C", "ALPHA", "Page: [ 2 of 2 ]: -15 C", 100);
	const auto signedText = Observe(markers, "111", "FLEX-A", "ALPHA", "Part (1/2): SYNTHETIC", 150);
	Expect(signedText.assembled && signedText.text == "SYNTHETIC -15 C" && signedText.colors.size() == signedText.text.size(),
		"keyword before a bracketed count must not split the message or strip the sign");
	Observe(markers, "112", "FLEX-A", "ALPHA", "[1/2] SYNTHETIC", 160);
	const auto wide = Observe(markers, "112", "FLEX-C", "ALPHA", "TAIL [  2  of  2  ]", 200);
	Expect(wide.assembled && wide.text == "SYNTHETIC TAIL", "spaced trailing count must not be clipped by a fixed lookback");
	Observe(markers, "113", "FLEX-A", "ALPHA", "[1/2] -41.5", 210);
	const auto signedNumber = Observe(markers, "113", "FLEX-C", "ALPHA", "[2/2] -0.25", 240);
	Expect(signedNumber.assembled && signedNumber.text == "-41.5 -0.25", "negative values are payload, not separators");
	Observe(markers, "114", "FLEX-A", "ALPHA", "Part [1/2]", 250);
	Expect(markers.ActiveCount() == 0, "an empty marker cannot complete a message");
	using pdw::multipart::FlushCause;
	Observe(markers, "115", "FLEX-A", "ALPHA", "Part: [2/2] OLD", 300);
	const auto conflict = Observe(markers, "115", "FLEX-B", "ALPHA", "Part: [2/2] NEW", 350);
	Expect(conflict.evicted.size() == 1 && conflict.evicted.front().cause == FlushCause::Conflict,
		"conflicting text must not count as a timeout");
	Observe(markers, "116", "FLEX-A", "ALPHA", "Part: [2/2] RESET", 400);
	const auto reset = markers.DrainAll();
	Expect(reset.size() == 1 && reset.front().cause == FlushCause::Reset && reset.front().partNumber == 2,
		"reset must preserve the numbered part and cause");

	auto nested = pdw::multipart::MultipartReassembler::ForPaging(5119);
	Observe(nested, "101", "FLEX-A", "ALPHA", "[2/2] END", 1000);
	Observe(nested, "102", "POCSAG", "ALPHA", "[2/2] CONTROL", 1000);
	const auto expired = nested.DrainExpired(181000);
	Expect(expired.size() == 1 && expired.front().address == "102" && expired.front().cause == FlushCause::Timeout,
		"numbered FLEX text must not expire while a header chain can still complete");
	const auto completed = Observe(nested, "101", "FLEX-B", "ALPHA", "[1/2] START", 241000);
	Expect(completed.assembled && completed.text == "START END" && completed.evicted.empty(),
		"a split first part completing at the FLEX deadline must produce a single row");
	Observe(nested, "103", "FLEX-A", "ALPHA", "[1/2] OLD", 250000);
	const auto stale = Observe(nested, "103", "FLEX-A", "ALPHA", "[2/2] NEW", 490001);
	Expect(!stale.assembled && stale.evicted.size() == 1 && stale.evicted.front().text == "[1/2] OLD",
		"an expired numbered part must never be guessed into a later message");

	pdw::multipart::MultipartReassembler reassembler(4, 100, 128, 8);

	pdw::multipart::MultipartResult result = Observe(reassembler,
		"1234567", "POCSAG", "ALPHA", "ordinary message", 1);
	Expect(result.status == pdw::multipart::MULTIPART_NOT_RECOGNIZED,
		"ordinary messages are not buffered");

	result = Observe(reassembler, "1234567", "POCSAG", "ALPHA",
		"Part 1 of 2: Road closed", 2, 3);
	Expect(result.status == pdw::multipart::MULTIPART_BUFFERED,
		"first text part is buffered");
	Expect(reassembler.ActiveCount() == 1, "one multipart chain is active");
	result = Observe(reassembler, "1234567", "POCSAG", "ALPHA",
		"Traffic diverted [Part 2 of 2]", 3, 4);
	Expect(result.status == pdw::multipart::MULTIPART_ASSEMBLED && result.assembled,
		"complete text chain assembles");
	Expect(result.text == "Road closed Traffic diverted",
		"part markers are removed and payload follows part order");
	Expect(result.totalParts == 2, "assembled result reports total parts");
	Expect(result.address == "1234567" && result.displayTime == "2",
		"assembled result retains Part 1 identity rather than the completing part");
	Expect(result.colors.size() == result.text.size(),
		"assembled text retains aligned display colours");

	result = Observe(reassembler, "7654321", "FLEX", "ALPHA",
		"PART #3 OF 3 - final", 10);
	Expect(result.status == pdw::multipart::MULTIPART_BUFFERED,
		"out-of-order final part is buffered");
	Observe(reassembler, "7654321", "FLEX", "ALPHA", "Part 1 of 3 first", 11);
	result = Observe(reassembler, "7654321", "FLEX", "ALPHA",
		"second - part 2 of 3", 12);
	Expect(result.status == pdw::multipart::MULTIPART_ASSEMBLED,
		"out-of-order explicit parts assemble when the gap arrives");
	Expect(result.text == "first second final", "out-of-order payload is ordered");
	Expect(result.displayTime == "11",
		"out-of-order assembly still takes visible details from Part 1");

	result = Observe(reassembler, "1111111", "POCSAG", "ALPHA",
		"Part 1 of 2 hello", 20);
	Expect(result.status == pdw::multipart::MULTIPART_BUFFERED, "duplicate fixture starts");
	result = Observe(reassembler, "1111111", "POCSAG", "ALPHA",
		"Part 1 of 2 hello", 21);
	Expect(result.status == pdw::multipart::MULTIPART_DUPLICATE,
		"identical repeated part is ignored");
	result = Observe(reassembler, "1111111", "POCSAG", "NUMERIC",
		"Part 2 of 2 separate", 22);
	Expect(result.status == pdw::multipart::MULTIPART_BUFFERED,
		"message type isolates chains for one capcode");

	result = Observe(reassembler, "2222222", "POCSAG", "ALPHA",
		"Part 2 of 2 first version", 30);
	Expect(result.status == pdw::multipart::MULTIPART_BUFFERED, "conflict fixture starts");
	result = Observe(reassembler, "2222222", "POCSAG", "ALPHA",
		"Part 2 of 2 changed version", 31);
	Expect(result.status == pdw::multipart::MULTIPART_CONFLICT,
		"conflicting same-number content is never guessed");

	pdw::multipart::MultipartReassembler expiry(2, 10, 128, 8);
	Observe(expiry, "3333333", "POCSAG", "ALPHA", "Part 1 of 2 old", 1);
	result = Observe(expiry, "3333333", "POCSAG", "ALPHA", "Part 2 of 2 new", 12);
	Expect(result.status == pdw::multipart::MULTIPART_BUFFERED,
		"expired content is not mixed into a later part");
	result = Observe(expiry, "3333333", "POCSAG", "ALPHA", "Part 1 of 2 fresh", 13);
	Expect(result.status == pdw::multipart::MULTIPART_ASSEMBLED &&
		result.text == "fresh new", "a fresh chain can complete after expiry");

	pdw::multipart::MultipartReassembler bounded(1, 100, 128, 8);
	Observe(bounded, "4444444", "POCSAG", "ALPHA", "Part 1 of 2 one", 1);
	result = Observe(bounded, "5555555", "POCSAG", "ALPHA", "Part 1 of 2 two", 2);
	Expect(result.status == pdw::multipart::MULTIPART_CAPACITY_REACHED,
		"bounded cache fails closed when full");

	pdw::multipart::MultipartReassembler shortText(2, 100, 5, 8);
	Observe(shortText, "6666666", "POCSAG", "ALPHA", "Part 1 of 2 abc", 1);
	result = Observe(shortText, "6666666", "POCSAG", "ALPHA", "Part 2 of 2 def", 2);
	Expect(result.status == pdw::multipart::MULTIPART_ASSEMBLED && result.truncated,
		"assembled text respects its byte bound");
	Expect(result.text == "abc d", "bounded assembly truncates deterministically");

	result = Observe(reassembler, "7777777", "POCSAG", "ALPHA", "Part 0 of 2 bad", 40);
	Expect(result.status == pdw::multipart::MULTIPART_INVALID,
		"invalid part ranges are rejected without guessing");
	result = Observe(reassembler, "7777777", "POCSAG", "ALPHA", "Part 1 of 99 bad", 41);
	Expect(result.status == pdw::multipart::MULTIPART_INVALID,
		"unbounded part counts are rejected");

	reassembler.Reset();
	Expect(reassembler.ActiveCount() == 0, "reset removes pending multipart state");

	// Hold policy, lossless DrainExpired/evicted rawText preservation, and resilient markers.
	Expect(pdw::multipart::ShouldHoldOriginalPart(pdw::multipart::MULTIPART_BUFFERED) &&
		pdw::multipart::ShouldHoldOriginalPart(pdw::multipart::MULTIPART_DUPLICATE) &&
		pdw::multipart::ShouldHoldOriginalPart(pdw::multipart::MULTIPART_ASSEMBLED) &&
		!pdw::multipart::ShouldHoldOriginalPart(pdw::multipart::MULTIPART_NOT_RECOGNIZED) &&
		!pdw::multipart::ShouldHoldOriginalPart(pdw::multipart::MULTIPART_CONFLICT),
		"multipart hold policy suppresses buffered parts while keeping unrecognized/conflict fallbacks");

	{
		pdw::multipart::MultipartReassembler lossyCheck(8, 50, 256, 8);
		Observe(lossyCheck, "8880001", "FLEX-A", "ALPHA", "Synthetic body (Part 1 of 2)", 100);
		std::vector<pdw::multipart::MultipartResult> drained = lossyCheck.DrainExpired(160);
		Expect(drained.size() == 1 && drained[0].isPartialFlush && !drained[0].assembled &&
			drained[0].text == "Synthetic body (Part 1 of 2)",
			"expired incomplete multipart page flushes verbatim with original Part marker intact");

		// Damaged edge "(P)rt 1 of 2)" and "(Part?1 of 2)" and anchored "[1/2]" assemble cleanly,
		// while mid-sentence "(1/2 km)" and dates "04/12/2026" are NOT falsely buffered.
		Expect(Observe(lossyCheck, "8880002", "FLEX-A", "ALPHA",
			"SYNTHETIC DISPATCH 04/12/2026 AT (1/2 KM) MARK", 200).status ==
			pdw::multipart::MULTIPART_NOT_RECOGNIZED,
			"dates and mid-sentence fractions are never mistaken for multipart markers");

		Expect(Observe(lossyCheck, "8880003", "FLEX-A", "ALPHA",
			"SYNTHETIC ALPHA FIRST HALF (P)rt 1 of 2)", 300).status ==
			pdw::multipart::MULTIPART_BUFFERED,
			"1-char bit-error corrupted edge '(P)rt 1 of 2)' is recognized and buffered");
		result = Observe(lossyCheck, "8880003", "FLEX-A", "ALPHA",
			"SECOND HALF :(Part?2 of 2)", 305);
		Expect(result.assembled &&
			result.text == "SYNTHETIC ALPHA FIRST HALF SECOND HALF",
			"bit-error damaged edge Part markers assemble cleanly and strip markers");

		Expect(Observe(lossyCheck, "8880004", "FLEX-A", "ALPHA",
			"[1/2] SYNTHETIC BRACKET START", 400).status ==
			pdw::multipart::MULTIPART_BUFFERED,
			"anchored leading [1/2] marker is buffered");
		result = Observe(lossyCheck, "8880004", "FLEX-A", "ALPHA",
			"AND BRACKET FINISH [2/2]", 405);
		Expect(result.assembled &&
			result.text == "SYNTHETIC BRACKET START AND BRACKET FINISH",
			"anchored [1/2] + [2/2] markers assemble cleanly");

		// Corrupted separator byte after "of" ("(Part 1 o.a2)") and corrupted opening
		// "(Part" prefix ("??a.a?] 2 of 2)") must still pair without false positives on prose.
		Expect(Observe(lossyCheck, "8880005", "FLEX-A", "ALPHA",
			"SYNTHETIC BODY ONE (Part 1 o.a2)", 500).status ==
			pdw::multipart::MULTIPART_BUFFERED,
			"bit-error corrupted space after 'of' in edge bracket is recognized");
		result = Observe(lossyCheck, "8880005", "FLEX-A", "ALPHA",
			"SYNTHETIC BODY TWO ??a.a?] 2 of 2)", 505);
		Expect(result.assembled &&
			result.text == "SYNTHETIC BODY ONE SYNTHETIC BODY TWO",
			"damaged-prefix trailing '2 of 2)' pairs with Part 1 cleanly");
		Expect(Observe(lossyCheck, "8880006", "FLEX-A", "ALPHA",
			"SYNTHETIC CREW OUT OF 2 UNITS)", 510).status ==
			pdw::multipart::MULTIPART_NOT_RECOGNIZED,
			"ordinary prose ending near 'of 2' without damaged marker is never buffered");
	}

	{
		// Regression: retransmitted Part 1 or Part 2 arriving after clean assembly
		// must be suppressed as MULTIPART_DUPLICATE rather than flushed as a stray
		// split half, while distinct new messages to the same capcode still assemble.
		pdw::multipart::MultipartReassembler dedup(128, 180000, 5119, 32, 256, 240000);
		Expect(Observe(dedup, "9990001", "FLEX-A", "ALPHA",
			"SYNTHETIC INCIDENT FIRST HALF (Part 1 of 2)", 1000).status ==
			pdw::multipart::MULTIPART_BUFFERED,
			"initial Part 1 buffered");
		result = Observe(dedup, "9990001", "FLEX-A", "ALPHA",
			"SYNTHETIC INCIDENT SECOND HALF (Part 2 of 2)", 105000);
		Expect(result.assembled &&
			result.text == "SYNTHETIC INCIDENT FIRST HALF SYNTHETIC INCIDENT SECOND HALF",
			"busy-period 104-second delayed Part 2 assembles within extended window");

		Expect(Observe(dedup, "9990001", "FLEX-A", "ALPHA",
			"SYNTHETIC INCIDENT SECOND HALF (Part 2 of 2)", 110000).status ==
			pdw::multipart::MULTIPART_DUPLICATE && dedup.ActiveCount() == 0,
			"retransmitted Part 2 after completion is suppressed instead of becoming a stray half");
		Expect(Observe(dedup, "9990001", "FLEX-A", "ALPHA",
			"SYNTHETIC INCIDENT FIRST HALF (Part 1 of 2)", 112000).status ==
			pdw::multipart::MULTIPART_DUPLICATE && dedup.ActiveCount() == 0,
			"retransmitted Part 1 after completion is suppressed instead of becoming a stray half");

		// A new distinct message to the same capcode shortly afterward must NOT be dropped.
		Expect(Observe(dedup, "9990001", "FLEX-A", "ALPHA",
			"DIFFERENT DISPATCH ONE (Part 1 of 2)", 115000).status ==
			pdw::multipart::MULTIPART_BUFFERED,
			"distinct new multipart message on same capcode is never blocked by completion cache");
		for (const char* repeated : {"SYNTHETIC INCIDENT SECOND HALF [2/2]", "[1/2] SYNTHETIC INCIDENT FIRST HALF"})
		{
			result = Observe(dedup, "9990001", "FLEX-D", "ALPHA", repeated, 116000);
			Expect(result.status == pdw::multipart::MULTIPART_DUPLICATE && result.evicted.empty() &&
				dedup.ActiveCount() == 1, "a late repeat cannot finish or replace a newer chain");
		}
		result = Observe(dedup, "9990001", "FLEX-C", "ALPHA",
			"DIFFERENT DISPATCH TWO (Part 2 of 2)", 120000);
		Expect(result.assembled && result.protocol == "FLEX-A" &&
			result.text == "DIFFERENT DISPATCH ONE DIFFERENT DISPATCH TWO",
			"cross-phase FLEX-A + FLEX-C multipart parts assemble cleanly while keeping Part 1 phase");

		// POCSAG stays isolated from FLEX even for the same capcode.
		Expect(Observe(dedup, "9990002", "FLEX-A", "ALPHA",
			"FLEX PART ONE (Part 1 of 2)", 130000).status ==
			pdw::multipart::MULTIPART_BUFFERED, "FLEX part buffered");
		Expect(Observe(dedup, "9990002", "POCSAG", "ALPHA",
			"POCSAG PART TWO (Part 2 of 2)", 131000).status ==
			pdw::multipart::MULTIPART_BUFFERED && dedup.ActiveCount() == 2,
			"FLEX and POCSAG multipart chains remain isolated");

		// Expiry of completion cache permits exact replay later.
		Expect(Observe(dedup, "9990001", "FLEX-A", "ALPHA",
			"SYNTHETIC INCIDENT FIRST HALF (Part 1 of 2)", 400000).status ==
			pdw::multipart::MULTIPART_BUFFERED,
			"expired completion entry permits later reuse");
	}

	{
		pdw::multipart::MultipartReassembler compact;
		Observe(compact, "1000001", "FLEX-B", "ALPHA", "(Part2of2) tail", 100);
		result = Observe(compact, "1000001", "FLEX-D", "ALPHA", "Part: 1/2 head", 101);
		Expect(result.assembled && result.text == "head tail" && result.colors.size() == 9,
			"compact reversed markers survive a change of FLEX phase");
		Expect(Observe(compact, "???????", "FLEX-A", "ALPHA", "[1/2] one", 102).status ==
			pdw::multipart::MULTIPART_INVALID && compact.ActiveCount() == 0,
			"unknown recipients do not share a multipart key");
		Expect(Observe(compact, "1000002", "POCSAG", "ALPHA", "sparepart1of2 stock", 103).status ==
			pdw::multipart::MULTIPART_NOT_RECOGNIZED, "embedded words do not trigger a hold");
		for (const char* ordinary : {"Meet (Gate 1 of 2)", "SYNTHETIC (Park 1 of 2)",
			"Page 1/2/2026 issued", "SYNTHETIC (unit 1 of 2)", "cost [1/2)",
			"test [Part 1 of 2)", "test (P)rt 1 of 2]", "test ( Part 1 / 2 ]"})
			Expect(Observe(compact, "1000002", "FLEX-A", "ALPHA", ordinary, 104).status ==
				pdw::multipart::MULTIPART_NOT_RECOGNIZED, "unrelated prose, dates and mismatched brackets are not parts");
		Observe(compact, "1000002", "FLEX-D", "ALPHA", "head ( Part 1 / 2 )", 105);
		result = Observe(compact, "1000002", "FLEX-B", "ALPHA", "[ Page 2 of 2 ] tail", 106);
		Expect(result.assembled && result.text == "head tail", "spaced brackets are removed as a pair");
		for (int number = 12; number > 0; --number)
			result = Observe(compact, "1000002", "POCSAG", "ALPHA",
				"[" + std::to_string(number) + "/12] unit", 200 - number);
		Expect(result.assembled && result.totalParts == 12, "double digit bounded bracket fragments join");
	}

	std::cout << "Multipart message reassembly core tests passed\n";
	return 0;
}
