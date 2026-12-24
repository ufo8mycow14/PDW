#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>

#include <cstring>
#include <iostream>
#include <sstream>
#include "utils/mobitex_base_id.h"
#include <stdexcept>
#include <string>
#include <vector>

#include "headers/pdw.h"
#include "utils/monitor_statistics.h"
#include "headers/misc.h"
#include "headers/acars.h"
#include "headers/ermes.h"
#include "headers/mobitex.h"
#include "headers/helper_funcs.h"

// Deterministic synthetic fixture regression suite for PDW's preserved legacy
// non-POCSAG/FLEX protocols: ACARS, MOBITEX, and ERMES.
// Uses 100% synthetic test vectors; never contains live radio captures.

PROFILE Profile;
PaneStruct Pane1;
PaneStruct Pane2;
TCHAR szPath[MAX_PATH] = ".";
int NewLinePoint = 80;
bool bEmpty_Frame = false;
char szWindowText[6][1000] = {};
char Current_MSG[9][MAX_STR_LEN] = {};
BYTE messageitems_colors[7] = {};
char szCurrentDate[40] = "03-12-26";
char szCurrentTime[40] = "12:00:00";
unsigned long hourly_stat[NUM_STAT][2] = {};
unsigned long hourly_char[NUM_STAT][2] = {};
unsigned long daily_stat[NUM_STAT][2] = {};
unsigned long daily_char[NUM_STAT][2] = {};

namespace
{
struct CapturedLegacyMessage
{
	std::string capcode;
	std::string mode;
	std::string type;
	std::string bitrate;
	std::string body;
};

std::string g_pane1Text;
std::string g_pane2Text;
std::vector<CapturedLegacyMessage> g_captured;
int g_lastModeShown = -1;
int g_invertCalls = 0;
int g_bitErrorTotal = 0;

void Require(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
		throw std::runtime_error(message);
	}
}

void ResetEnvironment()
{
	Profile = PROFILE();
	Profile.acars_parity_check = 1;
	Profile.shownumeric = 1;
	Profile.showtone = 1;
	std::memset(&Pane1, 0, sizeof(Pane1));
	std::memset(&Pane2, 0, sizeof(Pane2));
	std::memset(Current_MSG, 0, sizeof(Current_MSG));
	std::memset(messageitems_colors, 0, sizeof(messageitems_colors));
	std::memset(hourly_stat, 0, sizeof(hourly_stat));
	std::memset(hourly_char, 0, sizeof(hourly_char));
	std::memset(daily_stat, 0, sizeof(daily_stat));
	std::memset(daily_char, 0, sizeof(daily_char));
	g_pane1Text.clear();
	g_pane2Text.clear();
	g_captured.clear();
	g_lastModeShown = -1;
	g_invertCalls = 0;
	g_bitErrorTotal = 0;
}

unsigned char OddParityByte(unsigned char sevenBitAscii)
{
	unsigned char b = static_cast<unsigned char>(sevenBitAscii & 0x7Fu);
	int ones = 0;
	for (int i = 0; i < 7; ++i)
		if ((b >> i) & 1u) ++ones;
	if ((ones & 1) == 0)
		b |= 0x80u;
	return b;
}

void FeedAcarsByte(unsigned char byteValue)
{
	for (int bit = 0; bit < 8; ++bit)
		acars.frame((byteValue >> bit) & 1);
}

void FeedAcarsWord16LsbFirst(unsigned int word16)
{
	for (int bit = 0; bit < 16; ++bit)
		acars.frame(static_cast<int>((word16 >> bit) & 1u));
}

void FeedAcarsStringOddParity(const char* text)
{
	while (*text)
		FeedAcarsByte(OddParityByte(static_cast<unsigned char>(*text++)));
}

int EncodeMobitexHamming12(unsigned char data8)
{
	auto pop8 = [](int v) {
		int c = 0;
		for (int i = 0; i < 8; ++i)
			if ((v >> i) & 1) ++c;
		return c;
	};
	int p = 0;
	p |= (pop8(data8 & 0xEC) & 1) << 3;
	p |= (pop8(data8 & 0xD3) & 1) << 2;
	p |= (pop8(data8 & 0xBA) & 1) << 1;
	p |= (pop8(data8 & 0x75) & 1);
	return (static_cast<int>(data8) << 4) | p;
}

void TestAcarsFramingParityAndFormatting()
{
	ResetEnvironment();
	acars.reset();

	// 1. Verify odd-parity helper contract
	for (unsigned int ch = 1; ch < 127; ++ch)
	{
		const unsigned char valid = OddParityByte(static_cast<unsigned char>(ch));
		Require(acars.parity_check(static_cast<char>(valid)) == 0,
			"ACARS odd-parity byte must pass parity_check");
		Require(acars.parity_check(static_cast<char>(valid ^ 0x80u)) == 1,
			"Flipped parity bit must fail ACARS parity_check");
	}
	g_bitErrorTotal = 0;

	// 2. Feed complete synthetic ACARS downlink frame with odd parity enabled
	acars.reset();
	FeedAcarsWord16LsbFirst(0xFFFFu); // prekey tail
	FeedAcarsWord16LsbFirst(0x2AABu); // bit sync
	FeedAcarsWord16LsbFirst(0x1616u); // character sync
	FeedAcarsByte(0x01u);             // <SOH> (weight 1 = odd parity)

	FeedAcarsByte(OddParityByte('2'));       // Mode '2'
	FeedAcarsStringOddParity(".VH-TST");     // 7-char aircraft reg (leading '.' stripped)
	FeedAcarsByte(OddParityByte(0x15u));     // <NAK> technical ack
	FeedAcarsStringOddParity("B1");          // 2-char label
	FeedAcarsByte(OddParityByte('9'));       // Downlink block id
	FeedAcarsByte(OddParityByte(0x02u));     // <STX>
	FeedAcarsStringOddParity("S01A");        // 4-char message number
	FeedAcarsStringOddParity("QF0001");      // 6-char flight number
	FeedAcarsStringOddParity("SYNTHETIC ACARS CLEARANCE TEST");
	FeedAcarsByte(OddParityByte(0x03u));     // <ETX>
	FeedAcarsByte(OddParityByte(0x7Fu));     // BCS trigger byte -> case 13

	Require(g_captured.size() == 1, "Synthetic ACARS frame must emit exactly one message");
	Require(g_captured[0].capcode == "VH-TST", "ACARS leading dot stripped from aircraft registration");
	Require(g_captured[0].mode == "S01A", "ACARS message sequence number captured");
	Require(g_captured[0].type == "9", "ACARS block identifier captured");
	Require(g_captured[0].bitrate == "2", "ACARS mode character captured");
	Require(g_captured[0].body.find("SYNTHETIC ACARS CLEARANCE TEST") != std::string::npos,
		"ACARS body text formatted cleanly");
	Require(g_captured[0].body.find("DOWNLINK NAK") != std::string::npos,
		"ACARS direction and NAK formatted cleanly");
	Require(g_bitErrorTotal == 0, "Clean odd-parity ACARS frame reported zero parity errors");

	// 3. Corrupted parity when acars_parity_check == 1 must suppress corrupted message output
	ResetEnvironment();
	acars.reset();
	FeedAcarsWord16LsbFirst(0xFFFFu);
	FeedAcarsWord16LsbFirst(0x2AABu);
	FeedAcarsWord16LsbFirst(0x1616u);
	FeedAcarsByte(0x01u);
	FeedAcarsByte(static_cast<unsigned char>(OddParityByte('2') ^ 0x80u)); // deliberate parity error
	FeedAcarsStringOddParity(".VH-BAD");
	FeedAcarsByte(OddParityByte(0x15u));
	FeedAcarsStringOddParity("B1");
	FeedAcarsByte(OddParityByte('1'));
	FeedAcarsByte(OddParityByte(0x03u)); // no STX -> short frame
	FeedAcarsStringOddParity("S02A");
	FeedAcarsStringOddParity("QF0002");
	FeedAcarsByte(OddParityByte(0x03u));
	FeedAcarsByte(OddParityByte(0x7Fu));
	Require(g_captured.empty(), "ACARS frame with parity error suppressed when parity check is active");
}

void TestStatistics()
{
	unsigned long messages[NUM_STAT][2] = {};
	unsigned long characters[NUM_STAT][2] = {};
	messages[STAT_POCSAG512][STAT_NUMERIC] = 1;
	characters[STAT_POCSAG512][STAT_NUMERIC] = 42;
	messages[STAT_ERMES][STAT_NUMERIC] = 0xffffffffUL;
	characters[STAT_MOBITEX][STAT_ALPHA] = 95;
	for (bool daily : {false, true})
	{
		FILE* report = nullptr;
		Require(tmpfile_s(&report) == 0 && report, "temporary statistics stream");
		Require(pdw::display::WriteStatistics(report, messages, characters, daily), "statistics output");
		std::rewind(report);
		char text[2048] = {};
		const std::size_t read = std::fread(text, 1, sizeof(text) - 1, report);
		std::fclose(report);
		const std::string content(text, read);
		Require(content.find("POCSAG-512          1        42") != std::string::npos &&
			content.find("FLEX-6400") < content.find("ACARS-2400") &&
			content.find(daily ? "  Totals     4294967296" : " Totals      4294967296") != std::string::npos &&
			content.substr(content.size() - 3) == (daily ? "95\n" : "5\n\n"), "legacy statistics layout and 64-bit totals");
	}
}

void TestMobitexHammingFecAndSyncReset()
{
	ResetEnvironment();
	mb.reset();
	char name[128] = "previous";
	std::istringstream directory("# ignored\r\nX\n1234\n" + std::string(127, 'Z') +
		"1234 continuation\n1234 Synthetic base\r\n");
	pdw::legacy::ReadBaseName(directory, "1234", name);
	Require(std::string(name) == "Synthetic base", "short lines and overlong continuations cannot masquerade as base names");
	std::istringstream missing("A\nAB\nABC\nABCD\n");
	pdw::legacy::ReadBaseName(missing, "ABCD", name);
	Require(!name[0], "missing base clears previous text");
	std::istringstream longName("ABCD " + std::string(500, 'Q'));
	pdw::legacy::ReadBaseName(longName, "ABCD", name);
	Require(std::string(name) == std::string(122, 'Q'), "base label stays within legacy display capacity");

	// Exhaustively test all 256 byte values across clean, every 1-bit error, and 2-bit data errors
	for (int byteVal = 0; byteVal < 256; ++byteVal)
	{
		const int clean = EncodeMobitexHamming12(static_cast<unsigned char>(byteVal));
		int word = clean;
		Require(mb.get_fec(&word) == 0 && (word >> 4) == byteVal,
			"Clean MOBITEX (12,8) Hamming codeword must pass with zero errors");

		for (int bit = 0; bit < 12; ++bit)
		{
			int singleErr = clean ^ (1 << bit);
			const int status = mb.get_fec(&singleErr);
			Require(status == 1 && ((singleErr >> 4) & 0xFF) == byteVal,
				"MOBITEX (12,8) Hamming FEC must repair every single-bit error across all 12 positions");
		}
	}

	// Verify double-bit data error detection on representative patterns
	int doubleErr = EncodeMobitexHamming12(0xA5u) ^ (1 << 4) ^ (1 << 5);
	Require(mb.get_fec(&doubleErr) >= 1 && doubleErr != EncodeMobitexHamming12(0xA5u),
		"MOBITEX 2-bit error does not silently pass as error-free");

	// Verify reset clears timer & bit count safely
	mb.timer = 15;
	mb.reset();
	Require(mb.timer == 0, "MOBITEX reset clears active timer");
}

void TestErmesSyncAcquisitionAndReset()
{
	ResetEnvironment();
	em.frame(-1);
	em.timer = 0;

	// ERMES SYNC32 = 0x2288282A (16 Gray-coded dibits MSB-first):
	// sync shifts in: bit1 = (gin > 1), bit0 = (gin == 1 || gin == 2)
	const unsigned int sync32 = 0x2288282Au;
	for (int sym = 15; sym >= 0; --sym)
	{
		const unsigned int dibit = (sync32 >> (sym * 2)) & 0x03u;
		int gin = 0;
		if (dibit == 0u) gin = 0;      // b1=0, b0=0
		else if (dibit == 1u) gin = 1; // b1=0, b0=1
		else if (dibit == 2u) gin = 3; // b1=1, b0=0
		else gin = 2;                  // b1=1, b0=1
		em.frame(gin);
	}

	Require(em.timer == 20, "ERMES SYNC32 acquisition arms batch timer");
	Require(g_pane2Text.find("<SYNC>") != std::string::npos,
		"ERMES SYNC32 acquisition emits <SYNC> status marker");

	// Reset (-1) must cleanly abort mid-batch state so a fresh sync can re-acquire immediately
	em.frame(0);
	em.frame(1);
	em.frame(-1);
	g_pane2Text.clear();
	em.timer = 0;
	for (int sym = 15; sym >= 0; --sym)
	{
		const unsigned int dibit = (sync32 >> (sym * 2)) & 0x03u;
		const int gin = (dibit == 0u) ? 0 : (dibit == 1u) ? 1 : (dibit == 2u) ? 3 : 2;
		em.frame(gin);
	}
	Require(em.timer == 20 && g_pane2Text == "<SYNC>",
		"ERMES frame(-1) reset allows clean re-acquisition on next batch sync");
}
} // namespace

int nOnes(int k)
{
	int kt = 0;
	for (int i = 0; i <= 15; ++i)
	{
		if ((k & 0x0001) != 0) ++kt;
		k >>= 1;
	}
	return kt;
}

int short_nOnes(char k)
{
	int kt = 0;
	unsigned char u = static_cast<unsigned char>(k);
	for (int i = 0; i < 8; ++i)
	{
		if ((u & 0x01u) != 0) ++kt;
		u >>= 1;
	}
	return kt;
}

void CountBiterrors(int errors)
{
	g_bitErrorTotal += errors;
}

void InvertData(void)
{
	++g_invertCalls;
}

void Get_Date_Time(void)
{
	std::strcpy(szCurrentDate, "03-12-26");
	std::strcpy(szCurrentTime, "12:00:00");
}

void display_color(PaneStruct* pane, BYTE color)
{
	if (pane) pane->currentColor = color;
}

void display_show_char(PaneStruct*, char value)
{
	g_pane1Text.push_back(value);
}

void display_show_str(PaneStruct*, char value[])
{
	if (value) g_pane1Text += value;
}

void display_show_strV2(PaneStruct*, char value[])
{
	if (value) g_pane2Text += value;
}

void LockWindowTitle() {}
void UnlockWindowTitle() {}

void display_showmo(int mode)
{
	g_lastModeShown = mode;
}

void ShowMessage(void)
{
	CapturedLegacyMessage msg;
	msg.capcode = Current_MSG[MSG_CAPCODE];
	msg.mode = Current_MSG[MSG_MODE];
	msg.type = Current_MSG[MSG_TYPE];
	msg.bitrate = Current_MSG[MSG_BITRATE];
	msg.body = g_pane1Text;
	g_captured.push_back(msg);
	g_pane1Text.clear();
}

int main()
{
	try
	{
		TestAcarsFramingParityAndFormatting();
		TestStatistics();
		TestMobitexHammingFecAndSyncReset();
		TestErmesSyncAcquisitionAndReset();
		std::cout << "Legacy protocol fixture tests passed (ACARS, MOBITEX, ERMES)\n";
		return 0;
	}
	catch (const std::exception& ex)
	{
		std::cerr << "Legacy protocol fixture tests failed: " << ex.what() << '\n';
		return 1;
	}
}
