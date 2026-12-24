#ifdef NDEBUG
#undef NDEBUG
#endif
#include "smtp_message_core.h"

#include <cassert>
#include <string>

int main()
{
	const std::string reply = "250-First\r\n250-Second\r\n250 OK\r\n";
	for (std::size_t split = 1; split < reply.size(); ++split)
	{
		pdw::SmtpReply parser;
		assert(parser.Append(reply.data(), split) == 0);
		assert(parser.Append(reply.data() + split, reply.size() - split) == 250);
	}
	for (const std::string& invalid : { std::string("2\n"), std::string("22X text\n"),
		std::string("250-First\n550 second\n"), std::string("220!bad\n"), std::string("250\rX\n"),
		std::string("250 OK\r\n250 again\r\n"), std::string("250 \0x\n", 7), std::string(4096, '0') })
		assert(pdw::SmtpReply().Append(invalid.data(), invalid.size()) == -1);
	assert(pdw::SmtpReply().Append("334\r\n", 5) == 334);
	assert(pdw::SmtpReply().Append("550 No\n", 7) == 550);
	const std::string maximal = "250 " + std::string(4089, 'x') + "\r\n";
	assert(pdw::SmtpReply().Append(maximal.data(), maximal.size()) == 250);
	std::string message;
	assert(!pdw::SmtpAppendField(message, nullptr, 32));
	assert(pdw::SmtpAppendField(message, "12345", 32));
	assert(pdw::SmtpAppendField(message, "Fire", 32, "- "));
	assert(message == "12345 - Fire ");

	std::string bounded;
	assert(pdw::SmtpAppendField(bounded, "123456789", 5));
	assert(bounded == "12345");
	assert(!pdw::SmtpAppendField(bounded, "ignored", 5));

	const unsigned char separator = 0xBB;
	const char legacy[] = { 'O', 'n', 'e', static_cast<char>(separator), 'T', 'w', 'o', 0 };
	const pdw::SmtpMessageParts parts =
		pdw::SmtpSplitLegacyMessage(legacy, separator, 64);
	assert(parts.subject == "One - Two");
	assert(parts.body == "One\nTwo");

	const pdw::SmtpMessageParts truncated =
		pdw::SmtpSplitLegacyMessage("abcdefgh", separator, 4);
	assert(truncated.subject == "abcd");
	assert(truncated.body == "abcd");

	assert(pdw::SmtpSanitizeHeader("first\r\nBcc: injected") ==
		"first  Bcc: injected");
	assert(pdw::SmtpDotStuff(".first\r\nnormal\n..third") ==
		"..first\r\nnormal\n...third");
	assert(pdw::SmtpDotStuff("plain") == "plain");
	assert(pdw::SmtpNormalizeCrlf("line1\n.line2\r\nline3\r.line4") ==
		"line1\r\n.line2\r\nline3\r\n.line4");
	assert(pdw::SmtpDotStuff(pdw::SmtpNormalizeCrlf("alpha\n.\nbeta")) ==
		"alpha\r\n..\r\nbeta");

	assert(pdw::SmtpIsSafeMailbox("operator@example.com"));
	assert(pdw::SmtpIsSafeMailbox("first.last+tag@sub.example.com"));
	for (const std::string& badMailbox : {
		std::string(""), std::string("a@b.com>"), std::string("<a@b.com"),
		std::string("a b@c.com"), std::string("a\tb@c.com"), std::string("a@b.com;c@d.com"),
		std::string("a@b.com,c@d.com"), std::string("a@b.com\r\nQUIT"),
		std::string("a@b.com\n"), std::string("a@b.com\0extra", 13), std::string("a\x7f@b.com") })
		assert(!pdw::SmtpIsSafeMailbox(badMailbox));

	return 0;
}
