#ifndef STRICT
#define STRICT 1
#endif

#include "usb_sdr_dialog.h"
#include "usb_sdr_catalog.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "headers\resource.h"
#include "headers\pdw.h"
#include "headers\initapp.h"
#include "headers\ui_theme.h"
#include "headers\helper_funcs.h"

namespace
{
	using namespace pdw::signal;

	struct DisplayRow
	{
		bool isConnected;
		ConnectedUsbSdrDevice connected;
		UsbSdrCatalogEntry catalog;

		DisplayRow() : isConnected(false) {}
	};

	struct UsbSdrDialogState
	{
		std::string preferredReceiverId;
		bool standalone;
		PdwUsbSdrSelectionResult* selectionOut;
		std::vector<ReceiverPackage> packages;
		std::vector<ConnectedUsbSdrDevice> connectedDevices;
		std::vector<DisplayRow> visibleRows;
		std::string lastScanError;

		UsbSdrDialogState() : standalone(false), selectionOut(NULL) {}
	};

	UsbSdrDialogState* GetState(HWND dialog)
	{
		return reinterpret_cast<UsbSdrDialogState*>(GetWindowLongPtr(dialog, GWLP_USERDATA));
	}

	std::string BestCompatiblePackageId(const std::vector<ReceiverPackage>& packages,
		const std::string& preferredId)
	{
		for (std::size_t i = 0; i < packages.size(); ++i)
		{
			if (packages[i].compatible && packages[i].id == preferredId)
				return packages[i].id;
		}
		for (std::size_t i = 0; i < packages.size(); ++i)
		{
			if (packages[i].compatible) return packages[i].id;
		}
		return preferredId;
	}

	unsigned int SelectedBandMask(HWND dialog)
	{
		const LRESULT sel = SendDlgItemMessageA(dialog, IDC_USB_SDR_BAND_FILTER, CB_GETCURSEL, 0, 0);
		switch (sel)
		{
			case 1: return USB_SDR_BAND_HF;
			case 2: return USB_SDR_BAND_VHF;
			case 3: return USB_SDR_BAND_UHF;
			default: return USB_SDR_BAND_NONE;
		}
	}

	int SelectedViewMode(HWND dialog)
	{
		const LRESULT sel = SendDlgItemMessageA(dialog, IDC_USB_SDR_VIEW_MODE, CB_GETCURSEL, 0, 0);
		return (sel == CB_ERR) ? 0 : static_cast<int>(sel);
	}

	std::string SearchQuery(HWND dialog)
	{
		char text[160] = {0};
		GetDlgItemTextA(dialog, IDC_USB_SDR_SEARCH, text, sizeof(text));
		return text;
	}

	bool RowMatchesFilter(const UsbSdrCatalogEntry& entry, const std::string& extraText,
		unsigned int bandMask, const std::string& query)
	{
		if (bandMask != USB_SDR_BAND_NONE && (entry.bandFlags & bandMask) != bandMask)
			return false;
		if (query.empty()) return true;
		if (UsbSdrCatalogEntryMatchesFilter(entry, bandMask, query)) return true;
		std::string loweredExtra = extraText;
		std::string loweredQuery = query;
		for (std::size_t i = 0; i < loweredExtra.size(); ++i)
			loweredExtra[i] = static_cast<char>(tolower(static_cast<unsigned char>(loweredExtra[i])));
		for (std::size_t i = 0; i < loweredQuery.size(); ++i)
			loweredQuery[i] = static_cast<char>(tolower(static_cast<unsigned char>(loweredQuery[i])));
		return loweredExtra.find(loweredQuery) != std::string::npos;
	}

	void UpdateSelectedRowDetails(HWND dialog)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;
		HWND list = GetDlgItem(dialog, IDC_USB_SDR_LIST);
		const int selectedIndex = ListView_GetNextItem(list, -1, LVNI_SELECTED);
		if (selectedIndex < 0 || static_cast<std::size_t>(selectedIndex) >= state->visibleRows.size())
		{
			SetDlgItemTextA(dialog, IDC_USB_SDR_DETAILS,
				"Select a connected USB receiver or a supported HF/VHF/UHF model from the list above to inspect its USB ID, frequency range, driver requirements and PDW setup options.");
			EnableWindow(GetDlgItem(dialog, IDC_USB_SDR_INSTALL_DRIVER), FALSE);
			EnableWindow(GetDlgItem(dialog, IDC_USB_SDR_USE_DEVICE), FALSE);
			return;
		}

		const DisplayRow& row = state->visibleRows[static_cast<std::size_t>(selectedIndex)];
		const UsbSdrCatalogEntry& entry = row.catalog;
		std::string text;
		text.reserve(1024);
		text += "Model: " + FormatUsbSdrVendorAndModel(entry.vendor, entry.model) +
			"  |  Chipset: " + entry.tunerOrChipset + "\r\n";
		text += "USB ID: " + FormatUsbVidPid(entry.vid, entry.pid);
		if (entry.preferredInterface >= 0)
		{
			char iface[32];
			std::snprintf(iface, sizeof(iface), " (Interface MI_%02X)",
				static_cast<unsigned int>(entry.preferredInterface));
			text += iface;
		}
		text += "  |  Bands: " + FormatUsbSdrBands(entry.bandFlags) +
			" (" + FormatUsbSdrFrequencyRange(entry.minFrequencyHz, entry.maxFrequencyHz) + ")\r\n";
		text += std::string("PDW Mode: ") + UsbSdrPdwModeLabel(entry.pdwMode) +
			"  |  Required Driver: " + UsbSdrDriverKindLabel(entry.driverKind) + "\r\n";

		if (row.isConnected)
		{
			text += "Live USB Status: " + row.connected.statusSummary;
			if (!row.connected.activeService.empty())
				text += " [Windows Service: " + row.connected.activeService + "]";
			if (!row.connected.serialNumber.empty())
				text += " [Serial: " + row.connected.serialNumber + "]";
			text += "\r\n";
		}
		else
		{
			text += "Live USB Status: Not currently plugged into USB (Worldwide Catalog reference entry).\r\n";
		}
		text += "Setup Notes: " + entry.notes;

		SetDlgItemTextA(dialog, IDC_USB_SDR_DETAILS, text.c_str());

		const bool canSetupWinUsb = (entry.driverKind == USB_SDR_DRIVER_WINUSB ||
			entry.driverKind == USB_SDR_DRIVER_INBOX_WINUSB);
		EnableWindow(GetDlgItem(dialog, IDC_USB_SDR_INSTALL_DRIVER), canSetupWinUsb ? TRUE : FALSE);
		EnableWindow(GetDlgItem(dialog, IDC_USB_SDR_USE_DEVICE), TRUE);
	}

	void PopulateListView(HWND dialog)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;

		HWND list = GetDlgItem(dialog, IDC_USB_SDR_LIST);
		const BOOL suspendRedraw = IsWindowVisible(dialog);
		if (suspendRedraw) SendMessageA(list, WM_SETREDRAW, FALSE, 0);
		ListView_DeleteAllItems(list);
		state->visibleRows.clear();

		const int viewMode = SelectedViewMode(dialog);
		const unsigned int bandMask = SelectedBandMask(dialog);
		const std::string query = SearchQuery(dialog);

		if (viewMode == 0 || viewMode == 1)
		{
			for (std::size_t i = 0; i < state->connectedDevices.size(); ++i)
			{
				const ConnectedUsbSdrDevice& dev = state->connectedDevices[i];
				const std::string extra = dev.usbDisplayName + " " + dev.activeService + " " + dev.serialNumber;
				if (!RowMatchesFilter(dev.catalogEntry, extra, bandMask, query)) continue;
				DisplayRow row;
				row.isConnected = true;
				row.connected = dev;
				row.catalog = dev.catalogEntry;
				state->visibleRows.push_back(row);
			}
		}

		if (viewMode == 0 || viewMode == 2)
		{
			const std::vector<UsbSdrCatalogEntry> catalog = FilterUsbSdrCatalog(bandMask, query);
			for (std::size_t i = 0; i < catalog.size(); ++i)
			{
				DisplayRow row;
				row.isConnected = false;
				row.catalog = catalog[i];
				state->visibleRows.push_back(row);
			}
		}

		ListView_SetItemCount(list, static_cast<int>(state->visibleRows.size()));
		for (std::size_t i = 0; i < state->visibleRows.size(); ++i)
		{
			const DisplayRow& row = state->visibleRows[i];
			const UsbSdrCatalogEntry& entry = row.catalog;

			std::string statusCol = row.isConnected ?
				UsbSdrConnectionStateLabel(row.connected.state) : "Supported Catalog";
			std::string modelCol = FormatUsbSdrVendorAndModel(entry.vendor, entry.model);
			if (row.isConnected && row.connected.rtlSdrDeviceIndex >= 0)
			{
				char suffix[32];
				std::snprintf(suffix, sizeof(suffix), " [#%d]", row.connected.rtlSdrDeviceIndex);
				modelCol += suffix;
			}
			std::string usbIdCol = FormatUsbVidPid(entry.vid, entry.pid);
			if (row.isConnected && row.connected.usbInterface >= 0)
			{
				char miText[16];
				std::snprintf(miText, sizeof(miText), " MI_%02X",
					static_cast<unsigned int>(row.connected.usbInterface));
				usbIdCol += miText;
			}
			const std::string bandsCol = FormatUsbSdrBands(entry.bandFlags);
			const std::string freqCol = FormatUsbSdrFrequencyRange(entry.minFrequencyHz, entry.maxFrequencyHz);
			const std::string modeCol = UsbSdrPdwModeLabel(entry.pdwMode);
			const std::string driverCol = row.isConnected ?
				(row.connected.activeService.empty() ? std::string("None (No driver)") : row.connected.activeService) :
				std::string(UsbSdrDriverKindLabel(entry.driverKind));

			LVITEMA item = {0};
			item.mask = LVIF_TEXT;
			item.iItem = static_cast<int>(i);
			item.pszText = const_cast<char*>(statusCol.c_str());
			const int inserted = ListView_InsertItem(list, &item);
			if (inserted >= 0)
			{
				ListView_SetItemText(list, inserted, 1, const_cast<char*>(modelCol.c_str()));
				ListView_SetItemText(list, inserted, 2, const_cast<char*>(usbIdCol.c_str()));
				ListView_SetItemText(list, inserted, 3, const_cast<char*>(bandsCol.c_str()));
				ListView_SetItemText(list, inserted, 4, const_cast<char*>(freqCol.c_str()));
				ListView_SetItemText(list, inserted, 5, const_cast<char*>(modeCol.c_str()));
				ListView_SetItemText(list, inserted, 6, const_cast<char*>(driverCol.c_str()));
			}
		}

		if (suspendRedraw)
		{
			SendMessageA(list, WM_SETREDRAW, TRUE, 0);
			RedrawWindow(list, NULL, NULL, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
		}

		if (!state->visibleRows.empty())
		{
			ListView_SetItemState(list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		}
		UpdateSelectedRowDetails(dialog);
	}

	void PerformUsbScan(HWND dialog)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;
		state->packages = EnumerateRtlReceiverPackages();
		const std::string bestPkg = BestCompatiblePackageId(state->packages, state->preferredReceiverId);
		state->connectedDevices = ScanConnectedUsbSdrDevices(std::string(), bestPkg, state->lastScanError);

		char summary[320];
		if (!state->lastScanError.empty())
		{
			std::snprintf(summary, sizeof(summary), "USB scan error: %s", state->lastScanError.c_str());
		}
		else
		{
			unsigned int readyCount = 0;
			for (std::size_t i = 0; i < state->connectedDevices.size(); ++i)
			{
				if (state->connectedDevices[i].state == USB_SDR_STATUS_READY) ++readyCount;
			}
			std::snprintf(summary, sizeof(summary),
				"USB scan complete: %u connected SDR receiver(s) detected (%u ready for PDW) | %u worldwide HF/VHF/UHF models in catalog.",
				static_cast<unsigned int>(state->connectedDevices.size()),
				readyCount,
				static_cast<unsigned int>(GetWorldwideUsbSdrCatalog().size()));
		}
		SetDlgItemTextA(dialog, IDC_USB_SDR_SUMMARY, summary);
		PopulateListView(dialog);
	}

	void HandleDriverSetup(HWND dialog)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;
		HWND list = GetDlgItem(dialog, IDC_USB_SDR_LIST);
		const int selectedIndex = ListView_GetNextItem(list, -1, LVNI_SELECTED);
		if (selectedIndex < 0 || static_cast<std::size_t>(selectedIndex) >= state->visibleRows.size()) return;

		const DisplayRow& row = state->visibleRows[static_cast<std::size_t>(selectedIndex)];
		std::string infPath, instructions, error;
		if (!GenerateWinUsbDriverPackage(row.catalog, infPath, instructions, error))
		{
			MessageBoxA(dialog, error.c_str(), "PDW USB Driver Setup", MB_OK | MB_ICONWARNING);
			return;
		}

		const std::string zadigPath = FindBundledZadigExecutable();
		std::string prompt =
			"Generated a Windows 10/11 Inbox WinUSB driver specification for:\n" +
			row.catalog.vendor + " " + row.catalog.model + " [" +
			FormatUsbVidPid(row.catalog.vid, row.catalog.pid) + "]\n\n"
			"Saved INF:\n" + infPath + "\n\n";

		if (!zadigPath.empty())
		{
			prompt += "Would you like to launch the bundled Zadig 2.9 WinUSB installer now?\n"
				"(Administrator approval is required. In Zadig, select Options -> List All Devices, "
				"verify USB ID " + FormatUsbVidPid(row.catalog.vid, row.catalog.pid) +
				(row.catalog.preferredInterface >= 0 ? " Interface 0, " : ", ") +
				"and install WinUSB. Click 'No' to open the generated driver folder instead.)";
			const int answer = MessageBoxA(dialog, prompt.c_str(),
				"PDW USB SDR Driver Installer", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
			if (answer == IDYES)
			{
				const std::string toolsDir = GetReceiverRootDirectory() + "\\Driver Tools";
				const INT_PTR launchRes = reinterpret_cast<INT_PTR>(ShellExecuteA(
					dialog, "open", zadigPath.c_str(), NULL, toolsDir.c_str(), SW_SHOWNORMAL));
				if (launchRes <= 32)
				{
					MessageBoxA(dialog,
						"Zadig was not started (administrator elevation may have been cancelled). The generated WinUSB .inf remains available in Receivers\\Driver Tools\\Generated.",
						"PDW USB SDR Driver Installer", MB_OK | MB_ICONINFORMATION);
				}
			}
			else if (answer == IDNO)
			{
				const std::string::size_type sep = infPath.find_last_of("\\/");
				const std::string folder = (sep == std::string::npos) ? GetReceiverRootDirectory() : infPath.substr(0, sep);
				ShellExecuteA(dialog, "open", folder.c_str(), NULL, NULL, SW_SHOWNORMAL);
			}
		}
		else
		{
			prompt += "Open the generated WinUSB driver folder in File Explorer?";
			if (MessageBoxA(dialog, prompt.c_str(), "PDW USB SDR Driver Package",
				MB_YESNO | MB_ICONINFORMATION) == IDYES)
			{
				const std::string::size_type sep = infPath.find_last_of("\\/");
				const std::string folder = (sep == std::string::npos) ? GetReceiverRootDirectory() : infPath.substr(0, sep);
				ShellExecuteA(dialog, "open", folder.c_str(), NULL, NULL, SW_SHOWNORMAL);
			}
		}
	}

	void HandleImportDll(HWND dialog)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;

		char path[MAX_PATH] = {0};
		static const char filter[] =
			"RTL-SDR receiver DLL (rtlsdr.dll;librtlsdr.dll)\0rtlsdr.dll;librtlsdr.dll\0Windows DLL (*.dll)\0*.dll\0\0";
		OPENFILENAMEA ofn = {0};
		ofn.lStructSize = sizeof(ofn);
		ofn.hwndOwner = dialog;
		ofn.lpstrFilter = filter;
		ofn.lpstrFile = path;
		ofn.nMaxFile = sizeof(path);
		ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
		if (!GetOpenFileNameA(&ofn)) return;

		ReceiverPackage imported;
		std::string error;
		if (!ImportRtlReceiverPackage(path, std::string(), imported, error))
		{
			MessageBoxA(dialog, error.c_str(), "PDW Import Receiver DLL", MB_OK | MB_ICONERROR);
			return;
		}
		state->preferredReceiverId = imported.id;
		PerformUsbScan(dialog);
		MessageBoxA(dialog,
			("Imported receiver package '" + imported.displayName + "' and refreshed USB devices.").c_str(),
			"PDW Import Receiver DLL", MB_OK | MB_ICONINFORMATION);
	}

	void ApplyRowSelectionAndClose(HWND dialog, const DisplayRow& row)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;

		PdwUsbSdrSelectionResult chosen;
		chosen.accepted = true;
		chosen.receiverPackageId = BestCompatiblePackageId(state->packages, state->preferredReceiverId);
		chosen.rtlDeviceIndex = (row.isConnected && row.connected.rtlSdrDeviceIndex >= 0) ?
			row.connected.rtlSdrDeviceIndex : 0;

		if (row.catalog.pdwMode == USB_SDR_MODE_DIRECT_RTLSDR)
			chosen.recommendedAudioSource = 2; // AUDIO_SOURCE_RTL_SDR
		else if (row.catalog.pdwMode == USB_SDR_MODE_RTL_TCP)
			chosen.recommendedAudioSource = 1; // AUDIO_SOURCE_RTL_TCP
		else
			chosen.recommendedAudioSource = 0; // AUDIO_SOURCE_LOCAL

		chosen.summary = "Selected " + row.catalog.vendor + " " + row.catalog.model +
			" [" + FormatUsbVidPid(row.catalog.vid, row.catalog.pid) + "] (" +
			UsbSdrPdwModeLabel(row.catalog.pdwMode) + ").";

		if (state->selectionOut)
		{
			*state->selectionOut = chosen;
		}
		EndDialog(dialog, IDOK);
	}

	void HandleAutoDetect(HWND dialog)
	{
		UsbSdrDialogState* state = GetState(dialog);
		if (!state) return;
		PerformUsbScan(dialog);
		const UsbSdrAutoDetectResult autoRes = AutoDetectBestUsbSdr(
			state->connectedDevices, state->packages, state->preferredReceiverId);
		SetDlgItemTextA(dialog, IDC_USB_SDR_SUMMARY, autoRes.summary.c_str());

		if (!autoRes.foundConnectedDevice)
		{
			MessageBoxA(dialog, autoRes.summary.c_str(), "PDW USB Auto-Detect", MB_OK | MB_ICONINFORMATION);
			return;
		}

		// Highlight the auto-detected connected row in the list
		HWND list = GetDlgItem(dialog, IDC_USB_SDR_LIST);
		for (std::size_t i = 0; i < state->visibleRows.size(); ++i)
		{
			if (state->visibleRows[i].isConnected &&
				state->visibleRows[i].connected.instanceId == autoRes.device.instanceId)
			{
				ListView_SetItemState(list, static_cast<int>(i),
					LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
				ListView_EnsureVisible(list, static_cast<int>(i), FALSE);
				break;
			}
		}
		UpdateSelectedRowDetails(dialog);

		if (autoRes.readyToStart && state->selectionOut)
		{
			PdwUsbSdrSelectionResult chosen;
			chosen.accepted = true;
			chosen.recommendedAudioSource = autoRes.recommendedAudioSource;
			chosen.receiverPackageId = autoRes.recommendedReceiverId;
			chosen.rtlDeviceIndex = autoRes.recommendedRtlDeviceIndex;
			chosen.summary = autoRes.summary;
			*state->selectionOut = chosen;
			EndDialog(dialog, IDOK);
			return;
		}

		MessageBoxA(dialog, autoRes.summary.c_str(), "PDW USB Auto-Detect", MB_OK | MB_ICONINFORMATION);
	}

	INT_PTR CALLBACK UsbSdrCatalogDlgProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
	{
		switch (message)
		{
			case WM_INITDIALOG:
			{
				UsbSdrDialogState* state = reinterpret_cast<UsbSdrDialogState*>(lParam);
				SetWindowLongPtr(dialog, GWLP_USERDATA, lParam);

				SendDlgItemMessageA(dialog, IDC_USB_SDR_VIEW_MODE, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("Connected + Worldwide Supported Devices"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_VIEW_MODE, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("Connected USB SDRs Only"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_VIEW_MODE, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("Worldwide Catalog Only"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_VIEW_MODE, CB_SETCURSEL, 0, 0);

				SendDlgItemMessageA(dialog, IDC_USB_SDR_BAND_FILTER, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("All Bands (HF / VHF / UHF)"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_BAND_FILTER, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("HF Capable (< 30 MHz)"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_BAND_FILTER, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("VHF Capable (30 - 300 MHz)"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_BAND_FILTER, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>("UHF Capable (300 MHz+)"));
				SendDlgItemMessageA(dialog, IDC_USB_SDR_BAND_FILTER, CB_SETCURSEL, 0, 0);
				SendDlgItemMessageW(dialog, IDC_USB_SDR_SEARCH, EM_SETCUEBANNER, FALSE,
					reinterpret_cast<LPARAM>(L"Model or VID:PID"));

				HWND list = GetDlgItem(dialog, IDC_USB_SDR_LIST);
				ListView_SetExtendedListViewStyle(list,
					LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

				struct ColSpec { const char* title; int width; };
				const ColSpec cols[] = {
					{ "Status", 176 },
					{ "Vendor & Model", 215 },
					{ "USB ID", 90 },
					{ "Bands", 86 },
					{ "Frequency Range", 122 },
					{ "PDW Mode", 118 },
					{ "Windows Driver", 132 }
				};
				for (int i = 0; i < static_cast<int>(sizeof(cols) / sizeof(cols[0])); ++i)
				{
					LVCOLUMNA col = {0};
					col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
					col.pszText = const_cast<char*>(cols[i].title);
					col.cx = PdwWindowScale(dialog, cols[i].width);
					col.iSubItem = i;
					ListView_InsertColumn(list, i, &col);
				}

				if (state && state->standalone)
				{
					SetDlgItemTextA(dialog, IDC_USB_SDR_USE_DEVICE, "Configure in Radio...");
				}

				CenterWindow(dialog);
				PdwThemeApplyToWindow(dialog);
				PerformUsbScan(dialog);
				return TRUE;
			}

			case WM_NOTIFY:
			{
				const NMHDR* hdr = reinterpret_cast<const NMHDR*>(lParam);
				if (hdr && hdr->idFrom == IDC_USB_SDR_LIST)
				{
					if (hdr->code == LVN_ITEMCHANGED)
					{
						const NMLISTVIEW* nmlv = reinterpret_cast<const NMLISTVIEW*>(hdr);
						if ((nmlv->uChanged & LVIF_STATE) &&
							((nmlv->uNewState ^ nmlv->uOldState) & LVIS_SELECTED))
						{
							UpdateSelectedRowDetails(dialog);
						}
						return TRUE;
					}
					if (hdr->code == NM_DBLCLK)
					{
						UsbSdrDialogState* state = GetState(dialog);
						const int sel = ListView_GetNextItem(hdr->hwndFrom, -1, LVNI_SELECTED);
						if (state && sel >= 0 && static_cast<std::size_t>(sel) < state->visibleRows.size())
						{
							ApplyRowSelectionAndClose(dialog, state->visibleRows[static_cast<std::size_t>(sel)]);
							return TRUE;
						}
					}
				}
				break;
			}

			case WM_COMMAND:
			{
				const int id = LOWORD(wParam);
				const int code = HIWORD(wParam);
				if ((id == IDC_USB_SDR_VIEW_MODE || id == IDC_USB_SDR_BAND_FILTER) && code == CBN_SELCHANGE)
				{
					PopulateListView(dialog);
					return TRUE;
				}
				if (id == IDC_USB_SDR_SEARCH && code == EN_CHANGE)
				{
					PopulateListView(dialog);
					return TRUE;
				}
				switch (id)
				{
					case IDC_USB_SDR_SCAN:
						PerformUsbScan(dialog);
						return TRUE;

					case IDC_USB_SDR_AUTODETECT:
						HandleAutoDetect(dialog);
						return TRUE;

					case IDC_USB_SDR_INSTALL_DRIVER:
						HandleDriverSetup(dialog);
						return TRUE;

					case IDC_USB_SDR_IMPORT_DLL:
						HandleImportDll(dialog);
						return TRUE;

					case IDC_USB_SDR_OPEN_FOLDER:
					{
						const std::string driverTools = GetReceiverRootDirectory() + "\\Driver Tools";
						SHCreateDirectoryExA(dialog, driverTools.c_str(), NULL);
						ShellExecuteA(dialog, "open", driverTools.c_str(), NULL, NULL, SW_SHOWNORMAL);
						return TRUE;
					}

					case IDC_USB_SDR_USE_DEVICE:
					case IDOK:
					{
						UsbSdrDialogState* state = GetState(dialog);
						HWND list = GetDlgItem(dialog, IDC_USB_SDR_LIST);
						const int sel = ListView_GetNextItem(list, -1, LVNI_SELECTED);
						if (state && sel >= 0 && static_cast<std::size_t>(sel) < state->visibleRows.size())
						{
							ApplyRowSelectionAndClose(dialog, state->visibleRows[static_cast<std::size_t>(sel)]);
						}
						else
						{
							EndDialog(dialog, IDCANCEL);
						}
						return TRUE;
					}

					case IDCANCEL:
						EndDialog(dialog, IDCANCEL);
						return TRUE;
				}
				break;
			}

			case WM_CLOSE:
				EndDialog(dialog, IDCANCEL);
				return TRUE;
		}
		return FALSE;
	}
}

bool ShowUsbSdrCatalogDialog(
	HWND owner,
	const char* preferredReceiverId,
	PdwUsbSdrSelectionResult* selectionOut)
{
	PdwUsbSdrSelectionResult standaloneSelection;
	UsbSdrDialogState state;
	state.preferredReceiverId = preferredReceiverId ? preferredReceiverId : Profile.rtlReceiverId;
	state.standalone = (selectionOut == NULL);
	state.selectionOut = selectionOut ? selectionOut : &standaloneSelection;

	const INT_PTR dialogResult = GoModalDialogBoxParam(
		ghInstance,
		MAKEINTRESOURCE(USB_SDR_CATALOG_DLGBOX),
		owner ? owner : ghWnd,
		reinterpret_cast<DLGPROC>(UsbSdrCatalogDlgProc),
		reinterpret_cast<LPARAM>(&state));

	if (dialogResult != IDOK || !state.selectionOut->accepted)
		return false;

	if (!selectionOut && ghWnd)
	{
		// Standalone invocation from Monitor menu or Settings Center: open
		// Radio and Signal Sources pre-seeded with the full selection result so
		// the user can review package, device index, Test Source, and Apply/OK.
		SetPropA(ghWnd, "PDW.PendingUsbSdrSelection",
			reinterpret_cast<HANDLE>(&standaloneSelection));
		SendMessageA(ghWnd, WM_COMMAND, MAKEWPARAM(IDM_SIGNAL_SOURCES, 0), 0);
		RemovePropA(ghWnd, "PDW.PendingUsbSdrSelection");
	}
	return true;
}
