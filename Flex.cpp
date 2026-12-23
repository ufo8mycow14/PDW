// Flex.cpp
//
// This file uses the following functions:
//
//	  FLEX::FLEX()
//	  FLEX::~FLEX()
//	  int FLEX::xsumchk(long int l)
//	  void FLEX::show_addr(long int l)
//	  void FLEX::show_addr(long int l1, long int l2)
//	  void FLEX::show_phase_speed(int vt)
//	  void FLEX::showframe(int asa, int vsa)
//	  void FLEX::showblock(int blknum)
//	  void FLEX::showword(int wordnum)
//	  void FLEX::showwordhex(int wordnum)
//	  void frame_flex(char gin)


#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>

#include "headers\pdw.h"
#include "headers\sound_in.h"
#include "headers\misc.h"
#include "headers\helper_funcs.h"
#include "headers\initapp.h"
#include "utils\debug.h"
#include "utils\audio_signal_core.h"
#include "utils\flex_fragment_reassembly_core.h"
#include "utils\flex_fragment_integrity.h"
#include "utils\flex_frame_tracking.h"

#define min(a,b) (((a) < (b)) ? (a) : (b))
#define max(a,b) (((a) > (b)) ? (a) : (b))

#define MODE_SECURE				0
#define MODE_SHORT_INSTRUCTION	1
#define MODE_SH_TONE			2
#define MODE_STNUM				3
#define MODE_SFNUM				4
#define MODE_ALPHA				5
#define MODE_BINARY				6
#define MODE_NUNUM				7

//#define SYNC0	0x870C
#define SYNC1	0xA6C6
#define SYNC2	0xAAAA
//#define SYNC3	0x78F3

#define EOT1	0xAAAA
#define EOT2	0xFFFF


int flex_blk = 0;
int flex_bc  = 0;
static unsigned short flexSyncWords[4] = {};
static unsigned int flexSyncBitCount = 0;
static pdw::flex::FrameContinuity flexContinuity;

extern PROFILE Profile;			// profile information

extern PaneStruct Pane1;
extern PaneStruct Pane2;

long int capcode;
int FlexTempAddress;			// PH: Set to corresponding groupaddress (0-15)
int FLEX_9=0;					// PH: Set if receiving 9-digit capcodes

bool bEmpty_Frame;				// PH: Set if FLEX-Frame=EMTPY / ERMES-Batch=0

bool bFLEX_groupmessage;		// PH: Set if receiving a groupmessage (2029568-2029583)
bool bFLEX_Frame_contains_SI;	// PH: Set if this frame contains Short instructions
bool bFlexTIME_detected=false;	// PH: Set if FlexTIME is detected
bool bFlexTIME_not_used=false;	// PH: Set if FlexTIME is not used on this network

SYSTEMTIME recFlexTime, recTmpTime;
FILE *pFlexTIME = NULL;

extern int flex_timer;
extern int iCurrentFrame;		// current flex cycle
extern int iCurrentCycle;		// current flex frame

extern char ob[32];

extern bool bFlexActive, bReflex;

char vtype[8][9]={"SECURE ", " INSTR ", "SH/TONE", " StNUM ",
				  " SfNUM ", " ALPHA ", "BINARY ", " NuNUM "};

int flex_speed = STAT_FLEX1600;
int g_sps=1600;
int g_sps2=1600;
int level=2;
int syncs[8] = { 0x870C, 0x7B18, 0xB068, 0xDEA0, 0, 0, 0, 0x4C7C };

char phase;

// When enabled, the reassembler buffers valid FLEX fragment chains so the
// established display/routing path receives one completed message.
static pdw::flex::FragmentReassembler g_flexFragmentReassembler(
	128, pdw::flex::FragmentWindowMs, MAX_STR_LEN - 1, 8192);

static std::uint64_t FlexFragmentNowMs()
{
	return GetTickCount64();
}


FLEX::FLEX()
{
	memset(block, 0, sizeof(block));
	memset(block_rel, 0, sizeof(block_rel));
	memset(frame, 0, sizeof(frame));
}


FLEX::~FLEX()
{
}

// Reset routine called when changing data mode or if
// switching between soundcard & serial port input.
void flex_reset(void)
{
	memset(flexSyncWords, 0, sizeof(flexSyncWords));
	flexSyncBitCount = 0;
	flexContinuity = pdw::flex::FrameContinuity();
	g_sps = g_sps2 = 1600;
	level = 2;
	flex_blk = 0;
	flex_bc = 0;
	flex_timer = 0;
	bReflex = false;
	bFlexActive = false;
	pdw::signal::ClearPagingSoftReliability();
	flex_fragment_reassembly_reset();
	multipart_message_reassembly_reset();
}

void flex_fragment_reassembly_service(bool flushAll)
{
	const std::vector<pdw::flex::FragmentResult> flushed = flushAll
		? g_flexFragmentReassembler.DrainAll()
		: g_flexFragmentReassembler.DrainExpired(FlexFragmentNowMs());
	pdw::flex::Reception().pending.store(static_cast<unsigned long>(g_flexFragmentReassembler.ActiveCount()));
	for (std::size_t idx = 0; idx < flushed.size(); ++idx)
	{
		ShowAssembledFlexCopy(flushed[idx]);
	}
}

void flex_fragment_reassembly_reset(void)
{
	flex_fragment_reassembly_service(true);
	g_flexFragmentReassembler.Reset();
}

// checksum check for BIW and vector type words
// returns: 0 if word passes test; 1 if test failed
int FLEX::xsumchk(long int l)
{
	// was word already marked as bad?
	if (l > 0x3fffffl) return(1);

	// 4 bit checksum is made by summing up remaining part of word
	// in 4 bit increments, and taking the 4 lsb and complementing them.
	// Therefore: if we add up the whole word in 4 bit chunks the 4 lsb
	// bits had better come out to be 0x0f

	if (pdw::flex::ValidControlWord(l))
	{
		CountBiterrors(0);
		return(0);
	}
	else
	{
		CountBiterrors(1);
		return(1);
	}
}


// converts a short flex address to a CAPCODE; shows it on screen
void FLEX::show_address(long int l, long int l2, bool bLongAddress)
{
	if (!bLongAddress)
	{
		capcode = (l & 0x1fffffl) - 32768l;

		if (FLEX_9) FLEX_9--;
	}
	else
	{
		// to get capcode: take second word, invert it...
		unsigned long long wideCapcode =
			(unsigned long long)((l2 & 0x1fffffl) ^ 0x1fffffl);

		// multiply by 32768
		wideCapcode <<= 15;

		// add in 2068480 and first word
		// NOTE : in the patent for FLEX, the number given was 2067456...
		//			 which is apparently not correct
		wideCapcode += 2068480ull + (unsigned long long)(l & 0x1fffffl);
		capcode = (wideCapcode > 999999999ull) ? -1l : (long int)wideCapcode;

		if (FLEX_9 < 91) FLEX_9 += 10;
	}
	
	// capcode is bad if it was derived from a word with uncorrectable
	// errors or if it is less than zero

	if ((l > 0x3fffffl) || (bLongAddress && l2 > 0x3fffffl) || (capcode < 0))
	{
		++pdw::flex::Reception().badAddresses;
		strcpy(Current_MSG[MSG_CAPCODE], bLongAddress ? "?????????" : "???????");

		capcode=9999999;

		CountBiterrors(5);
	}
	else // OK here!
	{
		sprintf(Current_MSG[MSG_CAPCODE], bLongAddress ? "%09li" : "%07li", capcode);

		CountBiterrors(0);
	}

	if (Profile.convert_si && (capcode >= 2029568) && (capcode <= 2029583))
	{
		 bFLEX_groupmessage=true;
	}
	else bFLEX_groupmessage=false;

	/* Show Capcode */

	messageitems_colors[1] = COLOR_ADDRESS;

	/* Show Time/Date */

	Get_Date_Time();
	strcpy(Current_MSG[MSG_TIME], szCurrentTime);
	strcpy(Current_MSG[MSG_DATE], szCurrentDate);
	messageitems_colors[2] = COLOR_TIMESTAMP;
	messageitems_colors[3] = COLOR_TIMESTAMP;
}


/**************************/

// Return current bit rate based on flex_speed.
void FLEX::show_phase_speed(int vt)
{
	int v;

	switch(flex_speed)	// Add Bit Rate
	{
		default:
		case STAT_FLEX1600: v=1600;
		break;

		case STAT_FLEX3200: v=3200;
		break;

		case STAT_FLEX6400: v=6400;
		break;
	}

	/* Show FLEX-# */

	messageitems_colors[4] = COLOR_MODETYPEBIT;
	sprintf(Current_MSG[MSG_MODE], "FLEX-%c", phase);

	/* Show Type */

	messageitems_colors[5] = COLOR_MODETYPEBIT;

	if (vt == MODE_SHORT_INSTRUCTION && Profile.convert_si)
	{
		strcpy(Current_MSG[MSG_TYPE], " GROUP ");	// PH: Add "GROUP" in stead of "INSTR"
	}
	else
	{
		strcpy(Current_MSG[MSG_TYPE], vtype[vt]);	// Add flex format.
	}

	/* Show Bitrate */

	messageitems_colors[6] = COLOR_MODETYPEBIT;
	sprintf(Current_MSG[MSG_BITRATE], "%d", v);
}

/*

void FLEX::CheckFlexTime(void)
{
	SYSTEMTIME recSystemTime;
	time_t lPCTime, lFlexTime;

	GetLocalTime(&recSystemTime);
	lPCTime = recSystemTime.wHour * 3600 + recSystemTime.wMinute * 60 + recSystemTime.wSecond;
	lFlexTime = recFlexTime.wHour * 3600 + recFlexTime.wMinute * 60 + recFlexTime.wSecond;

	lPCTime = abs(lPCTime - lFlexTime);

	if(recFlexTime.wYear != recSystemTime.wYear || recFlexTime.wMonth != recSystemTime.wMonth || recFlexTime.wDay != recSystemTime.wDay || lPCTime > 2) 
	{
		OUTPUTDEBUGMSG((("TIME OUT OF SYNC! (%d seconds) \n"), lPCTime));		
		SetLocalTime(&recFlexTime);
		if (pFlexTIME) fwrite(" Systemtime has been corrected!", 31, 1, pFlexTIME);
	}
}

*/

void FLEX::FlexTIME()
{
	if (strstr(szPath, "DEBUG")) return;

	int i;

	float frame_seconds= (iCurrentFrame & 0x1f) * 1.875f;
	int seconds = static_cast<int>(frame_seconds);
	if (seconds < 0) seconds = 0;
	if (seconds > 59) seconds = 59;

	static int FLEX_time=0, FLEX_date=0, count=0;
	static bool havePendingDate=false, havePendingTime=false;
	static WORD pendingYear=0, pendingMonth=0, pendingDay=0;
	static WORD pendingHour=0, pendingMinute=0;
	static int pendingDateFrame=-1, pendingTimeFrame=-1;

	bool bTime = false, bDate = false;
	WORD parsedYear=0, parsedMonth=0, parsedDay=0;
	WORD parsedHour=0, parsedMinute=0;

	auto isLeapYear = [](WORD year) -> bool
	{
		return (year % 4u == 0u && year % 100u != 0u) || (year % 400u == 0u);
	};
	auto daysInMonth = [&](WORD year, WORD month) -> WORD
	{
		static const WORD kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		if (month < 1 || month > 12) return 0;
		if (month == 2 && isLeapYear(year)) return 29;
		return kDays[month - 1];
	};
	auto resolveFlexYear = [](unsigned int year5, WORD referenceYear) -> WORD
	{
		// FLEX encodes year mod 32 starting from 1994 (0..31 -> 1994..2025, rolling to 2026..2057).
		const int anchorYear = referenceYear >= 2026 ? static_cast<int>(referenceYear) : 2026;
		int year = 1994 + static_cast<int>(year5 & 0x1Fu);
		while (year + 16 < anchorYear) year += 32;
		return static_cast<WORD>(year);
	};

	SYSTEMTIME localNow = {};
	GetLocalTime(&localNow);

	for (i=0; i<=((frame[0] >> 8) & 0x03); i++)
	{
		if(xsumchk(frame[i]) != 0)
		{
			return;
		}
		if(i)
		{
			switch((frame[i] >> 4) & 0x07)
			{
				case 0:
					break;
				case 1:
				{
					unsigned long biw = static_cast<unsigned long>(frame[i]);
					biw >>= 7;
					const WORD candidateYear = resolveFlexYear(static_cast<unsigned int>(biw & 0x1Fu), localNow.wYear);
					biw >>= 5;
					const WORD candidateDay = static_cast<WORD>(biw & 0x1Fu);
					biw >>= 5;
					const WORD candidateMonth = static_cast<WORD>(biw & 0x0Fu);
					const WORD maxDay = daysInMonth(candidateYear, candidateMonth);
					if (candidateMonth >= 1 && candidateMonth <= 12 &&
						candidateDay >= 1 && candidateDay <= maxDay)
					{
						parsedYear = candidateYear;
						parsedMonth = candidateMonth;
						parsedDay = candidateDay;
						bDate = true;
						FLEX_date = 1;
					}
					break;
				}
				case 2:
				{
					unsigned long biw = static_cast<unsigned long>(frame[i]);
					biw >>= 7;
					const WORD candidateHour = static_cast<WORD>(biw & 0x1Fu);
					biw >>= 5;
					const WORD candidateMinute = static_cast<WORD>(biw & 0x3Fu);
					if (candidateHour <= 23 && candidateMinute <= 59)
					{
						parsedHour = candidateHour;
						parsedMinute = candidateMinute;
						bTime = true;
						FLEX_time = 1;
					}
					break;
				}
				case 5:
				case 7:
				case 6:
				case 3:
				case 4:
					break;
			}
		}
	}

	bool dateConfirmed = false;
	if (bDate)
	{
		const bool consecutive = pendingDateFrame < 0 ||
			(((iCurrentFrame - pendingDateFrame) & 0x7F) == 1);
		if (havePendingDate && consecutive &&
			pendingYear == parsedYear && pendingMonth == parsedMonth && pendingDay == parsedDay)
		{
			recFlexTime.wYear = parsedYear;
			recFlexTime.wMonth = parsedMonth;
			recFlexTime.wDay = parsedDay;
			dateConfirmed = true;
		}
		havePendingDate = true;
		pendingYear = parsedYear;
		pendingMonth = parsedMonth;
		pendingDay = parsedDay;
		pendingDateFrame = iCurrentFrame;
	}

	bool timeConfirmed = false;
	if (bTime)
	{
		const bool consecutive = pendingTimeFrame < 0 ||
			(((iCurrentFrame - pendingTimeFrame) & 0x7F) == 1);
		if (havePendingTime && consecutive &&
			pendingHour == parsedHour && pendingMinute == parsedMinute)
		{
			recFlexTime.wHour = parsedHour;
			recFlexTime.wMinute = parsedMinute;
			recFlexTime.wSecond = static_cast<WORD>(seconds);
			timeConfirmed = true;
		}
		havePendingTime = true;
		pendingHour = parsedHour;
		pendingMinute = parsedMinute;
		pendingTimeFrame = iCurrentFrame;
	}

	if (FLEX_time && FLEX_date && !bFlexTIME_detected) bFlexTIME_detected = true;

	if (iCurrentFrame == 0)
	{
		count++;

		if (count == 15 && !bFlexTIME_detected) bFlexTIME_not_used = true;
		else if (Profile.FlexTIME && (timeConfirmed || dateConfirmed))
		{
			GetLocalTime(&recTmpTime);
			if (timeConfirmed)
			{
				recTmpTime.wHour = recFlexTime.wHour;
				recTmpTime.wMinute = recFlexTime.wMinute;
				recTmpTime.wSecond = recFlexTime.wSecond;
				recTmpTime.wMilliseconds = 0;
			}
			if (dateConfirmed)
			{
				recTmpTime.wDay = recFlexTime.wDay;
				recTmpTime.wMonth = recFlexTime.wMonth;
				recTmpTime.wYear = recFlexTime.wYear;
			}
			if (recTmpTime.wMonth >= 1 && recTmpTime.wMonth <= 12 &&
				recTmpTime.wDay >= 1 && recTmpTime.wDay <= daysInMonth(recTmpTime.wYear, recTmpTime.wMonth) &&
				recTmpTime.wHour <= 23 && recTmpTime.wMinute <= 59 && recTmpTime.wSecond <= 59)
			{
				SetLocalTime(&recTmpTime);
			}
		}
	}
}

// This routine is called when a complete phase of information is collected.
// First, the BIW is used to determine the length of the address and vector field blocks.
// Each address field is then processed according to the information in the vector field.
void FLEX::showframe(int asa, int vsa, const pdw::flex::AlphaBlockLayout& recovered)
{
	extern unsigned int ecs[25];
	int vb, vt, tt, w1, w2, j, k, l, m, n=0, i, c=0;
	long int cc, cc2, cc3, fragmentHeader=0;
	bool bLongAddress=false, bXsumError=false, bFlexAssembledCopyReady=false;

	int iFragmentNumber, iContinuationFlag=0, iAssignedFrame=0;
	pdw::flex::FragmentResult flexFragmentResult;

	extern unsigned long hourly_stat[NUM_STAT][2];
	extern unsigned long hourly_char[NUM_STAT][2];
	extern unsigned long daily_stat[NUM_STAT][2];
	extern unsigned long daily_char[NUM_STAT][2];
	
	char szTemp[128];

	extern char szWindowText[6][1000];

	FlexTempAddress = -1;		// PH: Current temporary address(bit)

	if (recovered.LayoutOnly())
	{
		asa = recovered.addressStart;
		vsa = recovered.vectorStart;
	}
	if (recovered.LayoutOnly() || xsumchk(frame[0]) == 0)
	{
		if (asa < 1 || asa > vsa || vsa > 88) return;

		for (j=asa; j<vsa; j++, c=0, bLongAddress=false, bXsumError=false) // run through whole address field
		{
			if (iMessageIndex != 0 || message_buffer[0] != 0)
			{
				memset(message_buffer, 0, sizeof(message_buffer));
				memset(message_color, 0, sizeof(message_color));
				iMessageIndex = 0;
			}
			bFlexAssembledCopyReady = false;
			flexFragmentResult = pdw::flex::FragmentResult();
			fragmentHeader = 0;
			int rawFragment = -1;
			pdw::flex::FragmentObservation observation;
			bool displayAfterDelivery = false;
			bool unreliableAlpha = false;
			iContinuationFlag = 0;
			cc2 = frame[j] & 0x1fffffl;	// Check if this can be the low part of a long address

			// check for long addresses (bLongAddress indicates long address)
			if (cc2 < 0x008001l) bLongAddress=true;
			else if ((cc2 > 0x1e0000l) && (cc2 < 0x1f0001l)) bLongAddress=true;
			else if (cc2 > 0x1f7FFEl) bLongAddress=true;

			vb = vsa + j - asa;	// this is the vector word number associated with the address word j
			if (vb < 0 || vb >= 88) break;
			if (bLongAddress && frame[j] > 0x3fffffl && j + 1 < vsa && vb + 1 < 88 &&
				frame[j + 1] <= 0x3fffffl)
			{
				const long nextAddr = frame[j + 1] & 0x1fffffl;
				const bool nextIsValidShort = nextAddr >= 0x008001l &&
					(nextAddr <= 0x1e0000l || (nextAddr >= 0x1f0001l && nextAddr <= 0x1f7FFEl));
				if (nextIsValidShort) bLongAddress = false;
			}
			if (bLongAddress && (j + 1 >= vsa || vb + 1 >= 88)) break;
			vt = (frame[vb] >> 4) & 0x07;	// get message vector type

			if (xsumchk(frame[vb]) != 0)
			{
				++pdw::flex::Reception().badVectors;
				if (bLongAddress) j++;
				continue; 	// screwed up vector fields are not processed
			}
			if (Profile.FlexGroupMode && bLongAddress)
			{
				j++;
				continue; 	// Don't process long addresses if FlexGroupMode
			}
			{
				PdwWindowTitleGuard titleGuard;
				strcpy_s(szWindowText[4], sizeof(szWindowText[4]), "");
			}

			switch(vt)
			{
				case MODE_ALPHA:
				case MODE_SECURE:
				{
				// get start and stop word numbers
				w1 = frame[vb] >> 7;
				w2 = w1 >> 7;
				w1 = w1 & 0x7f;
				w2 = (w2 & 0x7f) + w1 - (bLongAddress ? 2 : 1);
				const int firstBody = vsa + (vsa - asa);
				if (w1 < firstBody || w1 >= 88 || w2 < w1 + (bLongAddress ? 0 : 1))
				{
					++pdw::flex::Reception().badVectors;
					if (bLongAddress) ++j;
					continue;
				}
				if (w2 > 87)
				{
					++pdw::flex::Reception().badVectors;
					unreliableAlpha = true;
					w2 = 87;
				}

				show_address(frame[j], frame[j+1], bLongAddress);	// show address
				show_phase_speed(vt);

				// get message fragment number (bits 11 and 12) from first header word
				// if != 3 then this is a continued message
				const int headerIndex = bLongAddress ? vb + 1 : w1++;
				const std::uint64_t observedAt = FlexFragmentNowMs();
				int alphaSum = -1;
				pdw::flex::FragmentCheck check;
				if (vt == MODE_ALPHA && !unreliableAlpha && !Profile.FlexGroupMode && !bFLEX_groupmessage &&
					strchr(Current_MSG[MSG_CAPCODE], '?') == NULL)
				{
					const bool verified = flex_speed == STAT_FLEX1600 && !bReflex && flexContinuity.VerifiedInfo();
					const auto delivery = pdw::flex::InspectAlpha(frame, damagedWords, correctedTwice, headerIndex,
						w1, w2, ecs, verified, [&](unsigned number, unsigned fragment)
						{
							if (!Profile.flexFragmentReassemblyEnabled) return -1;
							return g_flexFragmentReassembler.VerifiedPrefix(static_cast<std::uint32_t>(capcode),
								number, vt, fragment, observedAt);
						});
					delivery.Record(pdw::flex::Reception());
					alphaSum = delivery.alphaSum;
					check = delivery.check;
					unreliableAlpha = delivery.incomplete;
				}
				fragmentHeader = check.Read(frame, headerIndex);
				iFragmentNumber = static_cast<int>((fragmentHeader >> 11) & 3);
				iContinuationFlag = static_cast<int>((fragmentHeader >> 10) & 1);
				const bool eligibleAddress = !unreliableAlpha &&
					!Profile.FlexGroupMode && !bFLEX_groupmessage && capcode >= 0 &&
					(capcode < 2029568 || capcode > 2029583) &&
					strchr(Current_MSG[MSG_CAPCODE], '?') == NULL;
				const bool reassemblyEligible = Profile.flexFragmentReassemblyEnabled && eligibleAddress;
				const bool headerClean = fragmentHeader >= 0 && fragmentHeader <= 0x3fffffl;
				unsigned int recoveredMsgNumber = 0;
				unsigned int recoveredNextFrag = 3;
				bool hasRecoveredChain = false;
				if (!headerClean)
				{
					++pdw::flex::Reception().badHeaders;
					const std::uint64_t nowMs = FlexFragmentNowMs();
					if (reassemblyEligible &&
						g_flexFragmentReassembler.FindSingleActiveChainForAddress(
							static_cast<std::uint32_t>(capcode),
							static_cast<unsigned int>(vt), nowMs,
							recoveredMsgNumber, recoveredNextFrag))
					{
						hasRecoveredChain = true;
						iFragmentNumber = static_cast<int>(recoveredNextFrag);
						const long tailWord = (w2 >= w1 && w2 < 88) ? frame[w2] : 0;
						const bool tailHasTerminator = (tailWord <= 0x3fffffl) && (
							((tailWord & 0x1fffffl) == 0x1fffffl) ||
							((tailWord & 0x7fl) == 0x03) || ((tailWord & 0x7fl) == 0x00) ||
							(((tailWord >> 7) & 0x7fl) == 0x03) || (((tailWord >> 7) & 0x7fl) == 0x00) ||
							(((tailWord >> 14) & 0x7fl) == 0x03) || (((tailWord >> 14) & 0x7fl) == 0x00));
						const bool tailReachedFrameEnd = (w2 >= 84) && !tailHasTerminator;
						iContinuationFlag = tailHasTerminator ? 0 :
							(tailReachedFrameEnd ? 1 : (iContinuationFlag & 0x01));
					}
					else
					{
						// Uncorrectable header with no pending chain: treat as standalone
						// so the 7-bit signature byte is skipped and bitrate stays 1600.
						iFragmentNumber = 3;
						iContinuationFlag = 0;
					}
				}

				for (k=w1; k<=w2; k++)				// dump all message characters onto screen
				{
					const long payload = check.Read(frame, k);
					const bool wordClean = payload <= 0x3fffffl;
					if (wordClean && (payload & 0x1fffffl) == 0x1fffffl) break;
					bool hasCleanWordAfter = false;
					if (!wordClean)
					{
						for (int rem = k + 1; rem <= w2; ++rem)
						{
							const long rw = frame[rem];
							if (rw <= 0x3fffffl && (rw & 0x1fffffl) != 0x1fffffl &&
								(rw & 0x1fffffl) != 0x000000l)
							{
								hasCleanWordAfter = true;
								break;
							}
						}
					}
					const bool stopOnTerminator = wordClean || !hasCleanWordAfter;
					if (!wordClean) display_color(&Pane1, COLOR_BITERRORS);
					else display_color(&Pane1, COLOR_MESSAGE);

					// skip over header info (depends on fragment number)
					if (vt == MODE_SECURE || k > w1 || iFragmentNumber != 0x03)
					{
						c = (int) payload & 0x7fl;
						if ((c == 0x03 || c == 0x00) && stopOnTerminator) break;
						if (c != 0x03 && c != 0x00)
						{
							display_show_char(&Pane1, c);
							hourly_char[flex_speed][STAT_ALPHA]++;
							daily_char [flex_speed][STAT_ALPHA]++;
						}
					}

					cc = payload >> 7;
					c = (int) cc & 0x7fl;
					if ((c == 0x03 || c == 0x00) && stopOnTerminator) break;

					if (c != 0x03 && c != 0x00)
					{
						display_show_char(&Pane1, c);
						hourly_char[flex_speed][STAT_ALPHA]++;
						daily_char [flex_speed][STAT_ALPHA]++;
					}

					cc = payload >> 14;
					c = (int) cc & 0x7fl;
					if ((c == 0x03 || c == 0x00) && stopOnTerminator) break;

					if (c != 0x03 && c != 0x00)
					{
						display_show_char(&Pane1, c);
						hourly_char[flex_speed][STAT_ALPHA]++;
						daily_char [flex_speed][STAT_ALPHA]++;
					}
				}

				// Group mode stays entirely on its proven legacy behavior. Outside
				// group mode, enabled reassembly holds buffered fragments until the
				// chain completes or flushes losslessly on timeout/conflict.
				displayAfterDelivery = !Profile.flexFragmentReassemblyEnabled && eligibleAddress && headerClean &&
					(iFragmentNumber < 3 || iContinuationFlag) && vt == MODE_ALPHA && !bLongAddress &&
					check.result == pdw::flex::CheckResult::Matched && alphaSum >= 0 && iMessageIndex > 0 &&
					!correctedTwice[0] && !correctedTwice[j] && !correctedTwice[vb] && pdw::flex::ValidControlWord(frame[vb]);
				if (reassemblyEligible || displayAfterDelivery)
				{
					observation.address = static_cast<std::uint32_t>(capcode);
					observation.messageNumber = hasRecoveredChain ? recoveredMsgNumber :
						static_cast<unsigned int>((fragmentHeader >> 13) & 0x3f);
					observation.messageType = static_cast<unsigned int>(vt);
					observation.fragmentNumber = static_cast<unsigned int>(iFragmentNumber);
					observation.continuation = iContinuationFlag != 0;
					observation.observedAtMs = observedAt;
					observation.alphaSum = alphaSum;
					if (check.result == pdw::flex::CheckResult::Matched)
					{
						observation.evidence.check = static_cast<int>(fragmentHeader & 1023);
						if (alphaSum >= 0 && !bLongAddress && !correctedTwice[0] && !correctedTwice[j] &&
							!correctedTwice[vb] && pdw::flex::ValidControlWord(frame[vb]))
						{
							observation.evidence.frame = flexContinuity.VerifiedOrdinal();
							observation.evidence.verifiedThreeFrameRun = flexContinuity.VerifiedThreeFrameRun();
							observation.evidence.discontinuities = pdw::flex::Reception().discontinuities.load();
							if (iFragmentNumber == 3) observation.evidence.signature = static_cast<int>(frame[w1] & 127);
						}
					}
					observation.displayAddress = Current_MSG[MSG_CAPCODE];
					observation.displayTime = Current_MSG[MSG_TIME];
					observation.displayDate = Current_MSG[MSG_DATE];
					observation.displayMode = Current_MSG[MSG_MODE];
					observation.displayMessageType = Current_MSG[MSG_TYPE];
					observation.displayBitrate = Current_MSG[MSG_BITRATE];
					observation.text = message_buffer;
					observation.colors = reinterpret_cast<const std::uint8_t*>(message_color);
					observation.length = static_cast<std::size_t>(iMessageIndex);
				}
				if (reassemblyEligible)
				{
					if (headerClean || hasRecoveredChain)
					{
						flexFragmentResult = g_flexFragmentReassembler.Observe(observation);
					}
					else
					{
						flexFragmentResult =
							g_flexFragmentReassembler.ObserveDamagedHeaderCandidate(observation);
					}
					bFlexAssembledCopyReady = flexFragmentResult.assembled;
					auto& counts = pdw::flex::Reception();
					if (headerClean && iFragmentNumber == 3 && iContinuationFlag) ++counts.starts;
					if (headerClean && iFragmentNumber < 3) ++counts.continuations;
					if (bFlexAssembledCopyReady) ++counts.completed;
					if (flexFragmentResult.status == pdw::flex::FRAGMENT_DUPLICATE) ++counts.duplicates;
					if (flexFragmentResult.changedStart) ++counts.changedStarts;
					if (flexFragmentResult.rechecked && flexFragmentResult.assembled) ++counts.reusedPairs;
					else if (flexFragmentResult.rechecked) ++counts.reuseCandidates;
					if (flexFragmentResult.status == pdw::flex::FRAGMENT_CONFLICT ||
						flexFragmentResult.status == pdw::flex::FRAGMENT_CAPACITY_REACHED) ++counts.conflicts;
					counts.pending.store(static_cast<unsigned long>(g_flexFragmentReassembler.ActiveCount()));
				}

				if (iFragmentNumber < 3 || iContinuationFlag) rawFragment = iFragmentNumber;

				hourly_stat[flex_speed][STAT_ALPHA]++;
				daily_stat [flex_speed][STAT_ALPHA]++;
				}
				break;

				case MODE_SHORT_INSTRUCTION:

				// RAH/PH: Short instruction for temporary address in group messaging

				if (!Profile.showinstr) { if (bLongAddress) j++; continue; }

				if (Profile.convert_si) bFLEX_Frame_contains_SI = true;

				{
					PdwWindowTitleGuard titleGuard;
					strcpy_s(szWindowText[4], sizeof(szWindowText[4]), "Groupcall");
				}

				show_address(frame[j], frame[j+1], bLongAddress);	// show address
				if (bFLEX_groupmessage) { if (bLongAddress) j++; continue; }
				show_phase_speed(vt);

				iAssignedFrame  = (frame[vb] >> 10) & 0x7f;	// Frame with groupmessage
				FlexTempAddress = (frame[vb] >> 17) & 0x7f;	// Listen to this groupcode

				if (!Profile.convert_si)
				{
					display_color(&Pane1, COLOR_INSTRUCTIONS);

					display_show_str(&Pane1, "TEMPORARY ADDRESS");

					w1 = (frame[vb] >> 7) & 0x7;				// Bits i2..i0: 0=temp addr, 1..6=reserved, 7=TEST
	
					if      (w1 == 0) display_show_str(&Pane1, ": ");
					else if (w1 == 7) display_show_str(&Pane1, " (TEST): ");
					else			  display_show_str(&Pane1, " (RESERVED): ");

					sprintf(szTemp, "%07li -> FRAME %03i", FlexTempAddress+2029568, iAssignedFrame);
					display_show_str(&Pane1, szTemp);
				}
				break;

				case MODE_STNUM:
				case MODE_SFNUM:
				case MODE_NUNUM:

				// standard / special format numeric / numbered numeric message

				if (!Profile.shownumeric) { if (bLongAddress) j++; continue; }

				w1 = frame[vb] >> 7;
				w2 = w1 >> 7;
				w1 = w1 & 0x7f;
				w2 = (w2 & 0x07) + w1;	// numeric message is 7 words max
				if (w1 < (vsa + (vsa - asa)) || w1 >= 88 || w2 < w1)
				{
					++pdw::flex::Reception().badVectors;
					if (bLongAddress) j++;
					continue;
				}
				if (bLongAddress && xsumchk(frame[vb+1]) != 0)
				{
					++pdw::flex::Reception().badVectors;
					j++;
					continue;
				}
				if (w2 > 87) w2 = 87;

				show_address(frame[j], frame[j+1], bLongAddress);	// show address
				show_phase_speed(vt);

				if (!bLongAddress)		// load first message word into cc
				{
					cc = frame[w1];		// if short adress first message word @ w1
					w1++;
					w2++;
				}
				else
				{
					cc = frame[vb+1];	// long address - first message word in second vector field
				}

				// skip over first 10 bits for numbered numeric, otherwise skip first 2

				if (vt == 7) m = 14;
				else m = 6;

				for (k=w1; k<=w2; k++)
				{
					if (cc < 0x400000l) display_color(&Pane1, COLOR_NUMERIC);
					else display_color(&Pane1, COLOR_BITERRORS);

					for (l=0; l<21; l++)
					{
						c = c >> 1;

						if ((cc & 0x01) != 0l) c ^= 0x08;

						cc = cc >> 1;
						m--;

						if (m == 0)
						{
							display_show_char(&Pane1, aNumeric[c & 0x0f]);
							hourly_char[flex_speed][STAT_NUMERIC]++;
							daily_char [flex_speed][STAT_NUMERIC]++;
							m = 4;
						}
					}
					if (k < w2 && k < 88) cc = (long) frame[k];
				}
				hourly_stat[flex_speed][STAT_NUMERIC]++;
				daily_stat [flex_speed][STAT_NUMERIC]++;

				break;

				case MODE_SH_TONE:

				tt = (frame[vb] >> 7) & 0x03;  // message type

				if ((Profile.showtone && tt) || (Profile.shownumeric && !tt))
				{
					if (!tt && bLongAddress && xsumchk(frame[vb+1]) != 0)
					{
						++pdw::flex::Reception().badVectors;
						j++;
						continue;
					}
					show_address(frame[j], frame[j+1], bLongAddress);	// show address
					show_phase_speed(vt);

					display_color(&Pane1, COLOR_NUMERIC);

					if (tt)
					{
						display_show_str(&Pane1, "TONE-ONLY");
					}
					else // short numeric (3 or 8 numeric chars)
					{
						for (i=9; i<=17; i+=4)
						{
							cc = (frame[vb] >> i) & 0x0f;
							display_show_char(&Pane1, aNumeric[cc]);
						}

						hourly_char[flex_speed][STAT_NUMERIC] += 3;
						daily_char [flex_speed][STAT_NUMERIC] += 3;

						if (bLongAddress)  // long addresses have 2 vector words...
						{
							for (i=0; i<=16; i+=4)
							{
								cc = (frame[vb+1] >> i) & 0x0f;
								display_show_char(&Pane1, aNumeric[cc]);
							}
							hourly_char[flex_speed][STAT_NUMERIC] += 4;
							daily_char [flex_speed][STAT_NUMERIC] += 4;
						}
					}
					hourly_stat[flex_speed][STAT_NUMERIC]++;
					daily_stat [flex_speed][STAT_NUMERIC]++;
				}
				else { if (bLongAddress) j++; continue; }

				break;

				case MODE_BINARY:

				if (!Profile.showmisc) { if (bLongAddress) j++; continue; }

				w1 = frame[vb] >> 7;
				w2 = w1 >> 7;
				w1 = w1 & 0x7f;
				w2 = (w2 & 0x7f) + w1 - (bLongAddress ? 2 : 1);
				if (w1 < (vsa + (vsa - asa)) || w1 >= 88)
				{
					++pdw::flex::Reception().badVectors;
					if (bLongAddress) j++;
					continue;
				}
				if (bLongAddress && xsumchk(frame[vb+1]) != 0)
				{
					++pdw::flex::Reception().badVectors;
					j++;
					continue;
				}
				if (w2 > 87) w2 = 87;
				if (w1 > w2) { if (bLongAddress) j++; continue; }

				show_address(frame[j], frame[j+1], bLongAddress);	// show address
				show_phase_speed(vt);

				if (!bLongAddress)
				{
					iFragmentNumber = (int) (frame[w1] >> 13) & 0x03;

					if (iFragmentNumber == 3) w1+=2;
					else w1++;
				}
				else
				{
					iFragmentNumber = (int) (frame[vb+1] >> 13) & 0x03;

					if (iFragmentNumber == 3) w1++;
				}

				display_color(&Pane1, COLOR_MISC);

				for (k=w1, n=0, m=0; k<=w2; k++)
				{
					cc3 = frame[k];

					for (l=0; l<21; l++)
					{
						m = m >> 1;

						if ((cc3 & 0x01l) != 0) m = m ^ 0x08;

						cc3 = cc3 >> 1;
						n++;

						if (n == 4)
						{
							if (m < 10) display_show_char(&Pane1, 48+m);
							else display_show_char(&Pane1, 55+m);

							n=0, m=0;
						}
					}
				}
				break;
			}

			if (Profile.convert_si && ((vt == MODE_SHORT_INSTRUCTION) || bFLEX_groupmessage))
			{
				if (bFLEX_groupmessage)
				{
					ConvertGroupcall(capcode-2029568, vtype[vt], capcode, rawFragment);
				}
				else AddAssignment(iAssignedFrame, FlexTempAddress, capcode);
			}
			else
			{
				for (std::size_t evIdx = 0; evIdx < flexFragmentResult.evicted.size(); ++evIdx)
				{
					ShowAssembledFlexCopy(flexFragmentResult.evicted[evIdx]);
				}
				const bool suppressOriginalFlex = Profile.flexFragmentReassemblyEnabled &&
					(pdw::flex::ShouldHoldOriginalFragment(flexFragmentResult.status) ||
					 flexFragmentResult.heldInBuffer);
				if (suppressOriginalFlex) SuppressCurrentMessage();
				else if (displayAfterDelivery) ShowDeliveredFlex(observation);
				else if (unreliableAlpha) ShowIncompleteFlexMessage(-1);
				else if (rawFragment >= 0 || flexFragmentResult.status == pdw::flex::FRAGMENT_CONFLICT ||
					flexFragmentResult.status == pdw::flex::FRAGMENT_CAPACITY_REACHED) ShowIncompleteFlexMessage(rawFragment);
				else ShowMessage();
				if (bFlexAssembledCopyReady)
				{
					ShowAssembledFlexCopy(flexFragmentResult);
				}
			}

			if (bLongAddress) j++;	// if long address then make sure we skip over both parts
		}
		if (iMessageIndex != 0 || message_buffer[0] != 0)
		{
			memset(message_buffer, 0, sizeof(message_buffer));
			memset(message_color, 0, sizeof(message_color));
			iMessageIndex = 0;
		}
		Check4_MissedGroupcalls();	// At this point, no more addresses/messages should follow, so check for missed groupcalls
	}
} // Reset for new message.


// format a received frame
void FLEX::showblock(int blknum)
{
	extern unsigned int ecs[25];
	int j, k, err, asa, vsa;
	long int cc = 0;
	static int last_frame;
	bool bNoMoreData=false;	// Speed up frame processing

	if (blknum == 0)
	{
		memset(frame, 0, sizeof(frame));
		memset(damagedWords, 0, sizeof(damagedWords));
		memset(correctedTwice, 0, sizeof(correctedTwice));
		otherWordsClean = true;
	}

	for (int i=0; i<8; i++)	// format 32 bit frame into output buffer to do error correction
	{
		unsigned char ob_rel[32];
		for (j=0; j<32; j++)
		{
			k = (j*8) + i;
			ob[j] = block[k];
			ob_rel[j] = block_rel[k];
		}
		// Keep BIW (frame[0]) on strict hard BCH so noise never invents a frame;
		// allow reliability-gated Chase-ML recovery on subsequent words.
		if (blknum > 0 || i > 0)
		{
			pdw::signal::StageCodewordReliability(ob_rel);
		}
		else
		{
			pdw::signal::ClearStagedCodewordReliability();
		}

		err = ecd();		// do error correction (ecd also updates quality counters)

		k = (blknum << 3) + i;
		if (k > 0 && err != 0) otherWordsClean = false;
		if (k >= 0 && k < 88) correctedTwice[k] = err == 2;

		cc = 0x0000l;

		for (j=0; j<21; j++)
		{
			cc = cc >> 1;
			if (ob[j] == 0) cc ^= 0x100000l;
		}

		if (err == 3) cc |= 0x400000l;
		if (err >= 2 && k >= 0 && k < 88)
		{
			unsigned raw = 0;
			for (unsigned bit = 0; bit < 32; ++bit)
				if (block[8 * bit + i]) raw |= 1u << bit;
			damagedWords[k] = raw;
		}

		if (k >= 0 && k < 200) frame[k] = cc;
	}

	pdw::flex::AlphaBlockLayout recoveredBlock;
	if (blknum == 10 && flex_speed == STAT_FLEX1600 && !bReflex && !Profile.FlexGroupMode &&
		flexContinuity.VerifiedInfo())
	{
		if (frame[0] > 0x3fffffL)
		{
			recoveredBlock = pdw::flex::RecoverAlphaBlock(frame, damagedWords, ecs, MODE_ALPHA, otherWordsClean);
			if (recoveredBlock.Valid())
			{
				if (recoveredBlock.LayoutOnly()) ++pdw::flex::Reception().layoutOnlyBlocks;
				else frame[0] = recoveredBlock.control;
				flexContinuity.RestoredLayout();
				++pdw::flex::Reception().recoveredBlocks;
				flexContinuity.ConfirmBlock(true, true);
			}
		}
		else
		{
			const long recovered = pdw::flex::RecoverSingleAlphaVector(frame, damagedWords, ecs, MODE_ALPHA);
			if (recovered >= 0)
			{
				frame[(frame[0] >> 10) & 63] = recovered;
				flexContinuity.RestoredLayout();
				++pdw::flex::Reception().badVectors;
				++pdw::flex::Reception().recoveredVectors;
			}
		}
	}
	vsa = (int) ((frame[0] >> 10) & 0x3f);		// get word where vector  field starts (6 bits)
	asa = (int) ((frame[0] >> 8)  & 0x03) + 1;	// get word where address field starts (2 bits)

	if (blknum > 0 && (flex_speed == STAT_FLEX1600) && !bReflex &&
		((cc == 0x0000l) || (cc == 0x1fffffl)))
	{
		const int decodedLastWord = (blknum << 3) + 7;
		bool allVectorsCovered = false;
		if (pdw::flex::ValidControlWord(frame[0]) && asa >= 1 && vsa >= asa && vsa <= 88)
		{
			const int lastVectorWord = vsa + (vsa - asa) - 1;
			allVectorsCovered = (lastVectorWord <= decodedLastWord);
			for (int addrIdx = asa; allVectorsCovered && addrIdx < vsa; ++addrIdx)
			{
				if (frame[addrIdx] > 0x3fffffl) { allVectorsCovered = false; break; }
				const long addrLow = frame[addrIdx] & 0x1fffffl;
				const bool longAddr = (addrLow < 0x008001l) ||
					(addrLow > 0x1e0000l && addrLow < 0x1f0001l) ||
					(addrLow > 0x1f7FFEl);
				const int vecIdx = vsa + addrIdx - asa;
				if (vecIdx < 0 || vecIdx >= 88) break;
				if (pdw::flex::ValidControlWord(frame[vecIdx]))
				{
					const int vecType = (int)((frame[vecIdx] >> 4) & 0x07);
					int vecStart = (int)((frame[vecIdx] >> 7) & 0x7f);
					int vecEnd = vecIdx;
					if (vecType == MODE_ALPHA || vecType == MODE_SECURE || vecType == MODE_BINARY)
					{
						int vecLen = (int)((frame[vecIdx] >> 14) & 0x7f);
						vecEnd = vecStart + vecLen - (longAddr ? 2 : 1);
					}
					else if (vecType == MODE_STNUM || vecType == MODE_SFNUM || vecType == MODE_NUNUM)
					{
						int vecLen = (int)((frame[vecIdx] >> 14) & 0x07);
						vecEnd = vecStart + vecLen + (longAddr ? 0 : 1);
					}
					if (vecEnd > 87) vecEnd = 87;
					if (vecEnd > decodedLastWord) allVectorsCovered = false;
				}
				else allVectorsCovered = false;
				if (longAddr) ++addrIdx;
			}
		}
		if (allVectorsCovered)
		{
			bNoMoreData=true;	// Speed up frame processing once all referenced words arrived
		}
	}

	if (blknum == 0)
	{
		if (vsa == asa)					// PH: Assuming no messages in current frame,
		{
			bEmpty_Frame=true;
		}
		else
		{
			bEmpty_Frame=false;
		}

		if (!bFlexTIME_detected && !bFlexTIME_not_used)
		{
			FlexTIME();
		}
		else if ((iCurrentFrame == 0) && (last_frame == 127))
		{
			if (Profile.FlexTIME)
			{
				FlexTIME();
			}
		}
		last_frame = iCurrentFrame;
		const bool valid = pdw::flex::ValidControlWord(frame[0]) && vsa >= asa && 2 * vsa - asa <= 88;
		const bool twoLevel1600 = flex_speed == STAT_FLEX1600 && !bReflex;
		if (!bReflex) flexContinuity.ConfirmBlock(valid, twoLevel1600);
		if (bEmpty_Frame && twoLevel1600 && valid && (cc == 0 || cc == 0x1fffffl)) flex_blk = 1;
	}
	// show messages in frame if last block was processed and we're not in reflex mode
	else if (((blknum == 10) || bNoMoreData) && !bReflex)
	{
		showframe(asa, vsa, recoveredBlock);
		if (bNoMoreData) flex_blk=1;
	}
}


// displays given three character word... used when displaying a
// REFLEX message where the characters are spread over multiple phases.
void FLEX::showword(int wordnum)
{
	int c;
	long int cc = (long) frame[wordnum];

	if (cc > 0x200000l) display_color(&Pane1, COLOR_BITERRORS);
	else display_color(&Pane1, COLOR_MESSAGE);

	if ((cc != 0x0000l) && (cc != 0x1fffffl))
	{
		c = (int) cc & 0x7fl;
		display_show_char(&Pane1, c);
		cc = (long) frame[wordnum] >> 7;
		c = (int) cc & 0x7fl;
		display_show_char(&Pane1, c);
		cc = (long) frame[wordnum] >> 14;
		c = (int) cc & 0x7fl;
		display_show_char(&Pane1, c);
	}
}


void FLEX::showwordhex(int wordnum)
{
	display_show_char(&Pane1, '[');
	display_show_hex21(&Pane1, frame[wordnum]);
	display_show_char(&Pane1, ']');
}


void frame_flex(char gin)
{
	extern unsigned int ecs[25], bch[1025];
	flexContinuity.Advance();
	int cer, i, nh, j, reflex_flag=0;
	auto& slr = flexSyncWords;
	static int bct, hbit;
	double aver=0.0;

	extern double rcver[65];
	extern double exc;
	extern double ct1600, ct3200, ct_bit;
	extern double rcv_clkt;
	extern double rcv_clkt_hi;
	extern double rcv_clkt_fl;

	char sync[64];
	
	extern FLEX phase_A, phase_B, phase_C, phase_D;

	// update bit buffer
	// sync up signal is 1600 BPS 2 level FSK signal
	for (i=0; i<3; i++)
	{
		slr[i] = slr[i] << 1;
		if (slr[i+1] & 0x8000) slr[i] |= 0x0001;
	}
	slr[3] = slr[3] << 1;

	if (gin < 2) slr[3] |= 0x0001;
	if (flexSyncBitCount < 64 && ++flexSyncBitCount < 64) return;

	if (flex_blk == 0) // Need sync-up, or just end of transmission?
	{
		if (flex_timer && !flex_bc)
		{
			if (nOnes(slr[2] ^ EOT1) + nOnes(slr[3] ^ EOT2) == 0)	// End of transmission?
			{
				flex_timer=0;
				flexContinuity = pdw::flex::FrameContinuity();
				display_showmo(MODE_IDLE);
				return;
			}
		}
		// center portion always the same
		nh = nOnes(slr[1] ^ SYNC1) + nOnes(slr[2] ^ SYNC2);

		const bool invertedCandidate = nh > 16;
		const int centreErrors = invertedCandidate ? 32 - nh : nh;
		const bool track = !flex_bc && Profile.flex_1600 && !bFlexActive;
		bool invertRecovered = false;
		const bool recovered = track && flexContinuity.VerifyNext(slr, ecs, bch, ob, invertRecovered);
		const int firstWord = slr[0] ^ (invertedCandidate ? 0xFFFF : 0);
		const int lastWord = slr[3] ^ (invertedCandidate ? 0xFFFF : 0);
		if (track && !recovered && centreErrors <= 6 && flexContinuity.Consider(centreErrors +
			nOnes(firstWord ^ syncs[0]) + nOnes(lastWord ^ ~syncs[0]), invertedCandidate)) return;
		if (!flex_bc && (recovered || centreErrors <= 2))
		{
			int speed = recovered ? 0 : -1;
			for (int candidate = 0; !recovered && candidate < 8; ++candidate)
			{
				if (!syncs[candidate]) continue;
				const int errors = centreErrors + nOnes(firstWord ^ syncs[candidate]) +
					nOnes(lastWord ^ ~syncs[candidate]);
				if (errors > 2) continue;
				if (speed != -1) return;
				speed = candidate;
			}
			if (speed == -1)
			{
				if (centreErrors < 2 && nOnes(slr[0] ^ slr[3] ^ 0xFFFF) < 2)
				{
					display_color(&Pane1, COLOR_MISC);
					display_line(&Pane1);
					sprintf_s(sync, " UNKNOWN SYNC HEADER : %hX %hX %hX %hX", slr[0], slr[1], slr[2], slr[3]);
					display_show_strV2(&Pane1, sync);
					display_line(&Pane1);
				}
				return;
			}
			const int mode = speed & 3;
			if (!(mode == 0 ? Profile.flex_1600 : mode == 3 ? Profile.flex_6400 : Profile.flex_3200)) return;
			flex_speed = mode == 0 ? STAT_FLEX1600 : mode == 3 ? STAT_FLEX6400 : STAT_FLEX3200;
			if (recovered ? invertRecovered : invertedCandidate) InvertData();
			bFlexActive = true;
			flex_timer = 20;
			g_sps = (speed & 1) ? 3200 : 1600;
			level = (speed & 2) ? 4 : 2;
			bReflex = (speed & 4) != 0;
			if (g_sps == 3200) g_sps2 = 3200;
			// Commit the holdoff only after a supported, enabled header has
			// passed both outer-word checks. A centre-only match in noise
			// must not manufacture a FIW, frame or decoder error statistics.
			flexContinuity.Begin(recovered);
			flex_bc = recovered ? 41 : 89;

			// FINE DIDDLE RCV CLOCK RIGHT HERE****************************
			// idea - take average error over last 64 bits; subtract it off
			// this allows us to go to slower main rcv loop clock response

			// get average rcv clock error over last 64 bits
			for (j=0; j<64; j++) aver = aver + rcver[j];

			aver *= 0.015625;

			// divide by two - just for the heck of it

			aver *= 0.5;
			exc  += aver;

			// go to slower main rcv loop clock

			rcv_clkt = rcv_clkt_fl;
		}

		if (flex_bc > 0)
		{
			flex_bc--;

			// pick off cycle info word (bit numbers 71 to 40 in sync holdoff)
			if (!recovered && (flex_bc < 72) && (flex_bc > 39))
			{
				if (gin < 2) ob[71-flex_bc] = 1;
				else ob[71-flex_bc] = 0;
			}
			else if (flex_bc == 39)
			{
				if (g_sps2 == 3200)	// Tell soundcard routines we are changing
				{
					cross_over = 1;		// from 1600 to 3200 baud rate, and
					BaudRate = 3200;	// also need to skip some sync-up-data.
				}

				// process cycle info word when its been collected

				cer = ecd();		// do error correction

				if (cer <= 2)
				{
					int information = 0;
					for (int bit = 0; bit < 21; ++bit)
						if (!ob[bit]) information |= 1 << bit;
					const int cycle = (information >> 4) & 15;
					const int frameNumber = (information >> 8) & 127;
					flexContinuity.Information(cycle, frameNumber, cer == 0 && pdw::flex::ValidControlWord(information));
					display_cfstatus(cycle, frameNumber);
				}
				else
				{
					flexContinuity.Information(-1, -1);
					display_cfstatus(-1, -1);
				}

				bFLEX_Frame_contains_SI = false;

				if (bFlexActive)
				{
					if (bReflex) reflex_flag = 0x10;
					
					if (level == 2)
					{
						if (g_sps == 1600)
						{
							display_showmo(MODE_FLEX_A + reflex_flag);
						}
						else if (g_sps == 3200)
						{
							display_showmo(MODE_FLEX_A + MODE_FLEX_C + reflex_flag);
						}
					}
					else if (level == 4)
					{
						if (g_sps == 1600)
						{
							display_showmo(MODE_FLEX_A + MODE_FLEX_B + reflex_flag);
						}
						else if (g_sps == 3200)
						{
							display_showmo(MODE_FLEX_A + MODE_FLEX_B + MODE_FLEX_C + MODE_FLEX_D + reflex_flag);
						}
					}
				}
			}

			if (flex_bc == 0)
			{
				flex_blk = 11;
				bct = 0;
				hbit = 0;

				// at this point data rate could become either 1600 or 3200 SPS
				if (g_sps == 1600)
				{
					ct_bit = ct1600; // ct_bit = serial port baudrate
					BaudRate = 1600; // BaudRate = soundcard baudrate
				}
				else	// Note we don't change baud rate for soundcard here,
				{		// as we have already changed baud rate. 
					ct_bit = ct3200;
				}
				rcv_clkt = rcv_clkt_hi;	// loosen up rcv loop clock constant again
			}
		}
	}
	else	// update phases depending on transmission speed
	{
		if (g_sps == 1600)
		{
			// always have PHASE A
			if (gin < 2) phase_A.block[bct] = 1;
			else phase_A.block[bct] = 0;
			phase_A.block_rel[bct] = (level == 2)
				? pdw::signal::CurrentPagingSymbolReliability() : 0u;

			// if 4 level FSK - do PHASE B also
			if (level == 4)
			{
				if ((gin == 0) || (gin == 3)) phase_B.block[bct] = 1;
				else phase_B.block[bct] = 0;
				phase_B.block_rel[bct] = 0u;
			}
			bct++;
		}
		else	// split out bits
		{
			if (hbit == 0)
			{
				if (gin < 2) phase_A.block[bct] = 1;
				else phase_A.block[bct] = 0;
				phase_A.block_rel[bct] = (level == 2)
					? pdw::signal::CurrentPagingSymbolReliability() : 0u;

				if (level == 4)
				{
					if ((gin == 0) || (gin == 3)) phase_B.block[bct] = 1;
					else phase_B.block[bct] = 0;
					phase_B.block_rel[bct] = 0u;
				}
				hbit++;
			}
			else
			{
				if (gin < 2) phase_C.block[bct] = 1;
				else phase_C.block[bct] = 0;
				phase_C.block_rel[bct] = (level == 2)
					? pdw::signal::CurrentPagingSymbolReliability() : 0u;

				if (level == 4)
				{
					if ((gin == 0) || (gin == 3)) phase_D.block[bct] = 1;
					else phase_D.block[bct] = 0;
					phase_D.block_rel[bct] = 0u;
				}

				hbit = 0;
				bct++;
			}
		}

		if (bct == 256)
		{
			bct = 0;	   // also pass on block # (0 - 10)

			phase='A';
			phase_A.showblock(11-flex_blk);

			if (level == 4)
			{
				phase='B';
				phase_B.showblock(11-flex_blk);
			}

			if (g_sps == 3200)
			{
				phase='C';
				phase_C.showblock(11-flex_blk);

				if (level == 4)
				{
					phase='D';
					phase_D.showblock(11-flex_blk);
				}
			}

			flex_blk--;

			if (flex_blk == 0)	// if finished set speed back to 1600 sps
			{
				ct_bit = ct1600;  // ct_bit = serial port baudrate
				BaudRate = 1600;  // BaudRate = soundcard baudrate

				bFlexActive = false;

				// if in reflex mode: display raw message if BIW != 0x1fffff
				if (bReflex && (phase_A.frame[0] != 0x1fffffl))
				{
					phase_A.showwordhex(0);

					for (i=0; i<88; i++)
					{
						phase_A.showword(i);
						phase_B.showword(i);
						phase_C.showword(i);
						phase_D.showword(i);
					}
					ShowMessage();
				}
			}
		}
	}
}


void display_cfstatus(int cycle, int frame)
{
	static int oldframe=-1;
	if (cycle < 0 || frame < 0)
	{
		oldframe = -1;
		iCurrentCycle = 99;
		iCurrentFrame = 999;
		return;
	}

	if (oldframe == frame)
	{
		if (Profile.convert_si && bFLEX_Frame_contains_SI)
		{
			if (++frame >= 128)
			{
				frame = 0;
				if (++cycle >= 15) cycle = 0;
			}
		}
	}
	oldframe = frame;

	if (cycle == 15)
	{
		iCurrentCycle = 99;				// Sometimes PDW seems to display cycle "15", which
		iCurrentFrame = 999;			// does not exist, so let's display 99/999

		CountBiterrors(5);
	}
	else
	{
		iCurrentCycle = cycle;
		iCurrentFrame = frame;
	}
}
// end of display_cfstatus()
