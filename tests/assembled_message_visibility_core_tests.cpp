#include "assembled_message_visibility_core.h"

#include <cstdlib>
#include <iostream>

using pdw::assembled::Copy;

namespace
{
	void Expect(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << "FAILED: " << message << '\n';
		std::exit(1);
	}

	void CheckRoutes()
	{
		for (unsigned sequence = 0; sequence < 46656; ++sequence)
		{
			pdw::assembled::VisibilityGuard guard;
			unsigned remaining = sequence, seen = 0;
			for (unsigned step = 0; step < 6; ++step)
			{
				const unsigned request = 1 + remaining % 3;
				const bool assembled = remaining % 6 >= 3;
				remaining /= 6;
				const auto delivery = guard.Route(assembled ? Copy::Joined : Copy::Ordinary, "alert", "ALPHA", step,
					{(request & 1) != 0, (request & 2) != 0});
				const unsigned actual = (delivery.show.monitor ? 1u : 0u) | (delivery.show.filtered ? 2u : 0u);
				Expect(actual == (assembled ? request & ~seen : request),
					"only previously served panes may suppress a join");
				Expect(delivery.repeat == (assembled && seen != 0),
					"drawing in a new pane must not authorise repeated outputs");
				seen |= request;
			}
		}
	}
}

int main()
{
	pdw::assembled::VisibilityGuard guard(4, 100);
	const pdw::assembled::Panes both{true, true};
	Expect(!guard.Route(Copy::Ordinary, "alert", "ALPHA", 1, both).repeat,
		"an ordinary message is accepted");
	Expect(!guard.Route(Copy::Joined, "alert", "ALPHA", 2, both).show.Any(),
		"an assembled copy of an already visible message is suppressed");
	Expect(!guard.Route(Copy::Ordinary, "alert", "ALPHA", 3, both).repeat,
		"ordinary repeated traffic remains visible");
	Expect(!guard.Route(Copy::Joined, "different", "ALPHA", 4, both).repeat,
		"a distinct assembled payload is accepted");
	Expect(!guard.Route(Copy::Joined, "different", "ALPHA", 5, both).show.Any(),
		"the same assembled payload and capcode is emitted only once");
	Expect(!guard.Route(Copy::Joined, "different", "ALPHA", 5, both, "1001").repeat,
		"identical text for a distinct capcode is accepted");
	Expect(!guard.Route(Copy::Joined, "different", "ALPHA", 6, both, "1001").show.Any(),
		"repeated assembled payload for the same capcode is suppressed");
	Expect(!guard.Route(Copy::Joined, "different", "ALPHA", 6, both, "1002").repeat,
		"identical text sent to a second capcode within 120s is never suppressed or undercounted");
	Expect(!guard.Route(Copy::Joined, "alert", "NUMERIC", 6, both).repeat,
		"message type keeps unrelated payload formats distinct");
	Expect(!guard.Route(Copy::Joined, "alert", "ALPHA", 104, both).repeat,
		"expired content does not suppress later traffic");
	guard.Reset();
	Expect(!guard.Route(Copy::Joined, "different", "ALPHA", 105, both).repeat,
		"reset clears remembered visible messages");
	guard.Route(Copy::Ordinary, "test", "ALPHA", 106, {true, false});
	const auto remaining = guard.Route(Copy::Joined, "test", "ALPHA", 205, both);
	Expect(remaining.repeat && !remaining.show.monitor && remaining.show.filtered,
		"a monitor-only copy must not hide the filtered join");
	Expect(!guard.Route(Copy::Joined, "test", "ALPHA", 206, both).repeat,
		"a new pane does not extend the original timeout");
	pdw::assembled::VisibilityGuard single(1, 100);
	single.Route(Copy::Ordinary, "old", "ALPHA", 0, both);
	single.Route(Copy::Joined, "new", "ALPHA", 1, {false, false});
	Expect(!single.Route(Copy::Joined, "old", "ALPHA", 2, both).show.Any(), "an invisible row cannot evict a visible one");
	single.Route(Copy::Joined, "new", "ALPHA", 3, both);
	Expect(!single.Route(Copy::Joined, "old", "ALPHA", 4, both).repeat, "capacity evicts the oldest visible row");
	const auto partial = single.Route(Copy::Incomplete, "partial", "ALPHA", 5, both);
	const auto full = single.Route(Copy::Joined, "partial", "ALPHA", 6, both);
	Expect(!partial.repeat && partial.show.monitor && partial.show.filtered, "incomplete rows stay visible");
	Expect(full.repeat && full.show.monitor && full.show.filtered,
		"a partial cannot hide the first complete join or authorise repeated outputs");
	Expect(!single.Route(Copy::Joined, "partial", "ALPHA", 7, both).show.Any(), "complete copies stay suppressed");
	CheckRoutes();

	std::cout << "46,656 six-arrival pane sequences passed\n";
	return 0;
}
