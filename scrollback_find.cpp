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
		std::vector<std::size_t> results;
	};

	std::string SearchKey(std::string text, bool exact)
	{
		if (!exact && !text.empty()) CharLowerBuffA(&text[0], static_cast<DWORD>(text.size()));
		return text;
	}

	void Preview(HWND dialog, const SearchState& state)
	{
		const auto selection = static_cast<std::size_t>(SendDlgItemMessage(dialog, IDC_FIND_RESULTS, LB_GETCURSEL, 0, 0));
		SetDlgItemTextA(dialog, IDC_FIND_DETAIL, selection < state.results.size() ?
			state.messages[state.results[selection]].c_str() : "");
	}

	void Search(HWND dialog, SearchState& state, bool refresh)
	{
		if (refresh)
		{
			state.messages = WorkspaceSnapshot(IsDlgButtonChecked(dialog, IDC_FIND_FILTERED) == BST_CHECKED);
			state.summaries.clear();
			state.summaries.reserve(state.messages.size());
			for (const auto& message : state.messages)
				state.summaries.push_back(pdw::display::MessageSummary(message));
		}
		char query[256]{};
		GetDlgItemTextA(dialog, IDC_FIND_QUERY, query, static_cast<int>(_countof(query)));
		const bool exact = IsDlgButtonChecked(dialog, IDC_FIND_CASE) == BST_CHECKED;
		const std::string needle = SearchKey(pdw::display::MessageSummary(query), exact);
		HWND results = GetDlgItem(dialog, IDC_FIND_RESULTS);
		SendMessage(results, WM_SETREDRAW, FALSE, 0);
		SendMessage(results, LB_RESETCONTENT, 0, 0);
		state.results.clear();
		for (std::size_t index = 0; index < state.summaries.size(); ++index)
		{
			const auto& summary = state.summaries[index];
			if (!needle.empty() && SearchKey(summary, exact).find(needle) == std::string::npos) continue;
			if (SendMessageA(results, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(summary.c_str())) < 0) break;
			state.results.push_back(index);
		}
		if (!state.results.empty()) SendMessage(results, LB_SETCURSEL, 0, 0);
		SendMessage(results, WM_SETREDRAW, TRUE, 0);
		InvalidateRect(results, nullptr, TRUE);
		Preview(dialog, state);
		char status[170]{};
		snprintf(status, sizeof(status), "%zu of %zu messages. Refresh to include new arrivals.",
			state.results.size(), state.messages.size());
		SetDlgItemTextA(dialog, IDC_FIND_STATUS, status);
		NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, GetDlgItem(dialog, IDC_FIND_STATUS), OBJID_CLIENT, CHILDID_SELF);
	}

	INT_PTR CALLBACK FindProc(HWND dialog, UINT message, WPARAM param, LPARAM data)
	{
		auto state = reinterpret_cast<SearchState*>(GetWindowLongPtr(dialog, GWLP_USERDATA));
		switch (message)
		{
			case WM_INITDIALOG:
				state = new SearchState;
				SetWindowLongPtr(dialog, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
				CenterWindow(dialog);
				CheckDlgButton(dialog, IDC_FIND_FILTERED, data ? BST_CHECKED : BST_UNCHECKED);
				SendDlgItemMessage(dialog, IDC_FIND_QUERY, EM_SETLIMITTEXT, 255, 0);
				Search(dialog, *state, true);
				SetFocus(GetDlgItem(dialog, IDC_FIND_QUERY));
				return FALSE;
			case WM_GETMINMAXINFO:
				if (!state || !data) return FALSE;
				pdw::display::ReviewLayout::Minimum(dialog, data, 418, 268);
				return TRUE;
			case WM_SIZE:
			{
				if (!state || param == SIZE_MINIMIZED) return FALSE;
				const pdw::display::ReviewLayout layout(dialog, 418, 268);
				layout.Place(IDC_FIND_RESULTS, 12, 62, 394, 98, true, false, true);
				layout.Place(IDC_FIND_PREVIEW_LABEL, 12, 166, 165, 10, false);
				layout.Place(IDC_FIND_DETAIL, 12, 179, 394, 50, false, false, true);
				layout.Place(IDC_FIND_STATUS, 12, 237, 320, 22, false, false, true);
				layout.Place(IDCANCEL, 344, 237, 62, 19, false, true);
				return TRUE;
			}
			case WM_COMMAND:
				if (!state) return FALSE;
				switch (LOWORD(param))
				{
					case IDC_FIND_QUERY:
						if (HIWORD(param) == EN_CHANGE) SetTimer(dialog, 1, 120, nullptr);
						return TRUE;
					case IDC_FIND_RESULTS:
						if (HIWORD(param) == LBN_SELCHANGE) Preview(dialog, *state);
						return TRUE;
					case IDC_FIND_REFRESH:
					case IDC_FIND_FILTERED:
					case IDC_FIND_CASE:
						KillTimer(dialog, 1);
						Search(dialog, *state, LOWORD(param) != IDC_FIND_CASE);
						return TRUE;
					case IDCANCEL: EndDialog(dialog, 0); return TRUE;
				}
				break;
			case WM_TIMER:
				if (param != 1 || !state) return FALSE;
				KillTimer(dialog, 1);
				Search(dialog, *state, false);
				return TRUE;
			case WM_DESTROY:
				KillTimer(dialog, 1);
				SetWindowLongPtr(dialog, GWLP_USERDATA, 0);
				delete state;
				return TRUE;
		}
		return FALSE;
	}
}

void WorkspaceFind(HWND parent, bool filtered)
{
	GoModalDialogBoxParam(GetModuleHandle(nullptr), MAKEINTRESOURCE(SCROLLBACK_FIND_DLGBOX), parent,
		FindProc, filtered ? 1 : 0);
}
