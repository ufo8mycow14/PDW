#ifndef PDW_H
#define PDW_H

#define VER_MAJOR 1
#define VER_MINOR 0
#define VER_BUILD 0

#define FILTER_CAPCODE_LEN  9	// longest is FLEX long (9 chars)
#define FILTER_LABEL_LEN    256	// was 70, see issue #21
#define FILTER_TEXT_LEN     40	// PH: was 25
#define FILTER_FILE_LEN     128	// PH: was 256

#define MAX_STR_LEN			5120
#define PDW_WINDOW_TITLE_LEN 63
#define AUDIO_CUSTOM_RATE_COUNT 4
#define AUDIO_PROFILE_ID_LEN 63
#define AUDIO_PROFILE_NAME_LEN 127
#define AUDIO_ENDPOINT_ID_LEN 511
#define AUDIO_ENDPOINT_NAME_LEN 255
#define RTL_TCP_HOST_LEN 255
#define RTL_RECEIVER_ID_LEN 63
#define PUBLISH_PATH_LEN 511
#define PUBLISH_URL_LEN 1023
#define PUBLISH_ALIAS_LEN 127
#define DATA_OUTPUT_ALIAS_LEN 127
#define MQTT_BROKER_URL_LEN 511
#define MQTT_TOPIC_LEN 255
#define MQTT_USERNAME_LEN 127
#define SQLITE_OUTPUT_PATH_LEN 511
#define SQL_OUTPUT_TABLE_LEN 63
#define MYSQL_ODBC_DSN_LEN 255
#define MYSQL_ODBC_USERNAME_LEN 127
#define TELNET_BIND_ADDRESS_LEN 63
#define MESSAGE_ARCHIVE_PATH_LEN 511
#define GATEWAY_OUTBOX_PATH_LEN 511
#define GATEWAY_RECEIVER_ID_LEN 127

#define AUDIO_SOURCE_LOCAL   0
#define AUDIO_SOURCE_RTL_TCP 1
#define AUDIO_SOURCE_RTL_SDR 2

#define PDW_TIMER 101

#include "output_routes.h"
#include "../utils/radio_processing.h"

enum FILTER_TYPE {	UNUSED_FILTER  = 0,
					FLEX_FILTER    = 1,
					POCSAG_FILTER  = 2,
					TEXT_FILTER    = 3,
					ERMES_FILTER   = 4,
					ACARS_FILTER   = 5,
					MOBITEX_FILTER = 6	};

typedef struct
{
	long long	 directory_id;			// Capcode Directory row backing this runtime filter
	int			 filter_to_pane;		// Match is copied to PDW's lower Filtered pane
	int			 output_routing_configured; // Directory rule owns explicit output choices
	unsigned int output_routes;		// PDW_OUTPUT_ROUTE bits; global settings remain authoritative
	FILTER_TYPE  type;
	char		 capcode[FILTER_CAPCODE_LEN+1];
	char		 label[FILTER_LABEL_LEN+1];
	char		 text[FILTER_TEXT_LEN+1];
	int			 match_exact_msg;
	int			 cmd_enabled;
	int			 reject;
	int			 monitor_only;
	int			 wave_number;
	int			 label_enabled;
	int			 label_color;
	int			 smtp;
	int			 sep_filterfile_en;
	char		 sep_filterfile[3][FILTER_FILE_LEN+1];	// PH: max 3 sepfiles
	int			 sep_filterfiles;						// PH: number of sepfiles
	unsigned int hitcounter;
	char		 lasthit_date[10];
	char		 lasthit_time[10];
} FILTER;

#define MAX_FILE_LEN  256

#define MAIL_TEXT_LEN  100

#define FTP_SERVER_LEN       255
#define FTP_USERNAME_LEN     255
#define FTP_REMOTE_DIR_LEN   511
#define FTP_SSH_HOST_KEY_LEN 127
#define FTP_MAX_FILES         64
#define FTP_MIN_INTERVAL      10
#define FTP_MAX_INTERVAL   86400

#define FTP_PROTOCOL_FTP            0
#define FTP_PROTOCOL_FTPS_EXPLICIT  1
#define FTP_PROTOCOL_FTPS_IMPLICIT  2
#define FTP_PROTOCOL_SFTP           3

#define WINDOW_SIZE  0	// PH : Used in SetWindowPaneSize(int panes)
#define PANE_SIZES   1	// PH : Used in SetWindowPaneSize(int panes)
#define PANE_SWITCH  2	// PH : Used in SetWindowPaneSize(int panes)

#define PANE1		 0x01	// PH : Used in DrawPaneLabels(HWND hwnd, int pane)
#define PANE2		 0x02	// PH : Used in DrawPaneLabels(HWND hwnd, int pane)
#define PANERXQUAL	 0x04	// PH : Used in DrawPaneLabels(HWND hwnd, int pane)

#define MOBITEX_SHOW_MPAK	0x01
#define MOBITEX_SHOW_TEXT	0x02
#define MOBITEX_SHOW_HPDATA	0x04
#define MOBITEX_SHOW_DATA	0x08
#define MOBITEX_VERBOSE		0x10
#define MOBITEX_SHOW_HPID	0x20
#define MOBITEX_SHOW_SWEEP	0x40

// COLORS
#define COLOR_UNUSED		0
#define COLOR_BACKGROUND	1
#define COLOR_ADDRESS		2
#define COLOR_TIMESTAMP		3
#define COLOR_MODETYPEBIT	4
#define COLOR_MESSAGE		5
#define COLOR_NUMERIC		6
#define COLOR_MISC			7
#define COLOR_BITERRORS		8
#define COLOR_FILTERMATCH	9
#define COLOR_INSTRUCTIONS	10
#define COLOR_AC_MESSAGE_NR	11
#define COLOR_AC_DBI		12
#define COLOR_MB_SENDER		13

// LABEL COLORS
#define COLOR_FILTERLABEL	20	// 21-36 are reserved for the filter label colors


#define SYSTEMTRAY_ICON_MESSAGE (WM_USER+1) // ID for PDW sytem tray icon
#define PDW_DEFERRED_PANE_REFRESH_MESSAGE (WM_APP+74)
#define PDW_DEFERRED_WINDOW_TITLE_MESSAGE (WM_APP+75)
#define PDW_DEFERRED_TRAY_RESTORE_MESSAGE (WM_APP+76)

#include <cstring>

#pragma warning(disable : 4786)
#include <vector>
#pragma warning(default : 4786)
#include <string>
#include <algorithm>

using namespace std;

typedef vector<FILTER> FILTERLIST;
typedef vector<string> FTPFILELIST;

typedef struct
{
	int xPos;						// application window's horizontal position
	int yPos;						// application window's vertical position
	int xSize;						// application window's horizontal size
	int ySize;						// application window's vertical size
	char windowTitle[PDW_WINDOW_TITLE_LEN+1]; // optional name for this PDW instance
	int uiTheme;					// 0 follows Windows, 1 light, 2 dark
	unsigned int confirmExit;		// confirm exit flag
	unsigned int showtone;			// show tone-only messages flag
	unsigned int shownumeric;		// show numeric messages flag
	unsigned int showmisc;			// show miscellaneous messages flag
	unsigned int filterbeep;		// beep when filter is triggered
	unsigned int filterwindowonly;	// Show filtered messages only in filterwindow
	unsigned int decodepocsag;		// flag to enable POCSAG decoding
	unsigned int decodeflex;		// flag to enable FLEX/ReFLEX decoding
	unsigned int showinstr;			// flag to show Short Instructions
	unsigned int convert_si;		// flag to convert Short Instructions to textmessage
	unsigned int pocsag_512;		// show pocsag-512  flag
	unsigned int pocsag_1200;		// show pocsag-1200 flag
	unsigned int pocsag_2400;		// show pocsag-2400 flag
	unsigned int pocsag_fnu;		// Display pocsag function numbers as default (NTTA)
	unsigned int pocsag_showboth;	// Show "difficult" messages as numeric AND alpha
	unsigned int flex_1600;			// show flex-1600 flag
	unsigned int flex_3200;			// show flex-3200 flag
	unsigned int flex_6400;			// show flex-6400 flag
	unsigned int acars_parity_check;
	unsigned int show_cfs;			// flag to show FLEX cycle/frame information in titlebar
	unsigned int show_rejectblocked;// flag to show rejected/blocked messages in titlebar

	int  Hide_Column;
	int  LabelLog;					// Labels in normal logfile
	int  LabelNewline;				// Labels on new line
	char ColLogfile[10];			// Flag for columns to be logged in logfile
	char ColFilterfile[10];			// Flag for columns to be logged in filterfile
	int  Linefeed;					// Flag for converting ¯ to linefeed
	int  Separator;					// Flag for separating messages (empty line)
	int  MonthNumber;				// Flag for using monthnumber in logfilenames
	int  DateFormat;				// Flag for date format
	int  Date_USA;					// Flag for using MM-DD-YY in stead of DD-MM-YY
	char LogfilePath[MAX_PATH];		// Flag for using monthnumber in logfilenames
	int  BlockDuplicate;			// Flag for blocking duplicate messages
	int  FilterWindowColors;		// Flag for showing label colors in filterwindow
	int  FilterWindowExtra;			// Flag for showing CMD/DESC/SEP/etc in filterwindow

	int  SystemTray;				// Flag for enabeling the system tray
	int  SystemTrayRestore;			// Flag for enabeling auto restore from tray

	int  FlexTIME;					// Flag for FlexTIME as systemtime
	int  FlexGroupMode;				// Flag for FlexGroupMode
	int  flexFragmentReassemblyEnabled; // wait for and emit one complete FLEX alpha message
	int  hideIncompleteWarnings;

	int  SMTP;						// SMTP-email
	int  appriseEnabled;			// Apprise push notifications for filtered messages
	int  appriseIncludeMessageText; // explicit lock-screen privacy opt-in

	bool Trayed;					// TRUE if trayed

	int comPortEnabled;
	int comPort;					// COM port (1-4 or 5 for custom)
	int comPortRS232;				// Special serial converter from Rene
	int comRS232bitrate;
	int comPortAddr;				// COM port I/O address
	int comPortIRQ;					// COM port IRQ vector
	int fourlevel;					// use 4 Level FSK interface flag
	int invert;						// invert COM port/Sound card data
	int invert_option;				// 0=auto,1=Yes,2=No

	int percent;					// percent of total main window area

	double dRX_Quality;

	LOGFONT fontInfo;

	int  logfile_enabled;
	char logfile[MAX_FILE_LEN+1];
	int  logfile_use_date;

	int  filterfile_enabled;
	char filterfile[MAX_FILE_LEN+1];
	int  filterfile_use_date;
	int  filter_cmd_file_enabled;
	char filter_cmd[MAX_FILE_LEN+1];
	char filter_cmd_args[MAX_FILE_LEN+1];
	int  filter_default_type;
	int  filter_searchwhiletyping;

	FILTERLIST filters;

	char szMailHost[MAIL_TEXT_LEN] ;
	char szMailHeloDomain[MAIL_TEXT_LEN] ;
	char szMailTo[MAIL_TEXT_LEN * 5] ;
	char szMailFrom[MAIL_TEXT_LEN] ;
	char szMailUser[MAIL_TEXT_LEN] ;
	char szMailPassword[MAIL_TEXT_LEN] ;
	int	 iMailPort ;
	int	 nMailOptions ;

	int  ftpEnabled;
	int  ftpProtocol;
	char ftpServer[FTP_SERVER_LEN+1];
	int  ftpPort;
	char ftpUsername[FTP_USERNAME_LEN+1];
	char ftpRemoteDirectory[FTP_REMOTE_DIR_LEN+1];
	char ftpSshHostKeySha256[FTP_SSH_HOST_KEY_LEN+1];
	int  ftpPassive;
	unsigned int ftpIntervalSeconds;
	FTPFILELIST ftpFiles;

	int publishingEnabled;
	int publishingPermissionAcknowledged;
	int publishingPaused;
	int publishingFilteredOnly;
	int publishingStaticEnabled;
	int publishingWebhookEnabled;
	int publishingMaskAddress;
	int publishingIncludeMessage;
	unsigned int publishingMinimumIntervalSeconds;
	char publishingOutputPath[PUBLISH_PATH_LEN+1];
	char publishingWebhookUrl[PUBLISH_URL_LEN+1];
	char publishingSourceAlias[PUBLISH_ALIAS_LEN+1];

	// Optional modern outputs. These are deliberately separate from the legacy
	// SMTP, Apprise, FTP, and web-publishing switches so an adapter can fail or
	// be disabled without changing any established PDW behaviour.
	int dataOutputsEnabled;
	int dataOutputsPermissionAcknowledged;
	int dataOutputsFilteredOnly;
	int dataOutputsMaskAddress;
	int dataOutputsIncludeMessage;
	char dataOutputsSourceAlias[DATA_OUTPUT_ALIAS_LEN+1];

	int mqttEnabled;
	int mqttAllowInsecure;
	char mqttBrokerUrl[MQTT_BROKER_URL_LEN+1];
	char mqttTopic[MQTT_TOPIC_LEN+1];
	char mqttUsername[MQTT_USERNAME_LEN+1];

	int sqliteOutputEnabled;
	char sqliteOutputPath[SQLITE_OUTPUT_PATH_LEN+1];
	char sqliteOutputTable[SQL_OUTPUT_TABLE_LEN+1];

	int mysqlOdbcEnabled;
	char mysqlOdbcDsn[MYSQL_ODBC_DSN_LEN+1];
	char mysqlOdbcUsername[MYSQL_ODBC_USERNAME_LEN+1];
	char mysqlOdbcTable[SQL_OUTPUT_TABLE_LEN+1];

	int telnetOutputEnabled;
	int telnetAllowRemote;
	char telnetBindAddress[TELNET_BIND_ADDRESS_LEN+1];
	int telnetPort;

	int windowsToastEnabled;
	int windowsToastIncludeMessage;

	// Local-only capcode directory, searchable history, and read-only browser
	// dashboard. Message persistence and the HTTP listener remain opt-in.
	int messageHistoryEnabled;
	int messageHistoryIncludeMessage;
	unsigned int messageHistoryRetentionDays;
	char messageArchivePath[MESSAGE_ARCHIVE_PATH_LEN+1];
	int liveDashboardEnabled;
	int liveDashboardPort;

	int outputHealthAlertsEnabled;
	unsigned int outputHealthFailureThreshold;

	// Optional local-only, one-way gateway handoff. It is independent of all
	// destination routing and remains disabled unless explicitly enabled.
	int gatewayOutboxEnabled;
	char gatewayOutboxPath[GATEWAY_OUTBOX_PATH_LEN+1];
	char gatewayReceiverId[GATEWAY_RECEIVER_ID_LEN+1];
	unsigned int gatewayOutboxRetentionDays;
	unsigned int gatewayOutboxMaximumMegabytes;
	unsigned int gatewayOutboxQueueCapacity;

	COLORREF color_background;
	COLORREF color_address;
	COLORREF color_timestamp;
	COLORREF color_modetypebit;
	COLORREF color_numeric;
	COLORREF color_message;
	COLORREF color_misc;
	COLORREF color_biterrors;
	COLORREF color_filtermatch;
	COLORREF color_instructions;
	COLORREF color_ac_message_nr;
	COLORREF color_ac_dbi;
	COLORREF color_mb_sender;
	COLORREF color_filterlabel[17];	// array for all label colors

	int pane1_size;
	int pane2_size;
	int ScrollSpeed;
	int ScreenColumns[7];

	int  stat_file_enabled;
	int  stat_file_use_date;
	char stat_file[MAX_FILE_LEN+1];
	char edit_save_file[MAX_FILE_LEN+1];
	int maximize_flg;
	int maximize_tmp;
	int minimize_flg;
	int audioEnabled;
	int audioDevice;
	int audioChannels;
	int audioSampleRate;
	int audioConfig;
	int audioSource;
	char audioProfileId[AUDIO_PROFILE_ID_LEN+1];
	char audioProfileName[AUDIO_PROFILE_NAME_LEN+1];
	char audioDeviceEndpointId[AUDIO_ENDPOINT_ID_LEN+1];
	char audioDeviceName[AUDIO_ENDPOINT_NAME_LEN+1];
	int audioDeviceIdentityInvalid;
	char rtlTcpHost[RTL_TCP_HOST_LEN+1];
	int rtlTcpPort;
	unsigned int rtlFrequencyHz;
	unsigned int rtlSampleRate;
	unsigned int rtlAudioSampleRate;
	int rtlGainTenthsDb;
	int rtlFrequencyCorrectionPpm;
	int rtlBandwidthHz;
	int rtlAutomaticGain;
	int rtlSignalConditionerEnabled;
	pdw::signal::RadioProcessingSettings rtlProcessing;
	int rtlDeviceIndex;
	char rtlReceiverId[RTL_RECEIVER_ID_LEN+1];
	int audioThreshold[AUDIO_CUSTOM_RATE_COUNT];
	int audioResync[AUDIO_CUSTOM_RATE_COUNT];
	int audioCentering[AUDIO_CUSTOM_RATE_COUNT];

	BOOL monitor_paging;
	BOOL monitor_acars;
	BOOL monitor_mobitex;
	BOOL monitor_ermes;
	BOOL reverse_msg;
	int lang_mi_index;          // Decides language menu item.
	int lang_tbl_index;         // Decides language character map.
	bool ssl;
} PROFILE, *PPROFILE;

extern PROFILE Profile;     // profile information

// Keep enough columns for modern ultrawide/4K displays. The visible wrap point
// is still derived from each pane's client width, so smaller windows retain
// normal wrapping without horizontal scrolling.
#define LINE_SIZE 1024

typedef struct
{
	HWND hWnd;
	unsigned int  cyLines, cxClient, cyClient;
	int  iVscrollPos, iVscrollMax, iHscrollPos, iHscrollMax;
	unsigned int  Bottom;
	int  currentPos;
	BYTE currentColor;
	unsigned int buff_lines;
	char *buff_char;
	BYTE *buff_color;
} PaneStruct;

#define MODE_IDLE    0x00

#define MODE_REFLEX  0x10
#define MODE_POCSAG  0x20
#define MODE_ERMES   0x30
#define MODE_MOBITEX 0x40
#define MODE_ACARS   0x80
#define MODE_PAGING  0xF0

#define MODE_P512    0x01
#define MODE_P1200   0x02
#define MODE_P2400   0x04

#define MODE_FLEX_A  0x08
#define MODE_FLEX_B  0x04
#define MODE_FLEX_C  0x02
#define MODE_FLEX_D  0x01

#define STAT_FLEX6400    0
#define STAT_FLEX3200    1
#define STAT_FLEX1600    2
#define STAT_POCSAG2400  3
#define STAT_POCSAG1200  4
#define STAT_POCSAG512   5
#define STAT_ACARS2400   6
#define STAT_MOBITEX     7
#define STAT_ERMES       8
#define NUM_STAT         9

#define STAT_NUMERIC     0
#define STAT_ALPHA       1

namespace pdw { namespace flex { struct AlphaBlockLayout; } }

class FLEX
{
	private:
				void FlexTIME();
				int  xsumchk(long int l);
				void show_address(long int l, long int l2, bool bLongAddress);
				void showframe(int asa, int vsa, const pdw::flex::AlphaBlockLayout& recovered);
				void show_phase_speed(int vt);
	public:
				char block[256];		// was 300
				unsigned char block_rel[256];
				long int frame[200];
				unsigned int damagedWords[88]{};
				bool correctedTwice[88]{};
				bool otherWordsClean = false;
				char ppp;
				FLEX();
				~FLEX();
				void showblock(int blknum);
				void showword(int wordnum);
				void showwordhex(int wordnum);
};


class POCSAG
{
	private:
				long int pocaddr;
				int  wordc, nalp, nnum, shown, srca, srcn;
				bool bAddressWord; // Will be set if last word was an address flag
				int  alp[MAX_STR_LEN], num[40];
				int  function;
				unsigned char ob_rel[32];

				void show_addr(bool bAlpha);
				void show_message();
				void logbits(char *text, bool bClose);
				int  GetMessageType();
	public:
				POCSAG();
				~POCSAG();

				void reset();
				void process_word(int fn2);
				void frame(int bit);
};

// ***** Globals ******

// Text editing globals
extern unsigned int start_col, start_row, end_col, end_row;
extern int select_on, selected, selecting;
extern PaneStruct *select_pane;

extern char *label_colors[9]; // PH: Colors for filter labels
extern char *wave_files[11];
extern const char *pdw_version;

extern char aNumeric[17];

extern int g_sps;
extern int g_sps2;
extern int level;

extern bool bUpdateFilters;			// Does directory-backed runtime hit state need persisting?

// ************* Function Prototypes **************

BOOL Need_Ext(char *s);
void Free_Common_Objects(void);
void PrintClip(void);
void display_color(PaneStruct *pane, BYTE ct);
void display_show_char(PaneStruct *pane, char cin);
void display_show_str(PaneStruct *pane, char strin[]);
void ShowMessage();
void display_show_timestamp(PaneStruct *pane);
void display_showmo(int mode);
void display_show_hex21(PaneStruct *pane, long int l);
void display_show_hex16(PaneStruct *pane, int l);
void display_cfstatus(int cy=-1, int fr=-1);
void setupecc();
void frame_flex(char gin);
void flex_reset(void);
void flex_fragment_reassembly_reset(void);
void flex_fragment_reassembly_service(bool flushAll);
int  nOnes(int k);
int  bit10(int gin);
int  ecd();
int  filter_addr(char addr_str[], char filter_str[]);

// macros for easier readability...

#define GETHINST( x )  (reinterpret_cast<HINSTANCE>(GetWindowLongPtr((x), GWLP_HINSTANCE)))

// Windows function prototypes...

LRESULT FAR PASCAL PDWWndProc  (HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT FAR PASCAL Pane1WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT FAR PASCAL Pane2WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

bool GetEditSaveName(HWND hWnd);
void ClearPanes(bool bPane1, bool bPane2);
void InvertSelection(void);
void SaveClipToDisk(char *fname);
void CopyToClipboard(PaneStruct *pane, UINT min_col, UINT max_col, UINT min_row, UINT max_row);
void PanePaint(PaneStruct *pane);
void PaneHScroll(PaneStruct *pane, WPARAM wParam);
void PaneVScroll(PaneStruct *pane, WPARAM wParam, LPARAM lParam);
void BuildFilterString(char *temp_str, const FILTER& filter);
void ChangeDataMode(HWND hWnd, int mode);

INT_PTR NEAR GoModalDialogBoxParam(HINSTANCE hInstance, LPCSTR lpszTemplate, HWND hWnd, DLGPROC lpDlgProc, LPARAM lParam);
UINT_PTR CALLBACK CenterOpenDlgBox(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL CenterWindow(HWND hWnd);

BOOL FAR PASCAL AboutDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL ClearScreenDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL DebugDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam); // PH
BOOL FAR PASCAL LogFileDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL CustomAudioDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL SetupDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL SystemTrayDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam); // PH

BOOL NEAR SelectFont(HWND hDlg);

BOOL FAR PASCAL    ColorsDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT FAR PASCAL ColorWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL    ACARSColorsDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);                                
LRESULT FAR PASCAL ACARSColorWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL    MOBITEXColorsDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT FAR PASCAL MOBITEXColorWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL    ERMESColorsDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
LRESULT FAR PASCAL ERMESColorWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);                                                                                                

BOOL FAR PASCAL OptionsDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL GeneralOptionsDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL ScreenOptionsDlgProc(HWND hWnd, UINT uMsg,	WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL ScrollDlgProc(HWND hWnd, UINT uMsg,	WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL FilterDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL FilterEditDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL FilterOptionsDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL FilterFindDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL FilterCheckDuplicateDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL MonStatDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL FAR PASCAL MailDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
BOOL NEAR SetTitle(HWND hWnd, TCHAR *cTitle);

BOOL ErrorMessageBox(LPCTSTR lpszText, LPCTSTR lpszTitle, LPCTSTR lpszFile, INT Line);
BOOL GetPrivateProfileSettings(LPCTSTR lpszAppTitle, LPCTSTR lpszIniPathName, PPROFILE pProfile);
bool TryWriteSettings();
void WriteSettings();
void WriteFilters(PPROFILE pProfile, int backup);
bool ReadFilters(char *szFilters, PPROFILE pProfile, bool bNew);

bool LoadDriver(void);
void UnloadDriver(void);

void WriteStatFileHourly(FILE *fp);
void WriteStatFileDaily(FILE *fp);
void CreateDateFilename(char (&destination)[16], const char* extension, const SYSTEMTIME* previous = nullptr);
void GetFileName(const char*, char*, int);
void SetWindowPaneSize(int param);
void BuildPdwWindowTitle(char *buffer, size_t bufferSize);
void LockWindowTitle(void);
void UnlockWindowTitle(void);
struct PdwWindowTitleGuard
{
	PdwWindowTitleGuard() { LockWindowTitle(); }
	~PdwWindowTitleGuard() { UnlockWindowTitle(); }
	PdwWindowTitleGuard(const PdwWindowTitleGuard&) = delete;
	PdwWindowTitleGuard& operator=(const PdwWindowTitleGuard&) = delete;
};
void SetNewWindowText(char* text);
void SystemTrayWindow(bool bHideWindow);
void SystemTrayIcon(bool bRemoveIcon);

#endif
