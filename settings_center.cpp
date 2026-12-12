#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

#include "headers\config_backup.h"
#include "headers\resource.h"
#include "headers\pdw.h"
#include "headers\initapp.h"
#include "headers\live_signal_meter.h"
#include "headers\settings_center.h"
#include "headers\startup.h"
#include "headers\updates.h"
#include "headers\ui_theme.h"
#include "headers\version.h"

namespace
{
	struct PageDefinition
	{
		const char* title;
		const char* subtitle;
	};

	struct SettingAction
	{
		int page;
		UINT command;
		const char* title;
		const char* description;
	};

	const PageDefinition kPages[PDW_SETTINGS_PAGE_COUNT] =
	{
		{ "General", "Startup and everyday PDW behaviour." },
		{ "Appearance", "Choose how PDW follows Windows and presents text." },
		{ "Display", "Monitor columns, scrollback and background behaviour." },
		{ "Decoder", "Protocols, message handling and decoder behaviour." },
		{ "Signal & radio", "Select, test and diagnose the live signal source." },
		{ "Filters", "Control which decoded messages are highlighted or routed." },
		{ "Data outputs", "Configure email, notifications and approved decoded-output destinations." },
		{ "Health & diagnostics", "Check decoder statistics, diagnostics and delivery health." },
#ifdef _WIN64
		{ "About me", PDW_DISPLAY_VERSION "  /  x64" }
#else
		{ "About me", PDW_DISPLAY_VERSION "  /  Win32/x86" }
#endif
	};

	const SettingAction kActions[] =
	{
		{ PDW_SETTINGS_GENERAL, IDM_GENERAL, "General behaviour", "Exit confirmation, duplicate handling and common decoder behaviour." },
		{ PDW_SETTINGS_GENERAL, IDM_LOGFILE, "Monitor logfile", "Enable or configure daily and fixed-file logging for monitored messages." },
		{ PDW_SETTINGS_GENERAL, IDM_CONFIG_BACKUP, "Backup / Restore", "Export or restore every setting, filter, frequency, username and saved credentials." },
		{ PDW_SETTINGS_APPEARANCE, IDM_COLOR, "Text and colours", "Adjust monitor colours while retaining the current theme." },
		{ PDW_SETTINGS_APPEARANCE, IDM_FONT, "Monitor font", "Choose the fixed-width font used for decoded messages." },
		{ PDW_SETTINGS_DISPLAY, IDM_MESSAGE_HISTORY, "Message history", "Browse, search, purge or export the optional bounded local SQLite message archive." },
		{ PDW_SETTINGS_DISPLAY, IDM_SCREENOPTIONS, "View and columns", "Choose the decoded fields shown in each monitor pane." },
		{ PDW_SETTINGS_DISPLAY, IDM_SCROLLBACK, "Scrollback", "Set pane sizes, scrolling speed and retained history." },
		{ PDW_SETTINGS_DISPLAY, IDM_SYSTEMTRAY, "System tray", "Control minimise-to-tray and restore behaviour." },
		{ PDW_SETTINGS_DECODER, IDM_OPTIONS, "Decoder options", "Configure POCSAG, FLEX and message-processing options." },
		{ PDW_SETTINGS_SIGNAL, IDM_SIGNAL_SOURCES, "Signal source, receiver and replay", "Choose and test local audio, serial, network or USB input; record or replay WAV/SigMF signals." },
		{ PDW_SETTINGS_SIGNAL, IDM_USB_SDR_CATALOG, "USB SDR devices and drivers", "Scan connected USB receivers, auto-detect hardware, browse worldwide HF/VHF/UHF SDRs and set up WinUSB or receiver packages." },
		{ PDW_SETTINGS_SIGNAL, IDM_MULTI_CHANNEL, "Guarded multi-channel receivers", "Run isolated companion receiver workers feeding the local message history archive." },
		{ PDW_SETTINGS_SIGNAL, IDM_INTERFACE, "Legacy input setup", "Configure WinMM audio, serial input and slicer settings." },
		{ PDW_SETTINGS_SIGNAL, IDM_VOLUME, "Windows input volume", "Open the Windows mixer for the selected input." },
		{ PDW_SETTINGS_FILTERS, IDM_FILTERS, "Capcode Directory and filters", "Add, edit and configure matching, display and filter-file behaviour in one place." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_MAIL, "Email", "Configure filtered-message email delivery." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_APPRISE, "Push and Windows notifications", "Route matching messages to Apprise or Windows notifications." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_FTP, "File transfer", "Continuously upload selected files using FTP, FTPS or SFTP." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_PUBLISHING, "Publish to web", "Maintain approved feeds, web files and HTTPS webhooks." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_DATA_OUTPUTS, "Data outputs", "Configure privacy-aware MQTT, database and Telnet destinations." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_LIVE_DASHBOARD, "Local live dashboard", "Serve a loopback-only read-only browser view of local Message History and Capcode Directory." },
		{ PDW_SETTINGS_DATA_OUTPUTS, IDM_GATEWAY_OUTBOX, "Local Gateway Outbox", "Configure the disabled-by-default append-only local gateway handoff." },
		{ PDW_SETTINGS_HEALTH, IDM_RECEPTION_DETAILS, "Reception details", "Check missing frames, recovery and pending message parts without showing message text." },
		{ PDW_SETTINGS_HEALTH, IDM_OUTPUT_HEALTH, "Delivery health", "Review destination state, failures and pending alerts." },
		{ PDW_SETTINGS_HEALTH, IDM_MONSTAT, "Decoder statistics", "Review message counts, errors and current decoder activity." },
		{ PDW_SETTINGS_HEALTH, IDM_DEBUG, "Diagnostics", "Open PDW's diagnostic information and troubleshooting view." },
		{ PDW_SETTINGS_ABOUT, IDM_KEYBOARD_SHORTCUTS, "Keyboard shortcuts", "View keyboard shortcuts for monitoring, filters, recording and Settings." },
		{ PDW_SETTINGS_ABOUT, IDM_ABOUT, "About PDW", "View the PDW version, architecture, capabilities, credits and project links." },
		{ PDW_SETTINGS_ABOUT, IDM_UPDATES, "Updates and versions", "Check GitHub, turn on daily automatic updates or choose a published release." }
	};

	constexpr const char* tabLabels[] = {
		"General", "Appearance", "Display", "Decoder", "Radio", "Filters", "Outputs", "Health", "About"
	};
	static_assert(_countof(tabLabels) == PDW_SETTINGS_PAGE_COUNT, "Every settings page needs a tab");

	HWND g_window = nullptr;
	HWND g_tabs = nullptr;
	HWND g_search = nullptr;
	HWND g_content = nullptr;
	HWND g_startup = nullptr;
	HWND g_startupStatus = nullptr;
	HWND g_theme = nullptr;
	HWND g_themeStatus = nullptr;
	HWND g_signalPreview = nullptr;
	std::vector<int> g_visibleActions;
	int g_selectedPage = PDW_SETTINGS_GENERAL;
	int g_draftTheme = PDW_THEME_SYSTEM;
	int g_appliedTheme = PDW_THEME_SYSTEM;
	BOOL g_draftStartup = FALSE;
	BOOL g_appliedStartup = FALSE;
	bool g_dirty = false;
	bool g_layingOut = false;
	bool g_rendering = false;
	int g_dpi = 96;

	int Scale(int value)
	{
		return MulDiv(value, g_dpi, 96);
	}

	void SetDirty(bool dirty)
	{
		g_dirty = dirty;
		HWND apply = GetDlgItem(g_window, IDC_SC_APPLY);
		HWND revert = GetDlgItem(g_window, IDC_SC_REVERT);
		if (!dirty && (GetFocus() == apply || GetFocus() == revert))
			SendMessage(g_window, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(g_tabs), TRUE);
		EnableWindow(apply, dirty);
		EnableWindow(revert, dirty);
		SetDlgItemTextA(g_window, IDC_SC_HINT, dirty ? "Unsaved startup or theme changes." :
			"Apply saves startup and theme. Other dialogs save separately.");
	}

	std::string Lower(const char* text)
	{
		std::string result = text ? text : "";
		std::transform(result.begin(), result.end(), result.begin(),
			[](unsigned char value) { return static_cast<char>(std::tolower(value)); });
		return result;
	}

	bool ContainsText(const SettingAction& action, const std::string& query)
	{
		return Lower(action.title).find(query) != std::string::npos ||
			Lower(action.description).find(query) != std::string::npos ||
			Lower(kPages[action.page].title).find(query) != std::string::npos;
	}

	void RefreshDraftControls()
	{
		if (g_startup)
		{
			SendMessage(g_startup, BM_SETCHECK, g_draftStartup ? BST_CHECKED : BST_UNCHECKED, 0);
			InvalidateRect(g_startup, NULL, TRUE);
			SetWindowTextA(g_startupStatus, g_draftStartup ?
				"PDW will start 5 seconds after you sign in." :
				"PDW will only start when you open it.");
		}
		if (g_theme)
		{
			SendMessage(g_theme, CB_SETCURSEL, g_draftTheme, 0);
			SetWindowTextA(g_themeStatus, g_draftTheme == PDW_THEME_SYSTEM ?
				"PDW will change automatically with Windows." :
				"PDW will keep this appearance until you change it.");
		}
	}

	bool ApplyDraft(HWND owner)
	{
		if (g_draftStartup != g_appliedStartup)
		{
			char error[384] = { 0 };
			if (!SetStartWithWindowsEnabled(g_draftStartup, error, sizeof(error)))
			{
				MessageBoxA(owner, error, "Start with Windows", MB_OK | MB_ICONERROR);
				return false;
			}
			g_appliedStartup = g_draftStartup;
		}
		if (g_draftTheme != g_appliedTheme)
		{
			if (!PdwThemeSetMode(g_draftTheme, owner))
			{
				RefreshDraftControls();
				SetDirty(g_draftStartup != g_appliedStartup ||
					g_draftTheme != g_appliedTheme);
				return false;
			}
			g_appliedTheme = g_draftTheme;
		}
		SetDirty(false);
		SettingsCenterNotifyThemeChanged();
		return true;
	}

	void RevertDraft()
	{
		g_draftStartup = g_appliedStartup;
		g_draftTheme = g_appliedTheme;
		RefreshDraftControls();
		SetDirty(false);
	}

	int WrappedHeight(HDC dc, HFONT font, const char* text, int width)
	{
		HGDIOBJ oldFont = SelectObject(dc, font);
		RECT bounds = { 0, 0, (std::max)(1, width), 0 };
		DrawTextA(dc, text, -1, &bounds, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
		SelectObject(dc, oldFont);
		return bounds.bottom;
	}

	bool ConfirmClose(HWND window)
	{
		if (!g_dirty) return true;
		const int choice = MessageBoxA(window,
			"Apply your pending Settings changes before closing?\n\n"
			"Yes applies them, No discards them, and Cancel keeps Settings open.",
			"PDW Settings", MB_YESNOCANCEL | MB_ICONQUESTION);
		if (choice == IDCANCEL) return false;
		if (choice == IDYES) return ApplyDraft(window);
		RevertDraft();
		return true;
	}

	void SelectPage(int page);
	void Layout(bool center);

	void Focus(HWND target)
	{
		if (IsWindow(target) && IsWindowEnabled(target))
			SendMessage(g_window, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(target), TRUE);
	}

	LRESULT CALLBACK KeyProc(HWND control, UINT message, WPARAM key, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		const bool modified = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
		const bool action = GetParent(control) == g_content && GetDlgCtrlID(control) >= IDC_SC_ACTION_FIRST;
		if (message == WM_GETDLGCODE && data && ((modified && (key == VK_TAB || key == 'F')) || (action && key == VK_RETURN)))
			return DLGC_WANTMESSAGE;
		if (message == WM_KEYDOWN && action && key == VK_RETURN)
		{
			if (!(data & (1L << 30))) SendMessage(control, BM_CLICK, 0, 0);
			return 0;
		}
		if (message == WM_KEYDOWN && modified && key == 'F')
		{
			Focus(g_search);
			SendMessage(g_search, EM_SETSEL, 0, -1);
			return 0;
		}
		if (message == WM_KEYDOWN && ((modified && key == VK_TAB) ||
			(control == g_tabs && (key == VK_LEFT || key == VK_RIGHT || key == VK_HOME || key == VK_END))))
		{
			const bool previous = key == VK_LEFT || (key == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000));
			const int next = (g_selectedPage + PDW_SETTINGS_PAGE_COUNT + (previous ? -1 : 1)) % PDW_SETTINGS_PAGE_COUNT;
			Focus(g_tabs);
			SelectPage(key == VK_HOME ? 0 : key == VK_END ? PDW_SETTINGS_PAGE_COUNT - 1 : next);
			return 0;
		}
		if (message == WM_KEYDOWN && GetParent(control) == g_content && control != g_theme)
		{
			const int index = GetDlgCtrlID(control) - IDC_SC_ACTION_FIRST;
			const int count = static_cast<int>(g_visibleActions.size());
			if (count && (key == VK_HOME || key == VK_END || key == VK_PRIOR || key == VK_NEXT))
			{
				RECT bounds = {};
				GetClientRect(g_content, &bounds);
				const int rows = (std::max)(1, static_cast<int>(bounds.bottom) / Scale(72));
				const int target = key == VK_HOME ? 0 : key == VK_END ? count - 1 :
					(std::max)(0, (std::min)(count - 1, index + (key == VK_PRIOR ? -rows : rows)));
				Focus(GetDlgItem(g_content, IDC_SC_ACTION_FIRST + target));
				return 0;
			}
		}
		if (message == WM_NCDESTROY) RemoveWindowSubclass(control, KeyProc, id);
		return DefSubclassProc(control, message, key, data);
	}

	HFONT SettingsFont()
	{
		return reinterpret_cast<HFONT>(SendMessage(g_window, WM_GETFONT, 0, 0));
	}

	BOOL CALLBACK PrepareControl(HWND control, LPARAM)
	{
		const int id = GetDlgCtrlID(control);
		HFONT font = id == IDC_SC_TITLE ? PdwThemeMetricFont(g_window) : SettingsFont();
		SendMessage(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
		if (GetWindowLong(control, GWL_STYLE) & WS_TABSTOP) SetWindowSubclass(control, KeyProc, 1, 0);
		return TRUE;
	}

	void DrawAction(const NMCUSTOMDRAW& item);

	LRESULT CALLBACK ContentProc(HWND body, UINT message, WPARAM param, LPARAM data, UINT_PTR id, DWORD_PTR)
	{
		switch (message)
		{
			case WM_NOTIFY:
				if (data && reinterpret_cast<NMHDR*>(data)->code == NM_CUSTOMDRAW)
				{
					const auto& draw = *reinterpret_cast<NMCUSTOMDRAW*>(data);
					if (draw.dwDrawStage != CDDS_PREPAINT || draw.hdr.idFrom < IDC_SC_ACTION_FIRST ||
						draw.hdr.idFrom >= IDC_SC_ACTION_FIRST + g_visibleActions.size()) return CDRF_DODEFAULT;
					DrawAction(draw);
					return CDRF_SKIPDEFAULT;
				}
				break;
			case WM_COMMAND:
			case WM_CTLCOLORSTATIC:
			case WM_CTLCOLORBTN:
			case WM_CTLCOLOREDIT:
			case WM_CTLCOLORLISTBOX:
				return SendMessage(GetParent(body), message, param, data);
			case WM_NCDESTROY: RemoveWindowSubclass(body, ContentProc, id); break;
		}
		return DefSubclassProc(body, message, param, data);
	}

	HWND CreateControl(int id, const char* type, const char* label, DWORD style)
	{
		HWND control = CreateWindowExA(0, type, label, WS_CHILD | WS_VISIBLE | style,
			0, 0, 0, 0, g_content, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), ghInstance, nullptr);
		if (!control) return nullptr;
		PrepareControl(control, 0);
		const wchar_t* theme = PdwThemeIsDark() && !PdwThemeIsHighContrast() ?
			(id == IDC_SC_THEME ? L"DarkMode_CFD" : L"DarkMode_Explorer") : L"Explorer";
		SetWindowTheme(control, theme, nullptr);
		return control;
	}

	bool CreateDirectControls()
	{
		if (g_selectedPage == PDW_SETTINGS_GENERAL)
		{
			g_startup = CreateControl(IDC_SC_STARTUP, "BUTTON", "Start PDW with &Windows", WS_TABSTOP | BS_AUTOCHECKBOX);
			g_startupStatus = CreateControl(IDC_SC_STARTUP_STATUS, "STATIC", "", SS_NOPREFIX);
			if (!g_startup || !g_startupStatus) return false;
		}
		else if (g_selectedPage == PDW_SETTINGS_APPEARANCE)
		{
			if (!CreateControl(IDC_SC_THEME_LABEL, "STATIC", "&Theme", SS_LEFT)) return false;
			g_theme = CreateControl(IDC_SC_THEME, "COMBOBOX", "", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL);
			if (!g_theme) return false;
			for (const char* mode : { "Follow Windows", "Light", "Dark" })
				if (SendMessageA(g_theme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(mode)) < 0) return false;
			g_themeStatus = CreateControl(IDC_SC_THEME_STATUS, "STATIC", "", SS_NOPREFIX);
			if (!g_themeStatus) return false;
		}
		else if (g_selectedPage == PDW_SETTINGS_SIGNAL)
		{
			g_signalPreview = LiveSignalMeterCreate(g_content, IDC_SC_SIGNAL_PREVIEW);
			if (g_signalPreview) PrepareControl(g_signalPreview, 0);
		}
		RefreshDraftControls();
		return true;
	}

	void RenderPage()
	{
		if (g_rendering) return;
		g_rendering = true;
		if (IsChild(g_content, GetFocus())) Focus(g_tabs);
		while (HWND child = GetWindow(g_content, GW_CHILD))
		{
			if (!DestroyWindow(child))
			{
				g_rendering = false;
				EndDialog(g_window, IDCANCEL);
				return;
			}
		}
		g_startup = g_startupStatus = g_theme = g_themeStatus = g_signalPreview = nullptr;
		g_visibleActions.clear();
		char search[160] = {};
		GetWindowTextA(g_search, search, sizeof(search));
		const std::string query = Lower(search);
		const bool searching = !query.empty();
		TabCtrl_SetCurSel(g_tabs, searching ? -1 : g_selectedPage);
		SetDlgItemTextA(g_window, IDC_SC_TITLE, searching ? "Search results" : kPages[g_selectedPage].title);
		bool complete = searching || CreateDirectControls();
		for (int index = 0; index < static_cast<int>(_countof(kActions)); ++index)
		{
			const auto& action = kActions[index];
			if (searching ? !ContainsText(action, query) : action.page != g_selectedPage) continue;
			const std::string label = std::string(action.title) + "\r\n" + action.description;
			if (!CreateControl(IDC_SC_ACTION_FIRST + static_cast<int>(g_visibleActions.size()), "BUTTON",
				label.c_str(), WS_TABSTOP | BS_PUSHBUTTON | BS_MULTILINE))
			{
				complete = false;
				break;
			}
			g_visibleActions.push_back(index);
		}
		SetDlgItemTextA(g_window, IDC_SC_SUBTITLE, !complete ? "Some settings could not be loaded. Close Settings and try again." :
			!searching ? kPages[g_selectedPage].subtitle : g_visibleActions.empty() ?
			"No matching settings. Try a shorter search or select a tab." : "Select a result or clear Search to return to the current tab.");
		g_rendering = false;
		Layout(!IsWindowVisible(g_window));
	}

	void SelectPage(int page)
	{
		if (page < 0 || page >= PDW_SETTINGS_PAGE_COUNT) return;
		g_selectedPage = page;
		if (GetWindowTextLengthA(g_search)) SetWindowTextA(g_search, "");
		else RenderPage();
	}

	int PlaceContent(int width, bool place)
	{
		int offset = 0;
		const int gap = Scale(6);
		HDC dc = GetDC(g_content);
		HFONT font = SettingsFont();
		if (g_startup || g_theme)
		{
			HWND status = g_startup ? g_startupStatus : g_themeStatus;
			char text[160] = {};
			GetWindowTextA(status, text, sizeof(text));
			const int statusHeight = WrappedHeight(dc, font, text, width - Scale(12));
			if (place)
			{
				if (g_startup) MoveWindow(g_startup, Scale(6), 0, width - Scale(12), Scale(30), TRUE);
				if (g_theme)
				{
					MoveWindow(GetDlgItem(g_content, IDC_SC_THEME_LABEL), Scale(6), Scale(5), Scale(58), Scale(24), TRUE);
					MoveWindow(g_theme, Scale(68), 0, (std::min)(Scale(246), width - Scale(74)), Scale(180), TRUE);
				}
				MoveWindow(status, Scale(6), Scale(32), width - Scale(12), statusHeight, TRUE);
			}
			offset = Scale(44) + statusHeight;
		}
		if (g_signalPreview)
		{
			if (place) MoveWindow(g_signalPreview, 0, 0, width, Scale(78), TRUE);
			offset = Scale(78) + gap;
		}
		for (int index = 0; index < static_cast<int>(g_visibleActions.size()); ++index)
		{
			const auto& action = kActions[g_visibleActions[index]];
			const int textWidth = width - Scale(52);
			const int height = Scale(21) + WrappedHeight(dc, font, action.title, textWidth) +
				WrappedHeight(dc, font, action.description, textWidth);
			if (place) MoveWindow(GetDlgItem(g_content, IDC_SC_ACTION_FIRST + index), 0, offset, width, height, TRUE);
			offset += height + gap;
		}
		ReleaseDC(g_content, dc);
		return (std::max)(1, offset - gap);
	}

	void Layout(bool center)
	{
		if (!g_window || g_layingOut || g_rendering) return;
		g_layingOut = true;
		g_dpi = PdwWindowDpi(g_window);
		EnumChildWindows(g_window, PrepareControl, 0);
		RECT frame = {}, client = {}, anchor = {};
		GetWindowRect(g_window, &frame);
		GetClientRect(g_window, &client);
		HWND owner = center ? GetWindow(g_window, GW_OWNER) : g_window;
		GetWindowRect(owner, &anchor);
		MONITORINFO monitor = { sizeof(monitor) };
		GetMonitorInfo(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor);
		const RECT work = monitor.rcWork;
		const int edgeWidth = frame.right - frame.left - client.right;
		const int edgeHeight = frame.bottom - frame.top - client.bottom;
		const int margin = Scale(14);
		const int gap = Scale(8);
		HDC dc = GetDC(g_window);
		HFONT font = SettingsFont();
		HGDIOBJ oldFont = SelectObject(dc, font);
		int stripWidth = 0;
		for (const char* label : tabLabels)
		{
			SIZE extent = {};
			GetTextExtentPoint32A(dc, label, lstrlenA(label), &extent);
			stripWidth += extent.cx + Scale(29);
		}
		const HWND searchLabel = GetDlgItem(g_window, IDC_SC_LABEL);
		char caption[80]{};
		const int characters = GetWindowTextA(searchLabel, caption, static_cast<int>(_countof(caption)));
		SIZE labelSize{};
		GetTextExtentPoint32A(dc, caption, characters, &labelSize);
		SelectObject(dc, oldFont);
		const int available = work.right - work.left - edgeWidth - 2 * gap;
		const int width = (std::min)(available, (std::max)(Scale(648), stripWidth + 2 * margin));
		const int inner = width - 2 * margin;
		PdwStyleTabStrip(g_tabs);
		MoveWindow(g_tabs, margin, margin, inner, Scale(90), FALSE);
		const int rows = (std::max)(1, TabCtrl_GetRowCount(g_tabs));
		RECT item = {};
		TabCtrl_GetItemRect(g_tabs, 0, &item);
		const int stripHeight = rows * (item.bottom - item.top + Scale(4));
		MoveWindow(g_tabs, margin, margin, inner, stripHeight, TRUE);
		int offset = margin + stripHeight + gap;
		const bool compact = inner < Scale(510);
		MoveWindow(GetDlgItem(g_window, IDC_SC_TITLE), margin, offset, compact ? inner : inner / 2, Scale(30), TRUE);
		if (compact) offset += Scale(30);
		const int searchLeft = compact ? margin : margin + inner / 2;
		const int fieldLeft = searchLeft + labelSize.cx + gap;
		MoveWindow(searchLabel, searchLeft, offset + Scale(6), labelSize.cx, Scale(23), TRUE);
		MoveWindow(g_search, fieldLeft, offset, width - margin - fieldLeft, Scale(30), TRUE);
		offset += Scale(34);
		char text[256] = {};
		GetDlgItemTextA(g_window, IDC_SC_SUBTITLE, text, sizeof(text));
		const int subtitle = WrappedHeight(dc, font, text, inner);
		MoveWindow(GetDlgItem(g_window, IDC_SC_SUBTITLE), margin, offset, inner, subtitle, TRUE);
		offset += subtitle + Scale(12);
		const int buttonWidth = (std::min)(Scale(88), (inner - 2 * gap) / 3);
		const int buttonHeight = Scale(36);
		const int buttonsLeft = width - margin - 3 * buttonWidth - 2 * gap;
		const int hintWidth = compact ? inner : buttonsLeft - margin - gap;
		GetDlgItemTextA(g_window, IDC_SC_HINT, text, sizeof(text));
		const int hintHeight = WrappedHeight(dc, font, text, hintWidth);
		ReleaseDC(g_window, dc);
		const int footer = compact ? hintHeight + gap + buttonHeight : (std::max)(hintHeight, buttonHeight);
		const int reserve = offset + margin * 2 + footer;
		const int room = (std::max)(1, static_cast<int>(work.bottom - work.top) - 2 * gap - edgeHeight - reserve);
		const int ideal = PlaceContent(inner, false);
		const int pageHeight = (std::min)(room, ideal);
		const int totalHeight = reserve + pageHeight + edgeHeight;
		const int totalWidth = width + edgeWidth;
		const int left = center ? (anchor.left + anchor.right - totalWidth) / 2 : anchor.left;
		const int top = center ? (anchor.top + anchor.bottom - totalHeight) / 2 : anchor.top;
		SetWindowPos(g_window, nullptr, (std::max)(static_cast<int>(work.left), (std::min)(static_cast<int>(work.right) - totalWidth, left)),
			(std::max)(static_cast<int>(work.top), (std::min)(static_cast<int>(work.bottom) - totalHeight, top)),
			totalWidth, totalHeight, SWP_NOACTIVATE | SWP_NOZORDER);
		ShowScrollBar(g_content, SB_BOTH, FALSE);
		MoveWindow(g_content, margin, offset, inner, pageHeight, TRUE);
		if (ideal > pageHeight) ShowScrollBar(g_content, SB_VERT, TRUE);
		RECT body = {};
		GetClientRect(g_content, &body);
		const int contentHeight = PlaceContent(body.right, true);
		PdwSetScrollExtent(g_content, body.right, contentHeight);
		offset += pageHeight + margin;
		MoveWindow(GetDlgItem(g_window, IDC_SC_HINT), margin, offset, hintWidth, hintHeight, TRUE);
		if (compact) offset += hintHeight + gap;
		int position = buttonsLeft;
		for (int id : { IDC_SC_REVERT, IDC_SC_APPLY, IDCANCEL })
		{
			MoveWindow(GetDlgItem(g_window, id), position, offset, buttonWidth, buttonHeight, TRUE);
			position += buttonWidth + gap;
		}
		RedrawWindow(g_window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
		g_layingOut = false;
	}

	void DrawAction(const NMCUSTOMDRAW& item)
	{
		const auto index = item.hdr.idFrom - IDC_SC_ACTION_FIRST;
		RECT bounds = item.rc;
		HDC dc = item.hdc;
		const int saved = SaveDC(dc);
		const bool pressed = (item.uItemState & CDIS_SELECTED) != 0;
		const bool contrast = PdwThemeIsHighContrast();
		const COLORREF fill = pressed ? (contrast ? GetSysColor(COLOR_HIGHLIGHT) : PdwThemeAccentColor()) : PdwThemeSurfaceColor();
		const COLORREF ink = pressed ? (contrast ? GetSysColor(COLOR_HIGHLIGHTTEXT) : PdwThemeIsDark() ? RGB(0,0,0) : RGB(255,255,255)) : PdwThemeTextColor();
		HBRUSH brush = reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH));
		SetDCBrushColor(dc, fill);
		FillRect(dc, &bounds, brush);
		SetDCBrushColor(dc, pressed ? ink : PdwThemeBorderColor());
		FrameRect(dc, &bounds, brush);
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, ink);
		HFONT font = SettingsFont();
		SelectObject(dc, font);
		{
			const auto& action = kActions[g_visibleActions[index]];
			RECT text = { bounds.left + Scale(12), bounds.top + Scale(8), bounds.right - Scale(40), bounds.bottom };
			const int titleHeight = WrappedHeight(dc, font, action.title, text.right - text.left);
			SetTextColor(dc, pressed || contrast ? ink : PdwThemeAccentColor());
			DrawTextA(dc, action.title, -1, &text, DT_WORDBREAK | DT_NOPREFIX);
			RECT arrow = { text.right, bounds.top, bounds.right, bounds.bottom };
			DrawTextW(dc, L"\x203a", 1, &arrow, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
			text.top += titleHeight + Scale(4);
			SetTextColor(dc, ink);
			DrawTextA(dc, action.description, -1, &text, DT_WORDBREAK | DT_NOPREFIX);
		}
		if (GetFocus() == item.hdr.hwndFrom)
		{
			InflateRect(&bounds, -Scale(3), -Scale(3));
			SetDCBrushColor(dc, ink);
			for (int edge = 0; edge < Scale(2); ++edge)
			{
				FrameRect(dc, &bounds, brush);
				InflateRect(&bounds, -1, -1);
			}
		}
		RestoreDC(dc, saved);
	}

	INT_PTR CALLBACK SettingsProc(HWND window, UINT message, WPARAM param, LPARAM data)
	{
		switch (message)
		{
			case WM_INITDIALOG:
			{
				g_window = window;
				g_tabs = GetDlgItem(window, IDC_SC_TABS);
				g_search = GetDlgItem(window, IDC_SC_SEARCH);
				g_content = GetDlgItem(window, IDC_SC_BODY);
				SetWindowSubclass(g_content, ContentProc, 1, 0);
				SendMessage(g_search, EM_SETLIMITTEXT, 159, 0);
				for (int index = 0; index < PDW_SETTINGS_PAGE_COUNT; ++index)
				{
					TCITEMA item = {};
					item.mask = TCIF_TEXT;
					item.pszText = const_cast<char*>(tabLabels[index]);
					if (SendMessageA(g_tabs, TCM_INSERTITEMA, index, reinterpret_cast<LPARAM>(&item)) < 0)
					{
						EndDialog(window, -1);
						return TRUE;
					}
				}
				g_appliedStartup = g_draftStartup = IsStartWithWindowsEnabled();
				g_appliedTheme = g_draftTheme = Profile.uiTheme;
				SetDirty(false);
				RenderPage();
				SetFocus(g_tabs);
				return FALSE;
			}
			case WM_NOTIFY:
				if (reinterpret_cast<NMHDR*>(data)->hwndFrom == g_tabs && reinterpret_cast<NMHDR*>(data)->code == TCN_SELCHANGE)
				{
					SelectPage(TabCtrl_GetCurSel(g_tabs));
					return TRUE;
				}
				break;
			case WM_COMMAND:
			{
				const int id = LOWORD(param);
				if (id == IDC_SC_SEARCH && HIWORD(param) == EN_CHANGE) RenderPage();
				else if (id == IDC_SC_STARTUP && HIWORD(param) == BN_CLICKED)
				{
					g_draftStartup = SendMessage(g_startup, BM_GETCHECK, 0, 0) == BST_CHECKED;
					RefreshDraftControls();
					SetDirty(g_draftStartup != g_appliedStartup || g_draftTheme != g_appliedTheme);
				}
				else if (id == IDC_SC_THEME && HIWORD(param) == CBN_SELCHANGE)
				{
					g_draftTheme = static_cast<int>(SendMessage(g_theme, CB_GETCURSEL, 0, 0));
					RefreshDraftControls();
					SetDirty(g_draftStartup != g_appliedStartup || g_draftTheme != g_appliedTheme);
				}
				else if (id == IDC_SC_APPLY) ApplyDraft(window);
				else if (id == IDC_SC_REVERT) RevertDraft();
				else if (id == IDCANCEL) SendMessage(window, WM_CLOSE, 0, 0);
				else if (id == IDOK) Focus(GetDlgItem(g_content, IDC_SC_ACTION_FIRST));
				else if (id >= IDC_SC_ACTION_FIRST && id < IDC_SC_ACTION_FIRST + static_cast<int>(g_visibleActions.size()) && HIWORD(param) == BN_CLICKED)
				{
					const UINT command = kActions[g_visibleActions[id - IDC_SC_ACTION_FIRST]].command;
					SendMessage(ghWnd, WM_COMMAND, MAKEWPARAM(command, 0), 0);
					if (ConfigurationRestoreCompleted() || ConfigurationRestoreNeedsRecovery()) EndDialog(window, IDCANCEL);
					else if (IsWindow(window)) Focus(GetDlgItem(g_content, id));
				}
				else return FALSE;
				return TRUE;
			}
			case WM_MOUSEWHEEL:
				if (GetWindowLong(g_content, GWL_STYLE) & WS_VSCROLL)
				{
					SendMessage(g_content, message, param, data);
					return TRUE;
				}
				break;
			case WM_DPICHANGED:
			case WM_DISPLAYCHANGE:
				PostMessage(window, WM_APP + 1, 0, 0);
				break;
			case WM_APP + 1: Layout(false); return TRUE;
			case WM_CLOSE:
				if (IsWindowEnabled(window) && ConfirmClose(window)) EndDialog(window, IDCANCEL);
				return TRUE;
			case WM_DESTROY:
				g_window = g_tabs = g_search = g_content = nullptr;
				g_startup = g_startupStatus = g_theme = g_themeStatus = g_signalPreview = nullptr;
				g_visibleActions.clear();
				break;
		}
		return FALSE;
	}
}

void ShowSettingsCenter(HWND owner, int page)
{
	if (g_window)
	{
		if (IsWindowEnabled(g_window) && page != g_selectedPage) SelectPage(page);
		return;
	}
	if (page >= 0 && page < PDW_SETTINGS_PAGE_COUNT) g_selectedPage = page;
	if (GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(SETTINGS_HUB_DLGBOX), owner, SettingsProc, 0) == -1)
		MessageBoxA(owner, "Windows could not open Settings.", "PDW Settings", MB_OK | MB_ICONERROR);
}

void SettingsCenterNotifyThemeChanged(void)
{
	if (!g_window) return;
	if (!g_dirty)
	{
		g_appliedTheme = g_draftTheme = Profile.uiTheme;
		g_appliedStartup = g_draftStartup = IsStartWithWindowsEnabled();
		RefreshDraftControls();
	}
	LiveSignalMeterRefreshTheme(g_signalPreview);
	Layout(false);
}

void SettingsCenterClose(void)
{
	if (g_window) SendMessage(g_window, WM_CLOSE, 0, 0);
}

HWND SettingsCenterWindow(void)
{
	return g_window;
}

namespace
{
	INT_PTR CALLBACK UpdatesDlgProc(HWND window, UINT message, WPARAM wParam, LPARAM)
	{
		if (message == WM_INITDIALOG)
		{
			CenterWindow(window);
#ifdef _WIN64
			SetDlgItemTextA(window, IDC_UPDATE_VERSION, PDW_DISPLAY_VERSION "\r\nArchitecture: x64 (64-bit)");
#else
			SetDlgItemTextA(window, IDC_UPDATE_VERSION, PDW_DISPLAY_VERSION "\r\nArchitecture: Win32 (x86 compatibility)");
#endif
			std::vector<wchar_t> path(32768);
			const DWORD length = GetModuleFileNameW(NULL, path.data(), static_cast<DWORD>(path.size()));
			if (length && length < path.size())
			{
				path[length] = L'\0';
				wchar_t* slash = wcsrchr(path.data(), L'\\');
				if (slash) *slash = 0;
				SetDlgItemTextW(window, IDC_UPDATE_FOLDER, path.data());
			}
			pdw::updates::RefreshDialog(window);
			SetTimer(window, 1, 1000, nullptr);
			return TRUE;
		}
		if (message == WM_TIMER && wParam == 1)
		{
			pdw::updates::RefreshDialog(window);
			return TRUE;
		}
		if (message == WM_DESTROY) KillTimer(window, 1);
		if (message != WM_COMMAND) return FALSE;
		switch (LOWORD(wParam))
		{
			case IDC_UPDATE_DAILY:
				if (HIWORD(wParam) == BN_CLICKED) pdw::updates::SetDaily(window);
				return TRUE;
			case IDC_UPDATE_NOW:
				pdw::updates::CheckNow();
				pdw::updates::RefreshDialog(window);
				return TRUE;
			case IDC_UPDATE_LATEST:
			case IDC_UPDATE_VERSIONS:
			{
				const char* url = LOWORD(wParam) == IDC_UPDATE_LATEST ?
					"https://github.com/ufo8mycow14/PDW/releases/latest" :
					"https://github.com/ufo8mycow14/PDW/releases";
				if (reinterpret_cast<INT_PTR>(ShellExecuteA(window, "open", url,
					NULL, NULL, SW_SHOWNORMAL)) <= 32)
					MessageBoxA(window, "Could not open the browser. Visit https://github.com/ufo8mycow14/PDW/releases",
						"PDW updates", MB_OK | MB_ICONERROR);
				return TRUE;
			}
			case IDC_UPDATE_BACKUP:
				EndDialog(window, IDC_UPDATE_BACKUP);
				return TRUE;
			case IDOK:
			case IDCANCEL:
				EndDialog(window, IDCANCEL);
				return TRUE;
		}
		return FALSE;
	}
}

void ShowUpdatesAndVersions(HWND owner)
{
	if (GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(UPDATES_DLGBOX), owner,
		UpdatesDlgProc, 0) == IDC_UPDATE_BACKUP)
		SendMessage(ghWnd, WM_COMMAND, IDM_CONFIG_BACKUP, 0);
}
