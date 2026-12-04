//
// Misc.cpp
//

#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>
#include "headers\pdw.h"
#include "headers\initapp.h"
#include "headers\gfx.h"
#include "headers\decode.h"
#include "headers\misc.h"
#include "headers\language.h"
#include "headers\sound_in.h"
#include "headers\helper_funcs.h"
#include "headers\message_router.h"
#include "headers\gateway_outbox.h"
#include "utils\binary.h"
#include "utils\assembled_message_visibility_core.h"
#include "utils\audio_signal_core.h"
#include "utils\decoded_event.h"
#include "utils\filter_match_core.h"
#include "utils/pane_history.h"
#include "utils\flex_fragment_reassembly_core.h"
#include "utils\message_archive.h"
#include "utils\multi_channel_manager.h"
#include "utils\multipart_message_reassembly_core.h"

#include <memory>
#include <sstream>
#include "utils/legacy_message_safety.h"

#define FILTER_PARAM_LEN	500
#define MAXIMUM_GROUPSIZE	1000
#define CAPCODES_INDEX		0

#define MAX_SEPFILES		32

#define MONITOR				0
#define FILTER				1
#define SEPARATE			2

#define BLOCK_ADDRESS		0
#define BLOCK_TIME			1
#define BLOCK_CHECKSUM		2
#define BLOCK_MSGADDRESS	0x01	// == 1
#define BLOCK_ONLYMSG		0x02	// == 2
#define BLOCK_TIMER			0x03	// == 3
#define BLOCK_OPTION		0x03	// == First 2 bits
#define BLOCK_LOGFILE		0x04

#define OPEN_FILE			0
#define CLOSE_FILES			1

#define CURRENT				0
#define PREVIOUS			1

#define BUILDSHOWLINE_LINEFEED 1
#define BUILDSHOWLINE_LASTCHAR 2

unsigned int bch[1025], ecs[25];     // error correction sequence

int iMatch=-1, iAddrMatch=-1, iTextMatch=-1, iTextLength=0;
int iTextPositions[10], iTextLengths[10];

int iCurrentCycle, iCurrentFrame;	// Current flex cycle / frame

int aGroupCodes[17][MAXIMUM_GROUPSIZE];
int GroupFrame[17] = { -1, -1, -1, -1, -1, -1, -1, -1,
					   -1, -1, -1, -1, -1, -1, -1, -1, -1 };

int iPanePos=0;								// PH: Current line position, used by Wordwrap
int iLabelspace_Logfile[2];					// PH: # of spaces before label ([MONITOR] / [FILTER])

int  iConvertingGroupcall=0;				// PH: Set with groupbit if converting a groupcall
bool bMode_IDLE=true;						// PH: Set if not receiving data

bool bMobitexReplace;						// PH: Set if a mobitex message needs to be replaced (replace.txt)
char szMobitexReplace[256];					// PH: Contains mobitex replacement string (replace.txt)

char aNumeric[17]={"0123456789*U -]["};		// contains numeric paging data format

bool bShown[2]  = { false, false };
bool bLogged[3] = { false, false, false };

char Current_MSG[9][MAX_STR_LEN];			// PH: Buffer for all message items
											// 1 = MSG_CAPCODE
											// 2 = MSG_TIME
											// 3 = MSG_DATE
											// 4 = MSG_MODE
											// 5 = MSG_TYPE
											// 6 = MSG_BITRATE
											// 7 = MSG_MESSAGE
											// 8 = MSG_MOBITEX


char Previous_MSG[2][9][MAX_STR_LEN];		// PH: Buffer for previous message items
											// PH: [8]=last filtered messagetext

unsigned long int iSecondsElapsed=0;
pdw::legacy::DuplicateCache duplicateCache;	// PH: Array used for blocking messages

std::string szLogFileLine;			// PH: Current Logfile line
char szSepfilenames[MAX_SEPFILES][MAX_PATH];// PH: Buffer for current separate filename and the sepfiles in current groupcall
FILE* pSepFilterFiles[MAX_SEPFILES];
extern char szWindowText[6][1000];
extern char szFilenameDate[16];				// PH: Global buffer for date as filename

BYTE message_color[MAX_STR_LEN+1];			// buffer for filter colors
BYTE messageitems_colors[7];				// buffer for message items colors
unsigned char message_buffer[MAX_STR_LEN+1];// buffer for message characters
unsigned char mobitex_buffer[MAX_STR_LEN+1];// buffer for mobitex characters
unsigned char rev_msg_buffer[MAX_STR_LEN+1];// required for logfile output

int iMessageIndex=0;

static void CopyCurrentMessageField(int field, const std::string& value)
{
	strncpy(Current_MSG[field], value.c_str(), MAX_STR_LEN - 1);
	Current_MSG[field][MAX_STR_LEN - 1] = '\0';
}

char *dsc_pchar;
BYTE *dsc_pcolor;

FILE *pBlocked = NULL;						// PH: Used for blocked messages

// True only during the synchronous copy emitted after a complete FLEX
// fragment chain.
static bool g_showingAssembledFlexCopy = false;
static bool g_bypassMultipartReassembler = false;
static bool g_dscLastWasCr = false;
static pdw::multipart::MultipartReassembler g_multipartMessageReassembler(
	64, 45000, MAX_STR_LEN - 1, 32);
static pdw::assembled::VisibilityGuard g_assembledMessageVisibility(64, 120000);

namespace
{
	INIT_ONCE g_paneDataLockOnce = INIT_ONCE_STATIC_INIT;
	CRITICAL_SECTION g_paneDataLock;
	volatile LONG g_pane1RefreshPending = 0;
	volatile LONG g_pane2RefreshPending = 0;

	BOOL CALLBACK InitializePaneDataLock(PINIT_ONCE, PVOID, PVOID*)
	{
		InitializeCriticalSection(&g_paneDataLock);
		return TRUE;
	}

	void EnsurePaneDataLock()
	{
		InitOnceExecuteOnce(&g_paneDataLockOnce, InitializePaneDataLock, NULL, NULL);
	}

	class PaneDataGuard
	{
	public:
		PaneDataGuard() { PdwPaneDataEnter(); }
		~PaneDataGuard() { PdwPaneDataLeave(); }
	private:
		PaneDataGuard(const PaneDataGuard&);
		PaneDataGuard& operator=(const PaneDataGuard&);
	};

	pdw::display::PaneHistory& HistoryFor(const PaneStruct* pane)
	{
		static pdw::display::PaneHistory histories[2];
		return histories[pane == &Pane2 ? 1 : 0];
	}

	pdw::display::PaneSurface SurfaceFor(PaneStruct* pane)
	{
		return {pane->buff_char, pane->buff_color, static_cast<int>(pane->buff_lines),
			LINE_SIZE + 1, COLOR_MESSAGE, COLOR_UNUSED};
	}

	void QueuePaneRefresh(PaneStruct* pane)
	{
		if (!pane || !pane->hWnd) return;
		volatile LONG* pending = pane == &Pane1 ?
			&g_pane1RefreshPending : &g_pane2RefreshPending;
		if (InterlockedExchange(pending, 1) == 0)
			PostMessage(pane->hWnd, PDW_DEFERRED_PANE_REFRESH_MESSAGE, 0, 0);
	}

	int PaneCurrentPosition(PaneStruct* pane)
	{
		PaneDataGuard guard;
		return pane ? pane->currentPos : 0;
	}
}

void PdwPaneDataEnter(void)
{
	EnsurePaneDataLock();
	EnterCriticalSection(&g_paneDataLock);
}

void PdwPaneDataLeave(void)
{
	LeaveCriticalSection(&g_paneDataLock);
}

void PdwHandleDeferredPaneRefresh(PaneStruct *pane)
{
	if (!pane || !pane->hWnd) return;
	volatile LONG* pending = pane == &Pane1 ?
		&g_pane1RefreshPending : &g_pane2RefreshPending;
	InterlockedExchange(pending, 0);
	int maximum = 0;
	int position = 0;
	{
		PaneDataGuard guard;
		pane->iVscrollMax = (std::max)(0, static_cast<int>(pane->Bottom) - static_cast<int>(pane->cyLines));
		pane->iVscrollPos = min(pane->iVscrollPos, pane->iVscrollMax);
		maximum = pane->iVscrollMax;
		position = pane->iVscrollPos;
	}
	SetScrollRange(pane->hWnd, SB_VERT, 0, maximum, FALSE);
	SetScrollPos(pane->hWnd, SB_VERT, position, TRUE);
	InvalidateRect(pane->hWnd, NULL, TRUE);
}

static std::uint64_t MultipartMessageNowMs()
{
	static DWORD previousTick = 0;
	static std::uint64_t tickEpoch = 0;
	const DWORD currentTick = GetTickCount();
	if (currentTick < previousTick) tickEpoch += (static_cast<std::uint64_t>(1) << 32);
	previousTick = currentTick;
	return tickEpoch + currentTick;
}


void ResetBools();
bool BlockChecker(char *address, int fnu, char *message, bool reject);
static std::string FilterCsvColumns(const char* columns, bool header);
static void WriteFilterCsvHeader(FILE* file, const char* columns);

// Displays debug messages in the filter pane.
void misc_debug_msg(char *msg)
{
	display_color(&Pane2, COLOR_MESSAGE);
	display_show_strV2(&Pane2, msg);
}

// Reverse words in buffer which contain characters from the current character set.
// Note: Used by Hebrew language which displays messages right to left.
void reverse_msg_words(void)
{
	unsigned char *s = message_buffer; 
	int r;
	int start_x, end_x;

	int v = strlen((char *)s);

	for (int loop=0; loop < v; loop++)
	{
		if (in_lang_tbl(message_buffer[loop]) || isdigit(message_buffer[loop]))
		{
			start_x = loop;
			while (loop < v)
			{
				// If not a digit and not in language table then endof word/number.
				// Allow control characters.
				if (!in_lang_tbl(message_buffer[loop+1]))
				{
					if (message_buffer[loop+1] > 65) break;
				}
				if (message_buffer[loop+1] == 0) break;
				loop++;
			}
			end_x = loop;

			if (end_x > start_x)
			{
				r = 0;
				while (end_x >= start_x) rev_msg_buffer[r++] = message_buffer[end_x--];
				rev_msg_buffer[r] = 0;
				r=0;

				while (rev_msg_buffer[r] != 0)
				{
					message_buffer[start_x++] = rev_msg_buffer[r];
					r++;
				}
			}
		}
	}
}

// Passes string to filter buffer
void display_show_str(PaneStruct *pane, char strin[])
{
	for (int x=0; ((strin[x] != 0) && (x < 256)); x++)
	{
		display_show_char(pane, strin[x]);
	}
}

// Passes string to "pane's" buffer.
void display_show_strV2(PaneStruct *pane, char strin[])
{
	for (int x=0; ((strin[x] != 0) && (x < 256)); x++)
	{
		build_show_line(pane, strin[x], 0);
	}
}

// Builds the filter string to be shown in the upper/lower panes.
void display_show_char(PaneStruct *pane, char cin)
{
	if (Profile.monitor_mobitex)
	{
		if (cin == 0)
		{
			message_buffer[iMessageIndex] = '·';
			mobitex_buffer[iMessageIndex] = '·';
		}
		else if ((cin > 0) && (cin < 32))
		{
			message_buffer[iMessageIndex] = cin+32;
			mobitex_buffer[iMessageIndex] = cin;		// Keep original characters
		}
		else if ((cin > 126) && (cin != '»'))
		{
			message_buffer[iMessageIndex] = ' ';
			mobitex_buffer[iMessageIndex] = cin;		// Keep original characters
		}
		else
		{
			message_buffer[iMessageIndex] = cin;
			mobitex_buffer[iMessageIndex] = cin;		// Keep original characters
		}
	}
	else
	{
		PaneDataGuard guard;
		const BYTE charColor = pane->currentColor;
		const unsigned char uch = static_cast<unsigned char>(cin);
		const unsigned char linefeedGlyph = static_cast<unsigned char>('»');
		if (charColor == COLOR_BITERRORS && !Profile.monitor_acars && !Profile.monitor_mobitex)
		{
			g_dscLastWasCr = false;
			if (uch < 32 || uch >= 127)
				cin = '?';
		}
		else if (uch == '\n' || (uch == '\r' && !Profile.monitor_acars))
		{
			if (uch == '\n' && iMessageIndex > 0 &&
				message_buffer[iMessageIndex - 1] == linefeedGlyph &&
				g_dscLastWasCr)
			{
				g_dscLastWasCr = false;
				return;
			}
			g_dscLastWasCr = (uch == '\r');
			cin = '»';	// PH: Convert CR/LF line breaks to '»'
		}
		else
		{
			g_dscLastWasCr = false;
			if (uch == '\t' && !Profile.monitor_acars)
			{
				cin = ' ';
			}
			else if (uch >= 127 && uch != linefeedGlyph)
			{
				cin = '?';	// Display '?' for DEL (0x7F) and unexpected high bytes
			}
			else if (uch > 0 && uch < 32)
			{
				if (!((uch == 23 || uch == 4) && Profile.monitor_acars))
					cin = '?';	// Display '?' instead of raw control characters
			}
		}
		message_buffer[iMessageIndex] = static_cast<unsigned char>(cin);
		message_color[iMessageIndex] = charColor;
		if (iMessageIndex < MAX_STR_LEN-1) iMessageIndex++;
		return;
	}
	{
		PaneDataGuard guard;
		message_color[iMessageIndex] = pane->currentColor;
	}

	if (iMessageIndex < MAX_STR_LEN-1) iMessageIndex++;

} // end of display_show_char


void PdwResetPaneHistory(PaneStruct *pane)
{
	PaneDataGuard guard;
	HistoryFor(pane) = pdw::display::PaneHistory{};
}

void PdwResizeMessagePane(PaneStruct *pane, int width, int height)
{
	if (width <= 0 || cxChar <= 0 || cyChar <= 0) return;
	int maximum, position;
	bool rewrapped;
	{
		PaneDataGuard guard;
		pane->cxClient = width;
		pane->cyClient = height;
		pane->cyLines = height / cyChar;
		if (!pane->buff_lines || !pane->buff_char || !pane->buff_color) return;
		auto& history = HistoryFor(pane);
		const int columns = (std::max)(1, (std::min)(LINE_SIZE, width / static_cast<int>(cxChar)));
		rewrapped = history.Columns() != columns;
		const bool follow = pane->iVscrollPos >= pane->iVscrollMax;
		const int anchor = history.Resize(SurfaceFor(pane), columns, follow ? -1 : pane->iVscrollPos);
		pane->Bottom = history.Rows();
		maximum = pane->iVscrollMax = (std::max)(0, history.Rows() - static_cast<int>(pane->cyLines));
		position = pane->iVscrollPos = follow ? maximum : (std::min)(maximum, anchor);
		pane->iHscrollMax = pane->iHscrollPos = 0;
	}
	if (rewrapped && select_pane == pane)
	{
		select_on = selected = selecting = 0;
		if (GetCapture() == pane->hWnd) ReleaseCapture();
	}
	int& labelOffset = pane == &Pane1 ? PL1_SCount : PL2_SCount;
	if (labelOffset)
	{
		labelOffset = 0;
		DrawPaneLabels(ghWnd, pane == &Pane1 ? PANE1 : PANE2);
	}
	SetScrollRange(pane->hWnd, SB_HORZ, 0, 0, TRUE);
	SetScrollRange(pane->hWnd, SB_VERT, 0, maximum, FALSE);
	SetScrollPos(pane->hWnd, SB_VERT, position, TRUE);
	InvalidateRect(pane->hWnd, NULL, TRUE);
}

void build_show_line(PaneStruct *pane, char cin, int option)
{
	PaneDataGuard guard;
	if (!pane->buff_lines || !pane->buff_char || !pane->buff_color) return;
	auto& history = HistoryFor(pane);
	if (option == BUILDSHOWLINE_LINEFEED)
	{
		display_line(pane);
		history.BeginIndented(iItemPositions[MSG_MESSAGE]);
	}
	else
	{
		if (history.Position() >= MAX_STR_LEN + LINE_SIZE)
		{
			display_line(pane);
			history.BeginIndented(iItemPositions[MSG_MESSAGE]);
		}
		history.Append(cin, pane->currentColor);
	}
	iPanePos = pane->currentPos = history.Position();
}

void display_line(PaneStruct *pane)
{
	PaneDataGuard guard;
	if (!pane->buff_lines || !pane->buff_char || !pane->buff_color) return;
	auto& history = HistoryFor(pane);
	const auto surface = SurfaceFor(pane);
	if (!history.Columns() && pane->cxClient && cxChar > 0)
		history.Resize(surface, static_cast<int>(pane->cxClient) / static_cast<int>(cxChar), -1);
	const int oldVscrollPos = pane->iVscrollPos;
	const bool follow = pane->iVscrollPos >= pane->iVscrollMax;
	const int removed = history.Finish(surface, iItemPositions[MSG_MESSAGE],
		Profile.monitor_acars ? 16 : 0, !Profile.monitor_mobitex && !Profile.monitor_acars);
	pane->Bottom = history.Rows();
	pane->iVscrollMax = (std::max)(0, history.Rows() - static_cast<int>(pane->cyLines));
	pane->iVscrollPos = follow ? pane->iVscrollMax : (std::max)(0, pane->iVscrollPos - removed);
	if (select_pane == pane && (pane->iVscrollPos != oldVscrollPos || removed > 0))
	{
		select_on = selected = selecting = 0;
	}
	iPanePos = pane->currentPos = 0;
	QueuePaneRefresh(pane);
}


void AddAssignment(int assignedframe, int groupbit, int capcode)
{
	if (groupbit < 0 || groupbit >= 16)
	{
		if (iMessageIndex || message_buffer[0]) SuppressCurrentMessage();
		return;
	}
	if ((GroupFrame[groupbit] != assignedframe) &&
		(GroupFrame[groupbit] != -1) &&
		(aGroupCodes[groupbit][CAPCODES_INDEX]))
	{
		Remove_MissedGroupcall(groupbit);
	}

	if (aGroupCodes[groupbit][CAPCODES_INDEX] < MAXIMUM_GROUPSIZE - 1)
	{
		aGroupCodes[groupbit][CAPCODES_INDEX]++;
		aGroupCodes[groupbit][aGroupCodes[groupbit][CAPCODES_INDEX]] = capcode;

		GroupFrame[groupbit] = assignedframe;
	}
	if (iMessageIndex || message_buffer[0])
	{
		SuppressCurrentMessage();
	}
}

void ConvertGroupcall(int groupbit, char *vtype, int capcode)
{
	char szFile[MAX_PATH];

	extern int nCount_Blocked;	// PH: To keep track of the number of blocked messages
	extern int nCount_Missed[2];

	std::uint32_t addresses=0;
	char address[16]="";

	message_buffer[iMessageIndex] = 0;		// terminate the buffer string

	if (groupbit >= 0 && groupbit < 16 && capcode >= 2029568 && capcode <= 2029583)	// PH: If current capcode is a groupcode
	{
		if (GroupFrame[groupbit] == iCurrentFrame)
		{
			SortGroupCall(groupbit);	// PH: Sort current groupcall in ascending order

			if (Profile.BlockDuplicate)
			{
				for (int nCapcode=1; nCapcode <= aGroupCodes[groupbit][CAPCODES_INDEX] && nCapcode < MAXIMUM_GROUPSIZE; nCapcode++)
				{
					addresses += static_cast<std::uint32_t>(aGroupCodes[groupbit][nCapcode]);			// Make a sum of all capcodes
				}
				addresses += static_cast<std::uint32_t>(aGroupCodes[groupbit][CAPCODES_INDEX]) << 25u;	// MSB bits represent the number of capcodes

				sprintf(address, "%i", static_cast<int>(addresses));

				if (BlockChecker(address, 0, (char*)message_buffer, false))
				{
					if (Profile.show_rejectblocked)
					{
						strcpy_s(szWindowText[5], pdw::legacy::DuplicateStatus(true));
					}

					if ((Profile.BlockDuplicate & BLOCK_LOGFILE) && !pdw::multichannel::WorkerActive())
					{
						_snprintf_s(szFile, sizeof(szFile), _TRUNCATE, "%s\\blocked.txt", szPath);

						if ((pBlocked = fopen(szFile, "a")) != NULL)
						{
							Get_Date_Time();
							fprintf(pBlocked, "%i %s %s  %s\n", 2029568+groupbit, szCurrentTime, szCurrentDate, message_buffer);
							fclose(pBlocked);
							pBlocked = NULL;
						}
					}
					nCount_Blocked++;

					GroupFrame[groupbit] = -1;

					memset(aGroupCodes[groupbit], 0, sizeof(aGroupCodes[groupbit]));

					iConvertingGroupcall = 0;
					SuppressCurrentMessage();
					return;
				}
			}
			iConvertingGroupcall=groupbit+1;

			strcpy(Current_MSG[MSG_TYPE], " GROUP ");

			CreateDateFilename("", NULL);		// Get current date to use as filename

			for (int nCapcode=1; nCapcode <= aGroupCodes[groupbit][CAPCODES_INDEX]; nCapcode++)
			{
				if (aGroupCodes[groupbit][nCapcode] == 9999999) strcpy(Current_MSG[MSG_CAPCODE], "???????");
				else sprintf(Current_MSG[MSG_CAPCODE], "%07i", aGroupCodes[groupbit][nCapcode]);

				ShowMessage();	// PH: Display current short instruction
			}
			sprintf(Current_MSG[MSG_CAPCODE], "%07i", capcode);
			strcpy(Current_MSG[MSG_TYPE], vtype);

			ShowMessage();		// PH: Display current groupcode & original vector type

			memset(aGroupCodes[groupbit], 0, sizeof(int) * MAXIMUM_GROUPSIZE);

			GroupFrame[groupbit] = -1;

			iConvertingGroupcall=0;		// PH: Reset for next groupmessage
		}
		else
		{
			if (GroupFrame[groupbit] != -1) Remove_MissedGroupcall(groupbit);
			if (Current_MSG[MSG_BITRATE][3] == '0') nCount_Missed[1]++;
			CountBiterrors(5);
			ShowMessage();		// PH: Display only groupcode
			iConvertingGroupcall = 0;
			SuppressCurrentMessage();
			return;
		}
	}
	iConvertingGroupcall = 0;
	SuppressCurrentMessage();
}


void SortGroupCall(int groupbit)	// PH: Sort aGroupCodes[groupbit]
{
	for (int nCapcode=1; nCapcode <= aGroupCodes[groupbit][CAPCODES_INDEX]; nCapcode++)
	{
		int min, j;
		for (min=nCapcode, j=nCapcode+1;
			j < MAXIMUM_GROUPSIZE && aGroupCodes[groupbit][j] > 0; j++)
		{
			if (aGroupCodes[groupbit][j] < aGroupCodes[groupbit][min]) min = j;
		}

		int tmp=aGroupCodes[groupbit][nCapcode];

		aGroupCodes[groupbit][nCapcode] = aGroupCodes[groupbit][min];
		aGroupCodes[groupbit][min] = tmp;  // swap them
	}
}


void Check4_MissedGroupcalls()
{
	int difference, assignedframe;
	int currentframe=iCurrentFrame;

	for (int groupbit=0; groupbit<16; groupbit++)
	{
		if (GroupFrame[groupbit] != -1)		// Check if assignment in buffer for this groupcode
		{
			assignedframe = GroupFrame[groupbit];	// Get assigned frame

			if ((assignedframe > 120) && (currentframe < 8)) currentframe  += 128;	// Assigned frame was in previous cycle
			if ((assignedframe < 8) && (currentframe > 120)) assignedframe += 128;	// Assigned frame is in next cycle

			difference = assignedframe-currentframe;	// Calculate difference

			if (difference <= 0)	// If difference is 0 or lower, a groupcall has been missed
			{
				Remove_MissedGroupcall(groupbit);
			}
		}
	}
}


void Remove_MissedGroupcall(int groupbit)
{
	if (groupbit < 0 || groupbit >= 16) return;
	extern int nCount_Missed[2], nCount_Messages, nCount_Groupcalls;
	char szFile[MAX_PATH];
	
	FILE *pFLEX_missed = NULL;			// PH: file: "missed-groupcalls.txt"

	if (!pdw::multichannel::WorkerActive())
	{
		_snprintf_s(szFile, sizeof(szFile), _TRUNCATE, "%s\\missed-groupcalls.txt", szPath);

		if (!FileExists(szFile))
		{
			if ((pFLEX_missed = fopen(szFile, "a")) != NULL)
			{
				fprintf(pFLEX_missed, " Missed Groupcalls:\n\n");
			}
		}
		else if (pFLEX_missed == NULL) pFLEX_missed = fopen(szFile, "a");
	}

	if (pFLEX_missed)
	{
		Get_Date_Time();
		fprintf(pFLEX_missed, " %s %s (%i-%03i) : ", szCurrentDate, szCurrentTime, groupbit+2029568, GroupFrame[groupbit]);

		SortGroupCall(groupbit);	// PH: Sort current groupcall in ascending order

		for (int nCapcode=1; nCapcode < MAXIMUM_GROUPSIZE && aGroupCodes[groupbit][nCapcode] > 0; nCapcode++)
		{
			if (aGroupCodes[groupbit][nCapcode] == 9999999) fprintf(pFLEX_missed, "??????? ");
			else fprintf(pFLEX_missed, "%07i ", aGroupCodes[groupbit][nCapcode]);
		}

		fwrite("\n", 1, 1, pFLEX_missed);
		fclose(pFLEX_missed);
		pFLEX_missed = NULL;
	}
	memset(aGroupCodes[groupbit], 0, sizeof(int) * MAXIMUM_GROUPSIZE);

	strcpy(szWindowText[5], "MISSED GROUPCALL!");

	GroupFrame[groupbit] = -1;

	nCount_Missed[0]++;

	CountBiterrors(10);
}


static DecodedMessageNotificationContext BuildGatewayNotification(
	bool filterMatched, bool monitorOnly, bool filtered, bool rejected,
	bool blockedDuplicate, bool groupCall, bool groupFinal, bool fragmented,
	bool assembled, int matchedFilter, const char* filterLabel,
	const char* messageOverride)
{
	DecodedMessageNotificationContext notification;
	notification.filterMatched = filterMatched;
	notification.monitorOnly = monitorOnly;
	notification.filtered = filtered;
	notification.rejected = rejected;
	notification.blockedDuplicate = blockedDuplicate;
	notification.groupCall = groupCall;
	notification.groupFinal = groupFinal;
	notification.fragmented = fragmented;
	notification.assembled = assembled;
	notification.selectedForEmail = matchedFilter >= 0 ? Profile.filters[matchedFilter].smtp : 0;
	notification.outputRoutingConfigured = matchedFilter >= 0 ?
		Profile.filters[matchedFilter].output_routing_configured != 0 : false;
	notification.outputRoutes = matchedFilter >= 0 ?
		Profile.filters[matchedFilter].output_routes : 0;
	notification.filterIndex = matchedFilter;
	const int groupBit = iConvertingGroupcall ? iConvertingGroupcall - 1 :
		(groupFinal ? atoi(Current_MSG[MSG_CAPCODE]) - 2029568 : -1);
	notification.groupBit = (groupBit >= 0 && groupBit < 16) ? groupBit : -1;
	notification.cycle = strstr(Current_MSG[MSG_MODE], "FLEX") ? iCurrentCycle : -1;
	notification.frame = strstr(Current_MSG[MSG_MODE], "FLEX") ? iCurrentFrame : -1;
	notification.address = Current_MSG[MSG_CAPCODE];
	notification.time = Current_MSG[MSG_TIME];
	notification.date = Current_MSG[MSG_DATE];
	notification.mode = Current_MSG[MSG_MODE];
	notification.messageType = Current_MSG[MSG_TYPE];
	notification.bitrate = Current_MSG[MSG_BITRATE];
	notification.message = messageOverride ? messageOverride : Current_MSG[MSG_MESSAGE];
	notification.filterLabel = filterLabel ? filterLabel : "";
	return notification;
}

void ShowMessage()
{
	int pos, i, j, k, iSepfile, pane;
	int iMOBITEX=0;							// PH: Set if converting a Mobitex message
	int BlockOnlyMsg =((Profile.BlockDuplicate & BLOCK_OPTION) == BLOCK_ONLYMSG);

	bool bMONITOR=true;		// PH: To indicate if current message has to be written to Pane1

	bool bBlock=false, bSkip_character=false;
	bool bMATCH=false, bMONITOR_ONLY=false, bFILTERED=false;
	const bool bAssembledFlexCopy = g_showingAssembledFlexCopy;
	bool bAssembledTextMessage = false;
	bool bShowMessage=true, bFragment=false, bGroupcode;
	bool bNumeric=false;
	bool acceptedRowDisplayed=false;
	bool bNewFile, bNewLine;					// PH: To indicate if the logfile is new / already exists
	bool bSeparator[2] = { true, true };		// PH: Set if a separator is needed
	bool bCombine = false;						// PH: Used for grouping not-group messages

	static bool bPlayWaveFile, bPreviousDoubleDisplay=false;
	static bool bPreviousNumeric[2]= { false, false };	// PH: Was prev.MSG numeric?
														// ([MONITOR] / [FILTER])
	char szFilename[MAX_PATH];					// Buffer for filenames
	char szFragment[50]="";						// Buffer for fragment text
	char temp[MAX_STR_LEN];						// Temp buffer
	char ch;									// Buffer for current character (message_buffer[pos])
	char szLabelspacing[100];					// PH: Spaces before label
	char szCurrentLabel[2][FILTER_LABEL_LEN+50] = { "", "" };
	char aGroupnumbers[16][8]={"-1", "-2", "-3", "-4", "-5", "-6", "-7", "-8", "-9", "10", "11", "12", "13", "14", "15", "16"};

	extern bool bTrayed, bDoubleDisplay;
	extern int  nCount_Messages, nCount_Rejected, nCount_Blocked, nCount_Groupcalls;

	DWORD dwColor;

	PaneStruct *pPane;

	if (!iConvertingGroupcall)
	{
		g_dscLastWasCr = false;
		message_buffer[iMessageIndex]=0;		// terminate the buffer string
		message_color[iMessageIndex] = COLOR_UNUSED;
		iMessageIndex = 0;
	}

	bool bGroupcodeComputed = false;
	struct ShowMessageScopeGuard
	{
		bool* groupcodeRef;
		bool* groupcodeComputedRef;
		bool* playWaveRef;
		bool* fragmentRef;
		~ShowMessageScopeGuard()
		{
			const bool isGroupcode = *groupcodeComputedRef ? *groupcodeRef :
				(memcmp(Current_MSG[MSG_CAPCODE], "20295", 5) == 0);
			if (!iConvertingGroupcall || isGroupcode)
			{
				LogFileHandling(NULL, NULL, CLOSE_FILES);
				if (!(Profile.FlexGroupMode & FLEXGROUPMODE_COMBINE))
					memset(szSepfilenames, 0, sizeof(szSepfilenames));
				if (*playWaveRef)
				{
					PlayWaveFile(NULL, NULL, true);
					*playWaveRef = false;
				}
				*fragmentRef = false;
				SuppressCurrentMessage();
			}
			if (Current_MSG[MSG_MOBITEX][0]) Current_MSG[MSG_MOBITEX][0] = '\0';
		}
	} cleanupGuard = { &bGroupcode, &bGroupcodeComputed, &bPlayWaveFile, &bFragment };

	const bool isFlexTempGroupAddress =
		strncmp(Current_MSG[MSG_MODE], "FLEX", 4) == 0 &&
		strlen(Current_MSG[MSG_CAPCODE]) == 7 &&
		strcmp(Current_MSG[MSG_CAPCODE], "2029568") >= 0 &&
		strcmp(Current_MSG[MSG_CAPCODE], "2029583") <= 0;

	if (!g_bypassMultipartReassembler && !iConvertingGroupcall &&
		!isFlexTempGroupAddress && message_buffer[0] != 0)
	{
		pdw::multipart::MultipartObservation observation;
		observation.address = Current_MSG[MSG_CAPCODE];
		observation.protocol = Current_MSG[MSG_MODE];
		observation.messageType = Current_MSG[MSG_TYPE];
		observation.displayTime = Current_MSG[MSG_TIME];
		observation.displayDate = Current_MSG[MSG_DATE];
		observation.displayBitrate = Current_MSG[MSG_BITRATE];
		observation.observedAtMs = MultipartMessageNowMs();
		observation.text = message_buffer;
		observation.colors = message_color;
		observation.length = strlen(reinterpret_cast<const char*>(message_buffer));
		const pdw::multipart::MultipartResult multipart =
			g_multipartMessageReassembler.Observe(observation);
		for (std::size_t evIdx = 0; evIdx < multipart.evicted.size(); ++evIdx)
		{
			extern void ShowFlushedMultipartCopy(const pdw::multipart::MultipartResult& flushed);
			ShowFlushedMultipartCopy(multipart.evicted[evIdx]);
		}
		if (multipart.status == pdw::multipart::MULTIPART_DUPLICATE)
		{
			const bool fragmentGroup = iConvertingGroupcall != 0 ||
				memcmp(Current_MSG[MSG_CAPCODE], "20295", 5) == 0;
			DecodedMessageNotificationContext fragment = BuildGatewayNotification(
				false, false, false, false,
				true,
				fragmentGroup, false, true, false, -1, "",
				reinterpret_cast<const char*>(message_buffer));
			GatewayOutboxPublishDecodedMessage(fragment);
			SuppressCurrentMessage();
			return;
		}
		if (multipart.status == pdw::multipart::MULTIPART_BUFFERED)
		{
			SuppressCurrentMessage();
			return;
		}
		if (multipart.status == pdw::multipart::MULTIPART_ASSEMBLED)
		{
			CopyCurrentMessageField(MSG_CAPCODE, multipart.address);
			CopyCurrentMessageField(MSG_TIME, multipart.displayTime);
			CopyCurrentMessageField(MSG_DATE, multipart.displayDate);
			CopyCurrentMessageField(MSG_MODE, multipart.protocol);
			CopyCurrentMessageField(MSG_TYPE, multipart.messageType);
			CopyCurrentMessageField(MSG_BITRATE, multipart.displayBitrate);
			const std::size_t length = (std::min)(multipart.text.size(),
				static_cast<std::size_t>(MAX_STR_LEN - 1));
			memset(message_buffer, 0, sizeof(message_buffer));
			memset(message_color, COLOR_UNUSED, sizeof(message_color));
			memcpy(message_buffer, multipart.text.data(), length);
			if (!multipart.colors.empty())
				memcpy(message_color, &multipart.colors[0],
					(std::min)(length, multipart.colors.size()));
			message_buffer[length] = 0;
			message_color[length] = COLOR_UNUSED;
			iMessageIndex = 0;
			bAssembledTextMessage = true;
		}
	}
	
	if (Profile.lang_mi_index)
	{
		if (Profile.reverse_msg)
		{
			reverse_msg_words();	// Reverse message words if language requires it.
		}

		for (pos=0; message_buffer[pos] != 0; pos++)
		{
			message_buffer[pos] = remap_ch(message_buffer[pos]);
		}
	}

	memcpy(Current_MSG[MSG_MESSAGE], message_buffer, MAX_STR_LEN);

	bMobitexReplace=false;

	iMatch=Check_4_Filtermatch();	// PH: Check if current message matches a filter

	bGroupcode = memcmp(Current_MSG[MSG_CAPCODE], "20295", 5) ? false : true;
	bGroupcodeComputed = true;

	if (!iConvertingGroupcall)
	{
		nCount_Messages++;
	}
	else if (bGroupcode)
	{
		nCount_Groupcalls++;
		nCount_Messages++;

		if (Profile.FlexGroupMode & FLEXGROUPMODE_HIDEGROUPCODES)
		{
			bShowMessage=false;

			if (!bShown[MONITOR] && (Profile.BlockDuplicate & BLOCK_OPTION) == BLOCK_TIMER)	// Nothing shown + using timer
			{
				BlockChecker(0, 0, Current_MSG[MSG_MESSAGE], true);	// Current message might me in block-buffer
			}
		}
	}

	if (bShowMessage)
	{
		if ((strstr(Current_MSG[MSG_TYPE], "NUM")) ||
			(strstr(Current_MSG[MSG_TYPE], "TONE")))
		{
			bNumeric = true;	// This is a numeric / tone-only message
		}

		if (iMatch != -1)
		{
			if (Profile.filters[iMatch].directory_id > 0)
			{
				unsigned int nextHit = Profile.filters[iMatch].hitcounter;
				for (FILTERLIST::const_iterator filter = Profile.filters.begin();
					filter != Profile.filters.end(); ++filter)
					if (filter->directory_id == Profile.filters[iMatch].directory_id)
						nextHit = (std::max)(nextHit, filter->hitcounter);
				++nextHit;
				for (FILTERLIST::iterator filter = Profile.filters.begin();
					filter != Profile.filters.end(); ++filter)
				{
					if (filter->directory_id != Profile.filters[iMatch].directory_id) continue;
					filter->hitcounter = nextHit;
					memcpy(filter->lasthit_time, Current_MSG[MSG_TIME], 8);
					memcpy(filter->lasthit_date, Current_MSG[MSG_DATE], 8);
				}
			}
			else
			{
				Profile.filters[iMatch].hitcounter++;
				memcpy(Profile.filters[iMatch].lasthit_time, Current_MSG[MSG_TIME], 8);
				memcpy(Profile.filters[iMatch].lasthit_date, Current_MSG[MSG_DATE], 8);
			}

			bUpdateFilters = true;										// Persist directory-backed hit state when idle.

			bMATCH=true;

			if (Profile.filters[iMatch].monitor_only || bMobitexReplace)
			{
				bMONITOR_ONLY=true;
			}
			else if (!Profile.filters[iMatch].output_routing_configured ||
				Profile.filters[iMatch].filter_to_pane)
			{
				bFILTERED=true;
				if (Profile.filterwindowonly) bMONITOR=false;	// Don't display filtered messages in monitor pane
			}

			if (Profile.filters[iMatch].reject)
			{
				char rejectedLabel[FILTER_LABEL_LEN+50] = {};
				if (Profile.filters[iMatch].label[0])
				{
					if (strchr(Profile.filters[iMatch].label, '%'))
						MakeFilterLabel(Profile.filters[iMatch].label,
							Current_MSG[MSG_CAPCODE], rejectedLabel);
					else strcpy(rejectedLabel, Profile.filters[iMatch].label);
				}
				DecodedMessageNotificationContext rejectedEvent = BuildGatewayNotification(
					bMATCH, bMONITOR_ONLY, bFILTERED, true, false,
					iConvertingGroupcall != 0 || bGroupcode, bGroupcode,
					bFragment, bAssembledFlexCopy || bAssembledTextMessage,
					iMatch, rejectedLabel, NULL);
				GatewayOutboxPublishDecodedMessage(rejectedEvent);
				if (Profile.show_rejectblocked)
				{
					// Confirm the discard without repeating the rejected capcode or
					// decoded content in the title/status area.
					strcpy(szWindowText[5], "Rejected message discarded");
				}
				else szWindowText[5][0] = '\0';

				if (bGroupcode)
				{
					LogFileHandling(NULL, NULL, CLOSE_FILES);

					if (bPlayWaveFile)
					{
						PlayWaveFile(NULL, NULL, true);
						bPlayWaveFile = false;
					}
					if (iConvertingGroupcall)
					{
						ResetBools();
					}
				}
				nCount_Rejected++;
				return;
			}
		}
		else if ((strstr(Current_MSG[MSG_MODE], "POCSAG")) &&
				(memcmp(Current_MSG[MSG_MESSAGE], "WHC+", 4) == 0))
		{
			DecodedMessageNotificationContext instruction = BuildGatewayNotification(
				false, false, false, false, false, false, false,
				bFragment, bAssembledFlexCopy || bAssembledTextMessage, -1, "", NULL);
			GatewayOutboxPublishDecodedMessage(instruction);
			return;
		}

		if (Profile.BlockDuplicate && !iConvertingGroupcall)	// Do we want to block duplicate messages?
		{
			bBlock = BlockChecker(Current_MSG[MSG_CAPCODE], strstr(Current_MSG[MSG_MODE], "POCSAG") ? atoi(&Current_MSG[MSG_MODE][7]) : 0, Current_MSG[MSG_MESSAGE], false);

			if (bBlock)
			{
				char blockedLabel[FILTER_LABEL_LEN+50] = {};
				if (bMATCH && Profile.filters[iMatch].label[0])
				{
					if (strchr(Profile.filters[iMatch].label, '%'))
						MakeFilterLabel(Profile.filters[iMatch].label,
							Current_MSG[MSG_CAPCODE], blockedLabel);
					else strcpy(blockedLabel, Profile.filters[iMatch].label);
				}
				DecodedMessageNotificationContext blockedEvent = BuildGatewayNotification(
					bMATCH, bMONITOR_ONLY, bFILTERED, false, true,
					iConvertingGroupcall != 0 || bGroupcode, bGroupcode,
					bFragment, bAssembledFlexCopy || bAssembledTextMessage,
					bMATCH ? iMatch : -1, blockedLabel, NULL);
				GatewayOutboxPublishDecodedMessage(blockedEvent);
				if (Profile.show_rejectblocked)			// Show in title bar?
				{
					strcpy_s(szWindowText[5], pdw::legacy::DuplicateStatus(false));
				}

				if (Profile.BlockDuplicate & BLOCK_LOGFILE)
				{
					_snprintf_s(szFilename, sizeof(szFilename), _TRUNCATE, "%s\\blocked.txt", szPath);	// Add to blocked.txt

					if ((pBlocked = fopen(szFilename, "a")) != NULL)
					{
						fprintf(pBlocked, "%s %s %s  %s\n",	Current_MSG[MSG_CAPCODE],
															Current_MSG[MSG_TIME],
															Current_MSG[MSG_DATE],
															Current_MSG[MSG_MESSAGE]);
						fclose(pBlocked);
						pBlocked = NULL;
					}
				}
				nCount_Blocked++;

				return;
			}
			else if (bFILTERED && !(Profile.BlockDuplicate >> 4))	// Block duplicate FILTERED messages
			{
				if (CompareMessage(MSG_CAPCODE, FILTER) ||		// Compare capcodes/addresses
					(BlockOnlyMsg))								// or ignore if only comparing message
				{
					if (CompareMessage(MSG_MESSAGE, FILTER) &&	// Compare messages
						CompareMessage(MSG_TYPE, FILTER))		// Compare types (mostly for Mobitex)
					{
						bFILTERED=false;
						bMONITOR_ONLY=true;
					}
				}
			}
		}
		if (g_assembledMessageVisibility.ShouldSuppress(
			bAssembledFlexCopy || bAssembledTextMessage,
			Current_MSG[MSG_MESSAGE], Current_MSG[MSG_TYPE], MultipartMessageNowMs()))
		{
			DecodedMessageNotificationContext suppressedCopy = BuildGatewayNotification(
				bMATCH, bMONITOR_ONLY, bFILTERED, false, true,
				iConvertingGroupcall != 0 || bGroupcode, bGroupcode,
				bFragment, true, bMATCH ? iMatch : -1, "", NULL);
			GatewayOutboxPublishDecodedMessage(suppressedCopy);
			return;
		}
		if (bTrayed && Profile.SystemTrayRestore)
		{
			const bool shouldRestore =
				(Profile.SystemTrayRestore == 1) ||
				(Profile.SystemTrayRestore == 2 && (bMONITOR_ONLY || bFILTERED)) ||
				(Profile.SystemTrayRestore == 3 && bFILTERED) ||
				(Profile.SystemTrayRestore > 3);
			if (shouldRestore)
			{
				if (ghWnd && GetWindowThreadProcessId(ghWnd, NULL) != GetCurrentThreadId())
					PostMessage(ghWnd, PDW_DEFERRED_TRAY_RESTORE_MESSAGE, 0, 0);
				else
					SystemTrayWindow(false);
			}
		}

		if (Profile.FlexGroupMode)
		{
			if (!iConvertingGroupcall && (Profile.FlexGroupMode & FLEXGROUPMODE_COMBINE))
			{
				if (CompareMessage(MSG_MESSAGE, MONITOR) &&	!CompareMessage(MSG_CAPCODE, MONITOR))
				{
					if (memcmp(Current_MSG[MSG_CAPCODE], Previous_MSG[MONITOR][MSG_CAPCODE], 2) == 0)
					{
						bCombine=true;
					}
				}
			}
		}
		if (!bShown[MONITOR] && !bCombine) memset(szSepfilenames, 0, sizeof(szSepfilenames));

		for (pane=0; pane<2; pane++)	// Loop trough messageitems, first show MONITOR,
		{								// then show FILTER

			if (pane == MONITOR)
			{
				if (!bMONITOR || bCombine) continue;
				else
				{
					pPane = &Pane1;		// Show message in Pane1
				}
			}
			else if (pane == FILTER)
			{
				if (!bFILTERED || bCombine) break;
				else
				{
					pPane = &Pane2;		// Show message in Pane2
				}
			}

			if (Profile.Separator || Profile.FlexGroupMode)
			{
				if (bShown[pane])	// Already shown? (groupcall)
				{
					bSeparator[pane] = false;
				}
				else if (bDoubleDisplay)
				{
					if (strcmp(Current_MSG[MSG_TYPE], "NUMERIC") == 0)
					{
						bSeparator[pane] = false;
						bPreviousNumeric[pane] = false;
					}
				}
				else if (bNumeric && bPreviousNumeric[pane] && !Profile.FlexGroupMode)	// If prev+current messages are numeric
				{
					bSeparator[pane] = false;
				}
				else if (CompareMessage(MSG_MESSAGE, MONITOR) && !Profile.FlexGroupMode)	// Compare messages
				{
					bSeparator[pane] = false;
				}
			}
			else bSeparator[pane] = false;

			if (!bDoubleDisplay) bPreviousNumeric[pane] = bNumeric;

			if (Profile.FlexGroupMode && bShown[pane])
			{
				bSeparator[pane] = false;
				continue;
			}

			if (!bAssembledFlexCopy && strstr(Current_MSG[MSG_MODE], "FLEX") && (Current_MSG[MSG_BITRATE][3] != '0'))
			{
				if (Profile.FlexGroupMode)
				{
					 sprintf(szFragment, "  [Fragment #%c]", char(Current_MSG[MSG_BITRATE][3])+1);
				}
				else sprintf(szFragment, "[Continued message - Fragment #%c]", char(Current_MSG[MSG_BITRATE][3])+1);

				bFragment=true;
			}

			if (PaneCurrentPosition(pPane) > 0)
			{
				display_line(pPane);
			}

			if (bSeparator[pane] && pPane->Bottom) // If pane is not empty, add an empty line
			{
				display_show_strV2(pPane, " ");
				display_line(pPane);	// Ensure last line is displayed.
			}

			memcpy(Previous_MSG[pane], Current_MSG, (MAX_STR_LEN * 9));
			display_show_strV2(pPane, " ");

			// Display&log message
			for (i=0; i<7; i++)
			{
				if (Profile.ScreenColumns[i] == 0) break;

				for (j=PaneCurrentPosition(pPane); j<iItemPositions[Profile.ScreenColumns[i]]; j++)
				{
					display_show_strV2(pPane, " ");
				}

				if (Profile.ScreenColumns[i] == MSG_MESSAGE)
				{
					if (!Profile.FlexGroupMode && bFragment)
					{
						display_color(pPane, COLOR_INSTRUCTIONS);
						display_show_strV2(pPane, szFragment);
						display_line(pPane);
						for (j=PaneCurrentPosition(pPane); j<iItemPositions[MSG_MESSAGE]; j++)
						{
							display_show_strV2(pPane, " ");
						}
					}

					for (pos=0; message_buffer[pos] != 0; pos++, bSkip_character=false)
					{
						ch = message_buffer[pos];
						display_color(pPane, message_color[pos]);

						if (iTextMatch != -1)	// Do we (also) have a text iMatch?
						{
							if (iTextLengths[0] && !Profile.FlexGroupMode)
							{
								for (k=0; k<10 && iTextLengths[k]; k++)
								{
									if (pos >= iTextPositions[k] && pos < (iTextPositions[k] + iTextLengths[k]))
									{
										display_color(pPane, COLOR_FILTERMATCH);
									}
								}
							}
							else if (pos >= iTextMatch && pos < (iTextMatch+iTextLength))
							{
								display_color(pPane, COLOR_FILTERMATCH);
							}
						}

						if (Profile.monitor_acars)				// ACARS.CPP adds ATB-character
						{										// to mark the end of a line.
							if (ch == char(23))
							{
								build_show_line(pPane, ' ', BUILDSHOWLINE_LINEFEED);
								bSkip_character=true;
							}
						}
						else if (ch == ' ')				// PH: If character is a space
						{
							if (PaneCurrentPosition(pPane) == iItemPositions[MSG_MESSAGE])
							{
								bSkip_character=true;	// PH: If first char is a space, skip it
							}
						}
						else if (ch == '»')		// Check for linefeed character '»'
						{
							if (Profile.Linefeed)
							{
								if (PaneCurrentPosition(pPane) == iItemPositions[MSG_MESSAGE]) bSkip_character=true;
								else
								{
									build_show_line(pPane, ' ', BUILDSHOWLINE_LINEFEED);
									bSkip_character=true;
								}
							}
						}

						if (!bSkip_character)		// Show current character on screen
						{
							build_show_line(pPane, ch, (message_buffer[pos+1] == 0) ? BUILDSHOWLINE_LASTCHAR : 0);
						}
					}

					if (Profile.FlexGroupMode)
					{
						display_line(pPane);	// Display first group line (time/message)
					}
				}
				else
				{
					display_color(pPane, messageitems_colors[Profile.ScreenColumns[i]]);

					if (Profile.ScreenColumns[i] == MSG_CAPCODE)
					{
						if (Profile.FlexGroupMode)
						{
							if (iConvertingGroupcall)
							{
								sprintf(temp, "GROUP%s", aGroupnumbers[iConvertingGroupcall-1]);
							}
							display_color(pPane, messageitems_colors[MSG_TYPE]);
							display_show_strV2(pPane, iConvertingGroupcall? temp : Current_MSG[MSG_TYPE]);

							if (Profile.FlexGroupMode & FLEXGROUPMODE_LOGGING)
							{
								szLogFileLine = std::string(Current_MSG[MSG_TIME]) + " " +
                                    Current_MSG[MSG_DATE] + "  " +
                                    (iConvertingGroupcall ? temp : Current_MSG[MSG_TYPE]) +
                                    "  " + Current_MSG[MSG_MESSAGE] + "\n";
							}
							continue;
						}
						else
						{
							if (strlen(Current_MSG[MSG_CAPCODE]) == 7)
							{
								display_show_strV2(pPane, " ");	// Add extra space if 7 digit code
							}
							if (bFILTERED && (iAddrMatch != -1))
							{
								// did capcode iMatch (with text iMatch)?
								// change color of temp_str capcode to filter iMatch color...
								display_color(pPane, COLOR_FILTERMATCH);
							}
						}
					}
					if (Profile.ScreenColumns[i] == MSG_BITRATE)
					{
						display_show_strV2(pPane, " ");
					}
					display_show_strV2(pPane, Current_MSG[Profile.ScreenColumns[i]]);
				}
			}

			if (bDoubleDisplay && (strcmp(Current_MSG[MSG_TYPE], "NUMERIC") == 0))	// testen of dit nog werkt
			{
				display_show_strV2(pPane, " ");
				display_line(pPane);		// Separate grouped num+alpha message
			}
			bShown[pane]=true;
			acceptedRowDisplayed=true;
		}
		iMessageIndex = 0;					// reset to beginning of filter buffer

		if (Profile.FlexGroupMode)
		{
			for (pane=0; pane<2; pane++)	// Loop trough messageitems, first show MONITOR,
			{								// then show FILTER
				if (pane == MONITOR)
				{
					if (!bMONITOR) continue;
					else
					{
						pPane = &Pane1;		// Show message in Pane1
					}
				}
				else if (pane == FILTER)
				{
					if (!bFILTERED) break;
					else
					{
						pPane = &Pane2;		// Show message in Pane2
					}
				}
				memcpy(Previous_MSG[pane], Current_MSG, (MAX_STR_LEN * 9));

				for (i=0; i<3; i++)
				{
					if (Profile.ScreenColumns[i] == MSG_CAPCODE)
					{
						if (!iConvertingGroupcall && bFragment)
						{
							display_color(pPane, COLOR_INSTRUCTIONS);
							display_show_strV2(pPane, " ");
							display_show_strV2(pPane, szFragment);
						}

						for (int j=PaneCurrentPosition(pPane); j<iItemPositions[Profile.ScreenColumns[i]]; j++)
						{
							display_show_strV2(pPane, " ");
						}
						display_color(pPane, messageitems_colors[MSG_CAPCODE]);
						display_show_strV2(pPane, Current_MSG[MSG_CAPCODE]);
					}
				}
			}
		}

		if (bMATCH && Profile.filters[iMatch].label_enabled && Profile.filters[iMatch].label[0])
		{
			// Display description (LABEL) text
			if (strstr(Profile.filters[iMatch].label, "%"))
			{
				MakeFilterLabel(Profile.filters[iMatch].label, Current_MSG[MSG_CAPCODE], szCurrentLabel[0]);
			}
			else strcpy(szCurrentLabel[0], Profile.filters[iMatch].label);

			dwColor = (COLOR_FILTERLABEL+Profile.filters[iMatch].label_color);

			if (bMONITOR && (bMONITOR_ONLY || Profile.LabelLog))
			{
				if (PaneCurrentPosition(&Pane1) > iItemPositions[MSG_MESSAGE]) display_line(&Pane1);
			}
			if (bFILTERED)
			{
				if (PaneCurrentPosition(&Pane2) > iItemPositions[MSG_MESSAGE]) display_line(&Pane2);
			}

			sprintf(szCurrentLabel[1], "- %s -", szCurrentLabel[0]);	// Create "- label -" for logfiles

			auto showPaneLabel = [&](PaneStruct* targetPane)
			{
				memset(szLabelspacing, 0, sizeof(szLabelspacing));
				memset(szLabelspacing, ' ', (std::min)(sizeof(szLabelspacing) - 1,
					static_cast<std::size_t>((std::max)(0, iItemPositions[MSG_MESSAGE] - PaneCurrentPosition(targetPane)))));
				display_show_strV2(targetPane, szLabelspacing);
				display_color(targetPane, dwColor);
				display_show_strV2(targetPane, szCurrentLabel[0]);
			};

			if (bMONITOR_ONLY)
			{
				// PH: Get/show label in monitor pane
				showPaneLabel(&Pane1);
			}
			else if (bFILTERED)
			{
				// PH: Get/show filterlabel in filter pane
				showPaneLabel(&Pane2);
			
				if (Profile.LabelLog && bMONITOR)
				{
					// PH: Show filterlabel also in monitor pane
					showPaneLabel(&Pane1);
				}
			}
		}	// end of filter label

		if (bMONITOR && PaneCurrentPosition(&Pane1) > 0) display_line(&Pane1);		// Ensure last line is displayed.
		if (bFILTERED && PaneCurrentPosition(&Pane2) > 0) display_line(&Pane2);	// Ensure last line is displayed.

		if (bMATCH && Profile.filter_cmd_file_enabled) // Activate command file for every matching rule when globally enabled.
		{
			if (Profile.filter_cmd[0])
			{
				ActivateCommandFile();
			}
		}

		if (!iConvertingGroupcall)
		{
			CreateDateFilename("", NULL);	// Get current date to use as filename
		}

		if (Profile.logfile_enabled && bMONITOR && !pLogFile)
		{
			LogFileHandling(MONITOR, szFilename, OPEN_FILE);

			bNewFile = (!FileExists(szFilename)) ? true : false;
			pLogFile = fopen(szFilename, "a");
		}

		if (pLogFile)
		{
			bNewLine = (bSeparator[MONITOR] && !bNewFile) ? true : false;

			if (Profile.FlexGroupMode & FLEXGROUPMODE_LOGGING)
			{
				if ((!szLogFileLine.empty() && isdigit(static_cast<unsigned char>(szLogFileLine[0]))) && !bLogged[MONITOR] && !bCombine)
				{
					fprintf(pLogFile, "%s%s", bNewLine ? "\n" : "", szLogFileLine.c_str());
				}
				fprintf(pLogFile, "%s    %s  %s\n", bFragment ? szFragment : "               ", Current_MSG[MSG_CAPCODE], szCurrentLabel[0]);

				if (!bLogged[MONITOR])
				{
					bLogged[MONITOR] = true;
				}
			}
			else
			{
				CollectLogfileLine(Profile.ColLogfile, false);

				pdw::legacy::AppendLogLabel(szLogFileLine,
                    Profile.LabelLog ? szCurrentLabel[1] : "", Profile.LabelNewline != 0,
                    static_cast<std::size_t>(iLabelspace_Logfile[MONITOR]));

				fprintf(pLogFile, "%s%s", bNewLine ? "\n" : "", szLogFileLine.c_str());
			}
		}

		if (bMATCH)
		{
			const std::string filterCsvLine = FilterCsvColumns(Profile.ColFilterfile, false);

			if (bFILTERED)
			{
				if (Profile.filterfile_enabled && !pFilterFile)
				{
					LogFileHandling(FILTER, szFilename, OPEN_FILE);

					bNewFile = (!FileExists(szFilename)) ? true : false;
					pFilterFile = fopen(szFilename, "ab");
					if (pFilterFile && bNewFile) WriteFilterCsvHeader(pFilterFile, Profile.ColFilterfile);
				}
				if (pFilterFile) fwrite(filterCsvLine.data(), 1, filterCsvLine.size(), pFilterFile);
			}

			if (Profile.filters[iMatch].sep_filterfile_en && Profile.filters[iMatch].sep_filterfiles)
			{
				for (int k=0; k<Profile.filters[iMatch].sep_filterfiles; k++)
				{
					LogFileHandling(SEPARATE+k, szSepfilenames[CURRENT], OPEN_FILE);
					const bool separateNewFile = !FileExists(szSepfilenames[CURRENT]);

					for (iSepfile=1; iSepfile<MAX_SEPFILES; iSepfile++)
					{
						if (stricmp(szSepfilenames[CURRENT], szSepfilenames[iSepfile]) == 0)
						{
							bNewLine = false;
							bLogged[SEPARATE] = true;
							break;	// Exit if filename already exists
						}
						else if (!szSepfilenames[iSepfile][0])
						{
							bNewLine = (Profile.Separator && FileExists(szSepfilenames[CURRENT])) ? true : false;
							strcpy(szSepfilenames[iSepfile], szSepfilenames[CURRENT]);
							bLogged[SEPARATE] = false;
							break;
						}
					}
					if (iSepfile < MAX_SEPFILES)
					{
						if (!pSepFilterFiles[iSepfile])
						{
							pSepFilterFiles[iSepfile] = fopen(szSepfilenames[CURRENT], "ab");
							if (pSepFilterFiles[iSepfile] && separateNewFile)
								WriteFilterCsvHeader(pSepFilterFiles[iSepfile], Profile.ColFilterfile);
						}

						if (pSepFilterFiles[iSepfile])
							fwrite(filterCsvLine.data(), 1, filterCsvLine.size(), pSepFilterFiles[iSepfile]);
					}
				}
			}

			if (Profile.filterbeep)	// Playsound to indicate that a filtered item was received
			{
				if (PlayWaveFile(bMONITOR_ONLY, bFILTERED, false)) bPlayWaveFile=true;
			}
		}
		if (acceptedRowDisplayed) SignalDiagnosticsRecordAcceptedDecodeRow();
	} // if (bShowMessage)

	const bool eventFragmented = bFragment;
	const bool eventGroupCall = iConvertingGroupcall != 0 || bGroupcode;

	char szRoutedLabel[FILTER_LABEL_LEN+50] = {};
	if (bMATCH && Profile.filters[iMatch].label[0])
	{
		if (strchr(Profile.filters[iMatch].label, '%'))
			MakeFilterLabel(Profile.filters[iMatch].label,
				Current_MSG[MSG_CAPCODE], szRoutedLabel);
		else strcpy(szRoutedLabel, Profile.filters[iMatch].label);
	}
	DecodedMessageNotificationContext notification = BuildGatewayNotification(
		bMATCH, bMONITOR_ONLY, bFILTERED, false, false,
		eventGroupCall, bGroupcode, eventFragmented,
		bAssembledFlexCopy || bAssembledTextMessage,
		bMATCH ? iMatch : -1, szRoutedLabel,
		iMOBITEX ? Current_MSG[MSG_MOBITEX] : Current_MSG[MSG_MESSAGE]);
	GatewayOutboxPublishDecodedMessage(notification);
	MessageRouterPublishDecodedMessage(notification);

} // end of ShowMessage()


namespace
{
	struct SavedMessageDisplayState
	{
		char currentMsg[9][MAX_STR_LEN];
		char previousMsg[2][9][MAX_STR_LEN];
		unsigned char msgBuf[MAX_STR_LEN + 1];
		unsigned char mobBuf[MAX_STR_LEN + 1];
		BYTE msgCol[MAX_STR_LEN + 1];
		int msgIdx;
		bool showingFlex;
		bool bypassMultipart;
		bool lastCr;
	};
}

void ShowFlushedMultipartCopy(const pdw::multipart::MultipartResult& flushed)
{
	const unsigned char* text =
		reinterpret_cast<const unsigned char*>(flushed.text.data());
	const BYTE* colors = flushed.colors.empty() ? NULL : &flushed.colors[0];
	size_t length = flushed.text.size();
	if (text == NULL || length == 0) return;
	if (length >= MAX_STR_LEN) length = MAX_STR_LEN - 1;

	std::unique_ptr<SavedMessageDisplayState> saved(new SavedMessageDisplayState());
	memcpy(saved->currentMsg, Current_MSG, sizeof(Current_MSG));
	memcpy(saved->previousMsg, Previous_MSG, sizeof(Previous_MSG));
	memcpy(saved->msgBuf, message_buffer, sizeof(message_buffer));
	memcpy(saved->mobBuf, mobitex_buffer, sizeof(mobitex_buffer));
	memcpy(saved->msgCol, message_color, sizeof(message_color));
	saved->msgIdx = iMessageIndex;
	saved->showingFlex = g_showingAssembledFlexCopy;
	saved->bypassMultipart = g_bypassMultipartReassembler;
	saved->lastCr = g_dscLastWasCr;

	memset(message_buffer, 0, sizeof(message_buffer));
	memset(mobitex_buffer, 0, sizeof(mobitex_buffer));
	memset(message_color, COLOR_UNUSED, sizeof(message_color));
	memcpy(message_buffer, text, length);
	if (colors != NULL) memcpy(message_color, colors, (std::min)(length, flushed.colors.size()));
	else memset(message_color, COLOR_MESSAGE, length);
	message_buffer[length] = 0;
	message_color[length] = COLOR_UNUSED;
	iMessageIndex = static_cast<int>(length);
	CopyCurrentMessageField(MSG_CAPCODE, flushed.address);
	CopyCurrentMessageField(MSG_TIME, flushed.displayTime);
	CopyCurrentMessageField(MSG_DATE, flushed.displayDate);
	CopyCurrentMessageField(MSG_MODE, flushed.protocol);
	CopyCurrentMessageField(MSG_TYPE, flushed.messageType);
	CopyCurrentMessageField(MSG_BITRATE, flushed.displayBitrate);

	g_showingAssembledFlexCopy = false;
	g_bypassMultipartReassembler = true;
	ShowMessage();
	g_bypassMultipartReassembler = saved->bypassMultipart;
	g_showingAssembledFlexCopy = saved->showingFlex;
	g_dscLastWasCr = saved->lastCr;

	memcpy(Current_MSG, saved->currentMsg, sizeof(Current_MSG));
	memcpy(Previous_MSG, saved->previousMsg, sizeof(Previous_MSG));
	memcpy(message_buffer, saved->msgBuf, sizeof(message_buffer));
	memcpy(mobitex_buffer, saved->mobBuf, sizeof(mobitex_buffer));
	memcpy(message_color, saved->msgCol, sizeof(message_color));
	iMessageIndex = saved->msgIdx;
}

void ShowAssembledFlexCopy(const pdw::flex::FragmentResult& result)
{
	const unsigned char* text =
		reinterpret_cast<const unsigned char*>(result.text.data());
	const BYTE* colors = result.colors.empty() ? NULL : &result.colors[0];
	size_t length = result.text.size();
	if (text == NULL || length == 0) return;
	if (length >= MAX_STR_LEN) length = MAX_STR_LEN - 1;

	// Re-entrancy-safe snapshot so evicted partial flushes emitted before an
	// incoming message cannot clobber the caller's active message_buffer.
	std::unique_ptr<SavedMessageDisplayState> saved(new SavedMessageDisplayState());
	memcpy(saved->currentMsg, Current_MSG, sizeof(Current_MSG));
	memcpy(saved->previousMsg, Previous_MSG, sizeof(Previous_MSG));
	memcpy(saved->msgBuf, message_buffer, sizeof(message_buffer));
	memcpy(saved->mobBuf, mobitex_buffer, sizeof(mobitex_buffer));
	memcpy(saved->msgCol, message_color, sizeof(message_color));
	saved->msgIdx = iMessageIndex;
	saved->showingFlex = g_showingAssembledFlexCopy;
	saved->bypassMultipart = g_bypassMultipartReassembler;
	saved->lastCr = g_dscLastWasCr;

	memset(message_buffer, 0, sizeof(message_buffer));
	memset(mobitex_buffer, 0, sizeof(mobitex_buffer));
	memset(message_color, COLOR_UNUSED, sizeof(message_color));
	memcpy(message_buffer, text, length);
	if (colors != NULL) memcpy(message_color, colors, (std::min)(length, result.colors.size()));
	else memset(message_color, COLOR_MESSAGE, length);
	message_buffer[length] = 0;
	message_color[length] = COLOR_UNUSED;
	iMessageIndex = static_cast<int>(length);
	CopyCurrentMessageField(MSG_CAPCODE, result.displayAddress);
	CopyCurrentMessageField(MSG_TIME, result.displayTime);
	CopyCurrentMessageField(MSG_DATE, result.displayDate);
	CopyCurrentMessageField(MSG_MODE, result.displayMode);
	CopyCurrentMessageField(MSG_TYPE, result.displayMessageType);
	CopyCurrentMessageField(MSG_BITRATE, result.displayBitrate);

	g_showingAssembledFlexCopy = result.assembled;
	ShowMessage();
	g_showingAssembledFlexCopy = saved->showingFlex;
	g_bypassMultipartReassembler = saved->bypassMultipart;
	g_dscLastWasCr = saved->lastCr;

	memcpy(Current_MSG, saved->currentMsg, sizeof(Current_MSG));
	memcpy(Previous_MSG, saved->previousMsg, sizeof(Previous_MSG));
	memcpy(message_buffer, saved->msgBuf, sizeof(message_buffer));
	memcpy(mobitex_buffer, saved->mobBuf, sizeof(mobitex_buffer));
	memcpy(message_color, saved->msgCol, sizeof(message_color));
	iMessageIndex = saved->msgIdx;
}


bool BlockChecker(char *address, int fnu, char *message, bool reject)
{
    extern int nCount_BlockBuffer[2];
    bool blocked = false;
    const unsigned long duration = (Profile.BlockDuplicate >> 4) * 60;
    if (!iConvertingGroupcall && (Profile.BlockDuplicate & BLOCK_OPTION) != BLOCK_TIMER)
    {
        if (CompareMessage(MSG_CAPCODE, MONITOR) ||
            (Profile.BlockDuplicate & BLOCK_OPTION) == BLOCK_ONLYMSG)
            blocked = CompareMessage(MSG_MESSAGE, MONITOR) && CompareMessage(MSG_TYPE, MONITOR);
    }
    else if (duration)
    {
        const std::uint32_t checksum = pdw::legacy::DuplicateChecksum(message);
        if (reject) duplicateCache.RejectLast(checksum);
        else
        {
            const std::uint32_t key = pdw::legacy::DuplicateAddress(fnu, address);
            blocked = duplicateCache.Contains(key, checksum, iSecondsElapsed, duration);
            if (!blocked) duplicateCache.Append(key, checksum, iSecondsElapsed);
        }
    }
    nCount_BlockBuffer[0] = static_cast<int>(duplicateCache.Count());
    if (nCount_BlockBuffer[0] > nCount_BlockBuffer[1])
        nCount_BlockBuffer[1] = nCount_BlockBuffer[0];
    return blocked;
}


void ResetBools()
{
	bShown[MONITOR] = false;
	bShown[FILTER]  = false;

	bLogged[MONITOR]  = false;
	bLogged[FILTER]   = false;
	bLogged[SEPARATE] = false;
}


void SuppressCurrentMessage(void)
{
	ResetBools();
	bMobitexReplace = false;
	g_dscLastWasCr = false;
	memset(message_buffer, 0, sizeof(message_buffer));
	memset(mobitex_buffer, 0, sizeof(mobitex_buffer));
	memset(message_color, COLOR_UNUSED, sizeof(message_color));
	iMessageIndex = 0;
}

void multipart_message_reassembly_service(bool flushAll)
{
	const std::vector<pdw::multipart::MultipartResult> flushed = flushAll
		? g_multipartMessageReassembler.DrainAll()
		: g_multipartMessageReassembler.DrainExpired(MultipartMessageNowMs());
	for (std::size_t idx = 0; idx < flushed.size(); ++idx)
	{
		ShowFlushedMultipartCopy(flushed[idx]);
	}
}

void multipart_message_reassembly_reset(void)
{
	multipart_message_reassembly_service(true);
	g_multipartMessageReassembler.Reset();
	g_assembledMessageVisibility.Reset();
}


char LogFileHandling(int file, char *szFileName, int action)
{
	int  i=1, UseDate=0;
	char filename[MAX_PATH] = "";	// Temp buffer for setting filenames
	char ext[8] = "";				// Temp buffer for file extension
	
	CreateDateFilename("", NULL);	// TEST/TEMP

	if (action == OPEN_FILE)
	{
		switch (file)
		{
			case MONITOR:
			strncpy_s(filename, sizeof(filename), Profile.logfile, _TRUNCATE);
			strcpy_s(ext, sizeof(ext), ".log");
			UseDate = Profile.logfile_use_date;
			break;

			case FILTER:
				strncpy_s(filename, sizeof(filename), Profile.filterfile, _TRUNCATE);
				strcpy_s(ext, sizeof(ext), ".csv");
			UseDate = Profile.filterfile_use_date;
			break;

			case SEPARATE:
			strncpy_s(filename, sizeof(filename), Profile.filters[iMatch].sep_filterfile[0], _TRUNCATE);
			break;
			case SEPARATE+1:
			strncpy_s(filename, sizeof(filename), Profile.filters[iMatch].sep_filterfile[1], _TRUNCATE);
			break;
			case SEPARATE+2:
			strncpy_s(filename, sizeof(filename), Profile.filters[iMatch].sep_filterfile[2], _TRUNCATE);
			break;

			default:
			break;
		}
		szFileName[0] = '\0';

		if (!FileExists(Profile.LogfilePath)) CreateDirectory(Profile.LogfilePath, NULL);

		const bool hasPrefix = strstr(filename, "\\") == NULL;
		if (UseDate)
		{
			_snprintf_s(szFileName, MAX_PATH, _TRUNCATE, hasPrefix ? "%s\\%s%s" : "%s%s",
				hasPrefix ? Profile.LogfilePath : szFilenameDate,
				hasPrefix ? szFilenameDate : ext,
				hasPrefix ? ext : "");
		}
		else
		{
			_snprintf_s(szFileName, MAX_PATH, _TRUNCATE, hasPrefix ? "%s\\%s" : "%s",
				hasPrefix ? Profile.LogfilePath : filename,
				hasPrefix ? filename : "");
		}

		return(*szFileName);
	}
	else // if (action == CLOSE_FILES)
	{
		if (pLogFile)						// PH: If active, close logfile
		{
			fclose(pLogFile);
			pLogFile = NULL;
		}
		if (pFilterFile)					// PH: If active, close filterfile
		{
			fclose(pFilterFile);
			pFilterFile = NULL;
		}

		for (int i=0; i<MAX_SEPFILES; i++)
		{
			if (pSepFilterFiles[i])
			{
				fclose(pSepFilterFiles[i]);
				pSepFilterFiles[i] = NULL;
			}
		}
		return(FALSE);
	}
}


int CompareMessage(int item, int mon_or_filt)
{
	if ((item == MSG_MESSAGE) && !Current_MSG[item][0] && !Previous_MSG[mon_or_filt][item][0]) return true;

	if (strcmp(Current_MSG[item], Previous_MSG[mon_or_filt][item]) != 0) return false;

	return true;
}


char *MakeFilterLabel(char *szLabel, char *szCapcode, char *szNewLabel)
{
	pdw::filters::ExpandLegacyLabel(szLabel, szCapcode, szNewLabel,
		FILTER_LABEL_LEN + 50);
	return szNewLabel + strlen(szNewLabel);
}


bool PlayWaveFile(bool bMONITOR_ONLY, bool bFILTERED, bool bPlay)
{
	char *p={0};
	char szText[FILTER_TEXT_LEN+2]="";
	char szCapcode[FILTER_CAPCODE_LEN+1];
	static int Prio[2] = { 19, 19 };		// PH: Holds CURRENT/PREVIOUS priority
	static int PrioTMP[2] = { 19, 19 };		// PH: Holds TEMP priorities
	static char szWavefile[2][MAX_PATH];	// PH: Buffer for CURRENT/PREVIOUS wavefilename
	static char szWavefileTMP[2][MAX_PATH];	// PH: Buffer TEMP wavefilenames
	static DWORD dwFileSize[2];				// PH: Holds CURRENT/PREVIOUS filesize
	static DWORD dwFileSizeTMP[2];			// PH: Holds TEMP filesizes

	if (!bPlay)
	{
		PrioTMP[CURRENT] = bFILTERED ? 0 : 10;

		// Prio's :
		//
		//  0 : Filtered  / 1234567-text.wav / textfilter
		//  1 : Filtered  / 1234567.wav
		//  2 : Filtered  / 123456?.wav
		//  3 : Filtered  / 12345??.wav
		//  4 : Filtered  / 1234???.wav
		//  5 : Filtered  / 123????.wav
		//  6 : Filtered  / 12?????.wav
		//  7 : Filtered  / 1??????.wav
		//  8 : Filtered  / ???????.wav
		//  9 : Filtered  / SoundX.wav
		// 10 : Monitored / 1234567-text.wav / textfilter
		// 11 : Monitored / 1234567.wav
		// 12 : Monitored / 123456?.wav
		// 13 : Monitored / 12345??.wav
		// 14 : Monitored / 1234???.wav
		// 15 : Monitored / 123????.wav
		// 16 : Monitored / 12?????.wav
		// 17 : Monitored / 1??????.wav
		// 18 : Monitored / ???????.wav
		// 19 : Monitored / monitor-only.wav

		if ((Profile.filterbeep == 2) && bMONITOR_ONLY)
		{
			return (false);
		}

		szWavefileTMP[CURRENT][0] = '\0';
		if (Profile.filters[iMatch].capcode[0])
		{
			if (Profile.filters[iMatch].text[0])
			{
				_snprintf_s(szText, sizeof(szText), _TRUNCATE, "-%s", Profile.filters[iMatch].text);
			}
			_snprintf_s(szWavefileTMP[CURRENT], sizeof(szWavefileTMP[CURRENT]), _TRUNCATE,
				"%s\\%s%s.wav", szWavePathName, Current_MSG[MSG_CAPCODE], szText);

			if ((!FileExists(szWavefileTMP[CURRENT])) && (strstr(Profile.filters[iMatch].capcode, "?")))
			{
				const size_t filterCodeLen = strlen(Profile.filters[iMatch].capcode);
				const size_t msgCodeLen = strlen(Current_MSG[MSG_CAPCODE]);
				const size_t suffixOffset = filterCodeLen > msgCodeLen ? (filterCodeLen - msgCodeLen) : 0;
				strncpy_s(szCapcode, sizeof(szCapcode), Profile.filters[iMatch].capcode + suffixOffset, _TRUNCATE);

				while ((p = strchr(szCapcode, '?')) != NULL)
				{
					*p = 'X';
					PrioTMP[CURRENT]++;
				}
				_snprintf_s(szWavefileTMP[CURRENT], sizeof(szWavefileTMP[CURRENT]), _TRUNCATE,
					"%s\\%s%s.wav", szWavePathName, szCapcode, szText);
			}
			if (Profile.filters[iMatch].text[0]) PrioTMP[CURRENT]--;
		}
		else if (Profile.filters[iMatch].text[0])
		{
			_snprintf_s(szWavefileTMP[CURRENT], sizeof(szWavefileTMP[CURRENT]), _TRUNCATE,
				"%s\\%s.wav", szWavePathName, Profile.filters[iMatch].text);
		}

		if (!FileExists(szWavefileTMP[CURRENT]))		// PH: If code.wav is not found
		{
			if (Profile.filters[iMatch].wave_number > 0)
			{
				if (bMONITOR_ONLY)
				{
					_snprintf_s(szWavefileTMP[CURRENT], sizeof(szWavefileTMP[CURRENT]), _TRUNCATE,
						"%s\\monitor_only.wav", szWavePathName);
					PrioTMP[CURRENT]=19;
				}
				else if (bFILTERED)		// PH: else play sound*.wav
				{
					_snprintf_s(szWavefileTMP[CURRENT], sizeof(szWavefileTMP[CURRENT]), _TRUNCATE,
						"%s\\Sound%i.wav", szWavePathName, Profile.filters[iMatch].wave_number-1);
					PrioTMP[CURRENT]=9;
				}
			}
		}
		if (szWavefileTMP[CURRENT][0] && FileExists(szWavefileTMP[CURRENT]))		// PH: Check if code.wav exists
		{
			HANDLE hFile =  CreateFile(szWavefileTMP[CURRENT],
								GENERIC_READ,
								FILE_SHARE_READ,
								NULL,
								OPEN_EXISTING,
								FILE_ATTRIBUTE_NORMAL,
								NULL);
			if (hFile != INVALID_HANDLE_VALUE)
			{
				const DWORD size = GetFileSize(hFile, NULL);
				dwFileSizeTMP[CURRENT] = (size == INVALID_FILE_SIZE) ? 0 : size;
				CloseHandle(hFile);
				hFile = NULL;
			}
			else
			{
				dwFileSizeTMP[CURRENT] = 0;
			}

			if (((PrioTMP[CURRENT]  < PrioTMP[PREVIOUS]) && strcmp(szWavefileTMP[PREVIOUS], szWavefileTMP[CURRENT]) != 0) ||
				((PrioTMP[CURRENT] == PrioTMP[PREVIOUS]) && (dwFileSizeTMP[PREVIOUS] < dwFileSizeTMP[CURRENT])) ||
				  szWavefile[CURRENT][0] == 0)
			
			{
				strcpy(szWavefile[CURRENT], szWavefileTMP[CURRENT]);
				Prio[CURRENT] = PrioTMP[CURRENT];
				dwFileSize[CURRENT]=dwFileSizeTMP[CURRENT];
			}
			else return (true);

			strcpy(szWavefileTMP[PREVIOUS], szWavefileTMP[CURRENT]);
			PrioTMP[PREVIOUS] = PrioTMP[CURRENT];
			dwFileSizeTMP[PREVIOUS]=dwFileSizeTMP[CURRENT];

			return (true);
		}
	}
	else
	{
		if (!sndPlaySound(szWavefile[CURRENT], SND_FILENAME|SND_ASYNC|SND_NOSTOP))
		{
			if (((Prio[CURRENT]  < Prio[PREVIOUS]) && strcmp(szWavefile[PREVIOUS], szWavefile[CURRENT]) != 0) ||
				((Prio[CURRENT] == Prio[PREVIOUS]) && (dwFileSize[PREVIOUS] < dwFileSize[CURRENT])))
			{
				sndPlaySound(szWavefile[CURRENT], SND_FILENAME|SND_ASYNC);
			}
		}
		strcpy(szWavefile[PREVIOUS], szWavefile[CURRENT]);
		Prio[PREVIOUS] = Prio[CURRENT];
		dwFileSize[PREVIOUS]=dwFileSize[CURRENT];

		strcpy(szWavefile[CURRENT], "");
		Prio[CURRENT] = 19;
		dwFileSize[CURRENT] = 0;
	}

	return (false);
}


int Check_4_Filtermatch()
{
	int msg_len, code_len, txt_len, nFilters;
	int mode = 0;
	int i=0, j=0, k=0, l=0, m=0, n=0, pos=0;

	bool bCompare=false, bCorrectHeader=false, bKeyword=false;

	char szTextTMP[FILTER_TEXT_LEN+1]="";
	char* pSearch={0};

	iMatch = -1;			// PH: Set to filter-# if current message matches a filter

	if ((Profile.monitor_mobitex && strstr(Current_MSG[MSG_TYPE], "<SVP"))) return (-1);

	if (!Current_MSG[MSG_CAPCODE][0]) return (-1);

	if (Profile.monitor_paging)
	{
		if (strstr(Current_MSG[MSG_MODE], "FLEX"))
		{
			mode=FLEX_FILTER;
		}
		else if (strstr(Current_MSG[MSG_MODE], "POCSAG"))
		{
			mode=POCSAG_FILTER;
		}
	}
	else if (Profile.monitor_ermes)
	{
		mode=ERMES_FILTER;
	}
	else if (Profile.monitor_acars)
	{
		mode=ACARS_FILTER;
	}
	else if (Profile.monitor_mobitex)
	{
		mode=MOBITEX_FILTER;
	}

	code_len = strlen(Current_MSG[MSG_CAPCODE]);
	msg_len  = strlen(Current_MSG[MSG_MESSAGE]);
	nFilters = Profile.filters.size();

	// check if address matched a filter (iAddrMatch is filter index)
	// we may need to iMatch text strings for this address as well...
	for (int iFilter=0; iFilter<nFilters; iFilter++, i=j=k=l=0)
	{
		iAddrMatch  = -1;	// Set to filter-# if current message matches a capcode
		iTextMatch  = -1;	// If text-iMatch, set to position where filtertext starts
		iTextLength =  0;	// If single text-iMatch, set to text length

		if (iTextLengths[0])
		{
			for (i=0; i<10 && iTextLengths[i]; i++)
			{
				iTextPositions[i]=0;
				iTextLengths[i]=0;
			}
		}

		if (Profile.filters[iFilter].type == mode)
		{
			if (mode == FLEX_FILTER)
			{
				if (strlen(Profile.filters[iFilter].capcode) != code_len)
				{
					continue;	// Skip if short address & long filter, skip if filter starts with 00
				}
			}

			if (mode == MOBITEX_FILTER)
			{
				const size_t capcodeLength = strlen(Profile.filters[iFilter].capcode);
				const char matchMarker = capcodeLength >= 2 ?
					Profile.filters[iFilter].capcode[capcodeLength-2] : '\0';
				switch (matchMarker)
				{
					case 'R' :

					if (filter_addr(Current_MSG[MSG_CAPCODE], Profile.filters[iFilter].capcode))
					{
						iAddrMatch = iFilter;
					}
					break;

					case 'T' :

					if (filter_addr(Current_MSG[MSG_MODE], Profile.filters[iFilter].capcode))
					{
						iAddrMatch = iFilter;
					}
					break;

					default :

					if ((filter_addr(Current_MSG[MSG_CAPCODE], Profile.filters[iFilter].capcode)) ||
						(filter_addr(Current_MSG[MSG_MODE],    Profile.filters[iFilter].capcode)))
					{
						iAddrMatch = iFilter;
					}
					break;
				}
			}
			else
			{
				if (filter_addr(Current_MSG[MSG_CAPCODE], Profile.filters[iFilter].capcode))
				{
					if ((mode == POCSAG_FILTER) && Profile.filters[iFilter].capcode[7] == '-')
					{
						if (Current_MSG[MSG_MODE][7] == Profile.filters[iFilter].capcode[8])
						{
							iAddrMatch = iFilter;
						}
						else continue;
					}
					else iAddrMatch = iFilter;
				}
			}
		}

		// Is there (also) text that must be matched?
		if (Profile.filters[iFilter].type == TEXT_FILTER || (iAddrMatch == iFilter) && Profile.filters[iFilter].text[0])
		{
			txt_len = strlen(Profile.filters[iFilter].text);

			if (Profile.filters[iFilter].match_exact_msg)
			{
				if (stricmp(Current_MSG[MSG_MESSAGE], Profile.filters[iFilter].text) == 0)
				{
					iTextMatch = 0;
					iTextLength = txt_len;
				}
			}
			else if (Profile.filters[iFilter].text[0] == '^')
			{
				// Preserve the established prefix syntax even when the literal
				// prefix contains '+'. Required-keyword matching only applies to
				// expressions that do not begin with '^'.
				if (txt_len <= msg_len &&
					strnicmp(Current_MSG[MSG_MESSAGE], &Profile.filters[iFilter].text[1], txt_len-1) == 0)
				{
					iTextMatch = 0;
					iTextLength = txt_len-1;
				}
			}
			else if (strchr(Profile.filters[iFilter].text, '+') != 0)
			{
				// MatchRequiredTerms trims each term, so do not reject a valid
				// expression merely because its untrimmed source is longer than the
				// decoded message (for example, " PR:1 + Traffic ").
				if (pdw::filters::MatchRequiredTerms(Current_MSG[MSG_MESSAGE],
					Profile.filters[iFilter].text, iTextPositions, iTextLengths, 10) > 0)
				{
					iTextMatch = iFilter;
					iTextLength = txt_len;
				}
			}
			else if (txt_len <= msg_len)	// Text string has to be shorter than message
			{
				// now scan the temp_str for the temp_filter string...
				if (strstr(Profile.filters[iFilter].text, "&") != 0)
				{
					while (Profile.filters[iFilter].text[i] != 0 && l < 10)
					{
						while (Profile.filters[iFilter].text[i] != '&' && Profile.filters[iFilter].text[i] != 0)
						{
							szTextTMP[j++] = Profile.filters[iFilter].text[i++];
						}
						szTextTMP[j]='\0';

						pSearch = strstr(&Current_MSG[MSG_MESSAGE][k], szTextTMP);

						if (!pSearch)
						{
							if (iTextLengths[0])
							{
								for (i=0; i<10; i++)
								{
									iTextPositions[i]=0;
									iTextLengths[i]=0;
								}
							}
							break;
						}

						if (Profile.filters[iFilter].text[i] == '&')
						{
							i++;
							j=0;
						}
						k = (pSearch - Current_MSG[MSG_MESSAGE]);

						iTextPositions[l]=k;
						iTextLengths[l++]=strlen(szTextTMP);

						k += strlen(szTextTMP);
					}
					if (pSearch)
					{
						iTextMatch = iFilter;
					}
				}
				else
				{
					for (pos=0; pos <= (msg_len-txt_len); pos++)
					{
						if (strnicmp(&Current_MSG[MSG_MESSAGE][pos], Profile.filters[iFilter].text, txt_len) == 0)
						{
							iTextLength = txt_len;
							iTextMatch = pos;
							break;
						}
					}
				}
			}
			if (Profile.filters[iFilter].type == TEXT_FILTER || (iAddrMatch == iFilter))
			{
				if (iTextMatch != -1) iMatch = iFilter;
			}
			else continue;
		}
		else iMatch = iAddrMatch;

		if (iMatch != -1) break;
	}
	return (iMatch);
}


static pdw::legacy::MessageFields CurrentMessageFields()
{
    pdw::legacy::MessageFields fields;
    for (std::size_t i = 1; i < fields.size(); ++i) fields[i] = Current_MSG[i];
    return fields;
}

void ActivateCommandFile()
{
    char label[FILTER_LABEL_LEN + 50] = {};
    MakeFilterLabel(Profile.filters[iMatch].label, Current_MSG[MSG_CAPCODE], label);
    std::string command;
    if (!pdw::legacy::CommandLine(Profile.filter_cmd, Profile.filter_cmd_args,
        CurrentMessageFields(), label, iCurrentCycle, iCurrentFrame,
        Profile.monitor_mobitex != 0, MAX_STR_LEN, command))
    {
        strcpy_s(szWindowText[5], "Command action skipped: expanded command exceeds limit");
        return;
    }
    PROCESS_INFORMATION process = {};
    STARTUPINFO startup = {};
    startup.cb = sizeof(startup);
    // CreateProcess requires a mutable, NUL-terminated command line.
    std::vector<char> buffer(command.begin(), command.end());
    buffer.push_back('\0');
    if (CreateProcess(NULL, buffer.data(), NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
    {
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
    }
    else strcpy_s(szWindowText[5], "Command action failed to start");
}

void CollectLogfileLine(char *columns, bool filter)
{
    extern int FLEX_9;
    std::size_t spacing = 0;
    szLogFileLine = pdw::legacy::LogLine(CurrentMessageFields(), columns,
        Profile.monitor_acars != 0, Profile.monitor_mobitex != 0,
        Profile.Linefeed != 0, filter, Profile.monitor_paging && FLEX_9 > 25, spacing);
    iLabelspace_Logfile[filter ? FILTER : MONITOR] = static_cast<int>(spacing);
}


static std::string FilterCsvColumns(const char* columns, bool header)
{
	static const char* const names[8] = {
		"", "Capcode", "Time", "Date", "Mode", "Type", "Bitrate", "Message"
	};
	std::ostringstream output;
	bool first = true;
	for (int column = 1; column <= 7; ++column)
	{
		if (!strchr(columns, '0' + column)) continue;
		if (!first) output << ',';
		first = false;
		if (header) output << names[column];
		else
		{
			const char* value = column == 7 && Profile.monitor_mobitex && Current_MSG[MSG_MOBITEX][0]
				? Current_MSG[MSG_MOBITEX] : Current_MSG[column];
			output << pdw::archive::SpreadsheetCsvEscape(pdw::events::PdwTextToUtf8(value));
		}
	}
	output << "\r\n";
	return output.str();
}

static void WriteFilterCsvHeader(FILE* file, const char* columns)
{
	if (!file) return;
	const std::string header = FilterCsvColumns(columns, true);
	fwrite("\xEF\xBB\xBF", 1, 3, file);
	fwrite(header.data(), 1, header.size(), file);
}

void display_color(PaneStruct *pane, BYTE ct)
{
	PaneDataGuard guard;
	pane->currentColor = ct;
	return;
} // end of display_color


void display_showmo(int mode)
{
	bMode_IDLE = mode ? false : true;

	if (bMode_IDLE)
	{
		strcpy(szWindowText[2], "");
		strcpy(szWindowText[3], "");
		strcpy(szWindowText[4], "");
	}
	else if (mode == MODE_ERMES)
	{
		strcpy(szWindowText[2], "ERMES 6250");
	}
	else if (mode == MODE_MOBITEX)
	{
		strcpy(szWindowText[2], "MOBITEX");
	}
	else if (mode == MODE_ACARS)
	{
		strcpy(szWindowText[2], "ACARS 2400");
	}
	else if ((mode & MODE_POCSAG) == MODE_POCSAG)
	{
		strcpy(szWindowText[2], "POCSAG-");

		if      ((mode & MODE_P512)  == MODE_P512)  strcat(szWindowText[2], "512");
		else if ((mode & MODE_P1200) == MODE_P1200) strcat(szWindowText[2], "1200");
		else if ((mode & MODE_P2400) == MODE_P2400) strcat(szWindowText[2], "2400");
	}
	else if ((mode & MODE_FLEX_A) == MODE_FLEX_A)		// must be FLEX or ReFLEX...
	{
		if ((mode & MODE_REFLEX) == MODE_REFLEX)		// PH: ReFLEX ?
		{
			strcpy(szWindowText[2], "REFLEX ");
		}
		else											// PH: FLEX
		{
			strcpy(szWindowText[2], "FLEX ");
		}
		if ((mode & MODE_FLEX_D) == MODE_FLEX_D)
		strcat(szWindowText[2], "4 level 6400 (Phases ABCD)");	// PH: added "4 level 6400"

		else if ((mode & MODE_FLEX_B) == MODE_FLEX_B)
		strcat(szWindowText[2], "4 level 3200 (Phases AB)");	// PH: added "4 level 3200"

		else if ((mode & MODE_FLEX_C) == MODE_FLEX_C)
		strcat(szWindowText[2], "2 level 3200 (Phases AC)");	// PH: added "2 level 3200"

		else if ((mode & MODE_FLEX_A) == MODE_FLEX_A)
		strcat(szWindowText[2], "2 level 1600 (Phase A)");		// PH: added "2 level 1600"

		if (Profile.show_cfs)	// PH: Collect cycle/frame status
		{
			sprintf(szWindowText[3], "Cycle:%02i Frame:%03i", iCurrentCycle, iCurrentFrame);
		}
	}
	SetNewWindowText("");

} // end of display_showmo()


void CreateDateFilename(char *ext, SYSTEMTIME *yesterday)
{
	SYSTEMTIME now;
	char *months[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
						"JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

	if (yesterday) now=*yesterday;
	else GetLocalTime(&now);

	if (Profile.MonthNumber)
	{
		 sprintf(szFilenameDate, "%02d%02d%02d%s", now.wYear % 100, now.wMonth, now.wDay, ext);
	}
	else sprintf(szFilenameDate, "%02d%s%02d%s", now.wYear % 100, months[now.wMonth-1], now.wDay, ext);

	return;
}


void display_show_hex21(PaneStruct *pane, long int l)
{
	char tt[10];

	sprintf(tt, "%06lX", l);
	if (l > 0x3fffffl) display_color(pane, COLOR_BITERRORS);
	display_show_str(pane, tt);
}


void display_show_hex16(PaneStruct *pane, int l)
{
	char tt[10];

	sprintf(tt, "%04X", l);
	display_show_str(pane, tt);
}


//int filter_addr(char addr_str[], char filter_str[], int size)
int filter_addr(char addr_str[], char filter_str[])
{
	int i=0;

	int size=strlen(addr_str);

	while (i < size)
	{
		if ((filter_str[i] == '?') || (addr_str[i] == filter_str[i]))
		{
			i++;
		}
		else return 0;
	}
	return 1;
}


int short_nOnes(char k)
{
	int kt=0;

	if (k == 0) return(0);

	for (int i=0; i<=7; i++)
	{
		if ((k & 0x01) != 0) kt++;
		k = k >> 1;
	}
	return(kt);
}


int nOnes(int k)
{
	int kt=0;

	if (k == 0) return(0);

	for (int i=0; i<=15; i++)
	{
		if ((k & 0x0001) != 0) kt++;
		k = k >> 1;
	}
	return(kt);
}


int bit10(int gin)
{
	int k=0;

	for (int i=0; i<10; i++)
	{
		if ((gin & 0x01) != 0) k++;
		gin = gin >> 1;
	}
	return(k);
}


static void CountPagingBchWord(int errors);

int ecd()
{
	int synd, b1, b2, i;
	int errors=0, parity=0;

	int ecc = 0x000;
	int acc = 0;
	char raw_ob[32];
	memcpy(raw_ob, ob, 32);

	// run through error detection and correction routine

	for (i=0; i<=20; i++)
	{
		if (ob[i] == 1)
		{
			ecc = ecc ^ ecs[i];
			parity = parity ^ 0x01;
		}
	}

	for (i=21; i<=30; i++)
	{
		acc = acc << 1;
		if (ob[i] == 1) acc = acc ^ 0x01;
	}

	synd = ecc ^ acc;

	if (synd != 0) // if nonzero syndrome we have error
	{
		if (bch[synd] != 0) // check for correctable error
		{
			b1 = bch[synd] & 0x1f;
			b2 = bch[synd] >> 5;
			b2 = b2 & 0x1f;

			if (b2 != 0x1f)
			{
				ob[b2] = ob[b2] ^ 0x01;
				ecc = ecc ^ ecs[b2];
				parity ^= 0x01;
			}

			if (b1 != 0x1f)
			{
				ob[b1] = ob[b1] ^ 0x01;
				ecc = ecc ^ ecs[b1];
				parity ^= 0x01;
			}
			errors = bch[synd] >> 12;
		}
		else errors = 3;

		// parity tracks the information bits. Only a correction to an
		// information bit changes it; errors also counts ECC-bit damage.
		// Toggling for errors == 1 falsely rejected data+ECC error pairs.
	}

	// check parity ....
	parity = (parity + bit10(ecc)) & 0x01;

	if (parity != ob[31]) errors++;

	if (errors > 3) errors = 3;

	if (errors >= 2)
	{
		if (pdw::signal::TrySoftRecoverStagedBch3221(raw_ob, ob, errors, bch, ecs))
		{
			errors = 2;
		}
	}
	pdw::signal::ClearStagedCodewordReliability();

	CountPagingBchWord(errors);

	return(errors);
}


void setupecc()
{
	unsigned int srr, j, k;
	int i, n;

	// calculate all information needed to implement error correction
	srr = 0x3B4;

	for (i=0; i<=20; i++)
	{
		ecs[i] = srr;
		if ((srr & 0x01) != 0) srr = (srr >> 1) ^ 0x3B4;
		else                   srr = srr >> 1;
	}

	// bch holds a syndrome look-up table telling which bits to correct
	// first 5 bits hold location of first error; next 5 bits hold location
	// of second error; bits 12 & 13 tell how many bits are bad
	for (i=0; i<1024; i++) bch[i] = 0;

	for (n=0; n<=20; n++)	// two errors in data
	{
		for (i=0; i<=20; i++)
		{
			j = (i << 5) + n;
			k = ecs[n] ^ ecs[i];
			bch[k] = j + 0x2000;
		}
	}

	// one error in data
	for (n=0; n<=20; n++)
	{
		k = ecs[n];
		j = n + (0x1f << 5);
		bch[k] = j + 0x1000;
	}

	// one error in data and one error in ecc portion
	for (n=0; n<=20; n++)
	{
		for (i=0; i<10; i++)  // ecc screwed up bit
		{
			k = ecs[n] ^ (1 << i);
			j = n + (0x1f << 5);
			bch[k] = j + 0x2000;
		}
	}

	// one error in ecc
	for (n=0; n<10; n++)
	{
		k = 1 << n;
		bch[k] = 0x3ff + 0x1000;
	}

	// two errors in ecc
	for (n=0; n<10; n++)
	{
		for (i=0; i<10; i++)
		{
			if (i != n)
			{
				k = (1 << n) ^ (1 << i);
				bch[k] = 0x3ff + 0x2000;
			}
		}
	}
}


void WriteStatFileHourly(FILE *fp)
{
	long num_msg, num_char, alpha_msg, alpha_char;

	fprintf(fp, "              Numeric   Numeric      Alpha     Alpha\n");
	fprintf(fp, "                 Msgs     Chars       Msgs     Chars\n");

	fprintf(fp, "POCSAG-512   %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_POCSAG512][STAT_NUMERIC],
				hourly_char[STAT_POCSAG512][STAT_NUMERIC],
				hourly_stat[STAT_POCSAG512][STAT_ALPHA],
				hourly_char[STAT_POCSAG512][STAT_ALPHA]);

	fprintf(fp ,"POCSAG-1200  %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_POCSAG1200][STAT_NUMERIC],
				hourly_char[STAT_POCSAG1200][STAT_NUMERIC],
				hourly_stat[STAT_POCSAG1200][STAT_ALPHA],
				hourly_char[STAT_POCSAG1200][STAT_ALPHA]);

	fprintf(fp ,"POCSAG-2400  %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_POCSAG2400][STAT_NUMERIC],
				hourly_char[STAT_POCSAG2400][STAT_NUMERIC],
				hourly_stat[STAT_POCSAG2400][STAT_ALPHA],
				hourly_char[STAT_POCSAG2400][STAT_ALPHA]);

	fprintf(fp, "FLEX-1600    %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_FLEX1600][STAT_NUMERIC],
				hourly_char[STAT_FLEX1600][STAT_NUMERIC],
				hourly_stat[STAT_FLEX1600][STAT_ALPHA],
				hourly_char[STAT_FLEX1600][STAT_ALPHA]);

	fprintf(fp, "FLEX-3200    %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_FLEX3200][STAT_NUMERIC],
				hourly_char[STAT_FLEX3200][STAT_NUMERIC],
				hourly_stat[STAT_FLEX3200][STAT_ALPHA],
				hourly_char[STAT_FLEX3200][STAT_ALPHA]);

	fprintf(fp, "FLEX-6400    %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_FLEX6400][STAT_NUMERIC],
				hourly_char[STAT_FLEX6400][STAT_NUMERIC],
				hourly_stat[STAT_FLEX6400][STAT_ALPHA],
				hourly_char[STAT_FLEX6400][STAT_ALPHA]);

	fprintf(fp, "ACARS-2400   %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_ACARS2400][STAT_NUMERIC],
				hourly_char[STAT_ACARS2400][STAT_NUMERIC],
				hourly_stat[STAT_ACARS2400][STAT_ALPHA],
				hourly_char[STAT_ACARS2400][STAT_ALPHA]);

	fprintf(fp, "MOBITEX      %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_MOBITEX][STAT_NUMERIC],
				hourly_char[STAT_MOBITEX][STAT_NUMERIC],
				hourly_stat[STAT_MOBITEX][STAT_ALPHA],
				hourly_char[STAT_MOBITEX][STAT_ALPHA]);

	fprintf(fp, "ERMES        %8ld %9ld   %8ld %9ld\n",
				hourly_stat[STAT_ERMES][STAT_NUMERIC],
				hourly_char[STAT_ERMES][STAT_NUMERIC],
				hourly_stat[STAT_ERMES][STAT_ALPHA],
				hourly_char[STAT_ERMES][STAT_ALPHA]);

	fprintf(fp, "             -------- ---------   -------- ---------\n");

	num_msg	=	hourly_stat[STAT_FLEX6400][STAT_NUMERIC] +
				hourly_stat[STAT_FLEX3200][STAT_NUMERIC] +
				hourly_stat[STAT_FLEX1600][STAT_NUMERIC] +
				hourly_stat[STAT_POCSAG2400][STAT_NUMERIC] +
				hourly_stat[STAT_POCSAG1200][STAT_NUMERIC] +
				hourly_stat[STAT_POCSAG512][STAT_NUMERIC] +
				hourly_stat[STAT_ACARS2400][STAT_NUMERIC] +
				hourly_stat[STAT_MOBITEX][STAT_NUMERIC] +
				hourly_stat[STAT_ERMES][STAT_NUMERIC];
	num_char =	hourly_char[STAT_FLEX6400][STAT_NUMERIC] +
				hourly_char[STAT_FLEX3200][STAT_NUMERIC] +
				hourly_char[STAT_FLEX1600][STAT_NUMERIC] +
				hourly_char[STAT_POCSAG2400][STAT_NUMERIC] +
				hourly_char[STAT_POCSAG1200][STAT_NUMERIC] +
				hourly_char[STAT_POCSAG512][STAT_NUMERIC] +
				hourly_char[STAT_ACARS2400][STAT_NUMERIC] +
				hourly_char[STAT_MOBITEX][STAT_NUMERIC] +
				hourly_char[STAT_ERMES][STAT_NUMERIC];
	alpha_msg = hourly_stat[STAT_FLEX6400][STAT_ALPHA] +
				hourly_stat[STAT_FLEX3200][STAT_ALPHA] +
				hourly_stat[STAT_FLEX1600][STAT_ALPHA] +
				hourly_stat[STAT_POCSAG2400][STAT_ALPHA] +
				hourly_stat[STAT_POCSAG1200][STAT_ALPHA] +
				hourly_stat[STAT_POCSAG512][STAT_ALPHA] +
				hourly_stat[STAT_ACARS2400][STAT_ALPHA] +
				hourly_stat[STAT_MOBITEX][STAT_ALPHA] +
				hourly_stat[STAT_ERMES][STAT_ALPHA];
	alpha_char =hourly_char[STAT_FLEX6400][STAT_ALPHA] +
				hourly_char[STAT_FLEX3200][STAT_ALPHA] +
				hourly_char[STAT_FLEX1600][STAT_ALPHA] +
				hourly_char[STAT_POCSAG2400][STAT_ALPHA] +
				hourly_char[STAT_POCSAG1200][STAT_ALPHA] +
				hourly_char[STAT_POCSAG512][STAT_ALPHA] +
				hourly_char[STAT_ACARS2400][STAT_ALPHA] +
				hourly_char[STAT_MOBITEX][STAT_ALPHA] +
				hourly_char[STAT_ERMES][STAT_ALPHA];

	fprintf(fp, " Totals      %8ld %9ld   %8ld %9ld\n\n", num_msg, num_char, alpha_msg, alpha_char);

	return;
}


void WriteStatFileDaily(FILE *fp)
{
	long num_msg, num_char, alpha_msg, alpha_char;

	fprintf(fp, "              Numeric   Numeric      Alpha     Alpha\n");
	fprintf(fp, "                 Msgs     Chars       Msgs     Chars\n");

	fprintf(fp, "POCSAG-512   %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_POCSAG512][STAT_NUMERIC],
				daily_char[STAT_POCSAG512][STAT_NUMERIC],
				daily_stat[STAT_POCSAG512][STAT_ALPHA],
				daily_char[STAT_POCSAG512][STAT_ALPHA]);

	fprintf(fp, "POCSAG-1200  %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_POCSAG1200][STAT_NUMERIC],
				daily_char[STAT_POCSAG1200][STAT_NUMERIC],
				daily_stat[STAT_POCSAG1200][STAT_ALPHA],
				daily_char[STAT_POCSAG1200][STAT_ALPHA]);

	fprintf(fp, "POCSAG-2400  %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_POCSAG2400][STAT_NUMERIC],
				daily_char[STAT_POCSAG2400][STAT_NUMERIC],
				daily_stat[STAT_POCSAG2400][STAT_ALPHA],
				daily_char[STAT_POCSAG2400][STAT_ALPHA]);

	fprintf(fp, "FLEX-1600    %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_FLEX1600][STAT_NUMERIC],
				daily_char[STAT_FLEX1600][STAT_NUMERIC],
				daily_stat[STAT_FLEX1600][STAT_ALPHA],
				daily_char[STAT_FLEX1600][STAT_ALPHA]);

	fprintf(fp, "FLEX-3200    %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_FLEX3200][STAT_NUMERIC],
				daily_char[STAT_FLEX3200][STAT_NUMERIC],
				daily_stat[STAT_FLEX3200][STAT_ALPHA],
				daily_char[STAT_FLEX3200][STAT_ALPHA]);

	fprintf(fp, "FLEX-6400    %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_FLEX6400][STAT_NUMERIC],
				daily_char[STAT_FLEX6400][STAT_NUMERIC],
				daily_stat[STAT_FLEX6400][STAT_ALPHA],
				daily_char[STAT_FLEX6400][STAT_ALPHA]);

	fprintf(fp, "ACARS-2400   %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_ACARS2400][STAT_NUMERIC],
				daily_char[STAT_ACARS2400][STAT_NUMERIC],
				daily_stat[STAT_ACARS2400][STAT_ALPHA],
				daily_char[STAT_ACARS2400][STAT_ALPHA]);

	fprintf(fp, "MOBITEX      %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_MOBITEX][STAT_NUMERIC],
				daily_char[STAT_MOBITEX][STAT_NUMERIC],
				daily_stat[STAT_MOBITEX][STAT_ALPHA],
				daily_char[STAT_MOBITEX][STAT_ALPHA]);

	fprintf(fp, "ERMES        %8ld %9ld   %8ld %9ld\n",
				daily_stat[STAT_ERMES][STAT_NUMERIC],
				daily_char[STAT_ERMES][STAT_NUMERIC],
				daily_stat[STAT_ERMES][STAT_ALPHA],
				daily_char[STAT_ERMES][STAT_ALPHA]);

//--Endof ERMES

	fprintf(fp, "             -------- ---------   -------- ---------\n");

	num_msg =	daily_stat[STAT_FLEX6400][STAT_NUMERIC] +
				daily_stat[STAT_FLEX3200][STAT_NUMERIC] +
				daily_stat[STAT_FLEX1600][STAT_NUMERIC] +
				daily_stat[STAT_POCSAG2400][STAT_NUMERIC] +
				daily_stat[STAT_POCSAG1200][STAT_NUMERIC] +
				daily_stat[STAT_POCSAG512][STAT_NUMERIC] +
				daily_stat[STAT_ACARS2400][STAT_NUMERIC] +
				daily_stat[STAT_MOBITEX][STAT_NUMERIC] +
				daily_stat[STAT_ERMES][STAT_NUMERIC];
	num_char =	daily_char[STAT_FLEX6400][STAT_NUMERIC] +
				daily_char[STAT_FLEX3200][STAT_NUMERIC] +
				daily_char[STAT_FLEX1600][STAT_NUMERIC] +
				daily_char[STAT_POCSAG2400][STAT_NUMERIC] +
				daily_char[STAT_POCSAG1200][STAT_NUMERIC] +
				daily_char[STAT_POCSAG512][STAT_NUMERIC] +
				daily_char[STAT_ACARS2400][STAT_NUMERIC] +
				daily_char[STAT_MOBITEX][STAT_NUMERIC] +
				daily_char[STAT_ERMES][STAT_NUMERIC];
	alpha_msg = daily_stat[STAT_FLEX6400][STAT_ALPHA] +
				daily_stat[STAT_FLEX3200][STAT_ALPHA] +
				daily_stat[STAT_FLEX1600][STAT_ALPHA] +
				daily_stat[STAT_POCSAG2400][STAT_ALPHA] +
				daily_stat[STAT_POCSAG1200][STAT_ALPHA] +
				daily_stat[STAT_POCSAG512][STAT_ALPHA] +
				daily_stat[STAT_ACARS2400][STAT_ALPHA] +
				daily_stat[STAT_MOBITEX][STAT_ALPHA] +
				daily_stat[STAT_ERMES][STAT_ALPHA];
	alpha_char= daily_char[STAT_FLEX6400][STAT_ALPHA] +
				daily_char[STAT_FLEX3200][STAT_ALPHA] +
				daily_char[STAT_FLEX1600][STAT_ALPHA] +
				daily_char[STAT_POCSAG2400][STAT_ALPHA] +
				daily_char[STAT_POCSAG1200][STAT_ALPHA] +
				daily_char[STAT_POCSAG512][STAT_ALPHA] +
				daily_char[STAT_ACARS2400][STAT_ALPHA] +
				daily_char[STAT_MOBITEX][STAT_ALPHA] +
				daily_char[STAT_ERMES][STAT_ALPHA];

	fprintf(fp, "  Totals     %8ld %9ld   %8ld %9ld\n", num_msg, num_char, alpha_msg, alpha_char);

	return;
}


static void CountDecodeCheck(int errors, bool pagingBch)
{
	extern double dRX_Quality;
	static int nErrors=5, nErrorChecks=100, noerrors=0, count=0;

	if (errors)
	{
		nErrorChecks+=abs(errors);
		noerrors=0;
		count=1;
	}
	else
	{
		nErrorChecks++;
		noerrors++;
	}
	nErrors+=errors;

	if (nErrorChecks > 10000)
	{
		nErrorChecks/=1.999;
		nErrors/=2;
	}
	if (noerrors > 50)
	{
		count++;
		nErrors-=count;
		if (nErrors < 0) nErrors=0;
		noerrors=0;
	}
	dRX_Quality = 100 - ((double)(nErrors*100)/nErrorChecks);
	SignalDiagnosticsRecordDecodeResult(errors, pagingBch);
}

void CountBiterrors(int errors)
{
	CountDecodeCheck(errors, false);
}

static void CountPagingBchWord(int errors)
{
	CountDecodeCheck(errors, true);
}


void Get_Date_Time(void)
{
	switch (Profile.DateFormat)
	{
		default:
		case 0:
			GetDateFormat(LOCALE_USER_DEFAULT, 0, NULL, "dd'-'MM'-'yy", szCurrentDate, 40);
		break;

		case 1:
			GetDateFormat(LOCALE_USER_DEFAULT, 0, NULL, "MM'-'dd'-'yy", szCurrentDate, 40);
		break;

		case 2:
			GetDateFormat(LOCALE_USER_DEFAULT, 0, NULL, "yy'-'MM'-'dd", szCurrentDate, 40);
		break;
	}

	GetTimeFormat(LOCALE_USER_DEFAULT, TIME_FORCE24HOURFORMAT,
												  NULL, "HH':'mm':'ss", szCurrentTime, 40);
}


void InvertData(void)
{
	extern char atb_bit;
	extern int sync_bit;

	Profile.invert ^= 0x01; // Flip receive polarity

	low_audio  = Profile.invert ? DEFAULT_HI_AUDIO : DEFAULT_LO_AUDIO;
	high_audio = Profile.invert ? DEFAULT_LO_AUDIO : DEFAULT_HI_AUDIO;
	// The latches describe the same physical sample under the new polarity.
	// Leaving them unchanged invents an edge on the next sample and can
	// reschedule the clock half a symbol early immediately after sync.
	atb_bit ^= 0x01;
	sync_bit ^= 0x01;
}
