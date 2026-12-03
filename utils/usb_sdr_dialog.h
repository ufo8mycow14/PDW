#ifndef PDW_USB_SDR_DIALOG_H
#define PDW_USB_SDR_DIALOG_H

#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>
#include <string>

struct PdwUsbSdrSelectionResult
{
	bool accepted;
	int recommendedAudioSource; // 0 = Local, 1 = RTL-TCP, 2 = Direct RTL-SDR USB
	std::string receiverPackageId;
	int rtlDeviceIndex;
	std::string summary;

	PdwUsbSdrSelectionResult()
		: accepted(false), recommendedAudioSource(2), rtlDeviceIndex(0) {}
};

// Opens the modal USB SDR Devices, Auto-Detect & Driver/Package Installer dialog.
// If selectionOut is non-null (when invoked from Radio and Signal Sources),
// choosing "Use Selected Device" returns true and populates selectionOut without
// mutating persisted Profile state directly. When invoked standalone (selectionOut
// is null), choosing "Use Selected Device" opens Radio and Signal Sources with
// the selected device ready to test and apply.
bool ShowUsbSdrCatalogDialog(
	HWND owner,
	const char* preferredReceiverId,
	PdwUsbSdrSelectionResult* selectionOut);

#endif
