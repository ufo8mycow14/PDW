#include "Headers/workspace.h"
#include "Headers/pdw.h"
#include "Headers/Resource.h"
#include "utils/pane_history.h"
#include "utils/review_layout.h"

#include <cstdio>

namespace
{
	struct SearchState
	{
		std::vector<std::string> messages;
		std::vector<std::string> summaries;
		std::vector<std::string> folded;
		std::vector<std::size_t> results;
		bool filtered = false, reading = false, pending = false;
		int zoom = 150;
		HFONT font = nullptr;
	};

	constexpr int readerControls[] = {IDC_FIND_NEWER, IDC_FIND_OLDER, IDC_FIND_SMALLER, IDC_FIND_LARGER};

	void Layout(HWND dialog, bool reading)
	{
		RECT unit{0, 0, 4, 8}, client{};
		if (!MapDialogRect(dialog, &unit) || !GetClientRect(dialog, &client)) return;
		const int width = MulDiv(client.right, 4, unit.right);
		const int height = MulDiv(client.bottom, 8, unit.bottom);
		const int inner = width - 24;
		const int footer = height - 36;
		const auto place = [dialog](int control, int left, int top, int span, int rows) {
			RECT area{left, top, left + span, top + rows};
			MapDialogRect(dialog, &area);
			SetWindowPos(GetDlgItem(dialog, control), nullptr, area.left, area.top, area.right - area.left,
				area.bottom - area.top, SWP_NOACTIVATE | SWP_NOZORDER);
		};
		int detailTop = 67;
		if (reading)
		{
			place(IDC_FIND_STATUS, 12, 8, inner, 12);
			const int span = (inner - 24) / 5;
			int left = 12;
			for (int control : readerControls)
			{
				place(control, left, 22, span, 25);
				left += span + 6;
			}
			place(IDC_FIND_REFRESH, left, 22, width - left - 12, 25);
		}
		else
		{
			const bool compact = width < 364;
			const int options = compact ? 53 : 22;
			place(IDC_FIND_QUERY_LABEL, 12, 8, inner, 12);
			place(IDC_FIND_QUERY, 12, 22, compact ? inner : inner - 226, 25);
			place(IDC_FIND_FILTERED, compact ? 12 : width - 232, options, 78, 25);
			place(IDC_FIND_CASE, compact ? 96 : width - 148, options, 68, 25);
			place(IDC_FIND_REFRESH, width - 74, options, 62, 25);
			place(IDC_FIND_RESULTS_LABEL, 12, options + 32, inner, 12);
			const int listTop = options + 45;
			const int available = footer - listTop - 25;
			const int listHeight = available - (std::max)(42, available / 3);
			place(IDC_FIND_RESULTS, 12, listTop, inner, listHeight);
			detailTop = listTop + listHeight + 19;
			place(IDC_FIND_STATUS, 12, footer, inner - 154, 25);
		}
		place(IDC_FIND_PREVIEW_LABEL, 12, detailTop - 13, inner, 12);
		place(IDC_FIND_DETAIL, 12, detailTop, inner, footer - 6 - detailTop);
		place(IDC_FIND_READ, width - 160, footer, 80, 25);
		place(IDCANCEL, width - 74, footer, 62, 25);
	}

	void SetTextSize(HWND dialog, SearchState& state, int percent)
	{
		const auto base = reinterpret_cast<HFONT>(SendMessage(dialog, WM_GETFONT, 0, 0));
		HFONT replacement = nullptr;
		if (state.reading && percent != 100)
		{
			LOGFONTW description{};
			if (GetObjectW(base, sizeof(description), &description))
			{
				description.lfHeight = MulDiv(description.lfHeight, percent, 100);
				replacement = CreateFontIndirectW(&description);
			}
			if (!replacement)
			{
				if (state.font) return;
				percent = 100;
			}
		}
		SendDlgItemMessage(dialog, IDC_FIND_DETAIL, WM_SETFONT, reinterpret_cast<WPARAM>(replacement ? replacement : base), TRUE);
		if (state.font) DeleteObject(state.font);
		state.font = replacement;
		state.zoom = percent;
	}

	int Selection(HWND dialog)
	{
		return static_cast<int>(SendDlgItemMessage(dialog, IDC_FIND_RESULTS, LB_GETCURSEL, 0, 0));
	}

	void Status(HWND dialog, const SearchState& state)
	{
		char status[170]{};
		const int resultIndex = Selection(dialog);
		EnableWindow(GetDlgItem(dialog, IDC_FIND_READ), state.reading || resultIndex >= 0);
		if (state.reading)
		{
			const char* pane = state.filtered ? "Filtered" : "Monitor";
			if (resultIndex < 0) snprintf(status, sizeof(status), "%s   /   No messages. Refresh or return to results.", pane);
			else snprintf(status, sizeof(status), "%s   /   Message %d of %zu   /   Text %d%%",
				pane, resultIndex + 1, state.results.size(), state.zoom);
			EnableWindow(GetDlgItem(dialog, IDC_FIND_NEWER), resultIndex > 0);
			EnableWindow(GetDlgItem(dialog, IDC_FIND_OLDER), resultIndex >= 0 && resultIndex + 1 < static_cast<int>(state.results.size()));
			EnableWindow(GetDlgItem(dialog, IDC_FIND_SMALLER), resultIndex >= 0 && state.zoom > 100);
			EnableWindow(GetDlgItem(dialog, IDC_FIND_LARGER), resultIndex >= 0 && state.zoom < 250);
		}
		else snprintf(status, sizeof(status), "%zu of %zu messages. Refresh for new arrivals.",
			state.results.size(), state.messages.size());
		SetDlgItemTextA(dialog, IDC_FIND_STATUS, status);
		NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, GetDlgItem(dialog, IDC_FIND_STATUS), OBJID_CLIENT, CHILDID_SELF);
	}

	void FocusReader(HWND dialog)
	{
		SetFocus(GetDlgItem(dialog, Selection(dialog) < 0 ? IDC_FIND_REFRESH : IDC_FIND_DETAIL));
	}

	void ShowMode(HWND dialog, SearchState& state)
	{
		for (int control : {IDC_FIND_QUERY_LABEL, IDC_FIND_QUERY, IDC_FIND_FILTERED, IDC_FIND_CASE, IDC_FIND_RESULTS_LABEL, IDC_FIND_RESULTS})
			ShowWindow(GetDlgItem(dialog, control), state.reading ? SW_HIDE : SW_SHOWNA);
		for (int control : readerControls) ShowWindow(GetDlgItem(dialog, control), state.reading ? SW_SHOWNA : SW_HIDE);
		SetWindowTextA(dialog, state.reading ? "Message reader" : "Find in scrollback");
		SetDlgItemTextA(dialog, IDC_FIND_READ, state.reading ? "Res&ults" : "Read &message");
		Layout(dialog, state.reading);
		SetTextSize(dialog, state, state.zoom);
		Status(dialog, state);
	}

	std::string SearchKey(std::string text, bool exact)
	{
		if (!exact && !text.empty()) CharLowerBuffA(&text[0], static_cast<DWORD>(text.size()));
		return text;
	}

	void Preview(HWND dialog, const SearchState& state)
	{
		const auto selection = static_cast<std::size_t>(Selection(dialog));
		SetDlgItemTextA(dialog, IDC_FIND_DETAIL, selection < state.results.size() ?
			state.messages[state.results[selection]].c_str() : "");
		SendDlgItemMessage(dialog, IDC_FIND_DETAIL, EM_SETSEL, 0, 0);
		SendDlgItemMessage(dialog, IDC_FIND_DETAIL, EM_SCROLLCARET, 0, 0);
	}

	void Search(HWND dialog, SearchState& state, bool refresh)
	{
		KillTimer(dialog, 1);
		state.pending = false;
		if (refresh)
		{
			state.filtered = IsDlgButtonChecked(dialog, IDC_FIND_FILTERED) == BST_CHECKED;
			state.messages = WorkspaceSnapshot(state.filtered);
			state.summaries.clear();
			state.folded.clear();
			state.summaries.reserve(state.messages.size());
			for (const auto& message : state.messages)
				state.summaries.push_back(pdw::display::MessageSummary(message));
		}
		char query[256]{};
		GetDlgItemTextA(dialog, IDC_FIND_QUERY, query, static_cast<int>(_countof(query)));
		const bool exact = IsDlgButtonChecked(dialog, IDC_FIND_CASE) == BST_CHECKED;
		const std::string needle = SearchKey(pdw::display::MessageSummary(query), exact);
		if (!needle.empty() && !exact && state.folded.empty())
		{
			state.folded.reserve(state.summaries.size());
			for (const auto& summary : state.summaries) state.folded.push_back(SearchKey(summary, false));
		}
		const auto& keys = exact || needle.empty() ? state.summaries : state.folded;
		HWND results = GetDlgItem(dialog, IDC_FIND_RESULTS);
		if (!state.reading) SendMessage(results, WM_SETREDRAW, FALSE, 0);
		SendMessage(results, LB_RESETCONTENT, 0, 0);
		state.results.clear();
		for (std::size_t index = 0; index < state.summaries.size(); ++index)
		{
			const auto& summary = state.summaries[index];
			if (!needle.empty() && keys[index].find(needle) == std::string::npos) continue;
			if (SendMessageA(results, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(summary.c_str())) < 0) break;
			state.results.push_back(index);
		}
		if (!state.results.empty()) SendMessage(results, LB_SETCURSEL, 0, 0);
		if (!state.reading)
		{
			SendMessage(results, WM_SETREDRAW, TRUE, 0);
			InvalidateRect(results, nullptr, TRUE);
		}
		Preview(dialog, state);
		Status(dialog, state);
	}

	INT_PTR CALLBACK FindProc(HWND dialog, UINT message, WPARAM param, LPARAM data)
	{
		auto state = reinterpret_cast<SearchState*>(GetWindowLongPtr(dialog, GWLP_USERDATA));
		switch (message)
		{
			case WM_INITDIALOG:
				state = reinterpret_cast<SearchState*>(data);
				if (!state) return FALSE;
				SetWindowLongPtr(dialog, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
				CenterWindow(dialog);
				CheckDlgButton(dialog, IDC_FIND_FILTERED, state->filtered ? BST_CHECKED : BST_UNCHECKED);
				SendDlgItemMessage(dialog, IDC_FIND_QUERY, EM_SETLIMITTEXT, 255, 0);
				Search(dialog, *state, true);
				ShowMode(dialog, *state);
				if (state->reading) FocusReader(dialog);
				else SetFocus(GetDlgItem(dialog, IDC_FIND_QUERY));
				return FALSE;
			case WM_GETMINMAXINFO:
				if (!state || !data) return FALSE;
				pdw::display::ReviewLayout::Minimum(dialog, data, 268, 242);
				return TRUE;
			case WM_SIZE:
			{
				if (!state || param == SIZE_MINIMIZED) return FALSE;
				Layout(dialog, state->reading);
				return TRUE;
			}
			case WM_DPICHANGED:
				if (state) PostMessage(dialog, WM_APP + 1, 0, 0);
				return FALSE;
			case WM_APP + 1:
				if (state)
				{
					Layout(dialog, state->reading);
					if (state->reading) SetTextSize(dialog, *state, state->zoom);
				}
				return TRUE;
			case WM_COMMAND:
				if (!state) return FALSE;
				switch (LOWORD(param))
				{
					case IDC_FIND_QUERY:
						if (HIWORD(param) == EN_CHANGE && !state->reading)
						{
							state->pending = SetTimer(dialog, 1, 120, nullptr) != 0;
							if (!state->pending) Search(dialog, *state, false);
						}
						return TRUE;
					case IDC_FIND_RESULTS:
					case IDC_FIND_READ:
						if (LOWORD(param) == IDC_FIND_RESULTS)
						{
							if (HIWORD(param) == LBN_SELCHANGE) Preview(dialog, *state);
							if (HIWORD(param) != LBN_DBLCLK || state->reading) return TRUE;
						}
						if (state->pending) Search(dialog, *state, false);
						if (!state->reading && Selection(dialog) < 0) { SetFocus(GetDlgItem(dialog, IDC_FIND_QUERY)); return TRUE; }
						state->reading = !state->reading;
						ShowMode(dialog, *state);
						if (state->reading) FocusReader(dialog);
						else SetFocus(GetDlgItem(dialog, Selection(dialog) < 0 ? IDC_FIND_QUERY : IDC_FIND_RESULTS));
						return TRUE;
					case IDC_FIND_OLDER:
					case IDC_FIND_NEWER:
					{
						const int next = Selection(dialog) + (LOWORD(param) == IDC_FIND_OLDER ? 1 : -1);
						if (!state->reading || next < 0 || next >= static_cast<int>(state->results.size())) return TRUE;
						SendDlgItemMessage(dialog, IDC_FIND_RESULTS, LB_SETCURSEL, next, 0);
						Preview(dialog, *state);
						Status(dialog, *state);
						FocusReader(dialog);
						return TRUE;
					}
					case IDC_FIND_SMALLER:
					case IDC_FIND_LARGER:
					{
						const int zoom = state->zoom + (LOWORD(param) == IDC_FIND_LARGER ? 25 : -25);
						if (!state->reading || Selection(dialog) < 0 || zoom < 100 || zoom > 250) return TRUE;
						SetTextSize(dialog, *state, zoom);
						Status(dialog, *state);
						FocusReader(dialog);
						return TRUE;
					}
					case IDC_FIND_REFRESH:
					case IDC_FIND_FILTERED:
					case IDC_FIND_CASE:
						Search(dialog, *state, LOWORD(param) != IDC_FIND_CASE);
						if (state->reading) FocusReader(dialog);
						return TRUE;
					case IDCANCEL: EndDialog(dialog, 0); return TRUE;
				}
				break;
			case WM_TIMER:
				if (param != 1 || !state || !state->pending) return FALSE;
				Search(dialog, *state, false);
				return TRUE;
			case WM_DESTROY:
				KillTimer(dialog, 1);
				SetWindowLongPtr(dialog, GWLP_USERDATA, 0);
				return TRUE;
		}
		return FALSE;
	}
}

void WorkspaceFind(HWND parent, bool filtered, bool reading)
{
	SearchState state;
	state.filtered = filtered;
	state.reading = reading;
	GoModalDialogBoxParam(GetModuleHandle(nullptr), MAKEINTRESOURCE(SCROLLBACK_FIND_DLGBOX), parent,
		FindProc, reinterpret_cast<LPARAM>(&state));
	if (state.font) DeleteObject(state.font);
}
