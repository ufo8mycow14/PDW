// Gfx.cpp
// All graphics related stuff
//
// This file contains functions for the following:
//
//   1.Creating general perpose system pens/brushes.
//   2.Creating general perpose font objects.
//   3.Creating title bar gfx for pane1 and pane2.
//   4.Creating font/brush objects for pane1/pane2.
//   5.Functions for use with display_show_char() in misc.cpp.

#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <stdio.h>
#include <commdlg.h>
#include <string.h>
#include <time.h>

#include "headers\resource.h"
#include "headers\PDW.h"
#include "headers\slicer.h"
#include "headers\toolbar.h"
#include "headers\gfx.h"
#include "headers\initapp.h"
#include "headers\misc.h"
#include "headers\acars.h"
#include "headers\ui_theme.h"
#include "headers\workspace.h"

int PL1_SCount=0;		// pane1 label scroll position
int PL2_SCount=0;		// pane2 label scroll position

int Max_X_Client=0;		// Holds the max clientX screen size in pixel. e.g. 800/640 etc
int NewLinePoint=0;		// Holds the max characters that can fit in client area when full screen

pdw::display::MessageColumns CurrentMessageColumns()
{
	return pdw::display::MessageColumns::Measure(Profile.ScreenColumns, Profile.FlexGroupMode != 0,
		Profile.monitor_acars, Profile.monitor_ermes, Profile.monitor_mobitex);
}

HBRUSH  hbr=NULL;		// background brush for main win, pain1/pain2
HBRUSH  hboxbr=NULL;
HFONT   hfont=NULL;
HFONT   hboxfont=NULL;
HFONT   pdw_font[FONT_COUNT];	// Fonts for any purpose.
LOGFONT boxfontInfo;			// Used for font dialog box etc.
HBITMAP hbm_exclam=NULL;
BITMAP	bme;

HPEN	null_pen=NULL;       // Stock Object - General purpose
HBRUSH lgray_brush=NULL;  // System 3d face brush. Color depends on system color scheme. Default is gray.
HBRUSH black_brush=NULL;  // Stock Object - General purpose
HBRUSH gray_brush=NULL;   // Stock Object - General purpose
COLORREF sys_3d_face_cr;  // Used for setting background text color.

// These are for temp dlg child window functions
char TmpDlgChildClass[17] = "WinTmpChildClass";
HBITMAP hbm_chw=NULL;
BITMAP bm_chw;

// These are used with the color dialog box, for pane1/pane2 text colors
// and for system pen/brush creation.
DWORD rgbColor[17][3] = {{ 0,   0,   0  },	// BLACK
                         { 0,   0,   128},	// BLUE
                         { 0,   128, 0  },	// GREEN
                         { 0,   128, 128},	// CYAN
                         { 255, 0,   0  },	// RED
                         { 64,  0,   128},	// MAGENTA
                         { 128, 128, 64 },	// BROWN
                         { 192, 192, 192},	// LIGHTGRAY
                         { 138, 138, 138},	// DARKGRAY
                         { 0,   0,   255},	// LIGHTBLUE
                         { 0,   255, 0  },	// LIGHTGREEN
                         { 0,   255, 255},	// LIGHTCYAN
                         { 255, 64,  64 },	// LIGHTRED
                         { 255, 0,   255},	// LIGHTMAGENTA
                         { 255, 255, 0  },	// YELLOW
                         { 255, 255, 255},	// WHITE
                         { 255, 165, 0 }};	// ORANGE


HPEN SysPEN[16]; // This holds general purpose system pens


// Draw Pane1/Pane2 Title bar graphics.
// Note: The pane1/pane2 title bars are created on the main window above each pane.
void DrawTitleBarGfx(HWND hwnd)
{
	// Common Controls v6 can expose the window before WM_CREATE has finished
	// calculating the decoder font metrics.
	if (!cxChar || !pdw_font[FONT_LABELS]) return;
	DrawPaneLabels(hwnd, PANE1 | PANE2 | PANERXQUAL);
}

namespace
{
	const char* PaneColumnTitle(int field, bool monitor)
	{
		switch (field)
		{
			case MSG_CAPCODE: return Profile.monitor_acars ? "Aircraft Reg" : Profile.monitor_mobitex ? "MAN" : "Address";
			case MSG_TIME: return "Time";
			case MSG_DATE: return "Date";
			case MSG_MODE: return Profile.monitor_acars ? "Msg.No." : Profile.monitor_mobitex ? "Sender" : "Mode";
			case MSG_TYPE: return Profile.monitor_acars ? "DBI" : "Type";
			case MSG_BITRATE: return Profile.monitor_acars ? "Mode" : "Bitrate";
			case MSG_MESSAGE: return monitor ? "Monitored messages" : "Filtered messages";
			default: return "";
		}
	}

	void DrawHeaderRow(HDC context, HWND window, int top, int right, int scroll, bool monitor)
	{
		const int height = WorkspaceHeaderHeight(window);
		const int saved = SaveDC(context);
		IntersectClipRect(context, 0, top, right, top + height);
		RECT bounds = {0, top, right, top + height};
		SetDCBrushColor(context, PdwThemeHeaderColor());
		FillRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		SetDCBrushColor(context, PdwThemeBorderColor());
		bounds.top = bounds.bottom - 1;
		FillRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		const auto columns = CurrentMessageColumns();
		if (right < columns.offsets[MSG_MESSAGE] * static_cast<int>(cxChar) + PdwWindowScale(window, 160) && scroll == 0)
		{
			RECT title{PdwWindowScale(window, 12), top, right - 2, top + height - 1};
			DrawTextA(context, PaneColumnTitle(MSG_MESSAGE, monitor), -1, &title, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
			RestoreDC(context, saved);
			return;
		}
		int left = scroll;
		for (int index = 0; index < 7 && left < right; ++index)
		{
			const int field = columns.fields[index];
			if (field < MSG_CAPCODE || field > MSG_MESSAGE) break;
			const int edge = field == MSG_MESSAGE ? right : left + (columns.widths[field] + (index ? 0 : 1)) * static_cast<int>(cxChar);
			RECT cell = {left + 2, top, edge - 2, top + height - 1};
			if (field == MSG_MESSAGE) cell.left += PdwWindowScale(window, 8);
			DrawTextA(context, PaneColumnTitle(field, monitor), -1, &cell, DT_SINGLELINE | DT_VCENTER |
				DT_END_ELLIPSIS | DT_NOPREFIX | (field == MSG_MESSAGE ? DT_LEFT : DT_CENTER));
			RECT divider = {edge - 1, top + height / 4, edge, top + 3 * height / 4};
			FillRect(context, &divider, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			left = edge;
		}
		RestoreDC(context, saved);
	}
}

void DrawPaneLabels(HWND hwnd, int pane)
{
	if (WorkspaceCovered() || !cyChar) return;
	RECT client{};
	if (!GetClientRect(hwnd, &client)) return;
	HDC context = GetDC(hwnd);
	if (!context) return;
	const int saved = SaveDC(context);
	SelectObject(context, PdwThemeUiFontForWindow(hwnd));
	SetBkMode(context, TRANSPARENT);
	SetTextColor(context, PdwThemeTextColor());
	const int height = WorkspaceHeaderHeight(hwnd);
	const int meter = client.right - PdwWindowScale(hwnd, 88);
	if ((pane & PANE1) && pane1Height) DrawHeaderRow(context, hwnd, pane1Pos - height, meter, PL1_SCount, true);
	if ((pane & PANE2) && pane2Height) DrawHeaderRow(context, hwnd, pane2Pos - height, pane1Height ? client.right : meter, PL2_SCount, false);
	if (pane & PANERXQUAL)
	{
		const int bottom = pane1Height ? pane1Pos : pane2Pos;
		RECT badge = {meter, bottom - height, client.right, bottom};
		char label[32] = "RX  --";
		const double quality = ReadDecodeQuality();
		if (quality > 0) snprintf(label, sizeof(label), "RX %.1f%%", quality);
		SetDCBrushColor(context, PdwThemeSurfaceColor());
		FillRect(context, &badge, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		DrawTextA(context, label, -1, &badge, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
	}
	RestoreDC(context, saved);
	ReleaseDC(hwnd, context);
}


// Get general purpose logfonts
bool GetLogFONTS(void)
{
	bool bOK=true;
	LOGFONT logfont;
/*	
	memset(&logfont, 0, sizeof(LOGFONT));

	logfont.lfHeight			= -11;
	logfont.lfWidth				= 0;
	logfont.lfEscapement		= 0;
	logfont.lfOrientation		= 0;
	logfont.lfWeight			= FW_NORMAL;
	logfont.lfItalic			= 0;
	logfont.lfUnderline			= 0;
	logfont.lfStrikeOut			= 0;
	logfont.lfCharSet			= OEM_CHARSET;
	logfont.lfOutPrecision		= OUT_STROKE_PRECIS;
	logfont.lfClipPrecision		= CLIP_DEFAULT_PRECIS;
	logfont.lfQuality			= DEFAULT_QUALITY;
	logfont.lfPitchAndFamily	= FIXED_PITCH | FF_MODERN;
*/
	for (int i=0; i<FONT_COUNT; i++)
	{
		memset(&logfont, 0, sizeof(LOGFONT));

		switch (i)
		{
			case FONT_LABELS:

			lstrcpy(logfont.lfFaceName, "Segoe UI Variable Text");
			logfont.lfHeight = -13;
			logfont.lfWeight = FW_NORMAL;
			logfont.lfQuality = CLEARTYPE_QUALITY;
			
			break;

			case FONT_RXQUAL:

			lstrcpy(logfont.lfFaceName, "Segoe UI Variable Text");
			logfont.lfHeight = -13;
			logfont.lfWeight = FW_SEMIBOLD;
			logfont.lfQuality = CLEARTYPE_QUALITY;

			break;

/*			case FONT_COURIERNEW:
					lstrcpy(logfont.lfFaceName, "Courier New");
			break;

			default:
			case FONT_TIMESNEWROMAN:
					lstrcpy(logfont.lfFaceName, "Times New Roman");
					logfont.lfHeight = -13;
			break;

			case FONT_ARIAL:
					lstrcpy(logfont.lfFaceName, "Arial");
					logfont.lfHeight = -12;
			break;
*/
		}
		if (!(pdw_font[i] = CreateFontIndirect(&logfont))) bOK=false;
	}
	return(bOK);
}

// Free font objects allocated by above
void FreeLogFONTS(void)
{
	for (int i=0; i<FONT_COUNT;i++) if (pdw_font[i]) DeleteObject(pdw_font[i]);
}


// Setup a box font
bool SetBoxFONT(void)
{
	boxfontInfo.lfHeight		= -11;
	boxfontInfo.lfWidth			= 0;
	boxfontInfo.lfEscapement	= 0;
	boxfontInfo.lfOrientation	= 0;
	boxfontInfo.lfWeight		= FW_NORMAL;
	boxfontInfo.lfItalic		= 0;
	boxfontInfo.lfUnderline		= 0;
	boxfontInfo.lfStrikeOut		= 0;
	boxfontInfo.lfCharSet		= OEM_CHARSET;
	boxfontInfo.lfOutPrecision	= OUT_STROKE_PRECIS;
	boxfontInfo.lfClipPrecision	= CLIP_DEFAULT_PRECIS;
	boxfontInfo.lfQuality		= DEFAULT_QUALITY;
	boxfontInfo.lfPitchAndFamily= FIXED_PITCH | FF_MODERN;
	lstrcpy(boxfontInfo.lfFaceName, "Courier New");

	if (!(hboxfont = CreateFontIndirect(&boxfontInfo))) return(false);

	return(true);
}


// General purpse drawing and painting objects
// These use standard system colours
bool GetSysObjects(HWND hwnd)
{
	HDC hdc;
	bool bOK=true;
	LOGBRUSH log_brush;
 
	// General purpose system pens
	hdc = GetDC(hwnd);

	for (int i=0; i<16; i++)
	{
		if (!(SysPEN[i] = CreatePen(PS_SOLID,0,
			  GetNearestColor(hdc, RGB(rgbColor[i][0],
			  rgbColor[i][1],rgbColor[i][2])))))
		{
			bOK=false;
		}
	}

	ReleaseDC(hwnd, hdc);

	if(!bOK) return(false); // Got all pens?

	// Get system brush for drawing 3D surfaces.
	sys_3d_face_cr = (COLORREF)GetSysColor(COLOR_3DFACE);
	log_brush.lbStyle = BS_SOLID;
	log_brush.lbColor = (COLORREF)sys_3d_face_cr;
	log_brush.lbHatch = 0;    
    
	if (!(lgray_brush = (HBRUSH) CreateBrushIndirect(&log_brush))) return(false);

	// Windows stockobjects
	if (!(gray_brush = (HBRUSH) GetStockObject(GRAY_BRUSH))) return(false);
	if (!(black_brush = (HBRUSH) GetStockObject(BLACK_BRUSH))) return(false);
	if (!(null_pen = (HPEN) GetStockObject(NULL_PEN))) return(false);

	hbm_exclam = LoadBitmap(ghInstance,MAKEINTRESOURCE((WORD)IDS_EXCLAM));
	if (hbm_exclam) GetObject(hbm_exclam, sizeof(bme), &bme);

	return(true);
}


void FreeSysObjects(void)	// Free objects allocated by GetSysObjects.
{
	// Free general purpose system pens
	for(int i=0; i<16; i++)
	{
		if (SysPEN[i])
		{
			DeleteObject(SysPEN[i]);
			SysPEN[i] = NULL;
		}
	}
	if (lgray_brush)
	{
		DeleteObject(lgray_brush);
		lgray_brush = NULL;
	}
	if (hbm_exclam)
	{
		DeleteObject(hbm_exclam);
		hbm_exclam = NULL;
	}
	gray_brush = NULL;
	null_pen = NULL;
	black_brush = NULL;
}

bool Get_Drawing_Objects(void)	// Get pain1/pain2/font drawing objects.
{
	// These 3 are used by main program for background color etc.
	if(!(hbr = CreateSolidBrush(Profile.color_background)))		return(false);
	if(!(hboxbr = CreateSolidBrush(Profile.color_background)))  return(false);
	if(!(SetBoxFONT())) return(false);

	return(true);
}

void Free_Drawing_Objects(void)	// Free drawing objects allocated by Get_Drawing_Objects()
{
	// Free main win/pain1/pain2 related stuff
	if(hbr)		DeleteObject(hbr);
	if(hboxbr)	DeleteObject(hboxbr);
	if(hfont)	DeleteObject(hfont);
	if(hboxfont)DeleteObject(hboxfont);
}

void SetAPEN(HDC hdc, int fpen, int bpen)	// This simplifies pen color selection
{
	SetTextColor(hdc,GetNearestColor(hdc, RGB(rgbColor[fpen][0],
					 rgbColor[fpen][1],rgbColor[fpen][2])));
	SetBkColor(hdc,GetNearestColor(hdc, RGB(rgbColor[bpen][0],
					 rgbColor[bpen][1],rgbColor[bpen][2])));
}

// This simplifies pen color selection.
// This always uses the default 3Dface system color(gray-default) for the background pen color.
void SetAPEN_SYS(HDC hdc, int fpen)
{
	COLORREF text = fpen == BLACK ? PdwThemeTextColor() :
		RGB(rgbColor[fpen][0], rgbColor[fpen][1], rgbColor[fpen][2]);
	SetTextColor(hdc, GetNearestColor(hdc, text));
	SetBkColor(hdc, GetNearestColor(hdc, PdwThemeHeaderColor()));
	SetBkMode(hdc, TRANSPARENT);
}


// Draw unfilled-inverted 3D style box inside hwnd.
// x,y are upper left corner of box.
// w,h are width/height of box. Min for these is 6 pixels.
// Fill color is light gray.
void Draw3D_Box_INV(HDC hdc,int x, int y, int w, int h)
{
	// Draw line to go round box
	SelectObject(hdc,SysPEN[BLACK]);
	MoveToEx(hdc, x,(y+h),NULL);
	LineTo(hdc,x,y);              // left line
	LineTo(hdc,(x+w),y);          // top line

	SelectObject(hdc,SysPEN[WHITE]);
	LineTo(hdc,(x+w),(y+h));        // right line
	LineTo(hdc,x-1,(y+h));          // bottom line1
}


// Tmp child window for displaying bitmap in dialog box..
// Image to display is indicated by rc_index.
// x,y = window position inside dialog box.
// Window size is size of bitmap.
HWND TmpDlgChildWin(HWND phwnd, HINSTANCE hInstance, int rc_index, int x, int y)
{
	HWND hwnd=NULL;
	WNDCLASS wndclass;
	static int registered_class = 0;
 
	// Get bitmap resource.
	if (hbm_chw = LoadBitmap(hInstance, MAKEINTRESOURCE((WORD)rc_index)))
	{
		if(!(GetObject(hbm_chw, sizeof(bm_chw), &bm_chw)))
		{
			DeleteObject(hbm_chw);
			return(NULL);
		}
	}
 
	if(!registered_class)
	{  
		wndclass.style			= 0;
		wndclass.lpfnWndProc	= TmpDlgChildWinProc;
		wndclass.cbClsExtra		= 0;
		wndclass.cbWndExtra		= sizeof(LONG);
		wndclass.hInstance		= hInstance;
		wndclass.hIcon			= NULL;
		wndclass.hCursor		= LoadCursor(NULL, IDC_ARROW);
		wndclass.hbrBackground	= (HBRUSH) GetStockObject(BLACK_BRUSH); //(LTGRAY_BRUSH);
		wndclass.lpszMenuName	= NULL;
		wndclass.lpszClassName	= TmpDlgChildClass;

		if (!RegisterClass(&wndclass)) return (NULL);
		registered_class = 1;
	}
 
	hwnd = CreateWindow(TmpDlgChildClass, NULL,
						WS_CHILD | WS_VISIBLE,
						x,y,bm_chw.bmWidth,bm_chw.bmHeight,
						phwnd, NULL,hInstance, 0);
	return(hwnd);
}

// Procedure for tmp child window.
LRESULT CALLBACK TmpDlgChildWinProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	PAINTSTRUCT ps;
	HDC hdc;
	HDC hdc_mem=NULL;

	switch (message)
	{
		case WM_PAINT:
		hdc = BeginPaint(hwnd,&ps);
		if (hdc)
		{
			Draw3D_Box_INV(hdc,0,0, bm_chw.bmWidth+1,bm_chw.bmHeight+1);
			if(hbm_chw)
			{
				// draw bitmap
				if ((hdc_mem = CreateCompatibleDC(hdc)) != NULL)
				{
					HGDIOBJ oldBmp = SelectObject(hdc_mem, hbm_chw);
					BitBlt(hdc, 0, 0, bm_chw.bmWidth,
					bm_chw.bmHeight, hdc_mem, 0, 0, SRCPAINT);
					if (oldBmp) SelectObject(hdc_mem, oldBmp);
					DeleteDC(hdc_mem);
				}
			}
		}
		EndPaint(hwnd,&ps);
		break;

		case WM_CREATE:
		break;

		case WM_CLOSE:
		DestroyWindow(hwnd);
		break;

		case WM_DESTROY:
		if(hbm_chw != NULL)
		{      // Delete bitmap.
			DeleteObject(hbm_chw);
			hbm_chw = NULL;
		}
		break;

		default:                   /* for messages that we don't deal with */

		return DefWindowProc(hwnd, message, wParam, lParam);
	}
	return 0L;
}
