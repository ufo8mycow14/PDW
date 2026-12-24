#include "smtp_message_core.h"

#include <algorithm>
#include <cstring>

namespace pdw {

int SmtpReply::Append(const char* bytes, std::size_t length)
{
	if (!bytes || !length || length > 4095 - received_) return result_ = -1;
	received_ += length;
	for (std::size_t index = 0; index < length; ++index)
	{
		const char current = bytes[index];
		if (result_ || !current || (carriageReturn_ && current != '\n')) return result_ = -1;
		if (current == '\r') { carriageReturn_ = true; continue; }
		if (current == '\n')
		{
			if (column_ < 3 || code_ < 200 || code_ > 599 || (expected_ && code_ != expected_))
				return result_ = -1;
			if (!continuation_) result_ = code_;
			expected_ = code_;
			code_ = 0;
			column_ = 0;
			continuation_ = carriageReturn_ = false;
			continue;
		}
		if (column_ < 3)
		{
			if (current < '0' || current > '9') return result_ = -1;
			code_ = code_ * 10 + current - '0';
		}
		else if (column_ == 3)
		{
			if (current != ' ' && current != '-') return result_ = -1;
			continuation_ = current == '-';
		}
		++column_;
	}
	if (!result_ && received_ == 4095) return result_ = -1;
	return result_;
}

namespace {

void AppendBounded(std::string& target, const char* value, std::size_t maxLength)
{
	if (!value || target.size() >= maxLength)
		return;

	const std::size_t available = maxLength - target.size();
	target.append(value, std::min(available, std::strlen(value)));
}

void AppendBoundedChar(std::string& target, char value, std::size_t maxLength)
{
	if (target.size() < maxLength)
		target.push_back(value);
}

} // namespace

bool SmtpAppendField(
	std::string& message,
	const char* value,
	std::size_t maxLength,
	const char* prefix,
	const char* suffix)
{
	if (!value || !value[0] || message.size() >= maxLength)
		return false;

	AppendBounded(message, prefix, maxLength);
	AppendBounded(message, value, maxLength);
	AppendBounded(message, suffix, maxLength);
	return true;
}

SmtpMessageParts SmtpSplitLegacyMessage(
	const char* message,
	unsigned char separator,
	std::size_t maxPartLength)
{
	SmtpMessageParts parts;
	if (!message)
		return parts;

	for (const unsigned char* cursor = reinterpret_cast<const unsigned char*>(message);
		*cursor;
		++cursor)
	{
		if (*cursor == separator)
		{
			AppendBounded(parts.subject, " - ", maxPartLength);
			AppendBoundedChar(parts.body, '\n', maxPartLength);
		}
		else
		{
			AppendBoundedChar(parts.subject, static_cast<char>(*cursor), maxPartLength);
			AppendBoundedChar(parts.body, static_cast<char>(*cursor), maxPartLength);
		}
	}

	return parts;
}

std::string SmtpSanitizeHeader(const std::string& value)
{
	std::string safe(value);
	std::replace(safe.begin(), safe.end(), '\r', ' ');
	std::replace(safe.begin(), safe.end(), '\n', ' ');
	return safe;
}

bool SmtpIsSafeMailbox(const std::string& mailbox)
{
	if (mailbox.empty()) return false;
	for (unsigned char ch : mailbox)
	{
		if (ch <= 0x20u || ch == 0x7Fu || ch == '<' || ch == '>' || ch == ';' || ch == ',')
			return false;
	}
	return true;
}

std::string SmtpNormalizeCrlf(const std::string& body)
{
	std::string normalized;
	normalized.reserve(body.size() + (body.size() / 16) + 2);
	for (std::size_t index = 0; index < body.size(); ++index)
	{
		const char ch = body[index];
		if (ch == '\r')
		{
			normalized.push_back('\r');
			normalized.push_back('\n');
			if (index + 1 < body.size() && body[index + 1] == '\n')
				++index;
		}
		else if (ch == '\n')
		{
			normalized.push_back('\r');
			normalized.push_back('\n');
		}
		else
		{
			normalized.push_back(ch);
		}
	}
	return normalized;
}

std::string SmtpDotStuff(const std::string& body)
{
	std::string escaped;
	escaped.reserve(body.size() + (body.size() / 32) + 1);

	bool atLineStart = true;
	for (const char value : body)
	{
		if (atLineStart && value == '.')
			escaped.push_back('.');

		escaped.push_back(value);
		atLineStart = value == '\n';
	}

	return escaped;
}

} // namespace pdw
