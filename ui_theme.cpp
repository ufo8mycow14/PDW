#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <vssym32.h>

#include <algorithm>
#include <map>

#include "headers\resource.h"
#include "headers\pdw.h"
#include "headers\initapp.h"
#include "headers\menu.h"
#include "headers\settings_center.h"
#include "headers\toolbar.h"
#include "headers\ui_theme.h"
#include "headers\sigind.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

namespace
{
	bool g_initialized = false;
	bool g_bufferedPaint = false;
	bool g_dark = false;
	bool g_highContrast = false;
	HBRUSH g_backgroundBrush = NULL;
	HBRUSH g_surfaceBrush = NULL;
	HBRUSH g_headerBrush = NULL;
	HFONT g_uiFont = NULL;
	HFONT g_uiSemiboldFont = NULL;
	HHOOK g_dialogHook = NULL;
	unsigned int g_dialogDepth = 0;
	std::map<UINT, HFONT> g_scaledFonts;

	COLORREF g_background = RGB(243, 243, 243);
	COLORREF g_surface = RGB(255, 255, 255);
	COLORREF g_header = RGB(249, 249, 249);
	COLORREF g_text = RGB(32, 32, 32);
	COLORREF g_muted = RGB(92, 92, 92);
	COLORREF g_border = RGB(209, 209, 209);
	COLORREF g_accent = RGB(0, 103, 192);
	const char* kTopMenuLabels[] = { "&File", "&Monitor", "Fi&lters", "&Outputs", "&View", "&Help" };

	enum PreferredAppMode
	{
		PreferredAppModeDefault = 0,
		PreferredAppModeAllowDark = 1,
		PreferredAppModeForceDark = 2,
		PreferredAppModeForceLight = 3
	};
	typedef PreferredAppMode (WINAPI* SetPreferredAppModeProc)(PreferredAppMode mode);
	typedef void (WINAPI* FlushMenuThemesProc)(void);
	typedef BOOL (WINAPI* AllowDarkModeForWindowProc)(HWND window, BOOL allow);

	LRESULT CALLBACK GroupBoxThemeSubclass(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam,
		UINT_PTR subclassId, DWORD_PTR);

	bool ReadHighContrast()
	{
		HIGHCONTRAST highContrast;
		ZeroMemory(&highContrast, sizeof(highContrast));
		highContrast.cbSize = sizeof(highContrast);
		return SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(highContrast), &highContrast, 0) &&
			(highContrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
	}

	bool ReadSystemDarkMode()
	{
		HKEY key = NULL;
		DWORD appsUseLightTheme = 1;
		DWORD valueSize = sizeof(appsUseLightTheme);
		DWORD valueType = 0;
		if (RegOpenKeyEx(HKEY_CURRENT_USER,
			"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
			0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS)
		{
			RegQueryValueEx(key, "AppsUseLightTheme", NULL, &valueType,
				reinterpret_cast<LPBYTE>(&appsUseLightTheme), &valueSize);
			RegCloseKey(key);
		}
		return appsUseLightTheme == 0;
	}

	void RefreshNativeAppTheme()
	{
		// Windows 10 1903+ exposes these uxtheme entry points by ordinal. Calling
		// them dynamically keeps older systems safe while allowing native menu
		// bars and popup menus to match the selected Windows application theme.
		HMODULE themeModule = GetModuleHandleW(L"uxtheme.dll");
		if (!themeModule) themeModule = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
		if (!themeModule) return;
		SetPreferredAppModeProc setMode = reinterpret_cast<SetPreferredAppModeProc>(
			GetProcAddress(themeModule, MAKEINTRESOURCEA(135)));
		FlushMenuThemesProc flushMenus = reinterpret_cast<FlushMenuThemesProc>(
			GetProcAddress(themeModule, MAKEINTRESOURCEA(136)));
		if (setMode)
			setMode(g_highContrast ? PreferredAppModeDefault :
				(g_dark ? PreferredAppModeForceDark : PreferredAppModeForceLight));
		if (flushMenus) flushMenus();
	}

	void DeleteThemeObjects()
	{
		if (g_backgroundBrush) DeleteObject(g_backgroundBrush);
		if (g_surfaceBrush) DeleteObject(g_surfaceBrush);
		if (g_headerBrush) DeleteObject(g_headerBrush);
		if (g_uiFont) DeleteObject(g_uiFont);
		if (g_uiSemiboldFont) DeleteObject(g_uiSemiboldFont);
		g_backgroundBrush = NULL;
		g_surfaceBrush = NULL;
		g_headerBrush = NULL;
		g_uiFont = NULL;
		g_uiSemiboldFont = NULL;
	}

	void RefreshPalette()
	{
		g_highContrast = ReadHighContrast();
		g_dark = Profile.uiTheme == PDW_THEME_DARK ||
			(Profile.uiTheme == PDW_THEME_SYSTEM && ReadSystemDarkMode());

		if (g_highContrast)
		{
			g_background = GetSysColor(COLOR_WINDOW);
			g_surface = GetSysColor(COLOR_WINDOW);
			g_header = GetSysColor(COLOR_BTNFACE);
			g_text = GetSysColor(COLOR_WINDOWTEXT);
			g_muted = GetSysColor(COLOR_GRAYTEXT);
			g_border = GetSysColor(COLOR_WINDOWFRAME);
			g_accent = GetSysColor(COLOR_HIGHLIGHT);
			g_dark = false;
		}
		else if (g_dark)
		{
			// Keep the approved Windows 11 dark palette from the UI mock-up.
			// Legacy controls are softened separately so these colours remain
			// visually consistent without the old white frames and inputs.
			g_background = RGB(32, 32, 32);   // #202020
			g_surface = RGB(43, 43, 43);      // #2b2b2b
			g_header = RGB(40, 40, 40);       // #282828
			g_text = RGB(242, 242, 242);      // #f2f2f2
			g_muted = RGB(194, 194, 194);
			g_border = RGB(126, 126, 126);
			g_accent = RGB(96, 205, 255);     // #60cdff
		}
		else
		{
			g_background = RGB(243, 243, 243);
			g_surface = RGB(255, 255, 255);
			g_header = RGB(250, 250, 250);
			g_text = RGB(27, 27, 27);
			g_muted = RGB(76, 76, 76);
			g_border = RGB(136, 136, 136);
			g_accent = RGB(0, 76, 142);
		}
		RefreshNativeAppTheme();

		DeleteThemeObjects();
		g_backgroundBrush = CreateSolidBrush(g_background);
		g_surfaceBrush = CreateSolidBrush(g_surface);
		g_headerBrush = CreateSolidBrush(g_header);
		g_uiFont = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
			DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");
		g_uiSemiboldFont = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
			DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");
	}

	LRESULT CALLBACK HeaderProc(HWND header, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		if (message == WM_NCDESTROY) RemoveWindowSubclass(header, HeaderProc, id);
		if (g_highContrast || (message != WM_PAINT && message != WM_PRINTCLIENT))
			return DefSubclassProc(header, message, param, data);
		PAINTSTRUCT paint = {};
		HDC context = message == WM_PAINT ? BeginPaint(header, &paint) : reinterpret_cast<HDC>(param);
		const int saved = SaveDC(context);
		RECT bounds = {};
		GetClientRect(header, &bounds);
		FillRect(context, &bounds, g_headerBrush);
		SelectObject(context, reinterpret_cast<HFONT>(SendMessage(header, WM_GETFONT, 0, 0)));
		SetBkMode(context, TRANSPARENT);
		SetTextColor(context, g_text);
		SetDCBrushColor(context, g_border);
		const int padding = PdwWindowScale(header, 6);
		for (int index = 0; index < Header_GetItemCount(header); ++index)
		{
			RECT cell = {};
			wchar_t label[160] = {};
			HDITEMW column = {};
			column.mask = HDI_TEXT | HDI_FORMAT;
			column.pszText = label;
			column.cchTextMax = static_cast<int>(_countof(label));
			if (!Header_GetItemRect(header, index, &cell) || cell.right <= cell.left ||
				!SendMessageW(header, HDM_GETITEMW, index, reinterpret_cast<LPARAM>(&column))) continue;
			RECT line = { cell.right - 1, cell.top + 3, cell.right, cell.bottom - 3 };
			FillRect(context, &line, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			InflateRect(&cell, -padding, 0);
			const UINT align = (column.fmt & HDF_RIGHT) ? DT_RIGHT : (column.fmt & HDF_CENTER) ? DT_CENTER : DT_LEFT;
			DrawTextW(context, label, -1, &cell, align | DT_NOPREFIX | DT_END_ELLIPSIS | DT_VCENTER | DT_SINGLELINE);
		}
		bounds.top = bounds.bottom - 1;
		FillRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		RestoreDC(context, saved);
		if (message == WM_PAINT) EndPaint(header, &paint);
		return 0;
	}

	LRESULT CALLBACK FieldProc(HWND control, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		if (message == WM_NCDESTROY) RemoveWindowSubclass(control, FieldProc, id);
		const LRESULT result = DefSubclassProc(control, message, param, data);
		if (g_highContrast) return result;
		if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_ENABLE)
			RedrawWindow(control, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
		if (message != WM_NCPAINT && (message != WM_PRINT || !(data & PRF_NONCLIENT))) return result;
		HDC context = message == WM_PRINT ? reinterpret_cast<HDC>(param) : GetWindowDC(control);
		if (!context) return result;
		RECT frame = {};
		GetWindowRect(control, &frame);
		OffsetRect(&frame, -frame.left, -frame.top);
		const bool focused = GetFocus() == control;
		const COLORREF previous = SetDCBrushColor(context, focused ? g_accent : g_border);
		HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
		FrameRect(context, &frame, brush);
		if (GetWindowLong(control, GWL_EXSTYLE) & WS_EX_CLIENTEDGE)
		{
			InflateRect(&frame, -1, -1);
			if (!focused) SetDCBrushColor(context, IsWindowEnabled(control) ? g_surface : g_background);
			FrameRect(context, &frame, brush);
		}
		SetDCBrushColor(context, previous);
		if (message != WM_PRINT) ReleaseDC(control, context);
		return result;
	}

	LRESULT CALLBACK RadioProc(HWND button, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		if (message == WM_NCDESTROY) RemoveWindowSubclass(button, RadioProc, id);
		if (g_highContrast || (message != WM_PAINT && message != WM_PRINTCLIENT))
			return DefSubclassProc(button, message, param, data);
		PAINTSTRUCT paint = {};
		HDC context = message == WM_PAINT ? BeginPaint(button, &paint) : reinterpret_cast<HDC>(param);
		const int saved = SaveDC(context);
		DefSubclassProc(button, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(context), PRF_CLIENT);
		RECT text = {};
		GetClientRect(button, &text);
		SIZE mark = { PdwWindowScale(button, 13), PdwWindowScale(button, 13) };
		if (HTHEME theme = GetWindowTheme(button))
			GetThemePartSize(theme, context, BP_RADIOBUTTON, RBS_UNCHECKEDNORMAL, nullptr, TS_TRUE, &mark);
		text.left += mark.cx + PdwWindowScale(button, 1);
		FillRect(context, &text, g_backgroundBrush);
		text.left += PdwWindowScale(button, 3);
		wchar_t label[256] = {};
		GetWindowTextW(button, label, static_cast<int>(_countof(label)));
		SelectObject(context, reinterpret_cast<HFONT>(SendMessage(button, WM_GETFONT, 0, 0)));
		SetBkMode(context, TRANSPARENT);
		SetTextColor(context, IsWindowEnabled(button) ? g_text : g_muted);
		UINT flags = DT_SINGLELINE | DT_VCENTER;
		if (SendMessage(button, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) flags |= DT_HIDEPREFIX;
		DrawTextW(context, label, -1, &text, flags);
		if (GetFocus() == button) DrawFocusRect(context, &text);
		if (saved) RestoreDC(context, saved);
		if (message == WM_PAINT) EndPaint(button, &paint);
		return 0;
	}

	bool DrawDialogButton(const NMCUSTOMDRAW& draw)
	{
		if (g_highContrast || draw.dwDrawStage != CDDS_PREPAINT) return false;
		HWND button = draw.hdr.hwndFrom;
		char type[16] = {};
		GetClassNameA(button, type, sizeof(type));
		if (_stricmp(type, "Button")) return false;
		const LONG style = GetWindowLong(button, GWL_STYLE);
		if ((style & BS_TYPEMASK) > BS_DEFPUSHBUTTON || (style & (BS_BITMAP | BS_ICON | BS_MULTILINE))) return false;
		const bool enabled = IsWindowEnabled(button) != FALSE;
		const bool pressed = (draw.uItemState & CDIS_SELECTED) != 0;
		const bool focus = GetFocus() == button;
		const bool accent = enabled && (pressed || focus || (style & BS_DEFPUSHBUTTON) || (draw.uItemState & CDIS_HOT));
		const int saved = SaveDC(draw.hdc);
		HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
		SetDCBrushColor(draw.hdc, pressed ? g_accent : enabled ? g_surface : g_background);
		FillRect(draw.hdc, &draw.rc, brush);
		SetDCBrushColor(draw.hdc, accent ? g_accent : g_border);
		FrameRect(draw.hdc, &draw.rc, brush);
		SelectObject(draw.hdc, reinterpret_cast<HFONT>(SendMessage(button, WM_GETFONT, 0, 0)));
		SetBkMode(draw.hdc, TRANSPARENT);
		SetTextColor(draw.hdc, pressed ? (g_dark ? RGB(0,0,0) : RGB(255,255,255)) : enabled ? g_text : g_muted);
		wchar_t label[256] = {};
		GetWindowTextW(button, label, static_cast<int>(_countof(label)));
		RECT text = draw.rc;
		UINT flags = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
		if (SendMessage(button, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) flags |= DT_HIDEPREFIX;
		DrawTextW(draw.hdc, label, -1, &text, flags);
		if (focus)
		{
			InflateRect(&text, -3, -3);
			DrawFocusRect(draw.hdc, &text);
		}
		RestoreDC(draw.hdc, saved);
		return true;
	}

	BOOL CALLBACK ApplyChildTheme(HWND hWnd, LPARAM)
	{
		char className[32] = { 0 };
		GetClassNameA(hWnd, className, sizeof(className));
		if (_stricmp(className, "Button") == 0 &&
			(GetWindowLong(hWnd, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX)
		{
			// Classic group boxes use an almost-white etched frame in dark mode.
			// Paint a quieter one-pixel frame while preserving Windows' native
			// high-contrast rendering when that accessibility mode is active.
			if (g_highContrast)
			{
				RemoveWindowSubclass(hWnd, GroupBoxThemeSubclass, 0x50444742);
				SetWindowTheme(hWnd, L"Explorer", NULL);
			}
			else
			{
				SetWindowTheme(hWnd, L"", L"");
				SetWindowSubclass(hWnd, GroupBoxThemeSubclass, 0x50444742, 0);
			}
		}
		else
		{
			const bool inputControl = (_stricmp(className, "Edit") == 0 && !(GetWindowLong(hWnd, GWL_STYLE) & ES_MULTILINE)) ||
				_stricmp(className, "ComboBox") == 0;
			const wchar_t* theme = g_dark && !g_highContrast ?
				(inputControl ? L"DarkMode_CFD" : L"DarkMode_Explorer") : L"Explorer";
			SetWindowTheme(hWnd, theme, NULL);
			const LONG buttonType = GetWindowLong(hWnd, GWL_STYLE) & BS_TYPEMASK;
			if (!_stricmp(className, "Button") && (buttonType == BS_RADIOBUTTON || buttonType == BS_AUTORADIOBUTTON))
				SetWindowSubclass(hWnd, RadioProc, 1, 0);
			if (_stricmp(className, WC_LISTVIEWA) == 0)
			{
				HWND header = ListView_GetHeader(hWnd);
				if (header) SetWindowSubclass(header, HeaderProc, 1, 0);
				if (!g_highContrast) ListView_SetExtendedListViewStyleEx(hWnd, LVS_EX_GRIDLINES, 0);
				ListView_SetBkColor(hWnd, g_surface);
				ListView_SetTextBkColor(hWnd, g_surface);
				ListView_SetTextColor(hWnd, g_text);
			}
			const int id = GetDlgCtrlID(hWnd);
			if (_stricmp(className, WC_TABCONTROLA) == 0 && id == IDC_OUTPUT_TAB)
				PdwStyleTabStrip(hWnd);
			if ((GetWindowLong(hWnd, GWL_STYLE) & WS_BORDER) || (GetWindowLong(hWnd, GWL_EXSTYLE) & WS_EX_CLIENTEDGE))
				SetWindowSubclass(hWnd, FieldProc, 1, 0);
		}
		return TRUE;
	}

	void DrawGroupBox(HWND hWnd, HDC hdc)
	{
		RECT bounds;
		GetClientRect(hWnd, &bounds);
		if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;

		wchar_t title[256] = { 0 };
		GetWindowTextW(hWnd, title, static_cast<int>(_countof(title)));
		HFONT font = reinterpret_cast<HFONT>(SendMessage(hWnd, WM_GETFONT, 0, 0));
		if (!font) font = g_uiFont;
		HGDIOBJ oldFont = font ? SelectObject(hdc, font) : NULL;

		SIZE titleSize = { 0, 0 };
		const int titleLength = lstrlenW(title);
		if (titleLength) GetTextExtentPoint32W(hdc, title, titleLength, &titleSize);
		const int lineY = (std::max)(4, static_cast<int>(titleSize.cy / 2));
		const int titleLeft = PdwWindowScale(hWnd, 9);
		const int titleRight = titleLeft + titleSize.cx;

		HPEN borderPen = CreatePen(PS_SOLID, 1, g_border);
		HGDIOBJ oldPen = SelectObject(hdc, borderPen);
		MoveToEx(hdc, bounds.left, lineY, NULL);
		LineTo(hdc, titleLength ? titleLeft - 3 : bounds.right - 1, lineY);
		if (titleLength)
		{
			MoveToEx(hdc, titleRight + 3, lineY, NULL);
			LineTo(hdc, bounds.right - 1, lineY);
		}
		LineTo(hdc, bounds.right - 1, bounds.bottom - 1);
		LineTo(hdc, bounds.left, bounds.bottom - 1);
		LineTo(hdc, bounds.left, lineY);
		SelectObject(hdc, oldPen);
		DeleteObject(borderPen);

		if (titleLength)
		{
			RECT titleBackground = { titleLeft - 2, 0, titleRight + 2, titleSize.cy + 1 };
			FillRect(hdc, &titleBackground, g_backgroundBrush);
			SetBkMode(hdc, TRANSPARENT);
			SetTextColor(hdc, IsWindowEnabled(hWnd) ? g_text : g_muted);
			TextOutW(hdc, titleLeft, 0, title, titleLength);
		}

		if (oldFont) SelectObject(hdc, oldFont);
	}

	LRESULT CALLBACK GroupBoxThemeSubclass(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam,
		UINT_PTR subclassId, DWORD_PTR)
	{
		switch (message)
		{
			case WM_ERASEBKGND:
				return TRUE;

			case WM_PAINT:
			{
				PAINTSTRUCT paint;
				HDC hdc = BeginPaint(hWnd, &paint);
				DrawGroupBox(hWnd, hdc);
				EndPaint(hWnd, &paint);
				return 0;
			}

			case WM_PRINTCLIENT:
				DrawGroupBox(hWnd, reinterpret_cast<HDC>(wParam));
				return 0;

			case WM_ENABLE:
			case WM_SETTEXT:
			case WM_SETFONT:
				InvalidateRect(hWnd, NULL, TRUE);
				break;

			case WM_NCDESTROY:
				RemoveWindowSubclass(hWnd, GroupBoxThemeSubclass, subclassId);
				break;
		}
		return DefSubclassProc(hWnd, message, wParam, lParam);
	}

	LRESULT CALLBACK DialogThemeSubclass(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam,
		UINT_PTR subclassId, DWORD_PTR)
	{
		switch (message)
		{
			case WM_NOTIFY:
				if (lParam && reinterpret_cast<NMHDR*>(lParam)->code == NM_CUSTOMDRAW &&
					DrawDialogButton(*reinterpret_cast<NMCUSTOMDRAW*>(lParam))) return CDRF_SKIPDEFAULT;
				break;

			case WM_ERASEBKGND:
			{
				RECT area;
				GetClientRect(hWnd, &area);
				FillRect(reinterpret_cast<HDC>(wParam), &area, g_backgroundBrush);
				return TRUE;
			}

			case WM_CTLCOLORDLG:
				return reinterpret_cast<LRESULT>(g_backgroundBrush);

			case WM_CTLCOLORSTATIC:
			case WM_CTLCOLORBTN:
			{
				HDC hdc = reinterpret_cast<HDC>(wParam);
				HWND child = reinterpret_cast<HWND>(lParam);
				char type[16] = {};
				GetClassNameA(child, type, sizeof(type));
				if (!_stricmp(type, "Edit"))
				{
					const bool enabled = IsWindowEnabled(child) != FALSE;
					SetTextColor(hdc, enabled ? g_text : g_muted);
					SetBkColor(hdc, enabled ? g_surface : g_background);
					return reinterpret_cast<LRESULT>(enabled ? g_surfaceBrush : g_backgroundBrush);
				}
				SetTextColor(hdc, IsWindowEnabled(reinterpret_cast<HWND>(lParam)) ? g_text : g_muted);
				SetBkMode(hdc, TRANSPARENT);
				return reinterpret_cast<LRESULT>(g_backgroundBrush);
			}

			case WM_CTLCOLOREDIT:
			case WM_CTLCOLORLISTBOX:
			{
				HDC hdc = reinterpret_cast<HDC>(wParam);
				SetTextColor(hdc, IsWindowEnabled(reinterpret_cast<HWND>(lParam)) ? g_text : g_muted);
				SetBkColor(hdc, g_surface);
				return reinterpret_cast<LRESULT>(g_surfaceBrush);
			}

			case WM_NCDESTROY:
				RemoveWindowSubclass(hWnd, DialogThemeSubclass, subclassId);
				break;
		}
		return DefSubclassProc(hWnd, message, wParam, lParam);
	}

	void ApplyDialogTheme(HWND hWnd)
	{
		if (reinterpret_cast<HINSTANCE>(GetWindowLongPtr(hWnd, GWLP_HINSTANCE)) != ghInstance) return;
		PdwThemeApplyToWindow(hWnd);
		SetWindowSubclass(hWnd, DialogThemeSubclass, 0x50445754, 0);
		EnumChildWindows(hWnd, ApplyChildTheme, 0);
		InvalidateRect(hWnd, NULL, TRUE);
	}

	LRESULT CALLBACK DialogCbtHook(int code, WPARAM wParam, LPARAM lParam)
	{
		if (code == HCBT_ACTIVATE)
		{
			HWND dialog = reinterpret_cast<HWND>(wParam);
			char type[16] = {};
			GetClassNameA(dialog, type, sizeof(type));
			if (lstrcmpA(type, "#32770") == 0) ApplyDialogTheme(dialog);
		}
		return CallNextHookEx(g_dialogHook, code, wParam, lParam);
	}

	BOOL CALLBACK ApplyThreadWindow(HWND hWnd, LPARAM)
	{
		char className[32];
		className[0] = '\0';
		GetClassNameA(hWnd, className, sizeof(className));
		if (lstrcmpA(className, "#32770") == 0) ApplyDialogTheme(hWnd);
		else PdwThemeApplyToWindow(hWnd);
		return TRUE;
	}

	void PrepareMainMenu(HWND window)
	{
		HMENU menu = GetMenu(window);
		if (!menu) return;
		const int itemCount = (std::min)(GetMenuItemCount(menu),
			static_cast<int>(_countof(kTopMenuLabels)));
		for (int index = 0; index < itemCount; ++index)
		{
			MENUITEMINFOA item;
			ZeroMemory(&item, sizeof(item));
			item.cbSize = sizeof(item);
			item.fMask = MIIM_FTYPE | MIIM_DATA;
			item.fType = MFT_OWNERDRAW;
			item.dwItemData = reinterpret_cast<ULONG_PTR>(kTopMenuLabels[index]);
			SetMenuItemInfoA(menu, index, TRUE, &item);
		}
		MENUINFO info;
		ZeroMemory(&info, sizeof(info));
		info.cbSize = sizeof(info);
		info.fMask = MIM_BACKGROUND;
		info.hbrBack = g_headerBrush;
		SetMenuInfo(menu, &info);
	}

}

void PdwThemeInitialize(void)
{
	if (g_initialized) return;
	g_initialized = true;
	g_bufferedPaint = SUCCEEDED(BufferedPaintInit());
	RefreshPalette();
}

void PdwThemeShutdown(void)
{
	if (g_dialogHook) UnhookWindowsHookEx(g_dialogHook);
	g_dialogHook = NULL;
	DeleteThemeObjects();
	for (const auto& entry : g_scaledFonts) DeleteObject(entry.second);
	g_scaledFonts.clear();
	if (g_bufferedPaint) BufferedPaintUnInit();
	g_bufferedPaint = false;
	g_initialized = false;
}

void PdwThemeApplyToWindow(HWND hWnd)
{
	if (!hWnd) return;
	if (!g_initialized) PdwThemeInitialize();
	BOOL darkFrame = g_dark && !g_highContrast ? TRUE : FALSE;
	HMODULE themeModule = GetModuleHandleW(L"uxtheme.dll");
	AllowDarkModeForWindowProc allowDark = themeModule ?
		reinterpret_cast<AllowDarkModeForWindowProc>(
			GetProcAddress(themeModule, MAKEINTRESOURCEA(133))) : NULL;
	if (allowDark) allowDark(hWnd, darkFrame);
	DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkFrame, sizeof(darkFrame));
	SetWindowTheme(hWnd, darkFrame ? L"DarkMode_Explorer" : L"Explorer", NULL);
	SendMessage(hWnd, WM_THEMECHANGED, 0, 0);
}

void PdwThemeApplyToMainWindow(HWND hWnd, HWND toolbar)
{
	if (!g_initialized) PdwThemeInitialize();
	PdwThemeApplyToWindow(hWnd);
	PrepareMainMenu(hWnd);
	if (toolbar)
	{
		// PDW custom-draws this flat toolbar so its background and text can
		// transition reliably between light and dark modes on Common Controls v6.
		SetWindowTheme(toolbar, L"", L"");
		SendMessage(toolbar, CCM_SETBKCOLOR, 0, g_header);
		SendMessage(toolbar, WM_SETFONT,
			reinterpret_cast<WPARAM>(PdwThemeUiFontForWindow(hWnd)), TRUE);
		ToolbarRefreshTheme();
		TB_AutoSize(toolbar);
		InvalidateRect(toolbar, NULL, TRUE);
	}
	DrawMenuBar(hWnd);
	RedrawWindow(hWnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

LRESULT PdwThemeHandleToolbarCustomDraw(LPARAM lParam)
{
	LPNMHDR header = reinterpret_cast<LPNMHDR>(lParam);
	if (!header || header->hwndFrom != hToolbar || header->code != NM_CUSTOMDRAW) return 0;

	LPNMTBCUSTOMDRAW draw = reinterpret_cast<LPNMTBCUSTOMDRAW>(lParam);
	if (draw->nmcd.dwDrawStage == CDDS_PREPAINT)
	{
		RECT toolbarArea;
		GetClientRect(header->hwndFrom, &toolbarArea);
		HBRUSH toolbarBackground = CreateSolidBrush(g_header);
		FillRect(draw->nmcd.hdc, &toolbarArea, toolbarBackground);
		DeleteObject(toolbarBackground);
		return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
	}
	if (draw->nmcd.dwDrawStage == CDDS_POSTPAINT) return CDRF_DODEFAULT;
	if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
	{
		draw->clrText = g_text;
		draw->clrBtnFace = g_header;
		draw->clrHighlightHotTrack = g_surface;
		draw->clrTextHighlight = g_text;
		return TBCDRF_USECDCOLORS | TBCDRF_NOEDGES | TBCDRF_NOOFFSET |
			TBCDRF_NOBACKGROUND | TBCDRF_HILITEHOTTRACK;
	}
	return CDRF_DODEFAULT;
}

BOOL PdwThemeHandleMenuMeasure(LPARAM lParam)
{
	MEASUREITEMSTRUCT* measure = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
	if (!measure || measure->CtlType != ODT_MENU || !measure->itemData) return FALSE;
	const char* label = reinterpret_cast<const char*>(measure->itemData);
	bool topLevel = false;
	for (int index = 0; index < static_cast<int>(_countof(kTopMenuLabels)); ++index)
		if (label == kTopMenuLabels[index]) { topLevel = true; break; }
	if (!topLevel) return FALSE;

	HDC dc = GetDC(ghWnd);
	HGDIOBJ oldFont = SelectObject(dc, PdwThemeUiFontForWindow(ghWnd));
	RECT textBounds = { 0, 0, 0, 0 };
	DrawTextA(dc, label, -1, &textBounds, DT_CALCRECT | DT_SINGLELINE);
	const int dpi = static_cast<int>(PdwWindowDpi(ghWnd));
	if (oldFont) SelectObject(dc, oldFont);
	ReleaseDC(ghWnd, dc);
	measure->itemWidth = textBounds.right + MulDiv(20, dpi, 96);
	measure->itemHeight = (std::max)(static_cast<int>(textBounds.bottom) + MulDiv(10, dpi, 96), MulDiv(30, dpi, 96));
	return TRUE;
}

BOOL PdwThemeHandleMenuDraw(LPARAM lParam)
{
	DRAWITEMSTRUCT* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
	if (!item || item->CtlType != ODT_MENU || !item->itemData) return FALSE;
	const char* label = reinterpret_cast<const char*>(item->itemData);
	bool topLevel = false;
	for (int index = 0; index < static_cast<int>(_countof(kTopMenuLabels)); ++index)
		if (label == kTopMenuLabels[index]) { topLevel = true; break; }
	if (!topLevel) return FALSE;

	RECT bounds = item->rcItem;
	FillRect(item->hDC, &bounds, g_headerBrush);
	if (item->itemState & (ODS_SELECTED | ODS_HOTLIGHT))
	{
		RECT highlight = bounds;
		InflateRect(&highlight, -PdwWindowScale(ghWnd, 2), -PdwWindowScale(ghWnd, 3));
		HBRUSH brush = CreateSolidBrush(g_highContrast ? GetSysColor(COLOR_HIGHLIGHT) :
			g_dark ? RGB(18, 58, 75) : RGB(229, 243, 255));
		HGDIOBJ oldBrush = SelectObject(item->hDC, brush);
		HGDIOBJ oldPen = SelectObject(item->hDC, GetStockObject(NULL_PEN));
		RoundRect(item->hDC, highlight.left, highlight.top, highlight.right,
			highlight.bottom, 5, 5);
		SelectObject(item->hDC, oldPen);
		SelectObject(item->hDC, oldBrush);
		DeleteObject(brush);
	}

	SetBkMode(item->hDC, TRANSPARENT);
	SetTextColor(item->hDC,
		(item->itemState & ODS_DISABLED) ? g_muted :
		g_highContrast && (item->itemState & (ODS_SELECTED | ODS_HOTLIGHT)) ?
		GetSysColor(COLOR_HIGHLIGHTTEXT) : g_text);
	HGDIOBJ oldFont = SelectObject(item->hDC, PdwThemeUiFontForWindow(ghWnd));
	UINT format = DT_SINGLELINE | DT_CENTER | DT_VCENTER;
	if (item->itemState & ODS_NOACCEL) format |= DT_HIDEPREFIX;
	DrawTextA(item->hDC, label, -1, &bounds, format);
	if (oldFont) SelectObject(item->hDC, oldFont);
	if (item->itemState & ODS_FOCUS)
	{
		InflateRect(&bounds, -3, -3);
		DrawFocusRect(item->hDC, &bounds);
	}
	return TRUE;
}

void PdwThemeSystemSettingChanged(HWND hWnd)
{
	const bool highContrast = ReadHighContrast();
	if (Profile.uiTheme != PDW_THEME_SYSTEM && highContrast == g_highContrast) return;
	RefreshPalette();
	PdwThemeApplyToMainWindow(hWnd, hToolbar);
	EnumThreadWindows(GetCurrentThreadId(), ApplyThreadWindow, 0);
	SettingsCenterNotifyThemeChanged();
}

bool PdwThemeSetMode(int mode, HWND owner)
{
	if (mode < PDW_THEME_SYSTEM || mode > PDW_THEME_DARK) mode = PDW_THEME_SYSTEM;
	const int previousMode = Profile.uiTheme;
	Profile.uiTheme = mode;
	RefreshPalette();
	PdwThemeApplyToMainWindow(ghWnd, hToolbar);
	EnumThreadWindows(GetCurrentThreadId(), ApplyThreadWindow, 0);
	SettingsCenterNotifyThemeChanged();
	set_menu_items();
	if (!TryWriteSettings())
	{
		Profile.uiTheme = previousMode;
		RefreshPalette();
		PdwThemeApplyToMainWindow(ghWnd, hToolbar);
		EnumThreadWindows(GetCurrentThreadId(), ApplyThreadWindow, 0);
		SettingsCenterNotifyThemeChanged();
		set_menu_items();
		if (owner) InvalidateRect(owner, NULL, TRUE);
		MessageBoxA(owner ? owner : ghWnd,
			"PDW could not save the appearance setting. The previous appearance was restored. Choose a writable portable folder or correct PDW.INI permissions, then try again.",
			"PDW Appearance", MB_OK | MB_ICONERROR);
		return false;
	}
	if (owner) InvalidateRect(owner, NULL, TRUE);
	return true;
}

bool PdwThemeIsDark(void) { return g_dark; }
bool PdwThemeIsHighContrast(void) { return g_highContrast; }
COLORREF PdwThemeBackgroundColor(void) { return g_background; }
COLORREF PdwThemeSurfaceColor(void) { return g_surface; }
COLORREF PdwThemeHeaderColor(void) { return g_header; }
COLORREF PdwThemeTextColor(void) { return g_text; }
COLORREF PdwThemeMutedTextColor(void) { return g_muted; }
COLORREF PdwThemeBorderColor(void) { return g_border; }
COLORREF PdwThemeAccentColor(void) { return g_accent; }
HFONT PdwThemeUiFont(void) { return g_uiFont; }
HFONT PdwThemeUiSemiboldFont(void) { return g_uiSemiboldFont; }

UINT PdwWindowDpi(HWND window)
{
	typedef UINT (WINAPI* GetDpiForWindowProc)(HWND);
	const HMODULE user32 = GetModuleHandleW(L"user32.dll");
	const auto getDpi = user32 ? reinterpret_cast<GetDpiForWindowProc>(
		GetProcAddress(user32, "GetDpiForWindow")) : nullptr;
	UINT dpi = getDpi && window ? getDpi(window) : 0;
	if (!dpi)
	{
		HDC dc = GetDC(window);
		dpi = dc ? static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSX)) : 96;
		if (dc) ReleaseDC(window, dc);
	}
	return dpi ? dpi : 96;
}

int PdwWindowScale(HWND window, int value)
{
	return MulDiv(value, PdwWindowDpi(window), 96);
}

static HFONT ScaledUiFont(HWND window, bool metric)
{
	const UINT dpi = PdwWindowDpi(window);
	const UINT key = metric ? dpi | 0x10000U : dpi;
	auto found = g_scaledFonts.find(key);
	if (found != g_scaledFonts.end()) return found->second;
	HFONT font = CreateFontW(-MulDiv(metric ? 18 : 14, dpi, 96), 0, 0, 0, metric ? FW_SEMIBOLD : FW_NORMAL,
		FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
		CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
	if (!font) return reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
	g_scaledFonts[key] = font;
	return font;
}

HFONT PdwThemeUiFontForWindow(HWND window) { return ScaledUiFont(window, false); }
HFONT PdwThemeMetricFont(HWND window) { return ScaledUiFont(window, true); }

void PdwThemeBeginDialogHook(void)
{
	if (!g_initialized) PdwThemeInitialize();
	++g_dialogDepth;
	if (!g_dialogHook)
		g_dialogHook = SetWindowsHookEx(WH_CBT, DialogCbtHook, NULL, GetCurrentThreadId());
}

void PdwThemeEndDialogHook(void)
{
	if (g_dialogDepth && --g_dialogDepth) return;
	if (g_dialogHook) UnhookWindowsHookEx(g_dialogHook);
	g_dialogHook = NULL;
}

namespace
{
	LRESULT CALLBACK TabStripProc(HWND tabs, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		if (message == WM_NCDESTROY) RemoveWindowSubclass(tabs, TabStripProc, id);
		if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == TCM_SETCURSEL)
			InvalidateRect(tabs, nullptr, FALSE);
		if (message == WM_ERASEBKGND) return TRUE;
		if (message != WM_PAINT && message != WM_PRINTCLIENT) return DefSubclassProc(tabs, message, param, data);
		PAINTSTRUCT paint = {};
		HDC context = message == WM_PAINT ? BeginPaint(tabs, &paint) : reinterpret_cast<HDC>(param);
		const int saved = SaveDC(context);
		RECT client = {};
		GetClientRect(tabs, &client);
		FillRect(context, &client, g_backgroundBrush);
		SelectObject(context, reinterpret_cast<HFONT>(SendMessage(tabs, WM_GETFONT, 0, 0)));
		SetBkMode(context, TRANSPARENT);
		const int active = TabCtrl_GetCurSel(tabs);
		const int focused = TabCtrl_GetCurFocus(tabs);
		HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
		for (int index = 0; index < TabCtrl_GetItemCount(tabs); ++index)
		{
			RECT item = {};
			char label[96] = {};
			TCITEMA tab = {};
			tab.mask = TCIF_TEXT;
			tab.pszText = label;
			tab.cchTextMax = sizeof(label);
			if (!TabCtrl_GetItemRect(tabs, index, &item) ||
				!SendMessageA(tabs, TCM_GETITEMA, index, reinterpret_cast<LPARAM>(&tab))) continue;
			const bool activeTab = index == active;
			const COLORREF highlight = g_highContrast ? GetSysColor(COLOR_HIGHLIGHT) : g_accent;
			const COLORREF onHighlight = g_highContrast ? GetSysColor(COLOR_HIGHLIGHTTEXT) : g_dark ? RGB(0,0,0) : RGB(255,255,255);
			SetDCBrushColor(context, activeTab ? highlight : g_surface);
			FillRect(context, &item, brush);
			SetDCBrushColor(context, activeTab ? highlight : g_border);
			FrameRect(context, &item, brush);
			SetTextColor(context, activeTab ? onHighlight : g_text);
			DrawTextA(context, label, -1, &item, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			if (GetFocus() == tabs && index == focused)
			{
				InflateRect(&item, -3, -3);
				DrawFocusRect(context, &item);
			}
		}
		RestoreDC(context, saved);
		if (message == WM_PAINT) EndPaint(tabs, &paint);
		return 0;
	}

	void MoveViewport(HWND window, int axis, int position)
	{
		SCROLLINFO info = { sizeof(info), SIF_POS };
		if (!GetScrollInfo(window, axis, &info)) return;
		const int previous = info.nPos;
		info.nPos = position;
		const int change = previous - SetScrollInfo(window, axis, &info, TRUE);
		if (change) ScrollWindow(window, axis == SB_HORZ ? change : 0, axis == SB_VERT ? change : 0, nullptr, nullptr);
	}

	void RevealControl(HWND control)
	{
		HWND window = GetParent(control);
		RECT bounds = {}, area = {};
		GetClientRect(window, &area);
		GetWindowRect(control, &bounds);
		MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&bounds), 2);
		const int horizontal = bounds.left < 0 ? bounds.left : (std::max)(0L, (std::min)(bounds.left, bounds.right - area.right));
		const int vertical = bounds.top < 0 ? bounds.top : (std::max)(0L, (std::min)(bounds.top, bounds.bottom - area.bottom));
		if (horizontal) MoveViewport(window, SB_HORZ, GetScrollPos(window, SB_HORZ) + horizontal);
		if (vertical) MoveViewport(window, SB_VERT, GetScrollPos(window, SB_VERT) + vertical);
	}

	LRESULT CALLBACK RevealProc(HWND control, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		if (message == WM_SETFOCUS) RevealControl(control);
		if (message == WM_NCDESTROY) RemoveWindowSubclass(control, RevealProc, id);
		return DefSubclassProc(control, message, param, data);
	}

	LRESULT CALLBACK ScrollProc(HWND window, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		if (message == WM_NCDESTROY) RemoveWindowSubclass(window, ScrollProc, id);
		const bool wheel = message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
		if (!wheel && (data || (message != WM_HSCROLL && message != WM_VSCROLL)))
			return DefSubclassProc(window, message, param, data);
		const LONG style = GetWindowLong(window, GWL_STYLE);
		const bool horizontal = message == WM_HSCROLL || message == WM_MOUSEHWHEEL ||
			(wheel && (style & WS_HSCROLL) && (!(style & WS_VSCROLL) || (param & MK_SHIFT)));
		const int axis = horizontal ? SB_HORZ : SB_VERT;
		if (!(style & (horizontal ? WS_HSCROLL : WS_VSCROLL))) return 0;
		SCROLLINFO info = { sizeof(info), SIF_ALL };
		if (!GetScrollInfo(window, axis, &info)) return 0;
		int target = info.nPos;
		const int line = PdwWindowScale(window, 24);
		if (wheel)
		{
			UINT lines = 3;
			SystemParametersInfo(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
			const int distance = lines == WHEEL_PAGESCROLL ? static_cast<int>(info.nPage) :
				line * static_cast<int>((std::min)(lines, 100u));
			target += MulDiv(GET_WHEEL_DELTA_WPARAM(param), distance, message == WM_MOUSEHWHEEL ? WHEEL_DELTA : -WHEEL_DELTA);
		}
		else switch (LOWORD(param))
		{
			case SB_TOP: target = 0; break;
			case SB_BOTTOM: target = info.nMax; break;
			case SB_LINEUP: target -= line; break;
			case SB_LINEDOWN: target += line; break;
			case SB_PAGEUP: target -= static_cast<int>(info.nPage); break;
			case SB_PAGEDOWN: target += static_cast<int>(info.nPage); break;
			case SB_THUMBTRACK:
			case SB_THUMBPOSITION: target = info.nTrackPos; break;
		}
		MoveViewport(window, axis, target);
		return 0;
	}
}

void PdwStyleTabStrip(HWND tabs)
{
	SetWindowSubclass(tabs, TabStripProc, 1, 0);
	TabCtrl_SetPadding(tabs, PdwWindowScale(tabs, 11), PdwWindowScale(tabs, 8));
}

void PdwSetScrollExtent(HWND window, int width, int height)
{
	RECT client = {};
	GetClientRect(window, &client);
	const bool overflow = width > client.right || height > client.bottom;
	if (overflow) SetWindowSubclass(window, ScrollProc, 1, 0);
	else RemoveWindowSubclass(window, ScrollProc, 1);
	for (int axis : { SB_HORZ, SB_VERT })
	{
		SCROLLINFO info = { sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS };
		info.nMax = (axis == SB_HORZ ? width : height) - 1;
		info.nPage = static_cast<UINT>(axis == SB_HORZ ? client.right : client.bottom);
		SetScrollInfo(window, axis, &info, TRUE);
	}
	for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
	{
		if (overflow) SetWindowSubclass(child, RevealProc, 1, 0);
		else RemoveWindowSubclass(child, RevealProc, 1);
		if (overflow && child == GetFocus()) RevealControl(child);
	}
}

void PdwFitFixedDialog(HWND window, const RECT& workArea)
{
	const LONG style = GetWindowLong(window, GWL_STYLE);
	if (style & (WS_CHILD | WS_THICKFRAME | WS_HSCROLL | WS_VSCROLL)) return;
	RECT frame = {}, content = {};
	GetWindowRect(window, &frame);
	GetClientRect(window, &content);
	const int width = workArea.right - workArea.left;
	const int height = workArea.bottom - workArea.top;
	const int naturalWidth = frame.right - frame.left;
	const int naturalHeight = frame.bottom - frame.top;
	const bool vertical = naturalHeight > height;
	const bool horizontal = naturalWidth > width;
	if (!vertical && !horizontal) return;
	SetWindowPos(window, nullptr, 0, 0, (std::min)(width, naturalWidth + (vertical ? GetSystemMetrics(SM_CXVSCROLL) : 0)),
		(std::min)(height, naturalHeight + (horizontal ? GetSystemMetrics(SM_CYHSCROLL) : 0)),
		SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
	ShowScrollBar(window, SB_VERT, vertical);
	ShowScrollBar(window, SB_HORZ, horizontal);
	RECT client = {};
	GetClientRect(window, &client);
	if (content.right > client.right) ShowScrollBar(window, SB_HORZ, TRUE);
	if (content.bottom > client.bottom) ShowScrollBar(window, SB_VERT, TRUE);
	PdwSetScrollExtent(window, content.right, content.bottom);
}
