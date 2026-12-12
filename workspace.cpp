#include "Headers/workspace.h"
#include "Headers/Resource.h"
#include "Headers/pdw.h"
#include "Headers/initapp.h"
#include "Headers/sound_in.h"
#include "Headers/ui_theme.h"
#include "utils/workspace_layout.h"

#include <cstdio>
#include <numeric>

namespace
{
	using pdw::display::View;
	struct Action { int command; const char* label; int width; };
	constexpr Action actions[] = {
		{IDM_VIEW_SPLIT, "Split", 65}, {IDM_VIEW_MONITOR, "Monitor", 88},
		{IDM_VIEW_FILTERED, "Filtered", 84}, {IDM_FIND_SCROLLBACK, "Find", 68},
		{IDM_MESSAGE_HISTORY, "History", 84}, {IDM_HIDE_MESSAGES, "Hide text", 106}
	};
	constexpr int actionCount = static_cast<int>(_countof(actions));
	constexpr char workspaceClass[] = "PDWMonitorWorkspace";
	HWND bar = nullptr, cover = nullptr;
	View view = View::Split;
	bool covered = false, activity = true;
	int activityHeight = 0;
	pdw::display::ActivityWindow trend;
	PdwLiveSignalSnapshot latest{};

	int Unit(int value) { return PdwWindowScale(bar, value); }
	int Selected() { return IDM_VIEW_SPLIT + static_cast<int>(view); }

	void Fill(HDC context, RECT bounds, COLORREF color)
	{
		SetDCBrushColor(context, color);
		FillRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
	}

	void Label(HDC context, RECT bounds, const char* text, COLORREF color, UINT align = DT_LEFT)
	{
		SetTextColor(context, color);
		DrawTextA(context, text, -1, &bounds, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align);
	}

	void DrawButton(const DRAWITEMSTRUCT& item)
	{
		const bool currentView = static_cast<int>(item.CtlID) == Selected() ||
			(covered && item.CtlID == IDM_HIDE_MESSAGES);
		const bool active = currentView || (item.itemState & ODS_SELECTED) != 0;
		const bool high = PdwThemeIsHighContrast();
		const COLORREF accent = high ? GetSysColor(COLOR_HIGHLIGHT) : PdwThemeAccentColor();
		const COLORREF surface = active ? accent : PdwThemeSurfaceColor();
		const COLORREF foreground = !active ? PdwThemeTextColor() : high ? GetSysColor(COLOR_HIGHLIGHTTEXT) :
			PdwThemeIsDark() ? RGB(6, 24, 33) : RGB(255, 255, 255);
		HDC context = item.hDC;
		const int saved = SaveDC(context);
		RECT bounds = item.rcItem;
		Fill(context, bounds, PdwThemeHeaderColor());
		InflateRect(&bounds, -Unit(2), -Unit(4));
		SelectObject(context, GetStockObject(DC_BRUSH));
		SelectObject(context, GetStockObject(DC_PEN));
		SetDCPenColor(context, active ? accent : PdwThemeBorderColor());
		SetDCBrushColor(context, surface);
		RoundRect(context, bounds.left, bounds.top, bounds.right, bounds.bottom, Unit(10), Unit(10));
		SelectObject(context, PdwThemeUiFontForWindow(bar));
		SetBkMode(context, TRANSPARENT);
		char label[64]{};
		GetWindowTextA(item.hwndItem, label, static_cast<int>(_countof(label)));
		if (currentView && item.CtlID != IDM_HIDE_MESSAGES)
		{
			for (const auto& action : actions)
				if (action.command == static_cast<int>(item.CtlID)) strcpy_s(label, action.label);
			const int middle = (bounds.left + bounds.right) / 2;
			Fill(context, {middle - Unit(12), bounds.bottom - Unit(6), middle + Unit(12),
				bounds.bottom - Unit(4)}, foreground);
		}
		Label(context, bounds, label, item.itemState & ODS_DISABLED ? PdwThemeMutedTextColor() : foreground, DT_CENTER);
		if (item.itemState & ODS_FOCUS)
		{
			InflateRect(&bounds, -Unit(3), -Unit(3));
			SetDCBrushColor(context, foreground);
			FrameRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			InflateRect(&bounds, -1, -1);
			FrameRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		}
		RestoreDC(context, saved);
	}

	void DrawActivity(HDC context, RECT area)
	{
		const int width = area.right;
		const int top = area.bottom - activityHeight;
		const bool showGraph = width >= Unit(830);
		const int tracks = width >= Unit(615) ? 5 : 4;
		const int metrics = showGraph ? (std::min)(Unit(790), width - Unit(198)) : width;
		const char* names[] = {"Last row", "Joined", "Incomplete", "Drops", "Queue lag"};
		char values[5][32]{};
		if (latest.lastAcceptedDecodeTick)
			snprintf(values[0], sizeof(values[0]), "%lu s ago", latest.lastAcceptedDecodeAgeMs / 1000);
		else strcpy_s(values[0], "Waiting");
		snprintf(values[1], sizeof(values[1]), "%lu", latest.joinedRows);
		snprintf(values[2], sizeof(values[2]), "%lu", latest.incompleteRows);
		snprintf(values[3], sizeof(values[3]), "%llu", latest.decodeQueueDrops);
		snprintf(values[4], sizeof(values[4]), "%llu ms", latest.decoderLagMs);
		Fill(context, {0, top, width, area.bottom}, PdwThemeSurfaceColor());
		for (int index = 0; index < tracks; ++index)
		{
			const int left = metrics * index / tracks, right = metrics * (index + 1) / tracks;
			Label(context, {left + Unit(12), top + Unit(3), right - 2, top + Unit(24)}, names[index], PdwThemeMutedTextColor());
			const auto previous = SelectObject(context, PdwThemeMetricFont(bar));
			Label(context, {left + Unit(12), top + Unit(23), right - 2, area.bottom - Unit(4)}, values[index], PdwThemeTextColor());
			SelectObject(context, previous);
			Fill(context, {right - 1, top + Unit(9), right, area.bottom - Unit(9)}, PdwThemeBorderColor());
		}
		if (showGraph)
		{
			const int start = metrics + Unit(14), extent = width - start - Unit(14);
			const auto peak = (std::max)(1UL, *std::max_element(trend.seconds.begin(), trend.seconds.end()));
			char caption[64]{};
			snprintf(caption, sizeof(caption), "%lu rows in the last minute",
				std::accumulate(trend.seconds.begin(), trend.seconds.end(), 0UL));
			Label(context, {start, top + Unit(3), width - Unit(6), top + Unit(24)}, caption, PdwThemeTextColor());
			const int baseline = area.bottom - Unit(8);
			Fill(context, {start, baseline, start + extent, baseline + 1}, PdwThemeBorderColor());
			for (int index = 0; index < static_cast<int>(trend.seconds.size()); ++index)
			{
				if (!trend.seconds[index]) continue;
				const int height = (std::max)(2, static_cast<int>(Unit(20) * static_cast<double>(trend.seconds[index]) / peak));
				Fill(context, {start + index * extent / 60, baseline - height,
					start + (index + 1) * extent / 60 - 1, baseline}, PdwThemeAccentColor());
			}
		}
	}

	LRESULT CALLBACK WorkspaceProc(HWND window, UINT message, WPARAM param, LPARAM data)
	{
		switch (message)
		{
			case WM_COMMAND:
				if (HIWORD(param) == BN_CLICKED) SendMessage(GetParent(window), WM_COMMAND, param, data);
				return 0;
			case WM_DRAWITEM:
				if (data) DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(data));
				return TRUE;
			case WM_ERASEBKGND: return TRUE;
			case WM_PAINT:
			{
				PAINTSTRUCT paint{};
				HDC context = BeginPaint(window, &paint);
				RECT bounds{};
				GetClientRect(window, &bounds);
				const auto previous = SelectObject(context, PdwThemeUiFontForWindow(window));
				SetBkMode(context, TRANSPARENT);
				if (window == cover)
				{
					Fill(context, bounds, PdwThemeBackgroundColor());
					const int middle = bounds.bottom / 2;
					SelectObject(context, PdwThemeMetricFont(window));
					Label(context, {0, middle - Unit(34), bounds.right, middle}, "Message text hidden", PdwThemeTextColor(), DT_CENTER);
					SelectObject(context, PdwThemeUiFontForWindow(window));
					Label(context, {0, middle, bounds.right, middle + Unit(26)}, "Capture and outputs are unchanged. Ctrl+Shift+H to show.", PdwThemeTextColor(), DT_CENTER);
				}
				else
				{
					Fill(context, {0, 0, bounds.right, bounds.bottom - activityHeight}, PdwThemeHeaderColor());
					if (activityHeight) DrawActivity(context, bounds);
				}
				SelectObject(context, previous);
				EndPaint(window, &paint);
				return 0;
			}
		}
		return DefWindowProc(window, message, param, data);
	}

	void SyncControls(HWND parent)
	{
		HMENU menu = GetMenu(parent);
		CheckMenuRadioItem(menu, IDM_VIEW_SPLIT, IDM_VIEW_FILTERED, Selected(), MF_BYCOMMAND);
		CheckMenuItem(menu, IDM_VIEW_ACTIVITY, MF_BYCOMMAND | (activity ? MF_CHECKED : MF_UNCHECKED));
		CheckMenuItem(menu, IDM_HIDE_MESSAGES, MF_BYCOMMAND | (covered ? MF_CHECKED : MF_UNCHECKED));
		for (const auto& action : actions)
		{
			if (action.command < IDM_VIEW_SPLIT || action.command > IDM_VIEW_FILTERED) continue;
			const HWND button = GetDlgItem(bar, action.command);
			const std::string name = std::string(action.label) + (action.command == Selected() ? ", selected" : "");
			char oldName[64]{};
			GetWindowTextA(button, oldName, static_cast<int>(_countof(oldName)));
			if (name == oldName) continue;
			SetWindowTextA(button, name.c_str());
			NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, button, OBJID_CLIENT, CHILDID_SELF);
		}
		SetDlgItemTextA(bar, IDM_HIDE_MESSAGES, covered ? "Show text" : "Hide text");
		for (int command : {IDM_FIND_SCROLLBACK, IDM_MESSAGE_HISTORY, IDM_LIVE_DASHBOARD})
		{
			if (HWND button = GetDlgItem(bar, command)) EnableWindow(button, !covered);
			EnableMenuItem(menu, command, MF_BYCOMMAND | (covered ? MF_GRAYED : MF_ENABLED));
		}
		RedrawWindow(bar, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
	}
}

bool WorkspaceCreate(HWND parent)
{
	WNDCLASSA registration{};
	registration.lpfnWndProc = WorkspaceProc;
	registration.hInstance = ghInstance;
	registration.hCursor = LoadCursor(nullptr, IDC_ARROW);
	registration.lpszClassName = workspaceClass;
	if (!RegisterClassA(&registration) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
	bar = CreateWindowExA(WS_EX_CONTROLPARENT, workspaceClass, "Monitor workspace", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
		0, 0, 0, 0, parent, reinterpret_cast<HMENU>(IDW_WORKSPACE), ghInstance, nullptr);
	cover = CreateWindowA(workspaceClass, "Message text hidden. Capture and outputs unchanged.", WS_CHILD,
		0, 0, 0, 0, parent, reinterpret_cast<HMENU>(IDW_MESSAGE_COVER), ghInstance, nullptr);
	if (!bar || !cover) return false;
	for (const auto& action : actions)
	{
		if (!CreateWindowA("BUTTON", action.label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
			0, 0, 0, 0, bar, reinterpret_cast<HMENU>(static_cast<INT_PTR>(action.command)), ghInstance, nullptr)) return false;
	}
	SyncControls(parent);
	return true;
}

bool WorkspaceCovered() { return covered; }
int WorkspaceHeaderHeight(HWND parent) { return PdwWindowScale(parent, 30); }

void WorkspaceResize(HWND parent, int width, int top, int bottom)
{
	const int row = static_cast<int>(cyChar);
	const int header = WorkspaceHeaderHeight(parent);
	const bool stacked = width < Unit(525);
	const int buttonHeight = Unit(46);
	const int navigation = buttonHeight * (stacked ? 2 : 1);
	activityHeight = activity && bottom - top - navigation >= Unit(56) + 2 * (header + row) ? Unit(56) : 0;
	const int barHeight = navigation + activityHeight;
	MoveWindow(bar, 0, top, width, barHeight, TRUE);
	int left = Unit(10);
	for (int index = 0; index < actionCount; ++index)
	{
		const int cell = (width - Unit(20)) / 3;
		const int size = stacked ? cell : Unit(actions[index].width);
		if (stacked) left = Unit(10) + cell * (index % 3);
		else if (index == 3) left = width - Unit(10 + 68 + 84 + 106);
		MoveWindow(GetDlgItem(bar, actions[index].command), left, stacked && index >= 3 ? buttonHeight : 0,
			size, buttonHeight, TRUE);
		left += size;
	}
	RedrawWindow(bar, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
	top += barHeight;
	const auto layout = pdw::display::PaneLayout::Measure(top, bottom, header, row, Profile.percent, view);
	pane1Pos = layout.monitorTop;
	pane2Pos = layout.filteredTop;
	pane1Height = layout.monitorHeight;
	pane2Height = layout.filteredHeight;
	if (covered) SetWindowPos(cover, HWND_TOP, 0, top, width, (std::max)(0, bottom - top), SWP_SHOWWINDOW | SWP_NOACTIVATE);
	const auto place = [width](HWND pane, int position, int height) {
		if (height > 0) MoveWindow(pane, 0, position, width, height, TRUE);
		ShowWindow(pane, !covered && height > 0 ? SW_SHOWNA : SW_HIDE);
	};
	place(Pane1.hWnd, pane1Pos, pane1Height);
	place(Pane2.hWnd, pane2Pos, pane2Height);
	if (!covered) ShowWindow(cover, SW_HIDE);
}

void WorkspaceObserve(const PdwLiveSignalSnapshot& signal)
{
	if (!bar || !IsWindow(bar)) return;
	latest = signal;
	trend.Observe(GetTickCount64() / 1000, signal.acceptedDecodeRows);
	if (!activityHeight) return;
	RECT area{};
	GetClientRect(bar, &area);
	area.top = area.bottom - activityHeight;
	char summary[256]{};
	snprintf(summary, sizeof(summary), "Monitor workspace. %lu rows in the last minute. %lu joined. %lu incomplete. %llu drops. Queue lag %llu ms.",
		std::accumulate(trend.seconds.begin(), trend.seconds.end(), 0UL), latest.joinedRows,
		latest.incompleteRows, latest.decodeQueueDrops, latest.decoderLagMs);
	SetWindowTextA(bar, summary);
	InvalidateRect(bar, &area, FALSE);
}

bool WorkspaceCommand(HWND parent, UINT command)
{
	if (covered && (command == IDM_FIND_SCROLLBACK || command == IDM_MESSAGE_HISTORY || command == IDM_LIVE_DASHBOARD ||
		(command >= IDM_COPY_SELECTION && command <= IDM_COPY_PRINT) || command == IDT_TOOLBAR_BTN1 ||
		command == IDT_TOOLBAR_BTN2 || command == IDT_TOOLBAR_BTN3 || command == IDT_TOOLBAR_BTN4 ||
		command == IDT_TOOLBAR_BTN5)) return true;
	switch (command)
	{
		case IDM_VIEW_SPLIT: view = View::Split; break;
		case IDM_VIEW_MONITOR: view = View::Monitor; break;
		case IDM_VIEW_FILTERED: view = View::Filtered; break;
		case IDM_PANE_SWITCH:
			if (view == View::Split) return false;
			view = view == View::Monitor ? View::Filtered : View::Monitor;
			break;
		case IDM_VIEW_ACTIVITY: activity = !activity; break;
		case IDM_HIDE_MESSAGES:
			covered = !covered;
			if (covered) SetWindowTextA(parent, "PDW - Message text hidden");
			else SetNewWindowText(nullptr);
			break;
		case IDM_FIND_SCROLLBACK: WorkspaceFind(parent, view == View::Filtered); return true;
		case IDM_FOCUS_WORKSPACE:
			SetFocus(IsChild(bar, GetFocus()) ? parent : GetDlgItem(bar, Selected()));
			return true;
		default: return false;
	}
	SyncControls(parent);
	RECT bounds{};
	GetClientRect(parent, &bounds);
	SendMessage(parent, WM_SIZE, IsZoomed(parent) ? SIZE_MAXIMIZED : SIZE_RESTORED, MAKELPARAM(bounds.right, bounds.bottom));
	if (!IsChild(bar, GetFocus()) || !IsWindowEnabled(GetFocus())) SetFocus(parent);
	return true;
}

bool WorkspaceKey(const MSG& message)
{
	if (message.message != WM_KEYDOWN || !bar || !IsChild(bar, message.hwnd)) return false;
	if (message.wParam == VK_ESCAPE) { SetFocus(GetParent(bar)); return true; }
	if (message.wParam == VK_RETURN) { SendMessage(message.hwnd, BM_CLICK, 0, 0); return true; }
	if (message.wParam != VK_TAB && message.wParam != VK_LEFT && message.wParam != VK_RIGHT) return false;
	const int step = message.wParam == VK_LEFT || (message.wParam == VK_TAB && GetKeyState(VK_SHIFT) < 0) ? -1 : 1;
	int index = 0;
	while (index < actionCount && actions[index].command != GetDlgCtrlID(message.hwnd)) ++index;
	for (int count = 0; count < actionCount; ++count)
	{
		index = (index + step + actionCount) % actionCount;
		const HWND button = GetDlgItem(bar, actions[index].command);
		if (IsWindowEnabled(button)) { SetFocus(button); break; }
	}
	return true;
}
