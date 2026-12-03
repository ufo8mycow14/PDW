#ifndef PDW_USB_SDR_CATALOG_H
#define PDW_USB_SDR_CATALOG_H

#ifndef STRICT
#define STRICT 1
#endif

#include "receiver_catalog.h"

#include <cstdint>
#include <string>
#include <vector>

namespace pdw
{
namespace signal
{

enum UsbSdrBandFlags : unsigned int
{
	USB_SDR_BAND_NONE = 0x00u,
	USB_SDR_BAND_HF   = 0x01u, // LF / MF / HF (< 30 MHz)
	USB_SDR_BAND_VHF  = 0x02u, // VHF (30 - 300 MHz)
	USB_SDR_BAND_UHF  = 0x04u, // UHF / L-band / SHF (300 MHz+)
	USB_SDR_BAND_ALL  = 0x07u
};

enum UsbSdrPdwMode
{
	USB_SDR_MODE_DIRECT_RTLSDR = 0,
	USB_SDR_MODE_RTL_TCP = 1,
	USB_SDR_MODE_LOCAL_AUDIO = 2
};

enum UsbSdrDriverKind
{
	USB_SDR_DRIVER_WINUSB = 0,
	USB_SDR_DRIVER_INBOX_WINUSB = 1,
	USB_SDR_DRIVER_USB_AUDIO_HID = 2,
	USB_SDR_DRIVER_VENDOR_API = 3
};

enum UsbSdrConnectionState
{
	USB_SDR_STATUS_NOT_CONNECTED = 0,
	USB_SDR_STATUS_READY = 1,
	USB_SDR_STATUS_NEEDS_WINUSB = 2,
	USB_SDR_STATUS_NEEDS_PACKAGE = 3,
	USB_SDR_STATUS_NEEDS_VENDOR_DRIVER = 4
};

struct UsbSdrCatalogEntry
{
	std::string id;
	std::uint16_t vid;
	std::uint16_t pid;
	int preferredInterface; // -1 = non-composite or interface 0; >= 0 = exact MI_xx
	std::string vendor;
	std::string model;
	std::string tunerOrChipset;
	unsigned int bandFlags;
	std::uint64_t minFrequencyHz;
	std::uint64_t maxFrequencyHz;
	UsbSdrPdwMode pdwMode;
	UsbSdrDriverKind driverKind;
	std::string productKeyword; // optional USB product substring for shared VID:PID sticks
	std::string notes;

	UsbSdrCatalogEntry();
};

// Raw USB PnP node snapshot separated from SetupAPI so unit tests can verify
// composite-interface filtering, non-SDR Realtek hub exclusion, driver state
// classification, and auto-detection deterministically.
struct RawUsbPnpNode
{
	std::string instanceId;
	std::string hardwareIds;
	std::string friendlyName;
	std::string deviceDescription;
	std::string manufacturer;
	std::string serviceName;
	bool driverLoaded;
	bool hasProblem;
	unsigned long problemCode;

	RawUsbPnpNode();
};

struct ConnectedUsbSdrDevice
{
	UsbSdrCatalogEntry catalogEntry;
	std::string instanceId;
	std::uint16_t vid;
	std::uint16_t pid;
	int usbInterface; // -1 if non-composite, >= 0 for MI_xx
	std::string usbDisplayName;
	std::string activeService;
	UsbSdrConnectionState state;
	int rtlSdrDeviceIndex; // >= 0 when correlated to EnumerateRtlSdrDevices()
	std::string serialNumber;
	std::string statusSummary;

	ConnectedUsbSdrDevice();
};

struct UsbSdrAutoDetectResult
{
	bool foundConnectedDevice;
	bool readyToStart;
	int recommendedAudioSource; // 0 = Local Audio, 1 = RTL-TCP, 2 = Direct RTL-SDR USB
	std::string recommendedReceiverId;
	int recommendedRtlDeviceIndex;
	ConnectedUsbSdrDevice device;
	std::string summary;

	UsbSdrAutoDetectResult();
};

const std::vector<UsbSdrCatalogEntry>& GetWorldwideUsbSdrCatalog();

bool UsbSdrCatalogEntryMatchesFilter(
	const UsbSdrCatalogEntry& item,
	unsigned int requiredBandFlags,
	const std::string& searchQuery);

std::vector<UsbSdrCatalogEntry> FilterUsbSdrCatalog(
	unsigned int requiredBandFlags,
	const std::string& searchQuery);

const UsbSdrCatalogEntry* MatchUsbSdrCatalogEntry(
	std::uint16_t vid,
	std::uint16_t pid,
	const std::string& usbProductHint = std::string());

bool ParseUsbVidPidInterface(
	const std::string& deviceIdOrHardwareIds,
	std::uint16_t& vid,
	std::uint16_t& pid,
	int& usbInterface);

std::vector<RawUsbPnpNode> EnumerateRawPresentUsbNodes(std::string& error);

std::vector<ConnectedUsbSdrDevice> ClassifyConnectedUsbSdrNodes(
	const std::vector<RawUsbPnpNode>& rawNodes,
	const std::vector<ReceiverPackage>& receiverPackages,
	const std::vector<RtlSdrDeviceInfo>& enumeratedRtlDevices);

std::vector<ConnectedUsbSdrDevice> ScanConnectedUsbSdrDevices(
	const std::string& receiverRoot,
	const std::string& preferredReceiverId,
	std::string& error);

UsbSdrAutoDetectResult AutoDetectBestUsbSdr(
	const std::vector<ConnectedUsbSdrDevice>& connectedDevices,
	const std::vector<ReceiverPackage>& receiverPackages,
	const std::string& preferredReceiverId = std::string());

std::string FormatUsbVidPid(std::uint16_t vid, std::uint16_t pid);
std::string FormatUsbSdrVendorAndModel(const std::string& vendor, const std::string& model);
std::string FormatUsbSdrBands(unsigned int bandFlags);
std::string FormatUsbSdrFrequencyRange(std::uint64_t minHz, std::uint64_t maxHz);
const char* UsbSdrPdwModeLabel(UsbSdrPdwMode mode);
const char* UsbSdrDriverKindLabel(UsbSdrDriverKind kind);
const char* UsbSdrConnectionStateLabel(UsbSdrConnectionState state);

std::string FindBundledZadigExecutable(
	const std::string& receiverRoot = std::string());

// Generates a standards-compliant Windows 10/11 Inbox WinUSB .inf + install
// guide under <receiverRoot>\Driver Tools\Generated\<id>\ for WinUSB-eligible
// SDR devices. Refuses non-WinUSB devices (such as SDRplay vendor-API or USB
// Audio Class receivers) to prevent overwriting a working system/vendor driver.
bool GenerateWinUsbDriverPackage(
	const UsbSdrCatalogEntry& entry,
	std::string& generatedInfPath,
	std::string& instructions,
	std::string& error,
	const std::string& receiverRoot = std::string());

} // namespace signal
} // namespace pdw

#endif
