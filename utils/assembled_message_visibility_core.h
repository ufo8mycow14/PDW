#ifndef PDW_ASSEMBLED_MESSAGE_VISIBILITY_CORE_H
#define PDW_ASSEMBLED_MESSAGE_VISIBILITY_CORE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pdw
{
namespace assembled
{

enum class Copy { Ordinary, Joined, Incomplete };

struct Panes
{
	bool monitor;
	bool filtered;
	bool Any() const { return monitor || filtered; }
};

struct Visibility
{
	Panes show;
	bool repeat;
};

class VisibilityGuard
{
public:
	explicit VisibilityGuard(std::size_t maximumEntries = 64,
		std::uint64_t timeoutMs = 120000);

	Visibility Route(Copy copy, const std::string& text,
		const std::string& messageType, std::uint64_t observedAtMs, Panes requested,
		const std::string& address = std::string());
	void Reset();

private:
	struct Entry
	{
		std::string address;
		std::string text;
		std::string messageType;
		std::uint64_t observedAtMs;
		Panes visible;
	};

	void Expire(std::uint64_t nowMs);
	std::vector<Entry> entries_;
	std::size_t maximumEntries_;
	std::uint64_t timeoutMs_;
};

} // namespace assembled
} // namespace pdw

#endif
