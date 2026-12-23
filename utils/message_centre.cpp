#include "headers\message_centre.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#include "headers\message_archive_manager.h"
#include "headers\pdw.h"
#include "headers\resource.h"
#include "headers\sound_in.h"
#include "headers\ui_theme.h"
#include "decoded_event.h"
#include "review_layout.h"
#include "history_window.h"

extern HINSTANCE ghInstance;
extern PROFILE Profile;
extern TCHAR szPath[MAX_PATH];
extern FILE* pFilterFile;

namespace
{
	struct SeedCapcodeRequest
	{
		std::string protocol;
		std::string address;
		std::string displayName;
		std::string agency;
	};

	const UINT_PTR kCapcodeSearchTimerId = 1;
	const UINT kCapcodeSearchDebounceMs = 200;
	volatile LONG g_capcodeDirectoryDialogDepth = 0;

	bool IsShellScriptCommand(const std::string& commandFile)
	{
		std::string inner = commandFile;
		while (!inner.empty() && (inner.front() == ' ' || inner.front() == '\t')) inner.erase(inner.begin());
		while (!inner.empty() && (inner.back() == ' ' || inner.back() == '\t')) inner.pop_back();
		if (inner.size() >= 2 && inner.front() == '"' && inner.back() == '"')
			inner = inner.substr(1, inner.size() - 2);
		const std::size_t sep = inner.find_last_of("\\/");
		std::string base = (sep == std::string::npos) ? inner : inner.substr(sep + 1);
		while (!base.empty() && (base.back() == ' ' || base.back() == '.')) base.pop_back();
		for (char& ch : base)
			if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
		if (base == "cmd" || base == "cmd.exe" || base == "command" || base == "command.com")
			return true;
		if (base.size() >= 4)
		{
			const std::string ext = base.substr(base.size() - 4);
			if (ext == ".bat" || ext == ".cmd") return true;
		}
		return false;
	}

	bool HasUntrustedCommandPlaceholder(const std::string& args)
	{
		for (std::size_t i = 0; i + 1 < args.size(); ++i)
		{
			if (args[i] != '%') continue;
			const char next = args[i + 1];
			if (next >= '1' && next <= '8') return true;
		}
		return false;
	}

	struct CapcodeDialogState
	{
		std::vector<HWND> pages[3];
		std::vector<pdw::archive::CapcodeEntry> entries;
		unsigned long selectedColor;
		long long editingId;
		bool counted;
		CapcodeDialogState() : selectedColor(RGB(0, 102, 204)), editingId(0), counted(false) {}
	};

	void SelectDirectoryPage(HWND dialog, const CapcodeDialogState& state, int activePage)
	{
		if (activePage < 0 || activePage >= 3) return;
		HWND tabs = GetDlgItem(dialog, IDC_DIRECTORY_TABS);
		if (TabCtrl_GetCurSel(tabs) != activePage) TabCtrl_SetCurSel(tabs, activePage);
		for (int page = 0; page < 3; ++page)
			for (HWND child : state.pages[page]) ShowWindow(child, page == activePage ? SW_SHOWNA : SW_HIDE);
		for (int id : { IDC_CAPCODE_COPY, IDC_CAPCODE_DELETE, IDC_CAPCODE_SAVE })
			ShowWindow(GetDlgItem(dialog, id), activePage == 2 ? SW_HIDE : SW_SHOWNA);
		ShowWindow(GetDlgItem(dialog, IDC_FILTER_APPLY), activePage == 2 ? SW_SHOWNA : SW_HIDE);
	}

	bool InitializeDirectoryPages(HWND dialog, CapcodeDialogState& state)
	{
		HWND tabs = GetDlgItem(dialog, IDC_DIRECTORY_TABS);
		PdwStyleTabStrip(tabs);
		const char* labels[] = { "Rule details", "Rule outputs and files", "Filter settings" };
		for (int page = 0; page < 3; ++page)
		{
			TCITEMA tab = {};
			tab.mask = TCIF_TEXT;
			tab.pszText = const_cast<char*>(labels[page]);
			if (SendMessageA(tabs, TCM_INSERTITEMA, page, reinterpret_cast<LPARAM>(&tab)) < 0) return false;
		}
		int section = -1;
		for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
		{
			const int id = GetDlgCtrlID(child);
			if (id == IDC_CAPCODE_STATUS) break;
			if (id == IDC_DIRECTORY_RULE) section = 0;
			if (id == IDC_DIRECTORY_ROUTING) section = 1;
			if (id == IDC_DIRECTORY_OPTIONS) section = 2;
			if (section >= 0) state.pages[section].push_back(child);
		}
		for (const auto& page : state.pages) if (page.empty()) return false;
		SelectDirectoryPage(dialog, state, 0);
		return true;
	}

	struct HistoryDialogState
	{
		std::vector<pdw::archive::HistoryRow> rows;
		pdw::archive::HistoryReview review;
		std::string appliedSearch;
		std::string sinceUtc;
		int offset;
		int total;
		HistoryDialogState() : offset(0), total(0) {}
	};

	std::string ControlText(HWND dialog, int control)
	{
		const int length = GetWindowTextLengthA(GetDlgItem(dialog, control));
		std::vector<char> buffer(static_cast<std::size_t>(length) + 1, 0);
		GetDlgItemTextA(dialog, control, &buffer[0], static_cast<int>(buffer.size()));
		return pdw::events::PdwTextToUtf8(&buffer[0]);
	}

	bool IsAsciiOnly(const std::string& value)
	{
		for (std::size_t index = 0; index < value.size(); ++index)
		{
			if (static_cast<unsigned char>(value[index]) >= 0x80u)
				return false;
		}
		return true;
	}

	std::string Utf8ToPdw(const std::string& value)
	{
		if (value.empty() || IsAsciiOnly(value)) return value;
		const int wideLength = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
			value.data(), static_cast<int>(value.size()), NULL, 0);
		if (wideLength <= 0) return value;
		std::vector<wchar_t> wide(static_cast<std::size_t>(wideLength));
		MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
			static_cast<int>(value.size()), &wide[0], wideLength);
		const int ansiLength = WideCharToMultiByte(CP_ACP, 0, &wide[0], wideLength,
			NULL, 0, NULL, NULL);
		if (ansiLength <= 0) return value;
		std::string result(static_cast<std::size_t>(ansiLength), '\0');
		WideCharToMultiByte(CP_ACP, 0, &wide[0], wideLength, &result[0], ansiLength,
			NULL, NULL);
		return result;
	}

	void SetUtf8Control(HWND dialog, int control, const std::string& value)
	{
		if (IsAsciiOnly(value))
		{
			SetDlgItemTextA(dialog, control, value.c_str());
			return;
		}
		SetDlgItemTextA(dialog, control, Utf8ToPdw(value).c_str());
	}

	void SetCapcodeStatus(HWND dialog, const std::string& status)
	{
		SetUtf8Control(dialog, IDC_CAPCODE_STATUS, status);
		HWND statusControl = GetDlgItem(dialog, IDC_CAPCODE_STATUS);
		if (statusControl)
			NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, statusControl, OBJID_CLIENT, CHILDID_SELF);
	}

	bool CopyUtf8ToClipboard(HWND owner, const std::string& utf8Text)
	{
		const int wideChars = MultiByteToWideChar(CP_UTF8, 0,
			utf8Text.c_str(), -1, NULL, 0);
		if (wideChars <= 0) return false;
		const SIZE_T byteCount = static_cast<SIZE_T>(wideChars) * sizeof(wchar_t);
		HGLOBAL globalMem = GlobalAlloc(GMEM_MOVEABLE, byteCount);
		if (!globalMem) return false;
		wchar_t* buffer = static_cast<wchar_t*>(GlobalLock(globalMem));
		if (!buffer)
		{
			GlobalFree(globalMem);
			return false;
		}
		MultiByteToWideChar(CP_UTF8, 0, utf8Text.c_str(), -1, buffer, wideChars);
		GlobalUnlock(globalMem);
		if (!OpenClipboard(owner))
		{
			GlobalFree(globalMem);
			return false;
		}
		EmptyClipboard();
		if (!SetClipboardData(CF_UNICODETEXT, globalMem))
		{
			CloseClipboard();
			GlobalFree(globalMem);
			return false;
		}
		CloseClipboard();
		return true;
	}

	void AddListColumn(HWND list, int index, const char* title, int logicalWidth)
	{
		LVCOLUMNA column = {};
		column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
		column.iSubItem = index;
		column.cx = PdwWindowScale(list, logicalWidth);
		column.pszText = const_cast<char*>(title);
		ListView_InsertColumn(list, index, &column);
	}

	int InsertListText(HWND list, int row, int column, const std::string& text)
	{
		std::string converted;
		const char* displayPtr = text.c_str();
		if (!text.empty() && !IsAsciiOnly(text))
		{
			converted = Utf8ToPdw(text);
			displayPtr = converted.c_str();
		}
		if (column == 0)
		{
			LVITEMA item = {};
			item.mask = LVIF_TEXT | LVIF_PARAM;
			item.iItem = row;
			item.iSubItem = 0;
			item.lParam = row;
			item.pszText = const_cast<char*>(displayPtr);
			return ListView_InsertItem(list, &item);
		}
		ListView_SetItemText(list, row, column, const_cast<char*>(displayPtr));
		return row;
	}

	void PopulateProtocolCombo(HWND combo, bool includeAll)
	{
		if (includeAll) SendMessageA(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("All protocols"));
		else SendMessageA(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Any protocol"));
		static const char* const protocols[] = { "POCSAG", "FLEX", "ERMES", "ACARS", "MOBITEX" };
		for (std::size_t index = 0; index < sizeof(protocols) / sizeof(protocols[0]); ++index)
			SendMessageA(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(protocols[index]));
		SendMessage(combo, CB_SETCURSEL, 0, 0);
	}

	void PopulateFilterTypeCombo(HWND combo)
	{
		static const char* const names[] = {
			"Auto from protocol", "FLEX capcode", "POCSAG capcode", "Text",
			"ERMES address", "ACARS registration", "MOBITEX MAN"
		};
		for (std::size_t index = 0; index < sizeof(names) / sizeof(names[0]); ++index)
			SendMessageA(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(names[index]));
		SendMessage(combo, CB_SETCURSEL, 0, 0);
	}

	int SelectedFilterType(HWND combo)
	{
		const int selectedType = static_cast<int>(SendMessage(combo, CB_GETCURSEL, 0, 0));
		return selectedType < 0 || selectedType > 6 ? 0 : selectedType;
	}

	void PopulateLabelColorCombo(HWND combo)
	{
		static const char* const colors[] = {
			"1 - Light blue", "2 - Yellow", "3 - Red", "4 - Orange", "5 - Blue",
			"6 - Cyan", "7 - White", "8 - Light green", "9 - Light gray", "10 - Brown",
			"11 - Light cyan", "12 - Navy", "13 - Magenta", "14 - Sea green",
			"15 - Pink", "16 - Ice blue", "17 - Turquoise"
		};
		for (std::size_t index = 0; index < sizeof(colors) / sizeof(colors[0]); ++index)
			SendMessageA(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(colors[index]));
		SendMessage(combo, CB_SETCURSEL, 0, 0);
	}

	void PopulateAgencyPositionCombo(HWND combo)
	{
		static const char* const positions[] = {
			"Do not include in display name",
			"Before display name",
			"After display name"
		};
		for (std::size_t index = 0; index < _countof(positions); ++index)
			SendMessageA(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(positions[index]));
		SendMessage(combo, CB_SETCURSEL, PDW_AGENCY_LABEL_HIDDEN, 0);
	}

	const int kOutputControls[] = {
		IDC_CAPCODE_OUTPUT_EMAIL, IDC_CAPCODE_OUTPUT_APPRISE,
		IDC_CAPCODE_OUTPUT_PUBLISH, IDC_CAPCODE_OUTPUT_MQTT,
		IDC_CAPCODE_OUTPUT_SQLITE, IDC_CAPCODE_OUTPUT_MYSQL,
		IDC_CAPCODE_OUTPUT_TELNET, IDC_CAPCODE_OUTPUT_WINDOWS
	};

	const unsigned int kOutputBits[] = {
		PDW_OUTPUT_ROUTE_EMAIL, PDW_OUTPUT_ROUTE_APPRISE,
		PDW_OUTPUT_ROUTE_PUBLISHING, PDW_OUTPUT_ROUTE_MQTT,
		PDW_OUTPUT_ROUTE_SQLITE, PDW_OUTPUT_ROUTE_MYSQL_ODBC,
		PDW_OUTPUT_ROUTE_TELNET, PDW_OUTPUT_ROUTE_WINDOWS
	};

	unsigned int SelectedOutputRoutes(HWND dialog)
	{
		if (IsDlgButtonChecked(dialog, IDC_CAPCODE_SEND_OUTPUTS) != BST_CHECKED) return 0;
		unsigned int routes = 0;
		for (std::size_t index = 0; index < _countof(kOutputControls); ++index)
			if (IsDlgButtonChecked(dialog, kOutputControls[index]) == BST_CHECKED)
				routes |= kOutputBits[index];
		return routes;
	}

	void SelectOutputRoutes(HWND dialog, unsigned int routes, bool routingConfigured = true)
	{
		CheckDlgButton(dialog, IDC_CAPCODE_SEND_OUTPUTS,
			routingConfigured && routes ? BST_CHECKED : BST_UNCHECKED);
		for (std::size_t index = 0; index < _countof(kOutputControls); ++index)
			CheckDlgButton(dialog, kOutputControls[index],
				(routes & kOutputBits[index]) ? BST_CHECKED : BST_UNCHECKED);
	}

	void UpdateEntryControlEnables(HWND dialog)
	{
		const BOOL send = IsDlgButtonChecked(dialog, IDC_CAPCODE_SEND_OUTPUTS) == BST_CHECKED;
		for (std::size_t index = 0; index < _countof(kOutputControls); ++index)
			EnableWindow(GetDlgItem(dialog, kOutputControls[index]), send);
		const BOOL separate = IsDlgButtonChecked(dialog, IDC_CAPCODE_SEP_ENABLE) == BST_CHECKED;
		EnableWindow(GetDlgItem(dialog, IDC_CAPCODE_SEP_FILE1), separate);
		EnableWindow(GetDlgItem(dialog, IDC_CAPCODE_SEP_FILE2), separate);
		EnableWindow(GetDlgItem(dialog, IDC_CAPCODE_SEP_FILE3), separate);
		EnableWindow(GetDlgItem(dialog, IDC_CAPCODE_SEP_BROWSE), separate);
	}

	void SelectFilterType(HWND combo, int filterType)
	{
		SendMessage(combo, CB_SETCURSEL, filterType >= 0 && filterType <= 6 ? filterType : 0, 0);
	}

	bool Checked(HWND dialog, int control)
	{
		return IsDlgButtonChecked(dialog, control) == BST_CHECKED;
	}

	std::string SelectedProtocol(HWND combo)
	{
		const int selectedIndex = static_cast<int>(SendMessage(combo, CB_GETCURSEL, 0, 0));
		if (selectedIndex <= 0) return std::string();
		char text[32] = {};
		SendMessageA(combo, CB_GETLBTEXT, selectedIndex, reinterpret_cast<LPARAM>(text));
		return text;
	}

	std::string HistorySince(HWND dialog, ULONGLONG at)
	{
		const LRESULT range = SendDlgItemMessage(dialog, IDC_HISTORY_RANGE, CB_GETCURSEL, 0, 0);
		if (range < 1 || range > 3) return {};
		constexpr unsigned int hours[] = {0, 1, 24, 168};
		return pdw::archive::HistorySinceHours(hours[range], at);
	}

	pdw::archive::HistoryQuery HistoryQueryFromDialog(HWND dialog, int limit, int offset)
	{
		pdw::archive::HistoryQuery query;
		query.search = ControlText(dialog, IDC_HISTORY_SEARCH);
		query.protocol = SelectedProtocol(GetDlgItem(dialog, IDC_HISTORY_PROTOCOL));
		query.filteredOnly = IsDlgButtonChecked(dialog, IDC_HISTORY_FILTERED) != 0;
		const auto state = reinterpret_cast<HistoryDialogState*>(GetWindowLongPtr(dialog, GWLP_USERDATA));
		if (state) query.sinceUtc = state->sinceUtc;
		const LRESULT assembly = SendDlgItemMessage(dialog, IDC_HISTORY_ASSEMBLY, CB_GETCURSEL, 0, 0);
		if (assembly == 1) query.assembly = pdw::archive::AssemblyFilter::Incomplete;
		if (assembly == 2) query.assembly = pdw::archive::AssemblyFilter::Joined;
		query.limit = limit;
		query.offset = offset;
		return query;
	}

	void SelectProtocol(HWND combo, const std::string& protocol)
	{
		if (protocol.empty()) { SendMessage(combo, CB_SETCURSEL, 0, 0); return; }
		const int count = static_cast<int>(SendMessage(combo, CB_GETCOUNT, 0, 0));
		for (int index = 1; index < count; ++index)
		{
			char text[32] = {};
			SendMessageA(combo, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(text));
			if (_stricmp(text, protocol.c_str()) == 0)
			{
				SendMessage(combo, CB_SETCURSEL, index, 0);
				return;
			}
		}
	}

	void ClearCapcodeEditor(HWND dialog, CapcodeDialogState* state)
	{
		state->editingId = 0;
		SelectProtocol(GetDlgItem(dialog, IDC_CAPCODE_PROTOCOL), std::string());
		SelectFilterType(GetDlgItem(dialog, IDC_CAPCODE_FILTER_TYPE), Profile.filter_default_type);
		SetDlgItemTextA(dialog, IDC_CAPCODE_ADDRESS, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_NAME, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_AGENCY, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_NOTES, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_FILTER_TEXT, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_SEP_FILE1, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_SEP_FILE2, "");
		SetDlgItemTextA(dialog, IDC_CAPCODE_SEP_FILE3, "");
		CheckDlgButton(dialog, IDC_CAPCODE_FILTER, BST_CHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_REJECT, BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_MATCH_EXACT, BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_SHOW_LABEL, BST_CHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_MONITOR_ONLY, BST_UNCHECKED);
		SelectOutputRoutes(dialog, 0);
		CheckDlgButton(dialog, IDC_CAPCODE_SEP_ENABLE, BST_UNCHECKED);
		SendDlgItemMessage(dialog, IDC_CAPCODE_AGENCY_POSITION, CB_SETCURSEL,
			PDW_AGENCY_LABEL_HIDDEN, 0);
		SendDlgItemMessage(dialog, IDC_CAPCODE_LABEL_COLOR, CB_SETCURSEL, 0, 0);
		SetDlgItemTextA(dialog, IDC_CAPCODE_HIT_COUNTER, "Number of hits: 0");
		state->selectedColor = RGB(0, 102, 204);
		UpdateEntryControlEnables(dialog);
		SetDlgItemTextA(dialog, IDC_CAPCODE_STATUS,
			"Enter a capcode filter, or choose Text and leave Capcode blank.");
	}

	void RefreshCapcodes(HWND dialog, CapcodeDialogState* state)
	{
		KillTimer(dialog, kCapcodeSearchTimerId);
		std::string error;
		state->entries.clear();
		HWND list = GetDlgItem(dialog, IDC_CAPCODE_LIST);
		const std::string searchQuery = ControlText(dialog, IDC_CAPCODE_SEARCH);
		const bool querySucceeded = MessageArchiveListCapcodes(searchQuery, state->entries, error);
		const BOOL suspendRedraw = IsWindowVisible(dialog);
		if (suspendRedraw) SendMessage(list, WM_SETREDRAW, FALSE, 0);
		ListView_DeleteAllItems(list);
		if (!querySucceeded)
		{
			if (suspendRedraw)
			{
				SendMessage(list, WM_SETREDRAW, TRUE, 0);
				RedrawWindow(list, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
			}
			SetCapcodeStatus(dialog, error);
			return;
		}
		ListView_SetItemCount(list, static_cast<int>(state->entries.size()));
		static const char* const types[] = { "Auto", "FLEX", "POCSAG", "Text", "ERMES", "ACARS", "MOBITEX" };
		static const std::string kAny("Any");
		static const std::string kYes("Yes");
		static const std::string kNo("No");
		static const std::string kLegacy("Legacy");
		static const std::string kEmpty;
		for (std::size_t index = 0; index < state->entries.size(); ++index)
		{
			const pdw::archive::CapcodeEntry& entry = state->entries[index];
			const int row = static_cast<int>(index);
			InsertListText(list, row, 0, entry.protocol.empty() ? kAny : entry.protocol);
			InsertListText(list, row, 1, entry.address);
			InsertListText(list, row, 2, entry.displayName);
			InsertListText(list, row, 3, entry.agency);
			InsertListText(list, row, 4,
				entry.filterType >= 0 && entry.filterType <= 6 ? std::string(types[entry.filterType]) : std::string("Auto"));
			InsertListText(list, row, 5, entry.matchText);
			InsertListText(list, row, 6, entry.filterEnabled ? kYes : kNo);
			InsertListText(list, row, 7,
				entry.outputRoutingConfigured ? (entry.outputRoutes ? kYes : kNo) : kLegacy);
			char hits[32] = {};
			snprintf(hits, sizeof(hits), "%u", entry.hitCounter);
			InsertListText(list, row, 8, std::string(hits));
			InsertListText(list, row, 9, entry.monitorOnly ? kYes : kEmpty);
			InsertListText(list, row, 10, entry.separateFileEnabled ? kYes : kEmpty);
			InsertListText(list, row, 11, entry.reject ? kYes : kEmpty);
		}
		if (suspendRedraw)
		{
			SendMessage(list, WM_SETREDRAW, TRUE, 0);
			RedrawWindow(list, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
		}
		std::ostringstream status;
		status << state->entries.size() << (searchQuery.empty() ? " capcode directory entries." : " matching capcode directory entries.");
		SetDlgItemTextA(dialog, IDC_CAPCODE_STATUS, status.str().c_str());
	}

	void LoadSelectedCapcode(HWND dialog, CapcodeDialogState* state)
	{
		const int selectedIndex = ListView_GetNextItem(GetDlgItem(dialog, IDC_CAPCODE_LIST), -1, LVNI_SELECTED);
		if (selectedIndex < 0 || static_cast<std::size_t>(selectedIndex) >= state->entries.size()) return;
		const pdw::archive::CapcodeEntry& entry = state->entries[static_cast<std::size_t>(selectedIndex)];
		state->editingId = entry.id;
		SelectProtocol(GetDlgItem(dialog, IDC_CAPCODE_PROTOCOL), entry.protocol);
		SelectFilterType(GetDlgItem(dialog, IDC_CAPCODE_FILTER_TYPE), entry.filterType);
		SetUtf8Control(dialog, IDC_CAPCODE_ADDRESS, entry.address);
		SetUtf8Control(dialog, IDC_CAPCODE_NAME, entry.displayName);
		SetUtf8Control(dialog, IDC_CAPCODE_AGENCY, entry.agency);
		SetUtf8Control(dialog, IDC_CAPCODE_NOTES, entry.notes);
		SetUtf8Control(dialog, IDC_CAPCODE_FILTER_TEXT, entry.matchText);
		SetUtf8Control(dialog, IDC_CAPCODE_SEP_FILE1, entry.separateFile1);
		SetUtf8Control(dialog, IDC_CAPCODE_SEP_FILE2, entry.separateFile2);
		SetUtf8Control(dialog, IDC_CAPCODE_SEP_FILE3, entry.separateFile3);
		CheckDlgButton(dialog, IDC_CAPCODE_FILTER, entry.filterEnabled ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_REJECT, entry.reject ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_MATCH_EXACT, entry.matchExactMessage ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_SHOW_LABEL, entry.showFilterLabel ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_CAPCODE_MONITOR_ONLY, entry.monitorOnly ? BST_CHECKED : BST_UNCHECKED);
		SelectOutputRoutes(dialog, entry.outputRoutes, entry.outputRoutingConfigured);
		CheckDlgButton(dialog, IDC_CAPCODE_SEP_ENABLE, entry.separateFileEnabled ? BST_CHECKED : BST_UNCHECKED);
		SendDlgItemMessage(dialog, IDC_CAPCODE_AGENCY_POSITION, CB_SETCURSEL,
			entry.agencyLabelPosition >= PDW_AGENCY_LABEL_HIDDEN &&
			entry.agencyLabelPosition <= PDW_AGENCY_LABEL_AFTER ?
			entry.agencyLabelPosition : PDW_AGENCY_LABEL_HIDDEN, 0);
		SendDlgItemMessage(dialog, IDC_CAPCODE_LABEL_COLOR, CB_SETCURSEL,
			(entry.labelColor >= 0 && entry.labelColor <= 16) ? entry.labelColor : 0, 0);
		std::ostringstream hitText;
		hitText << "Number of hits: " << entry.hitCounter;
		if (!entry.lastHitDate.empty() || !entry.lastHitTime.empty())
			hitText << " - last: " << entry.lastHitDate << ' ' << entry.lastHitTime;
		SetUtf8Control(dialog, IDC_CAPCODE_HIT_COUNTER, hitText.str());
		state->selectedColor = entry.color;
		UpdateEntryControlEnables(dialog);
	}

	bool ChooseCsvPath(HWND dialog, bool save, char* path, std::size_t pathSize)
	{
		path[0] = '\0';
		static const char filter[] = "CSV files (*.csv)\0*.csv\0All files (*.*)\0*.*\0\0";
		OPENFILENAMEA choice = {};
		choice.lStructSize = sizeof(choice);
		choice.hwndOwner = dialog;
		choice.lpstrFilter = filter;
		choice.lpstrFile = path;
		choice.nMaxFile = static_cast<DWORD>(pathSize);
		choice.lpstrDefExt = "csv";
		choice.Flags = OFN_EXPLORER | OFN_HIDEREADONLY |
			(save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
		return (save ? GetSaveFileNameA(&choice) : GetOpenFileNameA(&choice)) != FALSE;
	}

	enum HistoryCsvPathChoice
	{
		HISTORY_CSV_PATH_CANCELLED = 0,
		HISTORY_CSV_PATH_SELECTED = 1,
		HISTORY_CSV_PATH_FAILED = 2
	};

	void BuildDefaultHistoryCsvName(char* path, std::size_t pathSize)
	{
		SYSTEMTIME now = {};
		GetLocalTime(&now);
		_snprintf_s(path, pathSize, _TRUNCATE,
			"PDW-message-history-%04u%02u%02u-%02u%02u%02u.csv",
			static_cast<unsigned int>(now.wYear), static_cast<unsigned int>(now.wMonth),
			static_cast<unsigned int>(now.wDay), static_cast<unsigned int>(now.wHour),
			static_cast<unsigned int>(now.wMinute), static_cast<unsigned int>(now.wSecond));
	}

	HistoryCsvPathChoice ChooseHistoryCsvPath(HWND dialog, char* path,
		std::size_t pathSize, std::string& error)
	{
		error.clear();
		BuildDefaultHistoryCsvName(path, pathSize);
		static const char filter[] = "CSV files (*.csv)\0*.csv\0All files (*.*)\0*.*\0\0";
		OPENFILENAMEA choice = {};
		choice.lStructSize = sizeof(choice);
		choice.hwndOwner = dialog;
		choice.lpstrFilter = filter;
		choice.nFilterIndex = 1;
		choice.lpstrFile = path;
		choice.nMaxFile = static_cast<DWORD>(pathSize);
		choice.lpstrInitialDir = szPath;
		choice.lpstrTitle = "Export Message History";
		choice.lpstrDefExt = "csv";
		choice.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST |
			OFN_NOCHANGEDIR | OFN_OVERWRITEPROMPT;
		if (GetSaveFileNameA(&choice)) return HISTORY_CSV_PATH_SELECTED;
		const DWORD dialogError = CommDlgExtendedError();
		if (!dialogError) return HISTORY_CSV_PATH_CANCELLED;
		char detail[160] = {};
		snprintf(detail, sizeof(detail),
			"Windows could not open the Save dialog (common-dialog error 0x%08lX).",
			static_cast<unsigned long>(dialogError));
		error = detail;
		return HISTORY_CSV_PATH_FAILED;
	}

	bool NormalizeExportPath(const std::string& path, std::string& normalized)
	{
		char fullPath[MAX_PATH] = {};
		char* filePart = NULL;
		const DWORD fullLength = GetFullPathNameA(path.c_str(),
			static_cast<DWORD>(_countof(fullPath)), fullPath, &filePart);
		if (!fullLength || fullLength >= _countof(fullPath)) return false;

		char longPath[MAX_PATH] = {};
		const DWORD longLength = GetLongPathNameA(fullPath, longPath,
			static_cast<DWORD>(_countof(longPath)));
		if (longLength && longLength < _countof(longPath)) normalized = longPath;
		else if (filePart)
		{
			// The destination normally does not exist yet, so resolve its existing
			// directory separately. This still makes an 8.3 directory alias compare
			// equal to the configured archive and SQLite sidecar paths.
			const std::string directory(fullPath,
				static_cast<std::size_t>(filePart - fullPath));
			char longDirectory[MAX_PATH] = {};
			const DWORD directoryLength = GetLongPathNameA(directory.c_str(),
				longDirectory, static_cast<DWORD>(_countof(longDirectory)));
			if (directoryLength && directoryLength < _countof(longDirectory))
			{
				normalized = longDirectory;
				if (!normalized.empty() && normalized[normalized.size() - 1] != '\\')
					normalized += '\\';
				normalized += filePart;
			}
			else normalized = fullPath;
		}
		else normalized = fullPath;
		std::replace(normalized.begin(), normalized.end(), '/', '\\');
		return true;
	}

	bool IsAbsolutePdwPath(const std::string& path)
	{
		return (path.size() >= 2 && path[1] == ':') ||
			(path.size() >= 2 && path[0] == '\\' && path[1] == '\\');
	}

	bool ValidateHistoryExportDestination(const std::string& chosenPath,
		std::string& destination, std::string& error)
	{
		error.clear();
		if (!NormalizeExportPath(chosenPath, destination))
		{
			error = "The selected CSV path is too long or could not be resolved.";
			return false;
		}

		const std::string configuredArchive = Profile.messageArchivePath;
		if (configuredArchive.empty()) return true;
		std::string archivePath = configuredArchive;
		if (!IsAbsolutePdwPath(archivePath))
		{
			archivePath = szPath;
			if (!archivePath.empty() && archivePath[archivePath.size() - 1] != '\\')
				archivePath += '\\';
			archivePath += configuredArchive;
		}
		std::string normalizedArchive;
		if (!NormalizeExportPath(archivePath, normalizedArchive))
		{
			error = "PDW could not verify that the CSV path is separate from the message archive.";
			return false;
		}

		if (_stricmp(destination.c_str(), normalizedArchive.c_str()) == 0 ||
			_stricmp(destination.c_str(), (normalizedArchive + "-wal").c_str()) == 0 ||
			_stricmp(destination.c_str(), (normalizedArchive + "-shm").c_str()) == 0 ||
			_stricmp(destination.c_str(), (normalizedArchive + "-journal").c_str()) == 0)
		{
			error = "Choose a different file. A CSV export cannot overwrite the message archive database or its SQLite sidecar files.";
			return false;
		}
		return true;
	}

	void SetHistoryStatus(HWND dialog, const std::string& status)
	{
		SetUtf8Control(dialog, IDC_HISTORY_STATUS, status);
		HWND statusControl = GetDlgItem(dialog, IDC_HISTORY_STATUS);
		if (statusControl)
			NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, statusControl, OBJID_CLIENT, CHILDID_SELF);
	}

	void ShowHistoryExportError(HWND dialog, const std::string& error)
	{
		SetHistoryStatus(dialog, "CSV export failed: " + error);
		const std::string message = Utf8ToPdw(
			"The message history could not be exported.\r\n\r\n" + error);
		MessageBoxA(dialog, message.c_str(), "PDW Message History", MB_OK | MB_ICONERROR);
	}

	bool CreateSiblingTemporaryFile(const std::string& destination,
		char* temporaryPath, std::size_t temporaryPathSize, std::string& error)
	{
		if (temporaryPathSize < MAX_PATH)
		{
			error = "PDW could not prepare a temporary CSV path.";
			return false;
		}
		const std::string::size_type separator = destination.find_last_of("\\/");
		if (separator == std::string::npos)
		{
			error = "The selected CSV folder could not be resolved.";
			return false;
		}
		const std::string directory = destination.substr(0, separator + 1);
		if (!GetTempFileNameA(directory.c_str(), "PDW", 0, temporaryPath))
		{
			char detail[224] = {};
			snprintf(detail, sizeof(detail),
				"PDW could not create a temporary export file in the selected folder (Windows error %lu). Check that the folder is writable.",
				static_cast<unsigned long>(GetLastError()));
			error = detail;
			return false;
		}
		return true;
	}

	bool WriteHistoryCsvAtomically(HWND dialog, const std::string& destination,
		int& exported, std::string& error)
	{
		exported = 0;
		error.clear();
		char temporaryPath[MAX_PATH] = {};
		if (!CreateSiblingTemporaryFile(destination, temporaryPath,
			_countof(temporaryPath), error)) return false;

		std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
		if (!output)
		{
			DeleteFileA(temporaryPath);
			error = "PDW could not open the temporary CSV file. Check that the selected folder is writable.";
			return false;
		}

		const pdw::archive::HistoryQuery query = HistoryQueryFromDialog(dialog, 500, 0);
		const auto state = reinterpret_cast<HistoryDialogState*>(GetWindowLongPtr(dialog, GWLP_USERDATA));
		if (!state || !MessageArchiveExportHistoryCsv(query, output, exported, error, &state->review))
		{
			output.close();
			DeleteFileA(temporaryPath);
			if (error.empty()) error = "PDW could not read the matching message history.";
			return false;
		}

		output.flush();
		const bool flushed = output.good();
		output.close();
		if (!flushed || output.fail())
		{
			DeleteFileA(temporaryPath);
			error = "PDW could not finish writing the CSV file. Check available disk space and folder permissions.";
			return false;
		}

		if (!MoveFileExA(temporaryPath, destination.c_str(),
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			const DWORD moveError = GetLastError();
			DeleteFileA(temporaryPath);
			char detail[256] = {};
			snprintf(detail, sizeof(detail),
				"PDW could not replace the selected CSV file (Windows error %lu). The existing file was left unchanged; close it in other programs and try again.",
				static_cast<unsigned long>(moveError));
			error = detail;
			return false;
		}
		return true;
	}

	class HistoryExportUiGuard
	{
	public:
		explicit HistoryExportUiGuard(HWND dialog) : dialog_(dialog),
			button_(GetDlgItem(dialog, IDC_HISTORY_EXPORT)), previousCursor_(NULL)
		{
			EnableWindow(button_, FALSE);
			previousCursor_ = SetCursor(LoadCursor(NULL, IDC_WAIT));
			SetHistoryStatus(dialog_, "Exporting all matching messages...");
			UpdateWindow(dialog_);
		}

		~HistoryExportUiGuard()
		{
			EnableWindow(button_, TRUE);
			SetCursor(previousCursor_ ? previousCursor_ : LoadCursor(NULL, IDC_ARROW));
			if (button_) SetFocus(button_);
		}

	private:
		HistoryExportUiGuard(const HistoryExportUiGuard&);
		HistoryExportUiGuard& operator=(const HistoryExportUiGuard&);
		HWND dialog_;
		HWND button_;
		HCURSOR previousCursor_;
	};

	void ExportHistoryCsv(HWND dialog)
	{
		char chosenPath[MAX_PATH] = {};
		std::string error;
		const HistoryCsvPathChoice choice = ChooseHistoryCsvPath(dialog, chosenPath,
			_countof(chosenPath), error);
		if (choice == HISTORY_CSV_PATH_CANCELLED) return;
		if (choice == HISTORY_CSV_PATH_FAILED)
		{
			ShowHistoryExportError(dialog, error);
			return;
		}

		std::string destination;
		if (!ValidateHistoryExportDestination(chosenPath, destination, error))
		{
			ShowHistoryExportError(dialog, error);
			return;
		}

		int exported = 0;
		bool succeeded = false;
		{
			HistoryExportUiGuard progress(dialog);
			succeeded = WriteHistoryCsvAtomically(dialog, destination, exported, error);
		}
		if (!succeeded)
		{
			ShowHistoryExportError(dialog, error);
			return;
		}

		char status[128] = {};
		snprintf(status, sizeof(status),
			"Exported %d matching messages as UTF-8 CSV.", exported);
		SetHistoryStatus(dialog, status);
	}

	void ImportCapcodes(HWND dialog, CapcodeDialogState* state)
	{
		char path[MAX_PATH] = {};
		if (!ChooseCsvPath(dialog, false, path, sizeof(path))) return;
		std::ifstream input(path, std::ios::binary);
		if (!input) { MessageBoxA(dialog, "The CSV file could not be opened.", "PDW Capcode Directory", MB_ICONERROR); return; }
		std::vector<pdw::archive::CapcodeEntry> entries;
		int rejected = 0;
		std::string parseError;
		if (!pdw::archive::ReadCapcodeDirectoryCsv(input, entries, rejected, parseError))
		{
			MessageBoxA(dialog, parseError.c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		pdw::archive::CapcodeImportStats importStats;
		std::string importError;
		if (!MessageArchiveImportCapcodes(entries, importStats, importError))
		{
			MessageBoxA(dialog, importError.c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		RefreshCapcodes(dialog, state);
		std::ostringstream status;
		status << "Added " << importStats.added << ", updated " << importStats.updated;
		if (importStats.duplicatesDiscarded)
			status << "; discarded " << importStats.duplicatesDiscarded << " duplicate capcodes";
		if (rejected) status << "; rejected " << rejected << " invalid rows";
		status << '.';
		SetDlgItemTextA(dialog, IDC_CAPCODE_STATUS, status.str().c_str());
	}

	void AddMissingCapcodes(HWND dialog, CapcodeDialogState* state)
	{
		char path[MAX_PATH] = {};
		if (!ChooseCsvPath(dialog, false, path, sizeof(path))) return;
		std::ifstream input(path, std::ios::binary);
		if (!input) { MessageBoxA(dialog, "The CSV file could not be opened.", "PDW Capcode Directory", MB_ICONERROR); return; }
		std::vector<pdw::archive::CapcodeEntry> entries;
		int malformed = 0;
		std::string parseError;
		if (!pdw::archive::ReadCapcodeDirectoryCsv(input, entries, malformed, parseError))
		{
			MessageBoxA(dialog, parseError.c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		pdw::archive::CapcodeAddMissingStats importStats;
		std::string importError;
		if (!MessageArchiveAddMissingCapcodes(entries, importStats, importError))
		{
			MessageBoxA(dialog, Utf8ToPdw(importError).c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		RefreshCapcodes(dialog, state);
		std::ostringstream status;
		status << "Added " << importStats.added << "; skipped "
			<< malformed + importStats.skippedUnsupported << " unsupported or malformed; already present "
			<< importStats.skippedExisting << '.';
		SetDlgItemTextA(dialog, IDC_CAPCODE_STATUS, status.str().c_str());
	}

	void ExportCapcodes(HWND dialog, CapcodeDialogState* state)
	{
		const std::string activeSearch = ControlText(dialog, IDC_CAPCODE_SEARCH);
		bool exportFilteredSubset = false;
		std::vector<pdw::archive::CapcodeEntry> fullEntries;
		const std::vector<pdw::archive::CapcodeEntry>* exportEntries = &state->entries;
		if (!activeSearch.empty())
		{
			const int answer = MessageBoxA(dialog,
				"A search filter is active in the Capcode Directory.\r\n\r\n"
				"Click Yes to export the entire Capcode Directory (recommended for backups).\r\n"
				"Click No to export only the currently listed search results.\r\n"
				"Click Cancel to abort.",
				"PDW Capcode Directory", MB_YESNOCANCEL | MB_ICONQUESTION);
			if (answer == IDCANCEL) return;
			if (answer == IDYES)
			{
				std::string listError;
				if (!MessageArchiveListCapcodes(std::string(), fullEntries, listError))
				{
					MessageBoxA(dialog, Utf8ToPdw(listError).c_str(), "PDW Capcode Directory", MB_ICONERROR);
					return;
				}
				exportEntries = &fullEntries;
			}
			else
			{
				exportFilteredSubset = true;
			}
		}

		char path[MAX_PATH] = {};
		if (!ChooseCsvPath(dialog, true, path, sizeof(path))) return;
		std::string destination;
		std::string error;
		if (!ValidateHistoryExportDestination(path, destination, error))
		{
			MessageBoxA(dialog, Utf8ToPdw(error).c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		char temporaryPath[MAX_PATH] = {};
		if (!CreateSiblingTemporaryFile(destination, temporaryPath, _countof(temporaryPath), error))
		{
			MessageBoxA(dialog, Utf8ToPdw(error).c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
		if (!output)
		{
			DeleteFileA(temporaryPath);
			MessageBoxA(dialog, "The CSV file could not be written.", "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		if (!pdw::archive::WriteCapcodeDirectoryCsv(*exportEntries, output, error))
		{
			output.close();
			DeleteFileA(temporaryPath);
			MessageBoxA(dialog, error.c_str(), "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		output.flush();
		const bool flushed = output.good();
		output.close();
		if (!flushed || output.fail() || !MoveFileExA(temporaryPath, destination.c_str(),
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			DeleteFileA(temporaryPath);
			MessageBoxA(dialog, "PDW could not finish replacing the Capcode Directory CSV file.", "PDW Capcode Directory", MB_ICONERROR);
			return;
		}
		char status[160] = {};
		snprintf(status, sizeof(status),
			exportFilteredSubset ?
				"Exported %lu filtered capcode directory entries as UTF-8 CSV." :
				"Exported %lu capcode directory entries as UTF-8 CSV.",
			static_cast<unsigned long>(exportEntries->size()));
		SetCapcodeStatus(dialog, status);
	}

	void CopySelectedCapcode(HWND dialog, CapcodeDialogState* state)
	{
		std::string value;
		const int selectedIndex = ListView_GetNextItem(GetDlgItem(dialog, IDC_CAPCODE_LIST), -1, LVNI_SELECTED);
		if (selectedIndex >= 0 && static_cast<std::size_t>(selectedIndex) < state->entries.size())
		{
			const pdw::archive::CapcodeEntry& entry = state->entries[static_cast<std::size_t>(selectedIndex)];
			value = !entry.address.empty() ? entry.address : entry.matchText;
		}
		if (value.empty()) value = ControlText(dialog, IDC_CAPCODE_ADDRESS);
		if (value.empty()) value = ControlText(dialog, IDC_CAPCODE_FILTER_TEXT);
		if (value.empty())
		{
			SetCapcodeStatus(dialog, "Select a directory entry or enter a capcode to copy.");
			return;
		}
		if (!CopyUtf8ToClipboard(dialog, value))
		{
			SetCapcodeStatus(dialog, "Windows Clipboard is busy; try copying again.");
			return;
		}
		SetCapcodeStatus(dialog, "Copied \"" + value + "\" to clipboard.");
	}

	void LayoutHistory(HWND dialog)
	{
		const pdw::display::ReviewGrid grid(dialog);
		if (!grid.width || !grid.height) return;
		const int inner = grid.width - 24;
		const bool compact = grid.width < 440;
		grid.Place(IDC_HISTORY_STATUS, 12, 10, inner - 110, 25);
		grid.Place(IDC_HISTORY_STORAGE, grid.width - 115, 8, 103, 25);
		const int searchWidth = compact ? inner - 62 : inner - 308;
		grid.Place(IDC_HISTORY_SEARCH_LABEL, 12, 40, searchWidth, 12);
		grid.Place(IDC_HISTORY_SEARCH, 12, 53, searchWidth, 25);
		grid.Place(IDC_HISTORY_FILTERED, grid.width - 68, 53, 56, 25);
		const int filtersTop = compact ? 84 : 40;
		const int filtersLeft = compact ? 12 : 18 + searchWidth;
		const int filtersWidth = compact ? inner : 240;
		const int fields[] = {IDC_HISTORY_PROTOCOL, IDC_HISTORY_RANGE, IDC_HISTORY_ASSEMBLY};
		const int labels[] = {IDC_HISTORY_PROTOCOL_LABEL, IDC_HISTORY_RANGE_LABEL, IDC_HISTORY_ASSEMBLY_LABEL};
		RECT fieldSize{};
		GetWindowRect(GetDlgItem(dialog, IDC_HISTORY_SEARCH), &fieldSize);
		for (int index = 0; index < 3; ++index)
		{
			const int left = filtersLeft + index * (filtersWidth + 6) / 3;
			const int end = filtersLeft + (index + 1) * (filtersWidth + 6) / 3 - 6;
			grid.Place(labels[index], left, filtersTop, end - left, 12);
			grid.Place(fields[index], left, filtersTop + 13, end - left, 160);
			const HWND combo = GetDlgItem(dialog, fields[index]);
			RECT bounds{};
			GetWindowRect(combo, &bounds);
			const int difference = (fieldSize.bottom - fieldSize.top) - (bounds.bottom - bounds.top);
			const LRESULT height = SendMessage(combo, CB_GETITEMHEIGHT, static_cast<WPARAM>(-1), 0);
			if (height != CB_ERR && difference && height + difference > 0)
				SendMessage(combo, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), height + difference);
		}
		const int actionsTop = filtersTop + 45;
		const int actions[] = {IDC_HISTORY_REFRESH, IDC_HISTORY_CLEAR, IDC_HISTORY_COPY, IDC_HISTORY_ADD_CAPCODE, IDC_HISTORY_EXPORT};
		for (int index = 0; index < 5; ++index)
		{
			const int left = 12 + index * (inner + 6) / 5;
			const int end = 12 + (index + 1) * (inner + 6) / 5 - 6;
			grid.Place(actions[index], left, actionsTop, end - left, 25);
		}
		SetDlgItemTextA(dialog, IDC_HISTORY_ADD_CAPCODE, compact ? "&Directory..." : "Open in &Directory...");
		const int footer = grid.height - 34;
		const int listTop = actionsTop + 32;
		const int available = footer - listTop - 26;
		const int detail = (std::max)(30, available / 3);
		grid.Place(IDC_HISTORY_LIST, 12, listTop, inner, available - detail);
		grid.Place(IDC_HISTORY_PREVIEW_LABEL, 12, footer - detail - 20, inner, 12);
		grid.Place(IDC_HISTORY_DETAIL, 12, footer - detail - 7, inner, detail);
		grid.Place(IDC_HISTORY_PREVIOUS, 12, footer, 55, 25);
		grid.Place(IDC_HISTORY_NEXT, 73, footer, 48, 25);
		grid.Place(IDC_HISTORY_PAGE, 127, footer + (compact ? 2 : 7), grid.width - 200, compact ? 23 : 15);
		grid.Place(IDOK, grid.width - 67, footer, 55, 25);
	}

	void FitHistory(HWND dialog)
	{
		MONITORINFO monitor{sizeof(monitor)};
		RECT frame{};
		if (GetMonitorInfo(MonitorFromWindow(GetParent(dialog), MONITOR_DEFAULTTONEAREST), &monitor) &&
			GetWindowRect(dialog, &frame))
		{
			const RECT& work = monitor.rcWork;
			SetWindowPos(dialog, nullptr, 0, 0, (std::min)(work.right - work.left, frame.right - frame.left),
				(std::min)(work.bottom - work.top, frame.bottom - frame.top), SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
		}
		CenterWindow(dialog);
		LayoutHistory(dialog);
	}

	void InitializeHistoryList(HWND list)
	{
		ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
		const char* titles[] = {"Received (UTC)", "Assembly", "Capcode", "Name", "Message", "Protocol", "Agency", "Type", "Filter"};
		const int widths[] = {174, 88, 86, 112, 300, 78, 120, 76, 110};
		for (int index = 0; index < static_cast<int>(_countof(titles)); ++index)
			AddListColumn(list, index, titles[index], widths[index]);
	}

	void ShowHistoryDetail(HWND dialog, const HistoryDialogState& state)
	{
		const int selectedIndex = ListView_GetNextItem(GetDlgItem(dialog, IDC_HISTORY_LIST), -1, LVNI_SELECTED);
		const bool valid = selectedIndex >= 0 && static_cast<std::size_t>(selectedIndex) < state.rows.size();
		EnableWindow(GetDlgItem(dialog, IDC_HISTORY_COPY), valid);
		EnableWindow(GetDlgItem(dialog, IDC_HISTORY_ADD_CAPCODE), valid);
		if (!valid) { SetDlgItemTextA(dialog, IDC_HISTORY_DETAIL, ""); return; }
		const auto& row = state.rows[selectedIndex];
		const auto& event = row.event;
		SetUtf8Control(dialog, IDC_HISTORY_DETAIL, event.mode + "  |  " + event.address +
			(row.displayName.empty() ? "" : "  |  " + row.displayName) +
			(event.fragmented ? "  |  Incomplete" : event.assembled ? "  |  Joined" : "") + "\r\n" +
			(event.message.empty() ? "No message text stored." : event.message));
	}

	void RefreshHistory(HWND dialog, HistoryDialogState* state, bool resetPage)
	{
		if (resetPage || state->appliedSearch != ControlText(dialog, IDC_HISTORY_SEARCH))
		{
			state->offset = 0;
			state->review = {};
			state->sinceUtc = HistorySince(dialog, state->review.at);
		}
		pdw::archive::HistoryQuery query =
			HistoryQueryFromDialog(dialog, 200, state->offset);
		state->appliedSearch = query.search;
		std::string error;
		HWND list = GetDlgItem(dialog, IDC_HISTORY_LIST);
		bool loaded = MessageArchiveQueryHistory(query, state->rows, state->total, error, &state->review);
		if (loaded && state->offset && state->rows.empty())
		{
			state->offset = query.offset = 0;
			loaded = MessageArchiveQueryHistory(query, state->rows, state->total, error, &state->review);
		}
		EnableWindow(GetDlgItem(dialog, IDC_HISTORY_EXPORT), loaded);
		if (!loaded)
		{
			state->review = {};
			state->rows.clear();
			state->offset = state->total = 0;
			ListView_DeleteAllItems(list);
			ShowHistoryDetail(dialog, *state);
			EnableWindow(GetDlgItem(dialog, IDC_HISTORY_PREVIOUS), FALSE);
			EnableWindow(GetDlgItem(dialog, IDC_HISTORY_NEXT), FALSE);
			SetDlgItemTextA(dialog, IDC_HISTORY_PAGE, "History unavailable - Refresh to retry");
			SetHistoryStatus(dialog, error);
			return;
		}
		const BOOL suspendRedraw = IsWindowVisible(dialog);
		if (suspendRedraw) SendMessage(list, WM_SETREDRAW, FALSE, 0);
		ListView_DeleteAllItems(list);
		ListView_SetItemCount(list, static_cast<int>(state->rows.size()));
		for (std::size_t index = 0; index < state->rows.size(); ++index)
		{
			const pdw::archive::HistoryRow& row = state->rows[index];
			const int listRow = static_cast<int>(index);
			InsertListText(list, listRow, 0, row.event.timestamp);
			InsertListText(list, listRow, 1, row.event.fragmented ? "Incomplete" : row.event.assembled ? "Joined" : "-");
			InsertListText(list, listRow, 2, row.event.address);
			InsertListText(list, listRow, 3, row.displayName);
			InsertListText(list, listRow, 4, row.event.message);
			InsertListText(list, listRow, 5, row.event.mode);
			InsertListText(list, listRow, 6, row.agency);
			InsertListText(list, listRow, 7, row.event.messageType);
			InsertListText(list, listRow, 8, row.event.filterLabel);
		}
		if (!state->rows.empty()) ListView_SetItemState(list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		ShowHistoryDetail(dialog, *state);
		if (suspendRedraw)
		{
			SendMessage(list, WM_SETREDRAW, TRUE, 0);
			RedrawWindow(list, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
		}
		const int page = state->offset / 200 + 1;
		const int pages = state->total > 0 ? (state->total - 1) / 200 + 1 : 1;
		char pageText[128];
		snprintf(pageText, sizeof(pageText), "Page %d of %d - %d matching messages", page, pages, state->total);
		SetDlgItemTextA(dialog, IDC_HISTORY_PAGE, pageText);
		NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, GetDlgItem(dialog, IDC_HISTORY_PAGE), OBJID_CLIENT, CHILDID_SELF);
		EnableWindow(GetDlgItem(dialog, IDC_HISTORY_PREVIOUS), state->offset > 0);
		EnableWindow(GetDlgItem(dialog, IDC_HISTORY_NEXT), state->total - state->offset > 200);
		SetDlgItemTextA(dialog, IDC_HISTORY_STATUS, MessageArchiveStatusText().c_str());
	}

	std::string CleanClipboardField(const std::string& field)
	{
		std::string cleaned = field;
		for (std::size_t index = 0; index < cleaned.size(); ++index)
		{
			if (cleaned[index] == '\t' || cleaned[index] == '\r' || cleaned[index] == '\n')
				cleaned[index] = ' ';
		}
		return cleaned;
	}

	void CopySelectedHistoryRow(HWND dialog, HistoryDialogState* state)
	{
		const int selectedIndex = ListView_GetNextItem(GetDlgItem(dialog, IDC_HISTORY_LIST), -1, LVNI_SELECTED);
		if (selectedIndex < 0 || static_cast<std::size_t>(selectedIndex) >= state->rows.size())
		{
			SetHistoryStatus(dialog, "Select a message row first to copy it.");
			return;
		}
		const pdw::archive::HistoryRow& row = state->rows[static_cast<std::size_t>(selectedIndex)];
		std::ostringstream line;
		line << CleanClipboardField(row.event.timestamp) << '\t'
			<< CleanClipboardField(row.event.mode) << '\t'
			<< CleanClipboardField(row.event.address) << '\t'
			<< CleanClipboardField(row.displayName) << '\t'
			<< CleanClipboardField(row.agency) << '\t'
			<< CleanClipboardField(row.event.messageType) << '\t'
			<< CleanClipboardField(row.event.message);
		if (!CopyUtf8ToClipboard(dialog, line.str()))
		{
			SetHistoryStatus(dialog, "Windows Clipboard is busy; try copying again.");
			return;
		}
		SetHistoryStatus(dialog, "Copied selected message row to clipboard.");
	}

	bool HistorySettingError(HWND dialog, int control, const char* text)
	{
		SetHistoryStatus(dialog, text);
		SetFocus(GetDlgItem(dialog, control));
		SendDlgItemMessage(dialog, control, EM_SETSEL, 0, -1);
		return false;
	}

	bool ReadHistoryStorage(HWND dialog, UINT& retention, std::string& path)
	{
		BOOL valid = FALSE;
		retention = GetDlgItemInt(dialog, IDC_HISTORY_RETENTION, &valid, FALSE);
		if (!valid || retention < 1 || retention > 3650 ||
			ControlText(dialog, IDC_HISTORY_RETENTION).find_first_not_of("0123456789") != std::string::npos)
			return HistorySettingError(dialog, IDC_HISTORY_RETENTION, "Enter a retention period from 1 to 3650 days.");
		wchar_t input[MESSAGE_ARCHIVE_PATH_LEN + 2]{};
		const int length = GetDlgItemTextW(dialog, IDC_HISTORY_PATH, input, _countof(input));
		if (!length || !input[wcsspn(input, L" \t")])
			return HistorySettingError(dialog, IDC_HISTORY_PATH, "Enter a database path or select Browse.");
		const int bytes = WideCharToMultiByte(CP_ACP, 0, input, length, nullptr, 0, nullptr, nullptr);
		if (length > MESSAGE_ARCHIVE_PATH_LEN || bytes > MESSAGE_ARCHIVE_PATH_LEN)
			return HistorySettingError(dialog, IDC_HISTORY_PATH, "The database path is too long. Choose a shorter path.");
		path.resize(bytes);
		wchar_t restored[MESSAGE_ARCHIVE_PATH_LEN + 1]{};
		if (!bytes || WideCharToMultiByte(CP_ACP, 0, input, length, &path[0], bytes, nullptr, nullptr) != bytes ||
			MultiByteToWideChar(CP_ACP, 0, path.data(), bytes, restored, MESSAGE_ARCHIVE_PATH_LEN) != length ||
			wcscmp(input, restored) != 0)
			return HistorySettingError(dialog, IDC_HISTORY_PATH, "Windows cannot store this path exactly. Choose a different path.");
		return true;
	}

	bool SaveHistorySettings(HWND dialog)
	{
		UINT retention = 0;
		std::string path;
		if (!ReadHistoryStorage(dialog, retention, path)) return false;
		const std::string previousPath = Profile.messageArchivePath;
		const int previousHistoryEnabled = Profile.messageHistoryEnabled;
		const int previousIncludeMessage = Profile.messageHistoryIncludeMessage;
		const unsigned int previousRetentionDays = Profile.messageHistoryRetentionDays;
		const int previousDashboardEnabled = Profile.liveDashboardEnabled;
		std::memcpy(Profile.messageArchivePath, path.c_str(), path.size() + 1);
		Profile.messageHistoryEnabled = IsDlgButtonChecked(dialog, IDC_HISTORY_ENABLE) != 0;
		Profile.messageHistoryIncludeMessage = IsDlgButtonChecked(dialog, IDC_HISTORY_MESSAGE) != 0;
		Profile.messageHistoryRetentionDays = retention;
		if (!Profile.messageHistoryEnabled) Profile.liveDashboardEnabled = 0;
		if (!TryWriteSettings())
		{
			strncpy(Profile.messageArchivePath, previousPath.c_str(),
				sizeof(Profile.messageArchivePath) - 1);
			Profile.messageArchivePath[sizeof(Profile.messageArchivePath) - 1] = '\0';
			Profile.messageHistoryEnabled = previousHistoryEnabled;
			Profile.messageHistoryIncludeMessage = previousIncludeMessage;
			Profile.messageHistoryRetentionDays = previousRetentionDays;
			Profile.liveDashboardEnabled = previousDashboardEnabled;
			SetDlgItemTextA(dialog, IDC_HISTORY_STATUS,
				"Message History settings were not saved; the previous configuration was restored.");
			MessageBoxA(dialog,
				"PDW could not save the Message History settings. The previous history configuration was restored. Choose a writable portable folder or correct PDW.INI permissions, then try again.",
				"PDW Message History", MB_OK | MB_ICONERROR);
			return false;
		}
		MessageArchiveSettingsChanged();
		SetDlgItemTextA(dialog, IDC_HISTORY_STATUS, MessageArchiveStatusText().c_str());
		return true;
	}

	void BrowseHistoryPath(HWND dialog)
	{
		char path[MESSAGE_ARCHIVE_PATH_LEN + 1] = {};
		if (GetWindowTextLengthA(GetDlgItem(dialog, IDC_HISTORY_PATH)) <= MESSAGE_ARCHIVE_PATH_LEN)
			GetDlgItemTextA(dialog, IDC_HISTORY_PATH, path, sizeof(path));
		static const char filter[] = "SQLite databases (*.sqlite3;*.sqlite;*.db)\0*.sqlite3;*.sqlite;*.db\0All files (*.*)\0*.*\0\0";
		OPENFILENAMEA choice = {};
		choice.lStructSize = sizeof(choice);
		choice.hwndOwner = dialog;
		choice.lpstrFilter = filter;
		choice.lpstrFile = path;
		choice.nMaxFile = sizeof(path);
		choice.lpstrDefExt = "sqlite3";
		choice.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
		if (GetSaveFileNameA(&choice)) SetDlgItemTextA(dialog, IDC_HISTORY_PATH, path);
	}

	void PurgeHistory(HWND dialog)
	{
		UINT retention = 0;
		std::string path;
		if (!ReadHistoryStorage(dialog, retention, path)) return;
		if (path != Profile.messageArchivePath)
		{
			HistorySettingError(dialog, IDC_HISTORY_PATH, "The database path has changed. Apply it before purging history.");
			return;
		}
		const auto prompt = "Delete messages older than " + std::to_string(retention) +
			(retention == 1 ? " day" : " days") + " from the current database?\r\n\r\n"
			"This cannot be undone. Capcode directory entries will be kept.";
		if (MessageBoxA(dialog, prompt.c_str(), "PDW Message History", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
		int removed = 0;
		std::string error;
		if (!MessageArchivePurgeHistory(retention, removed, error)) SetHistoryStatus(dialog, error);
		else
		{
			if (removed) SetWindowLongPtr(dialog, GWLP_USERDATA, TRUE);
			SetHistoryStatus(dialog, "Expired messages removed: " + std::to_string(removed) + ".");
		}
	}

	INT_PTR CALLBACK HistoryStorageProc(HWND dialog, UINT message, WPARAM param, LPARAM)
	{
		if (message == WM_INITDIALOG)
		{
			CenterWindow(dialog);
			CheckDlgButton(dialog, IDC_HISTORY_ENABLE, Profile.messageHistoryEnabled ? BST_CHECKED : BST_UNCHECKED);
			CheckDlgButton(dialog, IDC_HISTORY_MESSAGE, Profile.messageHistoryIncludeMessage ? BST_CHECKED : BST_UNCHECKED);
			SetDlgItemInt(dialog, IDC_HISTORY_RETENTION, Profile.messageHistoryRetentionDays, FALSE);
			SetDlgItemTextA(dialog, IDC_HISTORY_PATH, Profile.messageArchivePath);
			SetDlgItemTextA(dialog, IDC_HISTORY_STATUS, MessageArchiveStatusText().c_str());
			return TRUE;
		}
		if (message == WM_COMMAND)
		{
			switch (LOWORD(param))
			{
				case IDC_HISTORY_BROWSE: BrowseHistoryPath(dialog); return TRUE;
				case IDC_HISTORY_PURGE: PurgeHistory(dialog); return TRUE;
				case IDC_HISTORY_SAVE_SETTINGS:
					if (SaveHistorySettings(dialog)) EndDialog(dialog, IDOK);
					return TRUE;
				case IDCANCEL: EndDialog(dialog, GetWindowLongPtr(dialog, GWLP_USERDATA) ? IDOK : IDCANCEL); return TRUE;
			}
		}
		return FALSE;
	}

	void InitializeDirectoryOptions(HWND dialog)
	{
		CheckDlgButton(dialog, IDC_FILTERFILEEN, Profile.filterfile_enabled ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERFILEDATE, Profile.filterfile_use_date ? BST_CHECKED : BST_UNCHECKED);
		SetDlgItemTextA(dialog, IDC_FILTERFILE, Profile.filterfile);
		CheckDlgButton(dialog, IDC_LABELLOG, Profile.LabelLog ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_LABELNEWLINE, Profile.LabelNewline ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERCMDEN, Profile.filter_cmd_file_enabled ? BST_CHECKED : BST_UNCHECKED);
		SetDlgItemTextA(dialog, IDC_FILTERCMDFILE, Profile.filter_cmd);
		SetDlgItemTextA(dialog, IDC_FILTERCMDARGS, Profile.filter_cmd_args);
		CheckDlgButton(dialog, IDC_FILTERTONE, Profile.showtone ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERNUMERIC, Profile.shownumeric ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERBINARYHEX, Profile.showmisc ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERSCOLORS, Profile.FilterWindowColors ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERWINDOWONLY, Profile.filterwindowonly ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERBEEP, Profile.filterbeep ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(dialog, IDC_FILTERSEXTRA, Profile.FilterWindowExtra ? BST_CHECKED : BST_UNCHECKED);
		PopulateFilterTypeCombo(GetDlgItem(dialog, IDC_FILTERDEFTYPE));
		SelectFilterType(GetDlgItem(dialog, IDC_FILTERDEFTYPE), Profile.filter_default_type);
		for (int column = 1; column <= 7; ++column)
			CheckDlgButton(dialog, IDC_FILTERLOGCOLUMN + column,
				strchr(Profile.ColFilterfile, '0' + column) ? BST_CHECKED : BST_UNCHECKED);
	}

	void UpdateDirectoryOptionEnables(HWND dialog)
	{
		const BOOL fileEnabled = Checked(dialog, IDC_FILTERFILEEN) ? TRUE : FALSE;
		EnableWindow(GetDlgItem(dialog, IDC_FILTERFILE), fileEnabled);
		EnableWindow(GetDlgItem(dialog, IDC_FILTERBROWSE), fileEnabled);
		EnableWindow(GetDlgItem(dialog, IDC_FILTERFILEDATE), fileEnabled);
		const BOOL commandEnabled = Checked(dialog, IDC_FILTERCMDEN) ? TRUE : FALSE;
		EnableWindow(GetDlgItem(dialog, IDC_FILTERCMDFILE), commandEnabled);
		EnableWindow(GetDlgItem(dialog, IDC_FILTERCMDBROWSE), commandEnabled);
		EnableWindow(GetDlgItem(dialog, IDC_FILTERCMDARGS), commandEnabled);
	}

	void UpdateDirectoryExtraColumns(HWND dialog)
	{
		HWND list = GetDlgItem(dialog, IDC_CAPCODE_LIST);
		const bool show = Checked(dialog, IDC_FILTERSEXTRA);
		const int widths[3] = { 46, 46, 52 };
		for (int column = 9; column <= 11; ++column)
			ListView_SetColumnWidth(list, column, show ? PdwWindowScale(list, widths[column - 9]) : 0);
	}

	bool SaveDirectoryOptions(HWND dialog)
	{
		char selectedColumns[10] = {};
		for (int column = 1; column <= 7; ++column)
		{
			if (!Checked(dialog, IDC_FILTERLOGCOLUMN + column)) continue;
			const std::size_t length = strlen(selectedColumns);
			selectedColumns[length] = static_cast<char>('0' + column);
			selectedColumns[length + 1] = '\0';
		}
		if (!selectedColumns[0])
		{
			MessageBoxA(dialog, "Select at least one column for filter and separate CSV files.",
				"PDW Capcode Directory", MB_OK | MB_ICONWARNING);
			return false;
		}
		if (Checked(dialog, IDC_FILTERFILEEN) && !Checked(dialog, IDC_FILTERFILEDATE) &&
			ControlText(dialog, IDC_FILTERFILE).empty())
		{
			MessageBoxA(dialog, "Choose a filter CSV file, or enable date-based filenames.",
				"PDW Capcode Directory", MB_OK | MB_ICONWARNING);
			return false;
		}
		if (Checked(dialog, IDC_FILTERCMDEN) && ControlText(dialog, IDC_FILTERCMDFILE).empty())
		{
			MessageBoxA(dialog, "Choose the command file before enabling filter commands.",
				"PDW Capcode Directory", MB_OK | MB_ICONWARNING);
			return false;
		}
		const std::string filterFile = Utf8ToPdw(ControlText(dialog, IDC_FILTERFILE));
		const std::string commandFile = Utf8ToPdw(ControlText(dialog, IDC_FILTERCMDFILE));
		const std::string commandArgs = Utf8ToPdw(ControlText(dialog, IDC_FILTERCMDARGS));
		if (Checked(dialog, IDC_FILTERCMDEN) && IsShellScriptCommand(commandFile) &&
			HasUntrustedCommandPlaceholder(commandArgs))
		{
			MessageBoxA(dialog,
				"Batch scripts (.bat/.cmd) and cmd.exe cannot safely receive message or label placeholders (%1-%8). Use a compiled executable (.exe) instead.",
				"PDW Capcode Directory", MB_OK | MB_ICONWARNING);
			return false;
		}
		const int defaultFilterType = SelectedFilterType(GetDlgItem(dialog, IDC_FILTERDEFTYPE));
		{
			PdwSignalDecoderStateGuard guard;
			/* ::pFilterFile declared at file scope */
			if (pFilterFile)
			{
				fclose(pFilterFile);
				pFilterFile = NULL;
			}
			Profile.filterfile_enabled = Checked(dialog, IDC_FILTERFILEEN) ? 1 : 0;
			Profile.filterfile_use_date = Checked(dialog, IDC_FILTERFILEDATE) ? 1 : 0;
			strncpy(Profile.filterfile, filterFile.c_str(), sizeof(Profile.filterfile) - 1);
			Profile.filterfile[sizeof(Profile.filterfile) - 1] = '\0';
			Profile.LabelLog = Checked(dialog, IDC_LABELLOG) ? 1 : 0;
			Profile.LabelNewline = Checked(dialog, IDC_LABELNEWLINE) ? 1 : 0;
			Profile.filter_cmd_file_enabled = Checked(dialog, IDC_FILTERCMDEN) ? 1 : 0;
			strncpy(Profile.filter_cmd, commandFile.c_str(), sizeof(Profile.filter_cmd) - 1);
			Profile.filter_cmd[sizeof(Profile.filter_cmd) - 1] = '\0';
			strncpy(Profile.filter_cmd_args, commandArgs.c_str(), sizeof(Profile.filter_cmd_args) - 1);
			Profile.filter_cmd_args[sizeof(Profile.filter_cmd_args) - 1] = '\0';
			Profile.showtone = Checked(dialog, IDC_FILTERTONE) ? 1u : 0u;
			Profile.shownumeric = Checked(dialog, IDC_FILTERNUMERIC) ? 1u : 0u;
			Profile.showmisc = Checked(dialog, IDC_FILTERBINARYHEX) ? 1u : 0u;
			Profile.FilterWindowColors = Checked(dialog, IDC_FILTERSCOLORS) ? 1 : 0;
			Profile.filterwindowonly = Checked(dialog, IDC_FILTERWINDOWONLY) ? 1u : 0u;
			Profile.filterbeep = Checked(dialog, IDC_FILTERBEEP) ? 1u : 0u;
			Profile.FilterWindowExtra = Checked(dialog, IDC_FILTERSEXTRA) ? 1 : 0;
			Profile.filter_default_type = defaultFilterType;
			strcpy(Profile.ColFilterfile, selectedColumns);
		}
		if (!TryWriteSettings())
		{
			SetDlgItemTextA(dialog, IDC_CAPCODE_STATUS,
				"Shared settings were applied in memory, but PDW.INI could not be written.");
			MessageBoxA(dialog,
				"PDW could not write PDW.INI. Check folder permissions and disk space.",
				"PDW Capcode Directory", MB_OK | MB_ICONERROR);
			return false;
		}
		UpdateDirectoryExtraColumns(dialog);
		SetDlgItemTextA(dialog, IDC_CAPCODE_STATUS,
			"Shared CSV, display, command and general settings saved.");
		return true;
	}

	bool ChooseOutputCsv(HWND dialog, int control)
	{
		char path[MAX_PATH] = {};
		if (!ChooseCsvPath(dialog, true, path, sizeof(path))) return false;
		SetDlgItemTextA(dialog, control, path);
		return true;
	}

	void ChooseCommandFile(HWND dialog)
	{
		char path[MAX_PATH] = {};
		static const char filter[] = "Programs (*.exe;*.com)\0*.exe;*.com\0All files (*.*)\0*.*\0\0";
		OPENFILENAMEA choice = {};
		choice.lStructSize = sizeof(choice);
		choice.hwndOwner = dialog;
		choice.lpstrFilter = filter;
		choice.lpstrFile = path;
		choice.nMaxFile = sizeof(path);
		choice.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
		if (GetOpenFileNameA(&choice)) SetDlgItemTextA(dialog, IDC_FILTERCMDFILE, path);
	}

	pdw::archive::CapcodeEntry EntryFromDialog(HWND dialog, CapcodeDialogState* state)
	{
		pdw::archive::CapcodeEntry entry;
		for (std::vector<pdw::archive::CapcodeEntry>::const_iterator existing = state->entries.begin();
			existing != state->entries.end(); ++existing)
		{
			if (existing->id == state->editingId) { entry = *existing; break; }
		}
		entry.id = state->editingId;
		entry.protocol = SelectedProtocol(GetDlgItem(dialog, IDC_CAPCODE_PROTOCOL));
		entry.filterType = SelectedFilterType(GetDlgItem(dialog, IDC_CAPCODE_FILTER_TYPE));
		entry.address = ControlText(dialog, IDC_CAPCODE_ADDRESS);
		entry.displayName = ControlText(dialog, IDC_CAPCODE_NAME);
		entry.agency = ControlText(dialog, IDC_CAPCODE_AGENCY);
		entry.notes = ControlText(dialog, IDC_CAPCODE_NOTES);
		entry.matchText = ControlText(dialog, IDC_CAPCODE_FILTER_TEXT);
		entry.filterLabel = entry.displayName;
		entry.enabled = true;
		entry.filterEnabled = Checked(dialog, IDC_CAPCODE_FILTER);
		entry.outputRoutingConfigured = true;
		entry.outputRoutes = SelectedOutputRoutes(dialog);
		entry.reject = Checked(dialog, IDC_CAPCODE_REJECT);
		entry.matchExactMessage = Checked(dialog, IDC_CAPCODE_MATCH_EXACT);
		entry.showFilterLabel = Checked(dialog, IDC_CAPCODE_SHOW_LABEL);
		entry.commandEnabled = true;
		entry.monitorOnly = Checked(dialog, IDC_CAPCODE_MONITOR_ONLY);
		entry.emailEnabled = (entry.outputRoutes & PDW_OUTPUT_ROUTE_EMAIL) != 0;
		entry.separateFileEnabled = Checked(dialog, IDC_CAPCODE_SEP_ENABLE);
		entry.separateFile1 = ControlText(dialog, IDC_CAPCODE_SEP_FILE1);
		entry.separateFile2 = ControlText(dialog, IDC_CAPCODE_SEP_FILE2);
		entry.separateFile3 = ControlText(dialog, IDC_CAPCODE_SEP_FILE3);
		const int labelColor = static_cast<int>(SendDlgItemMessage(dialog,
			IDC_CAPCODE_LABEL_COLOR, CB_GETCURSEL, 0, 0));
		entry.labelColor = labelColor >= 0 && labelColor <= 16 ? labelColor : 0;
		const int agencyPosition = static_cast<int>(SendDlgItemMessage(dialog,
			IDC_CAPCODE_AGENCY_POSITION, CB_GETCURSEL, 0, 0));
		entry.agencyLabelPosition = agencyPosition >= PDW_AGENCY_LABEL_HIDDEN &&
			agencyPosition <= PDW_AGENCY_LABEL_AFTER ?
			agencyPosition : PDW_AGENCY_LABEL_HIDDEN;
		entry.color = state->selectedColor;
		return entry;
	}

	bool ReloadDirectoryRuntime(HWND dialog)
	{
		std::string error;
		if (MessageArchiveReloadRuntimeFilters(error)) return true;
		SetUtf8Control(dialog, IDC_CAPCODE_STATUS, error);
		MessageBoxA(dialog, Utf8ToPdw(error).c_str(), "PDW Capcode Directory", MB_ICONERROR);
		return false;
	}
}

bool IsCapcodeDirectoryDialogActive(void)
{
	return InterlockedCompareExchange(&g_capcodeDirectoryDialogDepth, 0, 0) > 0;
}

BOOL FAR PASCAL CapcodeDirectoryDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	CapcodeDialogState* state = reinterpret_cast<CapcodeDialogState*>(GetWindowLongPtr(hDlg, GWLP_USERDATA));
	switch (uMsg)
	{
		case WM_INITDIALOG:
		{
			state = new CapcodeDialogState();
			InterlockedIncrement(&g_capcodeDirectoryDialogDepth);
			state->counted = true;
			SetWindowLongPtr(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
			if (!InitializeDirectoryPages(hDlg, *state))
			{
				MessageBoxA(hDlg, "Windows could not load the directory pages.", "Capcode Directory", MB_ICONERROR);
				EndDialog(hDlg, IDCANCEL);
				return TRUE;
			}
			CenterWindow(hDlg);
			const HWND tabs = GetDlgItem(hDlg, IDC_DIRECTORY_TABS);
			RECT client{}, strip{};
			GetClientRect(hDlg, &client);
			GetWindowRect(tabs, &strip);
			MapWindowPoints(nullptr, hDlg, reinterpret_cast<POINT*>(&strip), 2);
			const int available = client.right - 2 * strip.left;
			if (available > 0 && available < strip.right - strip.left)
				SetWindowPos(tabs, nullptr, 0, 0, available, strip.bottom - strip.top,
					SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
			HWND list = GetDlgItem(hDlg, IDC_CAPCODE_LIST);
			ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
			AddListColumn(list, 0, "Protocol", 80);
			AddListColumn(list, 1, "Capcode", 85);
			AddListColumn(list, 2, "Display name", 150);
			AddListColumn(list, 3, "Agency / service", 130);
			AddListColumn(list, 4, "Filter type", 85);
			AddListColumn(list, 5, "Filter by keywords", 150);
			AddListColumn(list, 6, "Filter", 54);
			AddListColumn(list, 7, "Outputs", 62);
			AddListColumn(list, 8, "Hits", 55);
			AddListColumn(list, 9, "MON", 46);
			AddListColumn(list, 10, "SEP", 46);
			AddListColumn(list, 11, "Reject", 52);
			PopulateProtocolCombo(GetDlgItem(hDlg, IDC_CAPCODE_PROTOCOL), false);
			PopulateFilterTypeCombo(GetDlgItem(hDlg, IDC_CAPCODE_FILTER_TYPE));
			PopulateLabelColorCombo(GetDlgItem(hDlg, IDC_CAPCODE_LABEL_COLOR));
			PopulateAgencyPositionCombo(GetDlgItem(hDlg, IDC_CAPCODE_AGENCY_POSITION));
			SendDlgItemMessage(hDlg, IDC_CAPCODE_ADDRESS, EM_LIMITTEXT, 18, 0);
			SendDlgItemMessage(hDlg, IDC_CAPCODE_NAME, EM_LIMITTEXT, FILTER_LABEL_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_CAPCODE_FILTER_TEXT, EM_LIMITTEXT, FILTER_TEXT_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_CAPCODE_SEP_FILE1, EM_LIMITTEXT, FILTER_FILE_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_CAPCODE_SEP_FILE2, EM_LIMITTEXT, FILTER_FILE_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_CAPCODE_SEP_FILE3, EM_LIMITTEXT, FILTER_FILE_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_FILTERFILE, EM_LIMITTEXT, MAX_FILE_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_FILTERCMDFILE, EM_LIMITTEXT, MAX_FILE_LEN, 0);
			SendDlgItemMessage(hDlg, IDC_FILTERCMDARGS, EM_LIMITTEXT, MAX_FILE_LEN, 0);
			SendDlgItemMessageW(hDlg, IDC_CAPCODE_SEARCH, EM_SETCUEBANNER, FALSE,
				reinterpret_cast<LPARAM>(L"Capcode, name, agency or keyword"));
			InitializeDirectoryOptions(hDlg);
			UpdateDirectoryOptionEnables(hDlg);
			UpdateEntryControlEnables(hDlg);
			UpdateDirectoryExtraColumns(hDlg);
			ClearCapcodeEditor(hDlg, state);
			RefreshCapcodes(hDlg, state);
			const SeedCapcodeRequest* seed = reinterpret_cast<const SeedCapcodeRequest*>(lParam);
			if (seed && !seed->address.empty())
			{
				int matchedIndex = -1;
				for (std::size_t index = 0; index < state->entries.size(); ++index)
				{
					const pdw::archive::CapcodeEntry& entry = state->entries[index];
					if (_stricmp(entry.address.c_str(), seed->address.c_str()) != 0)
						continue;
					if (entry.protocol.empty() || seed->protocol.empty() ||
						_stricmp(entry.protocol.c_str(), seed->protocol.c_str()) == 0)
					{
						matchedIndex = static_cast<int>(index);
						if (!entry.protocol.empty() && !seed->protocol.empty())
							break;
					}
				}
				if (matchedIndex >= 0)
				{
					ListView_SetItemState(list, matchedIndex, LVIS_SELECTED | LVIS_FOCUSED,
						LVIS_SELECTED | LVIS_FOCUSED);
					ListView_EnsureVisible(list, matchedIndex, FALSE);
					LoadSelectedCapcode(hDlg, state);
					SetCapcodeStatus(hDlg, "Loaded existing Capcode Directory rule for " + seed->address + ".");
				}
				else
				{
					SelectProtocol(GetDlgItem(hDlg, IDC_CAPCODE_PROTOCOL), seed->protocol);
					SelectFilterType(GetDlgItem(hDlg, IDC_CAPCODE_FILTER_TYPE), 0);
					SetUtf8Control(hDlg, IDC_CAPCODE_ADDRESS, seed->address);
					if (!seed->displayName.empty())
						SetUtf8Control(hDlg, IDC_CAPCODE_NAME, seed->displayName);
					if (!seed->agency.empty())
						SetUtf8Control(hDlg, IDC_CAPCODE_AGENCY, seed->agency);
					SetCapcodeStatus(hDlg,
						"Pre-filled new rule for " + seed->address + " from Message History. Enter a display name and click Save entry.");
					HWND nameField = GetDlgItem(hDlg, IDC_CAPCODE_NAME);
					if (nameField)
					{
						SetFocus(nameField);
						return FALSE;
					}
				}
			}
			return TRUE;
		}

		case WM_NOTIFY:
			if (state && reinterpret_cast<NMHDR*>(lParam)->idFrom == IDC_DIRECTORY_TABS &&
				reinterpret_cast<NMHDR*>(lParam)->code == TCN_SELCHANGE)
			{
				SelectDirectoryPage(hDlg, *state, TabCtrl_GetCurSel(GetDlgItem(hDlg, IDC_DIRECTORY_TABS)));
				return TRUE;
			}
			if (state && reinterpret_cast<NMHDR*>(lParam)->idFrom == IDC_CAPCODE_LIST)
			{
				const int code = reinterpret_cast<NMHDR*>(lParam)->code;
				if (code == LVN_ITEMCHANGED)
				{
					const NMLISTVIEW* item = reinterpret_cast<const NMLISTVIEW*>(lParam);
					if ((item->uChanged & LVIF_STATE) != 0 &&
						((item->uNewState ^ item->uOldState) & LVIS_SELECTED) != 0 &&
						(item->uNewState & LVIS_SELECTED) != 0)
					{
						LoadSelectedCapcode(hDlg, state);
					}
				}
				else if (code == LVN_KEYDOWN)
				{
					const NMLVKEYDOWN* key = reinterpret_cast<const NMLVKEYDOWN*>(lParam);
					if (key->wVKey == 'C' && (GetKeyState(VK_CONTROL) & 0x8000) != 0)
						CopySelectedCapcode(hDlg, state);
				}
				else if (code == NM_CUSTOMDRAW && Profile.FilterWindowColors)
				{
					NMLVCUSTOMDRAW* draw = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
					if (draw->nmcd.dwDrawStage == CDDS_PREPAINT)
					{
						SetWindowLongPtr(hDlg, DWLP_MSGRESULT, CDRF_NOTIFYITEMDRAW);
						return TRUE;
					}
					if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT &&
						draw->nmcd.dwItemSpec < state->entries.size())
					{
						const int colorIndex = state->entries[draw->nmcd.dwItemSpec].labelColor;
						draw->clrText = Profile.color_filterlabel[
							colorIndex >= 0 && colorIndex <= 16 ? colorIndex : 0];
						SetWindowLongPtr(hDlg, DWLP_MSGRESULT, CDRF_DODEFAULT);
						return TRUE;
					}
				}
			}
			return TRUE;

		case WM_TIMER:
			if (wParam == kCapcodeSearchTimerId)
			{
				KillTimer(hDlg, kCapcodeSearchTimerId);
				if (state) RefreshCapcodes(hDlg, state);
				return TRUE;
			}
			break;

		case WM_COMMAND:
			if (!state) break;
			switch (LOWORD(wParam))
			{
				case IDC_CAPCODE_SEARCH:
					if (HIWORD(wParam) == EN_CHANGE)
						SetTimer(hDlg, kCapcodeSearchTimerId, kCapcodeSearchDebounceMs, NULL);
					return TRUE;
				case IDC_CAPCODE_NEW:
					SelectDirectoryPage(hDlg, *state, 0);
					ClearCapcodeEditor(hDlg, state);
					SetFocus(GetDlgItem(hDlg, IDC_CAPCODE_ADDRESS));
					return TRUE;
				case IDC_FILTERRELOAD:
					if (ReloadDirectoryRuntime(hDlg))
					{
						RefreshCapcodes(hDlg, state);
						SetDlgItemTextA(hDlg, IDC_CAPCODE_STATUS, "Capcode Directory reloaded; live filters are current.");
					}
					return TRUE;
				case IDC_FILTERFILEEN:
				case IDC_FILTERCMDEN:
					UpdateDirectoryOptionEnables(hDlg); return TRUE;
				case IDC_CAPCODE_SEND_OUTPUTS:
				case IDC_CAPCODE_SEP_ENABLE:
					UpdateEntryControlEnables(hDlg); return TRUE;
				case IDC_CAPCODE_FILTER:
					if (Checked(hDlg, IDC_CAPCODE_FILTER))
						CheckDlgButton(hDlg, IDC_CAPCODE_MONITOR_ONLY, BST_UNCHECKED);
					return TRUE;
				case IDC_CAPCODE_MONITOR_ONLY:
					if (Checked(hDlg, IDC_CAPCODE_MONITOR_ONLY))
						CheckDlgButton(hDlg, IDC_CAPCODE_FILTER, BST_UNCHECKED);
					return TRUE;
				case IDC_FILTERBROWSE:
					ChooseOutputCsv(hDlg, IDC_FILTERFILE); return TRUE;
				case IDC_FILTERCMDBROWSE:
					ChooseCommandFile(hDlg); return TRUE;
				case IDC_CAPCODE_SEP_BROWSE:
					{
						int target = IDC_CAPCODE_SEP_FILE1;
						if (!ControlText(hDlg, target).empty()) target = IDC_CAPCODE_SEP_FILE2;
						if (!ControlText(hDlg, target).empty()) target = IDC_CAPCODE_SEP_FILE3;
						ChooseOutputCsv(hDlg, target);
						return TRUE;
					}
				case IDC_FILTER_APPLY:
					SaveDirectoryOptions(hDlg); UpdateDirectoryOptionEnables(hDlg); return TRUE;
				case IDC_CAPCODE_COLOR:
				{
					static COLORREF custom[16] = {};
					CHOOSECOLORA choice = {};
					choice.lStructSize = sizeof(choice); choice.hwndOwner = hDlg;
					choice.rgbResult = state->selectedColor; choice.lpCustColors = custom;
					choice.Flags = CC_FULLOPEN | CC_RGBINIT;
					if (ChooseColorA(&choice)) state->selectedColor = choice.rgbResult;
					return TRUE;
				}
				case IDC_CAPCODE_SAVE:
				{
					pdw::archive::CapcodeEntry entry = EntryFromDialog(hDlg, state);
					if (Checked(hDlg, IDC_CAPCODE_SEND_OUTPUTS) && entry.outputRoutes == 0)
					{
						SelectDirectoryPage(hDlg, *state, 1);
						SetFocus(GetDlgItem(hDlg, IDC_CAPCODE_SEND_OUTPUTS));
						MessageBoxA(hDlg, "Select at least one enabled output destination, or clear Send to enabled outputs.",
							"PDW Capcode Directory", MB_OK | MB_ICONWARNING);
						return TRUE;
					}
					if (entry.separateFileEnabled && entry.separateFile1.empty() &&
						entry.separateFile2.empty() && entry.separateFile3.empty())
					{
						SelectDirectoryPage(hDlg, *state, 1);
						SetFocus(GetDlgItem(hDlg, IDC_CAPCODE_SEP_FILE1));
						MessageBoxA(hDlg, "Choose at least one separate filter CSV file.",
							"PDW Capcode Directory", MB_OK | MB_ICONWARNING);
						return TRUE;
					}
					std::string error;
					if (!MessageArchiveUpsertCapcode(entry, error)) SetUtf8Control(hDlg, IDC_CAPCODE_STATUS, error);
					else if (ReloadDirectoryRuntime(hDlg))
					{
						RefreshCapcodes(hDlg, state);
						SetDlgItemTextA(hDlg, IDC_CAPCODE_STATUS,
							"Saved and applied immediately to monitor, filtered pane, logs and outputs.");
					}
					return TRUE;
				}
				case IDC_CAPCODE_HIT_RESET:
				{
					if (state->editingId <= 0) return TRUE;
					std::string error;
					if (!MessageArchiveResetCapcodeHitCounter(state->editingId, error) ||
						!ReloadDirectoryRuntime(hDlg))
					{
						if (!error.empty()) SetUtf8Control(hDlg, IDC_CAPCODE_STATUS, error);
						return TRUE;
					}
					RefreshCapcodes(hDlg, state);
					SetDlgItemTextA(hDlg, IDC_CAPCODE_HIT_COUNTER, "Number of hits: 0");
					SetDlgItemTextA(hDlg, IDC_CAPCODE_STATUS, "Hit counter reset.");
					return TRUE;
				}
				case IDC_CAPCODE_DELETE:
				{
					const int selectedIndex = ListView_GetNextItem(GetDlgItem(hDlg, IDC_CAPCODE_LIST), -1, LVNI_SELECTED);
					if (selectedIndex < 0 || static_cast<std::size_t>(selectedIndex) >= state->entries.size()) return TRUE;
					if (MessageBoxA(hDlg, "Delete the selected capcode directory entry? Message history will remain intact.",
						"PDW Capcode Directory", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return TRUE;
					std::string error;
					const pdw::archive::CapcodeEntry entry = state->entries[static_cast<std::size_t>(selectedIndex)];
					if (!MessageArchiveDeleteCapcode(entry.id, error)) SetUtf8Control(hDlg, IDC_CAPCODE_STATUS, error);
					else if (ReloadDirectoryRuntime(hDlg)) { ClearCapcodeEditor(hDlg, state); RefreshCapcodes(hDlg, state); }
					return TRUE;
				}
				case IDC_CAPCODE_COPY: CopySelectedCapcode(hDlg, state); return TRUE;
				case IDC_CAPCODE_IMPORT: ImportCapcodes(hDlg, state); return TRUE;
				case IDC_CAPCODE_ADD_MISSING: AddMissingCapcodes(hDlg, state); return TRUE;
				case IDC_CAPCODE_EXPORT: ExportCapcodes(hDlg, state); return TRUE;
				case IDOK:
				case IDCANCEL:
					KillTimer(hDlg, kCapcodeSearchTimerId);
					EndDialog(hDlg, TRUE); return TRUE;
			}
			break;

		case WM_DESTROY:
			KillTimer(hDlg, kCapcodeSearchTimerId);
			if (state && state->counted)
			{
				state->counted = false;
				InterlockedDecrement(&g_capcodeDirectoryDialogDepth);
			}
			delete state;
			SetWindowLongPtr(hDlg, GWLP_USERDATA, 0);
			return TRUE;
	}
	return FALSE;
}

BOOL FAR PASCAL MessageHistoryDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	HistoryDialogState* state = reinterpret_cast<HistoryDialogState*>(GetWindowLongPtr(hDlg, GWLP_USERDATA));
	switch (uMsg)
	{
		case WM_INITDIALOG:
			state = new HistoryDialogState();
			SetWindowLongPtr(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
			InitializeHistoryList(GetDlgItem(hDlg, IDC_HISTORY_LIST));
			for (const char* value : {"All time", "Last hour", "Last 24 hours", "Last 7 days"})
				SendDlgItemMessageA(hDlg, IDC_HISTORY_RANGE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
			for (const char* value : {"All rows", "Incomplete", "Joined"})
				SendDlgItemMessageA(hDlg, IDC_HISTORY_ASSEMBLY, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
			SendDlgItemMessage(hDlg, IDC_HISTORY_RANGE, CB_SETCURSEL, 0, 0);
			SendDlgItemMessage(hDlg, IDC_HISTORY_ASSEMBLY, CB_SETCURSEL, 0, 0);
			PopulateProtocolCombo(GetDlgItem(hDlg, IDC_HISTORY_PROTOCOL), true);
			SendDlgItemMessageW(hDlg, IDC_HISTORY_SEARCH, EM_SETCUEBANNER, FALSE,
				reinterpret_cast<LPARAM>(L"Capcode, name, agency or message"));
			FitHistory(hDlg);
			RefreshHistory(hDlg, state, true);
			SetFocus(GetDlgItem(hDlg, IDC_HISTORY_SEARCH));
			return FALSE;

		case WM_GETMINMAXINFO:
			if (!state || !lParam) return FALSE;
			pdw::display::ReviewLayout::Minimum(hDlg, lParam, 320, 286);
			return TRUE;
		case WM_SIZE:
		{
			if (!state || wParam == SIZE_MINIMIZED) return FALSE;
			LayoutHistory(hDlg);
			return TRUE;
		}

		case WM_NOTIFY:
			if (state && lParam && reinterpret_cast<NMHDR*>(lParam)->idFrom == IDC_HISTORY_LIST)
			{
				const int code = reinterpret_cast<NMHDR*>(lParam)->code;
				if (code == LVN_ITEMCHANGED) ShowHistoryDetail(hDlg, *state);
				else if (code == LVN_KEYDOWN)
				{
					const NMLVKEYDOWN* key = reinterpret_cast<const NMLVKEYDOWN*>(lParam);
					if (key->wVKey == 'C' && (GetKeyState(VK_CONTROL) & 0x8000) != 0)
						CopySelectedHistoryRow(hDlg, state);
				}
				else if (code == NM_DBLCLK)
				{
					SendMessage(hDlg, WM_COMMAND, MAKEWPARAM(IDC_HISTORY_ADD_CAPCODE, BN_CLICKED), 0);
				}
			}
			return TRUE;

		case WM_COMMAND:
			if (!state) break;
			switch (LOWORD(wParam))
			{
				case IDC_HISTORY_STORAGE:
					if (GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(HISTORY_STORAGE_DLGBOX),
						hDlg, HistoryStorageProc, 0) == IDOK) RefreshHistory(hDlg, state, true);
					SetFocus(GetDlgItem(hDlg, IDC_HISTORY_STORAGE));
					return TRUE;
				case IDC_HISTORY_REFRESH: RefreshHistory(hDlg, state, true); return TRUE;
				case IDC_HISTORY_PROTOCOL:
				case IDC_HISTORY_RANGE:
				case IDC_HISTORY_ASSEMBLY:
					if (HIWORD(wParam) == CBN_SELCHANGE) RefreshHistory(hDlg, state, true);
					return TRUE;
				case IDC_HISTORY_FILTERED:
					if (HIWORD(wParam) == BN_CLICKED) RefreshHistory(hDlg, state, true);
					return TRUE;
				case IDC_HISTORY_CLEAR:
					SendDlgItemMessage(hDlg, IDC_HISTORY_RANGE, CB_SETCURSEL, 0, 0);
					SendDlgItemMessage(hDlg, IDC_HISTORY_ASSEMBLY, CB_SETCURSEL, 0, 0);
					SetDlgItemTextA(hDlg, IDC_HISTORY_SEARCH, "");
					SelectProtocol(GetDlgItem(hDlg, IDC_HISTORY_PROTOCOL), std::string());
					CheckDlgButton(hDlg, IDC_HISTORY_FILTERED, BST_UNCHECKED);
					RefreshHistory(hDlg, state, true);
					SetFocus(GetDlgItem(hDlg, IDC_HISTORY_SEARCH));
					return TRUE;
				case IDC_HISTORY_EXPORT:
					if (state->appliedSearch != ControlText(hDlg, IDC_HISTORY_SEARCH)) RefreshHistory(hDlg, state, true);
					if (state->review.through >= 0) ExportHistoryCsv(hDlg);
					return TRUE;
				case IDC_HISTORY_COPY: CopySelectedHistoryRow(hDlg, state); return TRUE;
				case IDC_HISTORY_ADD_CAPCODE:
				{
					const int selectedIndex = ListView_GetNextItem(GetDlgItem(hDlg, IDC_HISTORY_LIST), -1, LVNI_SELECTED);
					if (selectedIndex < 0 || static_cast<std::size_t>(selectedIndex) >= state->rows.size())
					{
						SetHistoryStatus(hDlg, "Select a message row first to open or create its Capcode Directory rule.");
						return TRUE;
					}
					const pdw::archive::HistoryRow& row = state->rows[static_cast<std::size_t>(selectedIndex)];
					if (row.event.address.empty())
					{
						SetHistoryStatus(hDlg, "The selected message has no capcode address to open in the Directory.");
						return TRUE;
					}
					SeedCapcodeRequest seed;
					seed.protocol = row.event.mode;
					seed.address = row.event.address;
					seed.displayName = row.displayName;
					seed.agency = row.agency;
					GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(CAPCODE_DIRECTORY_DLGBOX),
						hDlg, reinterpret_cast<DLGPROC>(CapcodeDirectoryDlgProc),
						reinterpret_cast<LPARAM>(&seed));
					RefreshHistory(hDlg, state, false);
					return TRUE;
				}
				case IDC_HISTORY_PREVIOUS:
				case IDC_HISTORY_NEXT:
					if (LOWORD(wParam) == IDC_HISTORY_PREVIOUS) state->offset = (std::max)(0, state->offset - 200);
					else if (state->total - state->offset > 200) state->offset += 200;
					RefreshHistory(hDlg, state, false);
					SetFocus(GetDlgItem(hDlg, state->rows.empty() ? IDC_HISTORY_REFRESH : IDC_HISTORY_LIST));
					return TRUE;
				case IDOK:
				case IDCANCEL: EndDialog(hDlg, TRUE); return TRUE;
			}
			break;

		case WM_DESTROY:
			delete state; SetWindowLongPtr(hDlg, GWLP_USERDATA, 0); return TRUE;
	}
	return FALSE;
}

static unsigned short UpdateDashboardControls(HWND dialog)
{
	const unsigned short port = MessageArchiveDashboardPort();
	const bool enabled = IsDlgButtonChecked(dialog, IDC_DASHBOARD_ENABLE) == BST_CHECKED;
	BOOL valid = FALSE;
	const UINT requested = GetDlgItemInt(dialog, IDC_DASHBOARD_PORT, &valid, FALSE);
	const bool pending = !valid || requested != static_cast<UINT>(Profile.liveDashboardPort) ||
		enabled != (Profile.liveDashboardEnabled != 0);
	EnableWindow(GetDlgItem(dialog, IDC_DASHBOARD_OPEN), port && !pending && enabled && requested == port);
	std::string status;
	if (pending) status = "Save settings to apply changes. The current listener has not changed.";
	else if (!Profile.messageHistoryEnabled) status = "Enable Message History to start the dashboard.";
	else if (!enabled) status = "Dashboard off. Enable the local dashboard and save settings to start it.";
	else if (!port) status = "Dashboard unavailable. " + MessageArchiveStatusText();
	else status = "Listening at http://127.0.0.1:" + std::to_string(port) + "/  |  Read only";
	SetUtf8Control(dialog, IDC_DASHBOARD_STATUS, status);
	return !pending && enabled && requested == port ? port : 0;
}

BOOL FAR PASCAL LiveDashboardDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM)
{
	switch (uMsg)
	{
		case WM_INITDIALOG:
			CenterWindow(hDlg);
			CheckDlgButton(hDlg, IDC_DASHBOARD_ENABLE, Profile.liveDashboardEnabled ? BST_CHECKED : BST_UNCHECKED);
			SetDlgItemInt(hDlg, IDC_DASHBOARD_PORT, Profile.liveDashboardPort, FALSE);
			UpdateDashboardControls(hDlg);
			return TRUE;

		case WM_COMMAND:
			switch (LOWORD(wParam))
			{
				case IDC_DASHBOARD_HISTORY:
					GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(MESSAGE_HISTORY_DLGBOX),
						hDlg, reinterpret_cast<DLGPROC>(MessageHistoryDlgProc), 0);
					if (!Profile.messageHistoryEnabled) CheckDlgButton(hDlg, IDC_DASHBOARD_ENABLE, BST_UNCHECKED);
					UpdateDashboardControls(hDlg);
					return TRUE;
				case IDC_DASHBOARD_ENABLE:
				case IDC_DASHBOARD_PORT:
					if (HIWORD(wParam) == BN_CLICKED || HIWORD(wParam) == EN_CHANGE) UpdateDashboardControls(hDlg);
					return TRUE;
				case IDC_DASHBOARD_SAVE:
				{
					BOOL valid = FALSE;
					const UINT port = GetDlgItemInt(hDlg, IDC_DASHBOARD_PORT, &valid, FALSE);
					const bool enabled = IsDlgButtonChecked(hDlg, IDC_DASHBOARD_ENABLE) != 0;
					if (!valid || port < 1 || port > 65535)
					{
						MessageBoxA(hDlg, "Port must be between 1 and 65535.", "PDW Local Dashboard", MB_ICONERROR); return TRUE;
					}
					if (enabled && !Profile.messageHistoryEnabled)
					{
						MessageBoxA(hDlg, "Enable local Message History first. The dashboard reads from that bounded local archive.", "PDW Local Dashboard", MB_ICONINFORMATION); return TRUE;
					}
					const int previousEnabled = Profile.liveDashboardEnabled;
					const int previousPort = Profile.liveDashboardPort;
					Profile.liveDashboardEnabled = enabled ? 1 : 0;
					Profile.liveDashboardPort = port;
					if (!TryWriteSettings())
					{
						Profile.liveDashboardEnabled = previousEnabled;
						Profile.liveDashboardPort = previousPort;
						SetDlgItemTextA(hDlg, IDC_DASHBOARD_STATUS,
							"Local Dashboard settings were not saved; the previous configuration was restored.");
						MessageBoxA(hDlg,
							"PDW could not write PDW.INI. The previous Local Dashboard settings were restored.",
							"PDW Local Dashboard", MB_OK | MB_ICONERROR);
						return TRUE;
					}
					MessageArchiveSettingsChanged();
					UpdateDashboardControls(hDlg);
					return TRUE;
				}
				case IDC_DASHBOARD_OPEN:
				{
					const unsigned short port = UpdateDashboardControls(hDlg);
					if (!port) return TRUE;
					const std::string url = "http://127.0.0.1:" + std::to_string(port) + "/";
					if (reinterpret_cast<INT_PTR>(ShellExecuteA(hDlg, "open", url.c_str(), NULL, NULL, SW_SHOWNORMAL)) <= 32)
						SetUtf8Control(hDlg, IDC_DASHBOARD_STATUS, "Browser could not open. Visit " + url);
					return TRUE;
				}
				case IDOK:
				case IDCANCEL: EndDialog(hDlg, TRUE); return TRUE;
			}
			break;
	}
	return FALSE;
}
