#include "usb_sdr_catalog.h"

#include <windows.h>

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	_Post_satisfies_(condition)
	void Expect(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAILED: " << message << '\n';
			std::exit(1);
		}
	}

	std::string ReadWholeFile(const std::string& path)
	{
		std::ifstream in(path.c_str(), std::ios::binary);
		std::ostringstream ss;
		ss << in.rdbuf();
		return ss.str();
	}

	void RemoveDirectoryTree(const std::string& dir)
	{
		WIN32_FIND_DATAA data = {0};
		HANDLE find = FindFirstFileA((dir + "\\*").c_str(), &data);
		if (find != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (std::strcmp(data.cFileName, ".") == 0 || std::strcmp(data.cFileName, "..") == 0)
					continue;
				const std::string child = dir + "\\" + data.cFileName;
				if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
					RemoveDirectoryTree(child);
				else
					DeleteFileA(child.c_str());
			} while (FindNextFileA(find, &data));
			FindClose(find);
		}
		RemoveDirectoryA(dir.c_str());
	}
}

int main()
{
	using namespace pdw::signal;

	// 1. Worldwide catalog completeness across HF, VHF, UHF, RTL-SDR, Airspy, SDRplay, HackRF, RX888, FUNcube
	const std::vector<UsbSdrCatalogEntry>& catalog = GetWorldwideUsbSdrCatalog();
	Expect(catalog.size() >= 65, "worldwide USB SDR catalog covers 65+ market models");

	const std::vector<UsbSdrCatalogEntry> hfDevices = FilterUsbSdrCatalog(USB_SDR_BAND_HF, "");
	const std::vector<UsbSdrCatalogEntry> vhfDevices = FilterUsbSdrCatalog(USB_SDR_BAND_VHF, "");
	const std::vector<UsbSdrCatalogEntry> uhfDevices = FilterUsbSdrCatalog(USB_SDR_BAND_UHF, "");
	Expect(hfDevices.size() >= 14, "HF SDR coverage present");
	Expect(vhfDevices.size() >= 55, "VHF SDR coverage present");
	Expect(uhfDevices.size() >= 55, "UHF SDR coverage present");

	const std::vector<UsbSdrCatalogEntry> blogV4Search = FilterUsbSdrCatalog(USB_SDR_BAND_ALL, "Blog V4");
	Expect(blogV4Search.size() == 2, "band + keyword search locates both RTL-SDR Blog V4 and V4L");
	bool foundV4 = false, foundV4L = false;
	for (std::size_t i = 0; i < blogV4Search.size(); ++i)
	{
		if (blogV4Search[i].id == "rtlsdr-blog-v4" &&
			blogV4Search[i].tunerOrChipset.find("R828D") != std::string::npos &&
			blogV4Search[i].notes.find("V1.4.0+") != std::string::npos)
			foundV4 = true;
		if (blogV4Search[i].id == "rtlsdr-blog-v4l" &&
			blogV4Search[i].tunerOrChipset.find("R828S") != std::string::npos &&
			blogV4Search[i].notes.find("V1.4.0+") != std::string::npos)
			foundV4L = true;
	}
	Expect(foundV4 && foundV4L, "V4 (R828D) and V4L (R828S) are distinct entries referencing V1.4.0+");

	// 2. VID:PID + MI_xx parser and product-hint refinement
	std::uint16_t vid = 0, pid = 0;
	int mi = -1;
	Expect(ParseUsbVidPidInterface("USB\\VID_0BDA&PID_2838&MI_00\\6&38A180A5&0&0000", vid, pid, mi),
		"parses composite RTL2838 MI_00");
	Expect(vid == 0x0BDA && pid == 0x2838 && mi == 0, "exact VID/PID/MI_00 values");

	Expect(ParseUsbVidPidInterface("USB\\VID_0BDA&PID_2832\\00001000", vid, pid, mi),
		"parses non-composite RTL2832U");
	Expect(vid == 0x0BDA && pid == 0x2832 && mi == -1, "exact VID/PID/-1 values");

	const UsbSdrCatalogEntry* blogMatch = MatchUsbSdrCatalogEntry(0x0BDA, 0x2838, "RTLSDRBlog Blog V4");
	Expect(blogMatch && blogMatch->id == "rtlsdr-blog-v4", "product hint refines 0BDA:2838 to Blog V4");
	const UsbSdrCatalogEntry* blogV4LMatch = MatchUsbSdrCatalogEntry(0x0BDA, 0x2838, "RTLSDRBlog Blog V4L");
	Expect(blogV4LMatch && blogV4LMatch->id == "rtlsdr-blog-v4l", "product hint refines 0BDA:2838 to Blog V4L before V4");
	const UsbSdrCatalogEntry* genericMatch = MatchUsbSdrCatalogEntry(0x0BDA, 0x2838, "Bulk-In, Interface");
	Expect(genericMatch && genericMatch->id == "realtek-rtl2838uhidir",
		"generic 0BDA:2838 falls back to RTL2838UHIDIR");
	Expect(MatchUsbSdrCatalogEntry(0x0BDA, 0x0411, "Generic SuperSpeed USB Hub") == NULL,
		"Realtek USB hub 0BDA:0411 is strictly excluded from SDR catalog");
	Expect(MatchUsbSdrCatalogEntry(0x0BDA, 0x0328, "USB3.0 Card Reader") == NULL,
		"Realtek card reader 0BDA:0328 is strictly excluded from SDR catalog");

	// 3. Classification of composite nodes, non-SDR Realtek exclusions, conflicting DVB-T, SDRplay guard, and auto-detect
	std::vector<RawUsbPnpNode> mockNodes;

	RawUsbPnpNode hubNode;
	hubNode.instanceId = "USB\\VID_0BDA&PID_5411\\5&123456&0&1";
	hubNode.friendlyName = "Generic USB Hub";
	hubNode.serviceName = "USBHUB3";
	hubNode.driverLoaded = true;
	mockNodes.push_back(hubNode);

	RawUsbPnpNode compositeParent;
	compositeParent.instanceId = "USB\\VID_0BDA&PID_2838\\00000001";
	compositeParent.deviceDescription = "USB Composite Device";
	compositeParent.serviceName = "usbccgp";
	compositeParent.driverLoaded = true;
	mockNodes.push_back(compositeParent);

	RawUsbPnpNode rtlMi00;
	rtlMi00.instanceId = "USB\\VID_0BDA&PID_2838&MI_00\\6&38A180A5&0&0000";
	rtlMi00.friendlyName = "Bulk-In, Interface";
	rtlMi00.serviceName = "WinUSB";
	rtlMi00.driverLoaded = true;
	mockNodes.push_back(rtlMi00);

	RawUsbPnpNode rtlMi01Ir;
	rtlMi01Ir.instanceId = "USB\\VID_0BDA&PID_2838&MI_01\\6&38A180A5&0&0001";
	rtlMi01Ir.friendlyName = "Bulk-In, Interface (IR)";
	rtlMi01Ir.hasProblem = true;
	rtlMi01Ir.problemCode = 28;
	mockNodes.push_back(rtlMi01Ir);

	RawUsbPnpNode dvbConflictRtl;
	dvbConflictRtl.instanceId = "USB\\VID_0BDA&PID_2832\\00000099";
	dvbConflictRtl.friendlyName = "REALTEK 2832U Device";
	dvbConflictRtl.serviceName = "RTL2832UBDA";
	dvbConflictRtl.driverLoaded = true;
	mockNodes.push_back(dvbConflictRtl);

	RawUsbPnpNode sdrplayNode;
	sdrplayNode.instanceId = "USB\\VID_1DF7&PID_3000\\20010203";
	sdrplayNode.deviceDescription = "SDRplay RSP1A";
	sdrplayNode.serviceName = "sdrplay_usb";
	sdrplayNode.driverLoaded = true;
	mockNodes.push_back(sdrplayNode);

	std::vector<ReceiverPackage> mockPackages(1);
	mockPackages[0].id = "rtl-sdr-standard";
	mockPackages[0].displayName = "RTL-SDR Standard";
	mockPackages[0].compatible = true;

	std::vector<RtlSdrDeviceInfo> mockRtlDevs(1);
	mockRtlDevs[0].index = 0;
	mockRtlDevs[0].manufacturer = "RTLSDRBlog";
	mockRtlDevs[0].product = "Blog V4";
	mockRtlDevs[0].serial = "00000001";

	const std::vector<ConnectedUsbSdrDevice> classified =
		ClassifyConnectedUsbSdrNodes(mockNodes, mockPackages, mockRtlDevs);
	Expect(classified.size() == 3,
		"excludes hub, composite parent, and MI_01 IR; keeps ready RTL, DVB-conflict RTL, and RSP1A");
	Expect(classified[0].state == USB_SDR_STATUS_READY &&
		classified[0].rtlSdrDeviceIndex == 0 &&
		classified[0].catalogEntry.id == "rtlsdr-blog-v4",
		"ready MI_00 correlates with librtlsdr index 0 and refines to Blog V4");
	Expect(classified[1].state == USB_SDR_STATUS_NEEDS_WINUSB &&
		classified[1].statusSummary.find("Conflicting DVB-T") != std::string::npos,
		"flags conflicting RTL2832UBDA driver");
	Expect(classified[2].state == USB_SDR_STATUS_READY &&
		classified[2].catalogEntry.driverKind == USB_SDR_DRIVER_VENDOR_API,
		"recognizes SDRplay RSP1A vendor driver");

	const UsbSdrAutoDetectResult autoRes =
		AutoDetectBestUsbSdr(classified, mockPackages, "rtl-sdr-standard");
	Expect(autoRes.foundConnectedDevice && autoRes.readyToStart &&
		autoRes.recommendedAudioSource == 2 &&
		autoRes.recommendedReceiverId == "rtl-sdr-standard" &&
		autoRes.recommendedRtlDeviceIndex == 0,
		"auto-detect selects ready Direct RTL-SDR USB receiver");

	Expect(FormatUsbSdrVendorAndModel("RTL-SDR Blog", "RTL-SDR Blog V4") ==
		"RTL-SDR Blog V4",
		"avoids duplicate vendor prefix when model already starts with vendor");
	Expect(FormatUsbSdrVendorAndModel("Realtek / Generic", "Generic RTL2832U DVB-T/DAB/FM") ==
		"Realtek / Generic RTL2832U DVB-T/DAB/FM",
		"avoids duplicate trailing slash-alias prefix in vendor + model");
	Expect(UsbSdrCatalogEntryMatchesFilter(*blogMatch, USB_SDR_BAND_HF, "v4") &&
		!UsbSdrCatalogEntryMatchesFilter(*blogMatch, USB_SDR_BAND_HF, "sdrplay"),
		"single-entry filter predicate matches FilterUsbSdrCatalog without heap copies");

	// 4. WinUSB .inf generator & safety refusal on SDRplay / FUNcube
	char cwdBuf[MAX_PATH] = {0};
	Expect(GetCurrentDirectoryA(MAX_PATH, cwdBuf) != 0, "current working directory available");
	char dirName[64];
	std::snprintf(dirName, sizeof(dirName), "PDWUsbSdrTests-%lu",
		static_cast<unsigned long>(GetCurrentProcessId()));
	const std::string testRoot = std::string(cwdBuf) + "\\" + dirName;
	RemoveDirectoryTree(testRoot);
	Expect(CreateDirectoryA(testRoot.c_str(), NULL) != FALSE, "creates test root");

	std::string infPath, instructions, error;
	Expect(GenerateWinUsbDriverPackage(*blogMatch, infPath, instructions, error, testRoot),
		"generates WinUSB .inf package for RTL-SDR Blog V4");
	const std::string infContents = ReadWholeFile(infPath);
	Expect(infContents.find("USB\\VID_0BDA&PID_2838&MI_00") != std::string::npos &&
		infContents.find("Needs   = WINUSB.NT") != std::string::npos &&
		infContents.find("{DEE824EF-729B-4A0E-9C14-B7117D33A817}") != std::string::npos,
		"generated .inf binds MI_00 to inbox WINUSB.NT and librtlsdr DeviceInterfaceGUID");

	const UsbSdrCatalogEntry* rsp1a = MatchUsbSdrCatalogEntry(0x1DF7, 0x3000, "");
	Expect(rsp1a != NULL, "RSP1A entry exists");
	Expect(!GenerateWinUsbDriverPackage(*rsp1a, infPath, instructions, error, testRoot),
		"refuses to overwrite SDRplay vendor driver with WinUSB");

	const UsbSdrCatalogEntry* funcube = MatchUsbSdrCatalogEntry(0x04D8, 0xFB31, "");
	Expect(funcube != NULL, "FUNcube Pro+ entry exists");
	Expect(!GenerateWinUsbDriverPackage(*funcube, infPath, instructions, error, testRoot),
		"refuses WinUSB generation for Inbox USB Audio Class FUNcube");

	// 5. Live SetupAPI USB scan smoke (must succeed without error on any Windows host)
	std::string liveScanError;
	const std::vector<RawUsbPnpNode> liveNodes = EnumerateRawPresentUsbNodes(liveScanError);
	Expect(liveScanError.empty(), "live Windows SetupAPI USB enumeration succeeds cleanly");
	const std::vector<ConnectedUsbSdrDevice> liveSdrs =
		ClassifyConnectedUsbSdrNodes(liveNodes, mockPackages, std::vector<RtlSdrDeviceInfo>());
	for (std::size_t i = 0; i < liveSdrs.size(); ++i)
	{
		Expect(liveSdrs[i].vid != 0x0BDA || (liveSdrs[i].pid != 0x0411 &&
			liveSdrs[i].pid != 0x5411 && liveSdrs[i].pid != 0x0328),
			"live scan never misclassifies Realtek hubs or card readers as SDRs");
	}

	RemoveDirectoryTree(testRoot);
	std::cout << "USB SDR catalog and scanner tests passed (" << catalog.size()
		<< " catalog models; " << liveSdrs.size() << " live USB SDR(s) detected)\n";
	return 0;
}
