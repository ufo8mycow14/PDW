#include "Headers/workspace.h"
#include "Headers/Resource.h"
#include "Headers/pdw.h"
#include "Headers/initapp.h"
#include "Headers/sound_in.h"
#include "Headers/ui_theme.h"
#include "utils/workspace_layout.h"
#include "utils/pager_totals.h"
#include "utils/reception_check.h"
#include "utils/flex_frame_tracking.h"
#include "utils/review_layout.h"

#include <commctrl.h>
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
	RECT pagerArea{};
	pdw::pagers::Captions pagerLabels = pdw::pagers::Describe({});
	pdw::display::ActivityWindow trend;
	PdwLiveSignalSnapshot latest{};
	bool stacked = false;

	pdw::display::ReceptionCheck receptionCheck;

	void RefreshReception(HWND dialog, int command = 0)
	{
		using State = pdw::display::ReceptionCheck::State;
		PdwLiveSignalSnapshot signal{};
		SignalDiagnosticsGetLiveSnapshot(&signal);
		const auto& counts = pdw::flex::Reception();
		const pdw::flex::AlphaTotals totals(counts);
		const pdw::display::ReceptionReading sample{
			GetTickCount64(), signal.decodeQueueDrops, signal.decodeResetDiscardedBlocks,
			signal.decoderThreadStarts, signal.decoderThreadStops,
			signal.acceptedDecodeRows, signal.joinedRows, signal.incompleteRows,
			totals.matched, totals.repaired, totals.failed, totals.conflicts,
			signal.sourceKind, signal.diagnosticReplay != 0};
		if (command == IDC_RECEPTION_CLEAR) receptionCheck = {};
		else if (command == IDC_RECEPTION_CHECK && receptionCheck.Status() != State::Running) receptionCheck.Start(sample);
		else receptionCheck.Observe(sample, command == IDC_RECEPTION_CHECK);
		const auto state = receptionCheck.Status();
		SetDlgItemTextA(dialog, IDC_RECEPTION_CHECK, state == State::Running ? "Finish chec&k" :
			state == State::Idle ? "Start chec&k" : "New chec&k");
		EnableWindow(GetDlgItem(dialog, IDC_RECEPTION_CLEAR), state != State::Idle);
		char interval[640]{};
		if (state == State::Interrupted)
			strcpy_s(interval, "Check interrupted: input or counters changed. Start a new check.\r\n\r\n");
		else if (state != State::Idle)
		{
			const auto& changes = receptionCheck.Changes();
			const auto seconds = changes.timeMs / 1000;
			snprintf(interval, sizeof(interval),
				"%s check   /   %02llu:%02llu:%02llu elapsed\r\n"
				"New rows: %lu   /   Joined: %lu   /   Incomplete: %lu\r\n"
				"FLEX fragments: %lu matched, %lu repaired, %lu failed\r\n"
				"Matches withheld for conflicting text: %lu\r\n"
				"Audio blocks: %llu dropped, %llu discarded on reset\r\n"
				"%s\r\n\r\nSession totals\r\n",
				state == State::Running ? "Running" : "Finished", seconds / 3600, seconds / 60 % 60, seconds % 60,
				changes.rows, changes.joined, changes.incomplete, changes.matched, changes.repaired, changes.failed,
				changes.conflicts, changes.drops, changes.discards,
				state == State::Running ? "Refresh or reopen to compare. Closing keeps the check running." :
				"This result stays here until you clear it, start again or exit PDW.");
		}
		const auto passed = totals.Passed(), checked = totals.Checked();
		const auto classified = static_cast<unsigned long long>(signal.flexPrefixes) +
			signal.unmatchedContinuations + signal.numberedParts;
		const auto other = classified < signal.incompleteRows ? signal.incompleteRows - classified : 0;
		char checks[140] = "No FLEX alpha fragments checked yet.";
		if (checked)
		{
			const auto tenths = passed * 1000 / checked;
			snprintf(checks, sizeof(checks), "FLEX alpha checks: %llu of %llu passed (%llu.%llu%%)",
				passed, checked, tenths / 10, tenths % 10);
		}
		char summary[3072]{};
		snprintf(summary, sizeof(summary),
			"%sMessage feed\r\n"
			"%lu rows   /   %lu joined   /   %lu incomplete\r\n"
			"Repeated joins: %lu already shown, %lu first complete copy in a pane\r\n"
			"Waiting: %lu FLEX chains, %lu numbered messages\r\n"
			"%s\r\nChecks cover received fragments only, not missed transmissions.\r\n\r\n"
			"Incomplete rows\r\n"
			"Start without an ending: %lu\r\nContinuation without a matching start: %lu\r\n"
			"Missing numbered parts: %lu\r\nOther incomplete rows: %llu\r\n\r\n"
			"Numbered messages\r\n"
			"First parts: %lu   /   Later parts: %lu   /   Sets completed: %lu\r\n"
			"Expired waiting for a match: %lu first parts, %lu later parts\r\n"
			"%lu repeats ignored   /   %lu conflicting parts\r\n"
			"Released on reset or shutdown: %lu   /   Buffer full: %lu\r\n\r\n"
			"FLEX reception\r\n"
			"%lu frame numbers read   /   %lu sequence changes\r\n"
			"%lu weak syncs   /   recovered: %lu adjacent, %lu separate bursts\r\n"
			"Adjacent recoveries needing frame information correction: %lu\r\n"
			"Alpha fragment checks: %lu matched, %lu repaired, %lu failed\r\n"
			"Four-bit text repairs: %lu   /   Suspect corrections withheld: %lu\r\n"
			"Whole-message check: %lu repairs, %lu conflicts\r\n"
			"Two-word repairs using both checks: %lu\r\n"
			"Final words repaired using both checks: %lu\r\n"
			"Block headers: %lu initially unreadable, %lu recovered (layout only: %lu)\r\n"
			"Message pointers: %lu initially unreadable, %lu recovered\r\n"
			"Unreadable: %lu frame info, %lu addresses, %lu headers\r\n"
			"%lu starts   /   %lu continuations   /   %lu chains completed\r\n"
			"%lu repeats ignored   /   %lu conflicts or full buffers\r\n"
			"Reused numbers: %lu changed starts, %lu rechecked, %lu pairs verified\r\n"
			"Expired: %lu prefixes, %lu lone tails, %lu chains with gaps\r\n"
			"Parts released on reset or shutdown: %lu\r\n\r\n"
			"Audio queue\r\n%llu blocks dropped   /   %llu discarded on reset   /   %llu ms lag\r\n\r\n"
			"A sequence change can also mean a break in transmission. It is not a count of lost messages.",
			interval, signal.acceptedDecodeRows, signal.joinedRows, signal.incompleteRows,
			counts.joinedSuppressed.load(), counts.joinedNewPane.load(),
			counts.pending.load(), counts.pendingText.load(), checks, signal.flexPrefixes, signal.unmatchedContinuations,
			signal.numberedParts, other, counts.textStarts.load(), counts.textTails.load(), counts.textCompleted.load(),
			counts.expiredFirst.load(), counts.expiredLater.load(), counts.textDuplicates.load(), counts.textConflicts.load(),
			counts.textResets.load(), counts.textCapacity.load(), counts.frames.load(), counts.discontinuities.load(), counts.weakSync.load(),
			counts.recoveredSync.load(), counts.recoveredBurst.load(), counts.correctedAdjacent.load(),
			totals.matched, totals.repaired, totals.failed, counts.kFourBit.load(), counts.kSuspect.load(),
			counts.signatureRepairs.load(), totals.conflicts, counts.signaturePairs.load(), counts.signatureEndings.load(),
			counts.badBlocks.load(), counts.recoveredBlocks.load(), counts.layoutOnlyBlocks.load(),
			counts.badVectors.load(), counts.recoveredVectors.load(), counts.badFrameInfo.load(), counts.badAddresses.load(),
			counts.badHeaders.load(), counts.starts.load(), counts.continuations.load(), counts.completed.load(),
			counts.duplicates.load(), counts.conflicts.load(), counts.changedStarts.load(), counts.reuseCandidates.load(),
			counts.reusedPairs.load(), counts.expiredPrefixes.load(), counts.expiredTails.load(), counts.expiredGaps.load(),
			counts.resetParts.load(), signal.decodeQueueDrops,
			signal.decodeResetDiscardedBlocks, signal.decoderLagMs);
		const HWND text = GetDlgItem(dialog, IDC_RECEPTION_TEXT);
		const auto details = std::string(summary) + "\r\n\r\nCompleted pager messages\r\n" + pagerLabels.summary +
			"\r\nCounts use local calendar days and exclude incomplete rows and playback.";
		SetWindowTextA(text, details.c_str());
		SendMessage(text, EM_SETSEL, 0, 0);
		SendMessage(text, EM_SCROLLCARET, 0, 0);
		NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, text, OBJID_CLIENT, CHILDID_SELF);
	}

	INT_PTR CALLBACK ReceptionProc(HWND dialog, UINT message, WPARAM param, LPARAM data)
	{
		switch (message)
		{
			case WM_INITDIALOG:
				CenterWindow(dialog);
				RefreshReception(dialog);
				SetFocus(GetDlgItem(dialog, IDC_RECEPTION_TEXT));
				return FALSE;
			case WM_GETMINMAXINFO:
				if (!data) return FALSE;
				pdw::display::ReviewLayout::Minimum(dialog, data, 324, 250);
				return TRUE;
			case WM_SIZE:
			{
				if (param == SIZE_MINIMIZED) return FALSE;
				const pdw::display::ReviewLayout layout(dialog, 324, 250);
				layout.Place(IDC_RECEPTION_TEXT, 12, 31, 300, 179, true, false, true);
				layout.Place(IDC_RECEPTION_CHECK, 12, 215, 69, 25, false);
				layout.Place(IDC_RECEPTION_CLEAR, 89, 215, 69, 25, false);
				layout.Place(IDC_RECEPTION_REFRESH, 166, 215, 69, 25, false, true);
				layout.Place(IDCANCEL, 243, 215, 69, 25, false, true);
				return TRUE;
			}
			case WM_COMMAND:
				if (LOWORD(param) == IDCANCEL) { EndDialog(dialog, 0); return TRUE; }
				if (LOWORD(param) == IDC_RECEPTION_REFRESH || LOWORD(param) == IDOK ||
					LOWORD(param) == IDC_RECEPTION_CHECK || LOWORD(param) == IDC_RECEPTION_CLEAR)
				{
					RefreshReception(dialog, LOWORD(param));
					SetFocus(GetDlgItem(dialog, IDC_RECEPTION_TEXT));
					return TRUE;
				}
		}
		return FALSE;
	}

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

	void DrawButton(const NMCUSTOMDRAW& item)
	{
		const int command = static_cast<int>(item.hdr.idFrom);
		const bool currentView = command == Selected() || (covered && command == IDM_HIDE_MESSAGES);
		const bool active = currentView || (item.uItemState & CDIS_SELECTED) != 0;
		const bool high = PdwThemeIsHighContrast();
		const COLORREF accent = high ? GetSysColor(COLOR_HIGHLIGHT) : PdwThemeAccentColor();
		const COLORREF surface = active ? accent : PdwThemeSurfaceColor();
		const COLORREF foreground = !active ? PdwThemeTextColor() : high ? GetSysColor(COLOR_HIGHLIGHTTEXT) :
			PdwThemeIsDark() ? RGB(6, 24, 33) : RGB(255, 255, 255);
		HDC context = item.hdc;
		const int saved = SaveDC(context);
		RECT bounds = item.rc;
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
		GetWindowTextA(item.hdr.hwndFrom, label, static_cast<int>(_countof(label)));
		if (currentView && command != IDM_HIDE_MESSAGES)
		{
			for (const auto& action : actions)
				if (action.command == command) strcpy_s(label, action.label);
			const int middle = (bounds.left + bounds.right) / 2;
			Fill(context, {middle - Unit(12), bounds.bottom - Unit(6), middle + Unit(12),
				bounds.bottom - Unit(4)}, foreground);
		}
		Label(context, bounds, label, IsWindowEnabled(item.hdr.hwndFrom) ? foreground : PdwThemeMutedTextColor(), DT_CENTER);
		if (GetFocus() == item.hdr.hwndFrom)
		{
			InflateRect(&bounds, -Unit(3), -Unit(3));
			SetDCBrushColor(context, foreground);
			for (int edge = 0; edge < Unit(2); ++edge)
			{
				FrameRect(context, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
				InflateRect(&bounds, -1, -1);
			}
		}
		RestoreDC(context, saved);
	}

	void DrawPagers(HDC context)
	{
		const char* headings[] = {"Pagers in last 24h", "Yesterday", "vs day before"};
		const std::string* values[] = {&pagerLabels.rolling, &pagerLabels.yesterday, &pagerLabels.change};
		const int width = pagerArea.right - pagerArea.left;
		for (int index = 0; index < 3; ++index)
		{
			const int left = pagerArea.left + index * width / 3;
			const int right = pagerArea.left + (index + 1) * width / 3;
			if (index) Fill(context, {left, pagerArea.top + Unit(7), left + 1, pagerArea.bottom - Unit(7)}, PdwThemeBorderColor());
			const int middle = pagerArea.top + Unit(21);
			Label(context, {left, pagerArea.top + Unit(1), right, middle}, headings[index], PdwThemeMutedTextColor(), DT_CENTER);
			const auto original = SelectObject(context, PdwThemeMetricFont(bar));
			const auto& value = *values[index];
			SIZE size{};
			if (GetTextExtentPoint32A(context, value.c_str(), static_cast<int>(value.size()), &size) && size.cx > right - left - Unit(6))
				SelectObject(context, original);
			Label(context, {left + 1, middle, right, pagerArea.bottom - Unit(2)}, value.c_str(), PdwThemeTextColor(), DT_CENTER);
			SelectObject(context, original);
		}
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
				if (HIWORD(param) == BN_CLICKED)
				{
					const HWND origin = GetFocus();
					SendMessage(GetParent(window), WM_COMMAND, param, data);
					if (IsChild(window, origin) && IsWindowEnabled(origin)) SetFocus(origin);
				}
				return 0;
			case WM_NOTIFY:
				if (data && reinterpret_cast<NMHDR*>(data)->code == NM_CUSTOMDRAW)
				{
					const auto& draw = *reinterpret_cast<NMCUSTOMDRAW*>(data);
					if (draw.dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
					DrawButton(draw);
					return CDRF_SKIPDEFAULT;
				}
				break;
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
					if (!IsRectEmpty(&pagerArea)) DrawPagers(context);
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
		CheckMenuItem(menu, IDM_VIEW_WARNINGS, MF_BYCOMMAND | (Profile.hideIncompleteWarnings ? MF_UNCHECKED : MF_CHECKED));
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
		for (int command : {IDM_FIND_SCROLLBACK, IDM_READ_MESSAGE, IDM_MESSAGE_HISTORY, IDM_LIVE_DASHBOARD})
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
		if (!CreateWindowA("BUTTON", action.label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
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
	stacked = width < Unit(525);
	const int buttonHeight = Unit(46);
	const int navigation = buttonHeight * (stacked ? 2 : 1);
	const int spare = bottom - top - navigation - 2 * (header + row);
	const int gapLeft = Unit(10 + 65 + 88 + 84 + 6);
	const int gapRight = width - Unit(10 + 68 + 84 + 106 + 6);
	const bool inlineTotals = gapRight - gapLeft >= Unit(420);
	const int extra = activity && !inlineTotals && spare >= buttonHeight ? buttonHeight : 0;
	pagerArea = {};
	if (activity && inlineTotals)
	{
		const int extent = (std::min)(Unit(580), gapRight - gapLeft);
		const int start = (gapLeft + gapRight - extent) / 2;
		pagerArea = {start, 0, start + extent, buttonHeight};
	}
	else if (extra) pagerArea = {0, navigation, width, navigation + extra};
	activityHeight = activity && spare - extra >= Unit(56) ? Unit(56) : 0;
	const int barHeight = navigation + extra + activityHeight;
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
	auto updated = pdw::pagers::Describe(pdw::pagers::Refresh());
	if (updated.summary != pagerLabels.summary)
	{
		pagerLabels = std::move(updated);
		if (!IsRectEmpty(&pagerArea)) InvalidateRect(bar, &pagerArea, FALSE);
	}
	char summary[640]{};
	snprintf(summary, sizeof(summary), "Monitor workspace. %lu rows in the last minute. %lu joined. %lu incomplete. %llu drops. Queue lag %llu ms. %s Reception details: Ctrl+Shift+R.",
		std::accumulate(trend.seconds.begin(), trend.seconds.end(), 0UL), latest.joinedRows,
		latest.incompleteRows, latest.decodeQueueDrops, latest.decoderLagMs, pagerLabels.summary.c_str());
	char previous[640]{};
	GetWindowTextA(bar, previous, static_cast<int>(_countof(previous)));
	if (strcmp(summary, previous) != 0) SetWindowTextA(bar, summary);
	if (!activityHeight) return;
	RECT area{};
	GetClientRect(bar, &area);
	area.top = area.bottom - activityHeight;
	InvalidateRect(bar, &area, FALSE);
}

bool WorkspaceCommand(HWND parent, UINT command)
{
	if (covered && (command == IDM_FIND_SCROLLBACK || command == IDM_READ_MESSAGE || command == IDM_MESSAGE_HISTORY || command == IDM_LIVE_DASHBOARD ||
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
		case IDM_VIEW_WARNINGS:
			WorkspaceShowWarnings(Profile.hideIncompleteWarnings != 0);
			WriteSettings();
			break;
		case IDM_RECEPTION_DETAILS:
		{
			const HWND origin = GetFocus();
			GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(RECEPTION_DETAILS_DLGBOX), parent, ReceptionProc, 0);
			if (IsChild(bar, origin) && IsWindowEnabled(origin)) SetFocus(origin);
			return true;
		}
		case IDM_HIDE_MESSAGES:
			covered = !covered;
			if (covered) SetWindowTextA(parent, "PDW - Message text hidden");
			else SetNewWindowText(nullptr);
			break;
		case IDM_FIND_SCROLLBACK:
		case IDM_READ_MESSAGE:
		{
			const HWND origin = GetFocus();
			WorkspaceFind(parent, view == View::Filtered, command == IDM_READ_MESSAGE);
			if (IsChild(bar, origin) && IsWindowEnabled(origin)) SetFocus(origin);
			return true;
		}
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
	int index = 0;
	while (index < actionCount && actions[index].command != GetDlgCtrlID(message.hwnd)) ++index;
	if (index == actionCount) return false;
	int step = 1;
	switch (message.wParam)
	{
		case VK_HOME: index = actionCount - 1; break;
		case VK_END: index = 0; step = -1; break;
		case VK_TAB: step = GetKeyState(VK_SHIFT) < 0 ? -1 : 1; break;
		case VK_LEFT: step = -1; break;
		case VK_RIGHT: break;
		case VK_UP:
		case VK_DOWN:
			step = message.wParam == VK_UP ? -1 : 1;
			if (stacked) index = (index + 3 - step) % actionCount;
			break;
		default: return false;
	}
	for (int count = 0; count < actionCount; ++count)
	{
		index = (index + step + actionCount) % actionCount;
		const HWND button = GetDlgItem(bar, actions[index].command);
		if (IsWindowEnabled(button)) { SetFocus(button); break; }
	}
	return true;
}
