#ifndef PDW_RECEPTION_CHECK_H
#define PDW_RECEPTION_CHECK_H

#include <cstdint>

namespace pdw { namespace display {

struct ReceptionReading
{
	std::uint64_t timeMs = 0, drops = 0, discards = 0, starts = 0, stops = 0;
	unsigned long rows = 0, joined = 0, incomplete = 0;
	unsigned long matched = 0, repaired = 0, failed = 0, conflicts = 0;
	int source = 0;
	bool replay = false;

	bool Continues(const ReceptionReading& previous) const
	{
		return source == previous.source && replay == previous.replay && starts == previous.starts && stops == previous.stops &&
			timeMs >= previous.timeMs && drops >= previous.drops && discards >= previous.discards &&
			rows >= previous.rows && joined >= previous.joined && incomplete >= previous.incomplete &&
			matched >= previous.matched && repaired >= previous.repaired && failed >= previous.failed && conflicts >= previous.conflicts;
	}
};

class ReceptionCheck
{
public:
	enum class State { Idle, Running, Finished, Interrupted };

	State Status() const { return state_; }
	const ReceptionReading& Changes() const { return changes_; }

	void Start(const ReceptionReading& sample)
	{
		first_ = latest_ = sample;
		changes_ = {};
		state_ = State::Running;
	}

	void Observe(const ReceptionReading& sample, bool finish = false)
	{
		if (state_ != State::Running) return;
		if (!sample.Continues(latest_))
		{
			state_ = State::Interrupted;
			changes_ = {};
			return;
		}
		latest_ = sample;
		changes_.timeMs = sample.timeMs - first_.timeMs;
		changes_.drops = sample.drops - first_.drops;
		changes_.discards = sample.discards - first_.discards;
		changes_.rows = sample.rows - first_.rows;
		changes_.joined = sample.joined - first_.joined;
		changes_.incomplete = sample.incomplete - first_.incomplete;
		changes_.matched = sample.matched - first_.matched;
		changes_.repaired = sample.repaired - first_.repaired;
		changes_.failed = sample.failed - first_.failed;
		changes_.conflicts = sample.conflicts - first_.conflicts;
		if (finish) state_ = State::Finished;
	}

private:
	State state_ = State::Idle;
	ReceptionReading first_{}, latest_{}, changes_{};
};

} }
#endif
