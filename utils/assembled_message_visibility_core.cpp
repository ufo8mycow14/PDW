#include "assembled_message_visibility_core.h"

#include <algorithm>

namespace pdw
{
namespace assembled
{

VisibilityGuard::VisibilityGuard(std::size_t maximumEntries,
	std::uint64_t timeoutMs)
	: maximumEntries_(maximumEntries), timeoutMs_(timeoutMs)
{
}

Visibility VisibilityGuard::Route(Copy copy, const std::string& text,
	const std::string& messageType, std::uint64_t observedAtMs, Panes requested,
	const std::string& address)
{
	Expire(observedAtMs);
	Entry* latest = nullptr;
	if (copy == Copy::Joined)
	{
		for (auto& entry : entries_)
		{
			if (entry.address != address || entry.text != text || entry.messageType != messageType) continue;
			latest = &entry;
			if (entry.visible.monitor) requested.monitor = false;
			if (entry.visible.filtered) requested.filtered = false;
			if (!requested.Any()) return {requested, true};
		}
	}
	if (latest)
	{
		if (requested.monitor) latest->visible.monitor = true;
		if (requested.filtered) latest->visible.filtered = true;
		return {requested, true};
	}
	if (maximumEntries_ && requested.Any())
	{
		if (entries_.size() >= maximumEntries_) entries_.erase(entries_.begin());
		const Panes complete = copy == Copy::Incomplete ? Panes{} : requested;
		entries_.push_back({address, text, messageType, observedAtMs, complete});
	}
	return {requested, false};
}

void VisibilityGuard::Reset()
{
	entries_.clear();
}

void VisibilityGuard::Expire(std::uint64_t nowMs)
{
	entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [this, nowMs](const Entry& entry) {
		return nowMs >= entry.observedAtMs && nowMs - entry.observedAtMs >= timeoutMs_;
	}), entries_.end());
}

} // namespace assembled
} // namespace pdw
