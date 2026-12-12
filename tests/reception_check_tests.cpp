#include "reception_check.h"

#include <cstdlib>
#include <iostream>

namespace
{
	using pdw::display::ReceptionCheck;
	using pdw::display::ReceptionReading;
	using State = ReceptionCheck::State;

	void Require(bool condition, const char* description)
	{
		if (condition) return;
		std::cerr << description << '\n';
		std::exit(EXIT_FAILURE);
	}

	void CheckInterrupt(const ReceptionReading& start, const ReceptionReading& active, const ReceptionReading& changed)
	{
		ReceptionCheck check;
		check.Start(start);
		check.Observe(active);
		check.Observe(changed, true);
		check.Observe(active);
		Require(check.Status() == State::Interrupted && !check.Changes().rows && !check.Changes().drops,
			"An interrupted interval must not return stale or wrapped counts");
		check.Start(changed);
		Require(check.Status() == State::Running && !check.Changes().timeMs, "Fresh check after interruption");
	}
}

int main()
{
	const ReceptionReading start{0xffffff00ULL, 23, 10, 4, 3, 500, 80, 9, 750, 12, 19, 1, 3, false};
	const ReceptionReading active{0xffffff00ULL + 86401000, 25, 11, 4, 3, 530, 105, 12, 830, 37, 24, 2, 3, false};
	ReceptionCheck check;
	check.Observe(start, true);
	Require(check.Status() == State::Idle, "Refresh cannot start a check");
	check.Start(start);
	check.Observe(start);
	Require(!check.Changes().timeMs && !check.Changes().matched && !check.Changes().incomplete, "Excluded previous counts");
	check.Observe(active);
	const auto& changes = check.Changes();
	Require(changes.timeMs == 86401000 && changes.drops == 2 && changes.discards == 1, "Clock rollover or queue deltas");
	Require(changes.rows == 30 && changes.joined == 25 && changes.incomplete == 3, "Incorrect display counts");
	Require(changes.matched == 80 && changes.repaired == 25 && changes.failed == 5 && changes.conflicts == 1,
		"FLEX checks must stay separate from display counts");
	check.Observe(active, true);
	check.Observe(start);
	Require(check.Status() == State::Finished && changes.rows == 30 && changes.timeMs == 86401000, "Finish must freeze results");
	check.Start(active);
	Require(check.Status() == State::Running && !changes.rows && !changes.joined && !changes.failed, "Fresh check includes old activity");
	check = {};
	Require(check.Status() == State::Idle && !changes.timeMs, "Clear must return to idle");
	for (auto field : {&ReceptionReading::rows, &ReceptionReading::joined, &ReceptionReading::incomplete,
		&ReceptionReading::matched, &ReceptionReading::repaired, &ReceptionReading::failed, &ReceptionReading::conflicts})
	{
		auto changed = active;
		--(changed.*field);
		CheckInterrupt(start, active, changed);
	}
	for (auto field : {&ReceptionReading::timeMs, &ReceptionReading::drops, &ReceptionReading::discards})
	{
		auto changed = active;
		--(changed.*field);
		CheckInterrupt(start, active, changed);
	}
	auto changed = active;
	++changed.starts;
	CheckInterrupt(start, active, changed);
	changed = active;
	++changed.stops;
	CheckInterrupt(start, active, changed);
	changed = active;
	changed.source = 2;
	CheckInterrupt(start, active, changed);
	changed = active;
	changed.replay = true;
	CheckInterrupt(start, active, changed);
	std::cout << "Check lifecycle, day-long deltas and 14 interruption conditions passed\n";
	return 0;
}
