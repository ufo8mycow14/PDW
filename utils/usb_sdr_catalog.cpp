#ifndef STRICT
#define STRICT 1
#endif

#include "usb_sdr_catalog.h"

#include <windows.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pdw
{
namespace signal
{

namespace
{
	std::string JoinPath(const std::string& left, const std::string& right)
	{
		if (left.empty()) return right;
		if (right.empty()) return left;
		const char tail = left[left.size() - 1];
		if (tail == '\\' || tail == '/') return left + right;
		return left + "\\" + right;
	}

	bool IsRegularFile(const std::string& path)
	{
		const DWORD attributes = GetFileAttributesA(path.c_str());
		return attributes != INVALID_FILE_ATTRIBUTES &&
			(attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 &&
			(attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
	}

	bool IsDirectory(const std::string& path)
	{
		const DWORD attributes = GetFileAttributesA(path.c_str());
		return attributes != INVALID_FILE_ATTRIBUTES &&
			(attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
			(attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
	}

	std::string Lowercase(const std::string& value)
	{
		std::string lowered(value);
		std::transform(lowered.begin(), lowered.end(), lowered.begin(),
			[](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
		return lowered;
	}

	std::string SanitizeSlug(const std::string& value)
	{
		std::string out;
		bool prevDash = false;
		for (std::size_t i = 0; i < value.size() && out.size() < 48; ++i)
		{
			const unsigned char ch = static_cast<unsigned char>(value[i]);
			if (std::isalnum(ch))
			{
				out.push_back(static_cast<char>(std::tolower(ch)));
				prevDash = false;
			}
			else if (!out.empty() && !prevDash)
			{
				out.push_back('-');
				prevDash = true;
			}
		}
		while (!out.empty() && out[out.size() - 1] == '-')
			out.erase(out.size() - 1);
		return out.empty() ? "usb-sdr" : out;
	}

	UsbSdrCatalogEntry MakeEntry(
		const char* id,
		std::uint16_t vid,
		std::uint16_t pid,
		int preferredInterface,
		const char* vendor,
		const char* model,
		const char* chipset,
		unsigned int bands,
		std::uint64_t minHz,
		std::uint64_t maxHz,
		UsbSdrPdwMode mode,
		UsbSdrDriverKind driver,
		const char* productKeyword,
		const char* notes)
	{
		UsbSdrCatalogEntry entry;
		entry.id = id;
		entry.vid = vid;
		entry.pid = pid;
		entry.preferredInterface = preferredInterface;
		entry.vendor = vendor;
		entry.model = model;
		entry.tunerOrChipset = chipset;
		entry.bandFlags = bands;
		entry.minFrequencyHz = minHz;
		entry.maxFrequencyHz = maxHz;
		entry.pdwMode = mode;
		entry.driverKind = driver;
		entry.productKeyword = productKeyword ? productKeyword : "";
		entry.notes = notes ? notes : "";
		return entry;
	}

	std::vector<UsbSdrCatalogEntry> BuildWorldwideCatalog()
	{
		const unsigned int HF = USB_SDR_BAND_HF;
		const unsigned int VHF = USB_SDR_BAND_VHF;
		const unsigned int UHF = USB_SDR_BAND_UHF;
		const unsigned int HF_VHF_UHF = HF | VHF | UHF;
		const unsigned int VHF_UHF = VHF | UHF;

		std::vector<UsbSdrCatalogEntry> items;
		items.reserve(84);

		// --- Direct RTL-SDR USB Receivers (Worldwide Branded & Upstream librtlsdr VID:PIDs) ---
		// Order V4L before V4 so the more specific "blog v4l" product hint matches first.
		items.push_back(MakeEntry("rtlsdr-blog-v4l", 0x0BDA, 0x2838, 0,
			"RTL-SDR Blog", "RTL-SDR Blog V4L", "RTL2832U + R828S + HF Upconverter",
			HF_VHF_UHF, 500000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "blog v4l",
			"Lite R828S variant with built-in HF upconverter + triplexed HF/VHF/UHF filtering; requires RTL-SDR Blog V1.4.0+ rtlsdr.dll (V1.4.0 bundled in 32-bit PDW; V1.4.1 supported for custom installs) and WinUSB on Interface 0."));
		items.push_back(MakeEntry("rtlsdr-blog-v4", 0x0BDA, 0x2838, 0,
			"RTL-SDR Blog", "RTL-SDR Blog V4", "RTL2832U + R828D + HF Upconverter",
			HF_VHF_UHF, 500000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "blog v4",
			"Built-in HF upconverter + triplexed HF/VHF/UHF filtering; requires RTL-SDR Blog V1.4.0+ rtlsdr.dll (V1.4.0 bundled in 32-bit PDW; V1.4.1 supported for custom installs) and WinUSB on Interface 0."));
		items.push_back(MakeEntry("rtlsdr-blog-v3", 0x0BDA, 0x2838, 0,
			"RTL-SDR Blog", "RTL-SDR Blog V3", "RTL2832U + R860/R820T2 (Direct-Sampling HF)",
			HF_VHF_UHF, 500000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "blog v3",
			"1 PPM TCXO, SMA, bias-tee, VHF/UHF quadrature + HF Q-branch direct sampling; uses WinUSB on Interface 0."));
		items.push_back(MakeEntry("nooelec-nesdr-smart-xtr", 0x0BDA, 0x2838, 0,
			"Nooelec", "NESDR SMArt XTR / SMArtee XTR", "RTL2832U + Elonics E4000",
			VHF_UHF, 55000000ULL, 2300000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "xtr",
			"Extended UHF/L-band range up to 2.3 GHz (small L-band gap near 1.1 GHz); uses WinUSB on Interface 0."));
		items.push_back(MakeEntry("nooelec-nesdr-smart", 0x0BDA, 0x2838, 0,
			"Nooelec", "NESDR SMArt v4 / v5 / SMArtee / Nano 3", "RTL2832U + R820T2 / R860",
			HF_VHF_UHF, 25000000ULL, 1750000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "nesdr",
			"0.5 PPM TCXO aluminum enclosure SDR covering upper HF (10m), VHF and UHF paging bands; WinUSB on Interface 0."));
		items.push_back(MakeEntry("flightaware-prostick", 0x0BDA, 0x2838, 0,
			"FlightAware", "Pro Stick / Pro Stick Plus", "RTL2832U + R820T2 + RF LNA",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "flightaware",
			"High-gain RTL2832U receiver (Pro Stick covers VHF/UHF; Pro Stick Plus adds 1090 MHz SAW filter); WinUSB on Interface 0."));
		items.push_back(MakeEntry("radarbox-flightstick", 0x0BDA, 0x2838, 0,
			"AirNav RadarBox", "FlightStick VHF / UHF", "RTL2832U + R820T2",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "radarbox",
			"Integrated LNA RTL2832U USB receiver; uses WinUSB on Interface 0."));
		items.push_back(MakeEntry("realtek-rtl2838uhidir", 0x0BDA, 0x2838, 0,
			"Realtek / Generic", "RTL2838UHIDIR / ezcap USB 2.0 DVB-T/DAB/FM", "RTL2832U + R820T2 / R860 / R828D / E4000",
			HF_VHF_UHF, 500000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Standard composite RTL-SDR USB ID worldwide (includes unbranded R820T2/R860/Blog V3/V4 sticks). Bind WinUSB to Interface 0 (MI_00); ignore MI_01 IR."));
		items.push_back(MakeEntry("realtek-rtl2832u", 0x0BDA, 0x2832, 0,
			"Realtek / Generic", "Generic RTL2832U SDR", "RTL2832U + R820T / R820T2 / E4000 / FC0013",
			HF_VHF_UHF, 22000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Primary single-interface or composite Realtek RTL2832U SDR; supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("pidcodes-open-rtlsdr", 0x1209, 0x2832, 0,
			"Open Hardware (pid.codes)", "Open-Source RTL2832U SDR", "RTL2832U + R820T2 / R860",
			HF_VHF_UHF, 500000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Community open-hardware RTL2832U receiver using pid.codes VID:PID; bind WinUSB."));

		// All remaining upstream librtlsdr known_devices[] VID:PIDs
		items.push_back(MakeEntry("astrometa-dvbt2", 0x15F4, 0x0131, 0,
			"Astrometa", "DVB-T / DVB-T2 USB Stick", "RTL2832P + R828D",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Composite Astrometa RTL2832P/R828D stick; install WinUSB on Interface 0."));
		items.push_back(MakeEntry("hanftek-astrometa", 0x15F4, 0x0133, 0,
			"HanfTek", "Astrometa DVB-T2 / FM / DAB", "RTL2832P + R828D",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly by librtlsdr via WinUSB on Interface 0."));
		items.push_back(MakeEntry("terratec-cinergy-t-r1", 0x0CCD, 0x00A9, 0,
			"TerraTec", "Cinergy T Stick Black (Rev 1)", "RTL2832U + FC0012",
			VHF_UHF, 22000000ULL, 948600000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"VHF/UHF Fitipower FC0012 tuner; supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-noxon-r1b3", 0x0CCD, 0x00B3, 0,
			"TerraTec", "NOXON DAB/DAB+ USB Dongle (Rev 1)", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-noxon-b4", 0x0CCD, 0x00B4, 0,
			"TerraTec", "Deutschlandradio / NOXON DAB Stick", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-noxon-b5", 0x0CCD, 0x00B5, 0,
			"TerraTec", "NOXON DAB Stick - Radio Energy", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-media-broadcast", 0x0CCD, 0x00B7, 0,
			"TerraTec", "Media Broadcast DAB Stick", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-br-dab", 0x0CCD, 0x00B8, 0,
			"TerraTec", "BR DAB Stick", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-wdr-dab", 0x0CCD, 0x00B9, 0,
			"TerraTec", "WDR DAB Stick", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-muenchen-dab", 0x0CCD, 0x00C0, 0,
			"TerraTec", "Muenchen DAB Stick", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-fraunhofer-dab", 0x0CCD, 0x00C6, 0,
			"TerraTec", "Fraunhofer DAB Stick", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-cinergy-t-rc", 0x0CCD, 0x00D3, 0,
			"TerraTec", "Cinergy T Stick RC (Rev 3)", "RTL2832U + E4000",
			VHF_UHF, 52000000ULL, 2200000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Elonics E4000 VHF/UHF tuner; supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-t-stick-plus", 0x0CCD, 0x00D7, 0,
			"TerraTec", "T Stick PLUS", "RTL2832U + E4000",
			VHF_UHF, 52000000ULL, 2200000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("terratec-noxon-rev2", 0x0CCD, 0x00E0, 0,
			"TerraTec", "NOXON DAB/DAB+ USB Dongle (Rev 2)", "RTL2832U + E4000 / R820T",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("dexatek-logilink-vg0002a", 0x1D19, 0x1101, 0,
			"Dexatek", "DK DVB-T Dongle (Logilink VG0002A)", "RTL2832U + FC2580 / E4000",
			VHF_UHF, 52000000ULL, 2200000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("dexatek-msi-digivox-mini-ii", 0x1D19, 0x1102, 0,
			"Dexatek / MSI", "DK DVB-T Dongle (MSI DigiVox mini II V3.0)", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("dexatek-5217-dvbt", 0x1D19, 0x1103, 0,
			"Dexatek", "DK 5217 DVB-T Dongle", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("msi-digivox-micro-hd", 0x1D19, 0x1104, 0,
			"MSI", "DigiVox Micro HD", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("leadtek-winfast-dtv-dongle-mini-d", 0x0413, 0x6680, 0,
			"Leadtek", "DigitalNow Quad DVB-T / WinFast DTV", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("leadtek-winfast-dtv-mini", 0x0413, 0x6F0F, 0,
			"Leadtek", "WinFast DTV Dongle mini", "RTL2832U + FC0012",
			VHF_UHF, 22000000ULL, 948600000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("genius-tvgo-t03", 0x0458, 0x707F, 0,
			"Genius", "TVGo DVB-T03 USB Dongle", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("pixelview-pv-dt235u", 0x1554, 0x5020, 0,
			"PixelView", "PV-DT235U(RN)", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("compro-videomate-u620f", 0x185B, 0x0620, 0,
			"Compro", "Videomate U620F", "RTL2832U + E4000",
			VHF_UHF, 52000000ULL, 2200000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("compro-videomate-u650f", 0x185B, 0x0650, 0,
			"Compro", "Videomate U650F", "RTL2832U + E4000",
			VHF_UHF, 52000000ULL, 2200000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("compro-videomate-u680f", 0x185B, 0x0680, 0,
			"Compro", "Videomate U680F", "RTL2832U + E4000",
			VHF_UHF, 52000000ULL, 2200000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("gigabyte-gt-u7300", 0x1B80, 0xD393, 0,
			"GIGABYTE", "GT-U7300", "RTL2832U + FC0012",
			VHF_UHF, 22000000ULL, 948600000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("dikom-usb-dvbt", 0x1B80, 0xD394, 0,
			"DIKOM", "USB-DVBT HD", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("peak-102569agpk", 0x1B80, 0xD395, 0,
			"Peak", "102569AGPK DVB-T", "RTL2832U + FC0012",
			VHF_UHF, 22000000ULL, 948600000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("kworld-kw-ub450-t", 0x1B80, 0xD397, 0,
			"KWorld", "KW-UB450-T USB DVB-T Pico TV", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("zaapa-zt-mindvbzp", 0x1B80, 0xD398, 0,
			"Zaapa", "ZT-MINDVBZP", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("sveon-stv20", 0x1B80, 0xD39D, 0,
			"SVEON", "STV20 DVB-T USB & FM", "RTL2832U + FC0012",
			VHF_UHF, 22000000ULL, 948600000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("twintech-ut-40", 0x1B80, 0xD3A4, 0,
			"Twintech", "UT-40", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("asus-u3100mini-plus", 0x1B80, 0xD3A8, 0,
			"ASUS", "U3100MINI_PLUS_V2", "RTL2832U + FC0013",
			VHF_UHF, 22000000ULL, 1100000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("sveon-stv27", 0x1B80, 0xD3AF, 0,
			"SVEON", "STV27 DVB-T USB & FM", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("sveon-stv21", 0x1B80, 0xD3B0, 0,
			"SVEON", "STV21 DVB-T USB & FM", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("sweex-dvbt", 0x1F4D, 0xA803, 0,
			"Sweex", "DVB-T USB", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("gtek-t803", 0x1F4D, 0xB803, 0,
			"GTek", "T803", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("lifeview-lv5tdlx", 0x1F4D, 0xC803, 0,
			"Lifeview", "LV5TDeluxe DVB-T", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("mygica-td312", 0x1F4D, 0xD286, 0,
			"MyGica", "TD312", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));
		items.push_back(MakeEntry("prolectrix-dv107669", 0x1F4D, 0xD803, 0,
			"PROLECTRIX", "DV107669", "RTL2832U",
			VHF_UHF, 24000000ULL, 1766000000ULL,
			USB_SDR_MODE_DIRECT_RTLSDR, USB_SDR_DRIVER_WINUSB, "",
			"Supported directly in PDW via WinUSB."));

		// --- Worldwide Wideband HF / VHF / UHF USB SDRs (RTL-TCP Bridge or Local/USB Audio) ---
		items.push_back(MakeEntry("airspy-r2", 0x1D50, 0x60A1, 0,
			"Airspy", "Airspy R2 / Airspy Mini", "R820T2 / R860 + LPC4370 (12-bit)",
			VHF_UHF, 24000000ULL, 1800000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_INBOX_WINUSB, "",
			"Loads Windows Inbox WinUSB automatically. Connect to PDW via airspy_tcp (RTL-TCP mode) or virtual audio from SDR#/SDR++."));
		items.push_back(MakeEntry("airspy-hf-discovery", 0x03EB, 0x800C, 0,
			"Airspy", "Airspy HF+ / HF+ Dual Port / HF+ Discovery", "STA709 High-Dynamic-Range HF/VHF",
			HF | VHF, 500ULL, 260000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_INBOX_WINUSB, "",
			"Covers 0.5 kHz - 31 MHz HF and 60 - 260 MHz VHF (including 148 MHz VHF paging). Uses Windows Inbox WinUSB; feed PDW via RTL-TCP bridge or virtual audio."));

		// SDRplay family (Vendor API - protected from WinUSB replacement)
		items.push_back(MakeEntry("sdrplay-rsp1", 0x1DF7, 0x2500, -1,
			"SDRplay", "RSP1", "MSi001 + MSi2500 (12-bit)",
			HF_VHF_UHF, 10000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"Install the official SDRplay API driver (do NOT replace with WinUSB unless using open-source libmirisdr/miri_tcp). Feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));
		items.push_back(MakeEntry("sdrplay-rsp1a", 0x1DF7, 0x3000, -1,
			"SDRplay", "RSP1A", "MSi001 + MSi2500 (14-bit)",
			HF_VHF_UHF, 1000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"1 kHz - 2 GHz LF/MF/HF/VHF/UHF receiver. Keep the official SDRplay API Service installed and feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));
		items.push_back(MakeEntry("sdrplay-rsp2", 0x1DF7, 0x3010, -1,
			"SDRplay", "RSP2 / RSP2pro", "MSi001 + MSi2500 (Multi-Antenna)",
			HF_VHF_UHF, 1000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"1 kHz - 2 GHz HF/VHF/UHF receiver. Keep the official SDRplay API Service installed and feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));
		items.push_back(MakeEntry("sdrplay-rspduo", 0x1DF7, 0x3020, -1,
			"SDRplay", "RSPduo (Dual-Tuner)", "Dual MSi001 + MSi2500 (14-bit)",
			HF_VHF_UHF, 1000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"Dual-tuner 1 kHz - 2 GHz receiver. Keep the official SDRplay API Service installed and feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));
		items.push_back(MakeEntry("sdrplay-rspdx", 0x1DF7, 0x3030, -1,
			"SDRplay", "RSPdx", "MSi001 + MSi2500 (HDR LF/MF/HF + VHF/UHF)",
			HF_VHF_UHF, 1000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"HDR 1 kHz - 2 GHz receiver. Keep the official SDRplay API Service installed and feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));
		items.push_back(MakeEntry("sdrplay-rsp1b", 0x1DF7, 0x3050, -1,
			"SDRplay", "RSP1B", "MSi001 + MSi2500 (14-bit Low-Noise)",
			HF_VHF_UHF, 1000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"1 kHz - 2 GHz metal-enclosure SDR. Keep the official SDRplay API Service installed and feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));
		items.push_back(MakeEntry("sdrplay-rspdx-r2", 0x1DF7, 0x3060, -1,
			"SDRplay", "RSPdx-R2", "MSi001 + MSi2500 (HDR Rev 2)",
			HF_VHF_UHF, 1000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"1 kHz - 2 GHz flagship SDR. Keep the official SDRplay API Service installed and feed PDW via rsp_tcp (RTL-TCP) or virtual audio."));

		// Mirics open hardware
		items.push_back(MakeEntry("mirics-msi2500-hauppauge", 0x2040, 0xD300, 0,
			"Mirics / Hauppauge", "MSi2500 + MSi001 Wideband USB SDR", "MSi2500 + MSi001",
			HF_VHF_UHF, 100000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"Uses WinUSB + miri_tcp (RTL-TCP bridge) or SDR++ to feed PDW."));
		items.push_back(MakeEntry("mirics-dexatek-1105", 0x1D19, 0x1105, 0,
			"Mirics / Dexatek", "MSi2500 USB Receiver", "MSi2500 + MSi001",
			HF_VHF_UHF, 100000ULL, 2000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"Uses WinUSB + miri_tcp (RTL-TCP bridge) to feed PDW."));

		// Great Scott Gadgets HackRF family
		items.push_back(MakeEntry("gsg-hackrf-one", 0x1D50, 0x6089, 0,
			"Great Scott Gadgets", "HackRF One / HackRF Pro", "MAX2837 + RFFC5072 + LPC4320",
			HF_VHF_UHF, 1000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"1 MHz - 6 GHz wideband transceiver. Uses WinUSB; connect to PDW via hackrf_tcp / SoapySDR RTL-TCP or virtual audio."));
		items.push_back(MakeEntry("gsg-jawbreaker", 0x1D50, 0x604B, 0,
			"Great Scott Gadgets", "HackRF Jawbreaker", "MAX2837 + RFFC5072",
			HF_VHF_UHF, 10000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"Uses WinUSB; connect to PDW via hackrf_tcp or virtual audio."));
		items.push_back(MakeEntry("ccc-rad1o", 0x1D50, 0xCC15, 0,
			"CCC / Great Scott Gadgets", "rad1o SDR", "MAX2837 + RFFC5071",
			HF_VHF_UHF, 50000000ULL, 4000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"Uses WinUSB; connect to PDW via hackrf_tcp or virtual audio."));
		items.push_back(MakeEntry("portapack-mayhem", 0x1D50, 0x6018, 0,
			"PortaPack / Mayhem", "HackRF PortaPack H2 / H4 (USB SDR Mode)", "MAX2837 + RFFC5072",
			HF_VHF_UHF, 1000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"PortaPack in USB HackRF mode; uses WinUSB + hackrf_tcp or USB audio."));

		// RX888 / Direct-Sampling HF+VHF/UHF
		items.push_back(MakeEntry("rx888-mkii", 0x04B4, 0x00F1, 0,
			"RX888 / IK1XPV", "RX888 / RX888 MkII / BBRF103", "LTC2208 16-bit ADC + R828D + Cypress FX3",
			HF_VHF_UHF, 1000ULL, 1800000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_WINUSB, "",
			"16-bit 64/128 MSPS direct-sampling HF + R828D VHF/UHF. Uses WinUSB on FX3 streamer; route demodulated audio from SDR Console / HDSDR / SDR++ into PDW."));
		items.push_back(MakeEntry("rx888-fx3-bootloader", 0x04B4, 0x00F3, 0,
			"RX888 / Cypress", "RX888 / BBRF103 (FX3 Bootloader)", "Cypress EZ-USB FX3",
			HF_VHF_UHF, 1000ULL, 1800000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_WINUSB, "",
			"Pre-firmware FX3 USB 3.0 bootloader for RX888 / RX888 MkII / BBRF103; bind WinUSB so ExtIO/SDR host software can upload firmware."));

		// Analog Devices ADALM-Pluto
		items.push_back(MakeEntry("adi-plutosdr", 0x0456, 0xB673, 0,
			"Analog Devices", "ADALM-Pluto (PlutoSDR)", "AD9363 / AD9364 + Zynq-7010",
			VHF_UHF, 70000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"70 MHz - 6 GHz (325 MHz - 3.8 GHz stock). Uses libiio WinUSB interface; connect to PDW via pluto_tcp (RTL-TCP) or virtual audio."));

		// Nuand bladeRF
		items.push_back(MakeEntry("nuand-bladerf1", 0x1D50, 0x6066, 0,
			"Nuand", "bladeRF x40 / x115", "LMS6002D + Cyclone IV",
			VHF_UHF, 300000000ULL, 3800000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"300 MHz - 3.8 GHz (down to 60 kHz HF/VHF with XB-200 transverter). Uses WinUSB; feed PDW via RTL-TCP bridge or virtual audio."));
		items.push_back(MakeEntry("nuand-bladerf2-micro", 0x2CF0, 0x5250, 0,
			"Nuand", "bladeRF 2.0 micro (xA4 / xA9)", "AD9361 + Cyclone V",
			VHF_UHF, 47000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"47 MHz - 6 GHz 2x2 MIMO SDR. Uses WinUSB; feed PDW via SoapySDR RTL-TCP or virtual audio."));
		items.push_back(MakeEntry("nuand-bladerf-legacy", 0x2CF0, 0x5246, 0,
			"Nuand", "bladeRF USB 3.0", "LMS6002D / AD9361",
			VHF_UHF, 47000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"Uses WinUSB; feed PDW via RTL-TCP bridge or virtual audio."));

		// MyriadRF LimeSDR
		items.push_back(MakeEntry("myriadrf-limesdr-usb", 0x1D50, 0x6108, 0,
			"MyriadRF", "LimeSDR-USB", "LMS7002M + FX3",
			HF_VHF_UHF, 100000ULL, 3800000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"100 kHz - 3.8 GHz HF/VHF/UHF SDR. Uses WinUSB; feed PDW via SoapySDR RTL-TCP or virtual audio."));
		items.push_back(MakeEntry("myriadrf-limesdr-mini", 0x0403, 0x601F, 0,
			"MyriadRF", "LimeSDR Mini / Mini 2.0", "LMS7002M + FT601 USB 3.0",
			VHF_UHF, 10000000ULL, 3500000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_VENDOR_API, "",
			"10 MHz - 3.5 GHz SDR using FTDI FT601 D3XX driver; feed PDW via SoapySDR RTL-TCP or virtual audio."));

		// Ettus Research USRP B200 series
		items.push_back(MakeEntry("ettus-usrp-b200", 0x2500, 0x0020, 0,
			"Ettus Research / NI", "USRP B200 / B210", "AD9361 / AD9364 + Spartan-6",
			VHF_UHF, 70000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"70 MHz - 6 GHz precision SDR. Uses UHD WinUSB driver; feed PDW via RTL-TCP bridge or virtual audio."));
		items.push_back(MakeEntry("ettus-usrp-b200mini", 0x2500, 0x0021, 0,
			"Ettus Research / NI", "USRP B200mini / B205mini-i", "AD9364 + Spartan-6",
			VHF_UHF, 70000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"70 MHz - 6 GHz compact SDR. Uses UHD WinUSB driver; feed PDW via RTL-TCP bridge or virtual audio."));
		items.push_back(MakeEntry("ettus-usrp-b205mini", 0x2500, 0x0022, 0,
			"Ettus Research / NI", "USRP B205mini", "AD9364 + Spartan-6",
			VHF_UHF, 70000000ULL, 6000000000ULL,
			USB_SDR_MODE_RTL_TCP, USB_SDR_DRIVER_WINUSB, "",
			"70 MHz - 6 GHz compact SDR. Uses UHD WinUSB driver; feed PDW via RTL-TCP bridge or virtual audio."));

		// FUNcube Dongle Pro / Pro+ & USB Audio SDRs (Windows Inbox USB Audio + HID)
		items.push_back(MakeEntry("funcube-dongle-pro-plus", 0x04D8, 0xFB31, -1,
			"AMSAT-UK / Hanlincrest", "FUNcube Dongle Pro+", "MSi001 + 192 kHz USB Audio",
			HF_VHF_UHF, 150000ULL, 1900000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_USB_AUDIO_HID, "",
			"150 kHz - 240 MHz & 420 MHz - 1.9 GHz. Uses built-in Windows USB Audio + HID (no external driver needed!). Select Local Audio or virtual cable from SDR host."));
		items.push_back(MakeEntry("funcube-dongle-pro", 0x04D8, 0xFB56, -1,
			"AMSAT-UK / Hanlincrest", "FUNcube Dongle Pro", "E4000 + 96 kHz USB Audio",
			VHF_UHF, 64000000ULL, 1700000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_USB_AUDIO_HID, "",
			"64 MHz - 1.7 GHz VHF/UHF SDR. Uses built-in Windows USB Audio + HID (no external driver needed!)."));
		items.push_back(MakeEntry("perseus-hf", 0x04B4, 0x325C, 0,
			"Microtelecom", "Perseus Direct-Sampling HF Receiver", "14-bit 80 MSPS DDC HF",
			HF, 10000ULL, 40000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_WINUSB, "",
			"10 kHz - 40 MHz reference HF receiver; uses WinUSB and feeds HF ACARS/paging audio to PDW via Virtual Audio."));
		items.push_back(MakeEntry("softrock-peaberry-hf", 0x16C0, 0x05DC, -1,
			"SoftRock / AE9RB", "SoftRock Ensemble / Peaberry HF SDR", "Si570 + Soundcard/USB IQ",
			HF, 100000ULL, 30000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_USB_AUDIO_HID, "peaberry",
			"HF QSD transceiver/receiver; feeds demodulated audio to PDW via Windows Local Audio."));
		items.push_back(MakeEntry("icom-ic-r8600", 0x0C26, 0x0023, -1,
			"Icom", "IC-R8600 Wideband Communications Receiver", "FPGA DDC 10 kHz - 3 GHz USB Audio/IQ",
			HF_VHF_UHF, 10000ULL, 3000000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_USB_AUDIO_HID, "",
			"10 kHz - 3 GHz HF/VHF/UHF receiver; exposes a native USB Audio capture endpoint selectable directly in PDW Interface Setup!"));
		items.push_back(MakeEntry("icom-ic-705", 0x0C26, 0x0036, -1,
			"Icom", "IC-705 HF/VHF/UHF SDR Transceiver", "Direct-Sampling + VHF/UHF USB Audio",
			HF_VHF_UHF, 30000ULL, 470000000ULL,
			USB_SDR_MODE_LOCAL_AUDIO, USB_SDR_DRIVER_USB_AUDIO_HID, "",
			"30 kHz - 200 MHz & 400 - 470 MHz; exposes a native USB Audio capture endpoint selectable directly in PDW Interface Setup!"));

		return items;
	}

	bool ReadSetupPropertyString(HDEVINFO devInfo, SP_DEVINFO_DATA& devData,
		DWORD property, std::string& out)
	{
		out.clear();
		char buffer[1024] = {0};
		DWORD regType = 0;
		DWORD required = 0;
		if (!SetupDiGetDeviceRegistryPropertyA(devInfo, &devData, property,
			&regType, reinterpret_cast<PBYTE>(buffer), sizeof(buffer) - 2, &required))
		{
			return false;
		}
		if (!required || required > sizeof(buffer) - 2) return false;
		if (regType == REG_MULTI_SZ)
		{
			const std::string properties(buffer, required);
			std::size_t cursor = 0;
			while (cursor < properties.size() && properties[cursor] != '\0')
			{
				const auto next = properties.find('\0', cursor);
				if (next == std::string::npos) { out.clear(); return false; }
				if (!out.empty()) out.push_back(';');
				out.append(properties, cursor, next - cursor);
				cursor = next + 1;
			}
			return !out.empty();
		}
		if (regType != REG_SZ && regType != REG_EXPAND_SZ) return false;
		buffer[required] = '\0';
		out = buffer;
		return !out.empty();
	}

	bool IsWinUsbService(const std::string& serviceLower)
	{
		return serviceLower == "winusb" || serviceLower == "libusb0" || serviceLower == "libusbk";
	}

	bool IsConflictingDvbService(const std::string& serviceLower)
	{
		return serviceLower.find("rtl2832") != std::string::npos ||
			serviceLower.find("bda") != std::string::npos ||
			serviceLower.find("dvb") != std::string::npos;
	}

	bool IsUsbAudioOrHidService(const std::string& serviceLower)
	{
		return serviceLower == "usbaudio" || serviceLower == "usbaudio2" ||
			serviceLower == "hidusb" || serviceLower == "usbccgp";
	}

	std::string ExtractUsbSerialFromInstanceId(const std::string& instanceId)
	{
		// Non-composite USB\VID_xxxx&PID_yyyy\<serial> where <serial> has no '&'
		const std::string::size_type lastSlash = instanceId.find_last_of('\\');
		if (lastSlash == std::string::npos || lastSlash + 1 >= instanceId.size())
			return std::string();
		const std::string tail = instanceId.substr(lastSlash + 1);
		if (tail.find('&') != std::string::npos) return std::string();
		return tail;
	}
}

UsbSdrCatalogEntry::UsbSdrCatalogEntry()
	: vid(0), pid(0), preferredInterface(0), bandFlags(USB_SDR_BAND_NONE),
	  minFrequencyHz(0), maxFrequencyHz(0), pdwMode(USB_SDR_MODE_DIRECT_RTLSDR),
	  driverKind(USB_SDR_DRIVER_WINUSB)
{
}

RawUsbPnpNode::RawUsbPnpNode()
	: driverLoaded(false), hasProblem(false), problemCode(0)
{
}

ConnectedUsbSdrDevice::ConnectedUsbSdrDevice()
	: vid(0), pid(0), usbInterface(-1), state(USB_SDR_STATUS_NOT_CONNECTED),
	  rtlSdrDeviceIndex(-1)
{
}

UsbSdrAutoDetectResult::UsbSdrAutoDetectResult()
	: foundConnectedDevice(false), readyToStart(false),
	  recommendedAudioSource(0), recommendedRtlDeviceIndex(0)
{
}

const std::vector<UsbSdrCatalogEntry>& GetWorldwideUsbSdrCatalog()
{
	static const std::vector<UsbSdrCatalogEntry> catalog = BuildWorldwideCatalog();
	return catalog;
}

bool UsbSdrCatalogEntryMatchesFilter(
	const UsbSdrCatalogEntry& item,
	unsigned int requiredBandFlags,
	const std::string& searchQuery)
{
	if (requiredBandFlags != USB_SDR_BAND_NONE &&
		(item.bandFlags & requiredBandFlags) != requiredBandFlags)
	{
		return false;
	}
	const std::string needle = Lowercase(searchQuery);
	if (needle.empty()) return true;

	const std::string vidPid = Lowercase(FormatUsbVidPid(item.vid, item.pid));
	const std::string bands = Lowercase(FormatUsbSdrBands(item.bandFlags));
	const std::string mode = Lowercase(UsbSdrPdwModeLabel(item.pdwMode));
	return Lowercase(item.vendor).find(needle) != std::string::npos ||
		Lowercase(item.model).find(needle) != std::string::npos ||
		Lowercase(item.tunerOrChipset).find(needle) != std::string::npos ||
		Lowercase(item.notes).find(needle) != std::string::npos ||
		vidPid.find(needle) != std::string::npos ||
		bands.find(needle) != std::string::npos ||
		mode.find(needle) != std::string::npos;
}

std::vector<UsbSdrCatalogEntry> FilterUsbSdrCatalog(
	unsigned int requiredBandFlags,
	const std::string& searchQuery)
{
	const std::vector<UsbSdrCatalogEntry>& all = GetWorldwideUsbSdrCatalog();
	std::vector<UsbSdrCatalogEntry> filtered;
	filtered.reserve(all.size());
	for (std::size_t i = 0; i < all.size(); ++i)
	{
		if (UsbSdrCatalogEntryMatchesFilter(all[i], requiredBandFlags, searchQuery))
			filtered.push_back(all[i]);
	}
	return filtered;
}

const UsbSdrCatalogEntry* MatchUsbSdrCatalogEntry(
	std::uint16_t vid,
	std::uint16_t pid,
	const std::string& usbProductHint)
{
	const std::vector<UsbSdrCatalogEntry>& all = GetWorldwideUsbSdrCatalog();
	const std::string hint = Lowercase(usbProductHint);
	const UsbSdrCatalogEntry* genericFallback = NULL;

	for (std::size_t i = 0; i < all.size(); ++i)
	{
		if (all[i].vid != vid || all[i].pid != pid) continue;
		if (!all[i].productKeyword.empty())
		{
			if (!hint.empty() && hint.find(all[i].productKeyword) != std::string::npos)
				return &all[i];
		}
		else if (!genericFallback)
		{
			genericFallback = &all[i];
		}
	}
	if (genericFallback) return genericFallback;

	for (std::size_t i = 0; i < all.size(); ++i)
	{
		if (all[i].vid == vid && all[i].pid == pid) return &all[i];
	}
	return NULL;
}

bool ParseUsbVidPidInterface(
	const std::string& deviceIdOrHardwareIds,
	std::uint16_t& vid,
	std::uint16_t& pid,
	int& usbInterface)
{
	vid = 0;
	pid = 0;
	usbInterface = -1;
	const std::string upper = [&]() {
		std::string copy(deviceIdOrHardwareIds);
		std::transform(copy.begin(), copy.end(), copy.begin(),
			[](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
		return copy;
	}();

	const std::string::size_type vidPos = upper.find("VID_");
	const std::string::size_type pidPos = upper.find("PID_");
	if (vidPos == std::string::npos || pidPos == std::string::npos ||
		vidPos + 8 > upper.size() || pidPos + 8 > upper.size())
	{
		return false;
	}

	auto parseHex4 = [](const char* text, std::uint16_t& out) -> bool
	{
		unsigned int value = 0;
		for (int i = 0; i < 4; ++i)
		{
			const unsigned char ch = static_cast<unsigned char>(text[i]);
			if (!std::isxdigit(ch)) return false;
			value <<= 4;
			if (ch >= '0' && ch <= '9') value |= static_cast<unsigned int>(ch - '0');
			else value |= static_cast<unsigned int>(ch - 'A' + 10);
		}
		out = static_cast<std::uint16_t>(value);
		return true;
	};

	if (!parseHex4(upper.c_str() + vidPos + 4, vid) ||
		!parseHex4(upper.c_str() + pidPos + 4, pid))
	{
		return false;
	}

	const std::string::size_type miPos = upper.find("&MI_");
	if (miPos != std::string::npos && miPos + 6 <= upper.size() &&
		std::isxdigit(static_cast<unsigned char>(upper[miPos + 4])) &&
		std::isxdigit(static_cast<unsigned char>(upper[miPos + 5])))
	{
		char hex2[3] = { upper[miPos + 4], upper[miPos + 5], '\0' };
		usbInterface = static_cast<int>(std::strtol(hex2, NULL, 16));
	}
	return true;
}

std::vector<RawUsbPnpNode> EnumerateRawPresentUsbNodes(std::string& error)
{
	error.clear();
	std::vector<RawUsbPnpNode> nodes;
	HDEVINFO devInfo = SetupDiGetClassDevsA(NULL, "USB", NULL,
		DIGCF_PRESENT | DIGCF_ALLCLASSES);
	if (devInfo == INVALID_HANDLE_VALUE)
	{
		error = "Windows SetupAPI could not enumerate connected USB devices.";
		return nodes;
	}

	SP_DEVINFO_DATA devData;
	std::memset(&devData, 0, sizeof(devData));
	devData.cbSize = sizeof(devData);

	for (DWORD index = 0; SetupDiEnumDeviceInfo(devInfo, index, &devData); ++index)
	{
		RawUsbPnpNode node;
		char instanceBuf[MAX_PATH * 2] = {0};
		if (SetupDiGetDeviceInstanceIdA(devInfo, &devData, instanceBuf,
			static_cast<DWORD>(sizeof(instanceBuf) - 1), NULL))
		{
			node.instanceId = instanceBuf;
		}
		ReadSetupPropertyString(devInfo, devData, SPDRP_HARDWAREID, node.hardwareIds);
		ReadSetupPropertyString(devInfo, devData, SPDRP_FRIENDLYNAME, node.friendlyName);
		ReadSetupPropertyString(devInfo, devData, SPDRP_DEVICEDESC, node.deviceDescription);
		ReadSetupPropertyString(devInfo, devData, SPDRP_MFG, node.manufacturer);
		ReadSetupPropertyString(devInfo, devData, SPDRP_SERVICE, node.serviceName);

		ULONG devStatus = 0;
		ULONG problemNumber = 0;
		if (CM_Get_DevNode_Status(&devStatus, &problemNumber, devData.DevInst, 0) == CR_SUCCESS)
		{
			node.driverLoaded = (devStatus & DN_DRIVER_LOADED) != 0;
			node.hasProblem = (devStatus & DN_HAS_PROBLEM) != 0;
			node.problemCode = problemNumber;
		}
		nodes.push_back(node);
		std::memset(&devData, 0, sizeof(devData));
		devData.cbSize = sizeof(devData);
	}

	SetupDiDestroyDeviceInfoList(devInfo);
	return nodes;
}

std::vector<ConnectedUsbSdrDevice> ClassifyConnectedUsbSdrNodes(
	const std::vector<RawUsbPnpNode>& rawNodes,
	const std::vector<ReceiverPackage>& receiverPackages,
	const std::vector<RtlSdrDeviceInfo>& enumeratedRtlDevices)
{
	bool hasCompatibleRtlPackage = false;
	for (std::size_t i = 0; i < receiverPackages.size(); ++i)
	{
		if (receiverPackages[i].compatible)
		{
			hasCompatibleRtlPackage = true;
			break;
		}
	}

	// First pass: note which VID:PID pairs expose an explicit MI_00 child node so
	// we skip the parent usbccgp composite container and non-SDR MI_01 IR HID nodes.
	struct VidPidPair { std::uint16_t vid; std::uint16_t pid; };
	std::vector<VidPidPair> compositeVidPids;
	for (std::size_t i = 0; i < rawNodes.size(); ++i)
	{
		std::uint16_t vid = 0, pid = 0;
		int mi = -1;
		const std::string parseTarget = !rawNodes[i].instanceId.empty() ?
			rawNodes[i].instanceId : rawNodes[i].hardwareIds;
		if (!ParseUsbVidPidInterface(parseTarget, vid, pid, mi)) continue;
		if (mi >= 0)
		{
			bool seen = false;
			for (std::size_t j = 0; j < compositeVidPids.size(); ++j)
			{
				if (compositeVidPids[j].vid == vid && compositeVidPids[j].pid == pid)
				{
					seen = true;
					break;
				}
			}
			if (!seen)
			{
				VidPidPair pair = { vid, pid };
				compositeVidPids.push_back(pair);
			}
		}
	}

	std::vector<ConnectedUsbSdrDevice> results;
	std::vector<bool> rtlIndexClaimed(enumeratedRtlDevices.size(), false);

	for (std::size_t i = 0; i < rawNodes.size(); ++i)
	{
		const RawUsbPnpNode& node = rawNodes[i];
		std::uint16_t vid = 0, pid = 0;
		int mi = -1;
		const std::string parseTarget = !node.instanceId.empty() ?
			node.instanceId : node.hardwareIds;
		if (!ParseUsbVidPidInterface(parseTarget, vid, pid, mi)) continue;

		const std::string hint = node.friendlyName + " " + node.deviceDescription + " " + node.manufacturer;
		const UsbSdrCatalogEntry* catalogMatch = MatchUsbSdrCatalogEntry(vid, pid, hint);
		if (!catalogMatch) continue; // Strictly ignore non-SDR USB devices (hubs, card readers, HID, storage)

		const std::string serviceLower = Lowercase(node.serviceName);
		bool hasCompositeChildren = false;
		for (std::size_t j = 0; j < compositeVidPids.size(); ++j)
		{
			if (compositeVidPids[j].vid == vid && compositeVidPids[j].pid == pid)
			{
				hasCompositeChildren = true;
				break;
			}
		}

		// Skip parent usbccgp composite wrapper when MI_xx children exist, except
		// for USB Audio Class devices where the composite device itself is fine if no preferred MI.
		if (mi < 0 && hasCompositeChildren && serviceLower == "usbccgp" &&
			catalogMatch->driverKind != USB_SDR_DRIVER_USB_AUDIO_HID)
		{
			continue;
		}

		// Skip auxiliary composite interfaces (such as MI_01 IR receiver on RTL2832U sticks).
		if (mi >= 0 && catalogMatch->preferredInterface >= 0 && mi != catalogMatch->preferredInterface)
		{
			continue;
		}
		if (mi > 0 && catalogMatch->driverKind == USB_SDR_DRIVER_USB_AUDIO_HID)
		{
			continue;
		}

		ConnectedUsbSdrDevice connected;
		connected.catalogEntry = *catalogMatch;
		connected.instanceId = node.instanceId;
		connected.vid = vid;
		connected.pid = pid;
		connected.usbInterface = mi;
		connected.usbDisplayName = !node.friendlyName.empty() ? node.friendlyName :
			(!node.deviceDescription.empty() ? node.deviceDescription : catalogMatch->model);
		connected.activeService = node.serviceName;
		connected.serialNumber = ExtractUsbSerialFromInstanceId(node.instanceId);

		// Correlate with librtlsdr device list when Direct RTL-SDR + WinUSB
		if (catalogMatch->pdwMode == USB_SDR_MODE_DIRECT_RTLSDR && IsWinUsbService(serviceLower) &&
			!node.hasProblem)
		{
			int matchedRtlIdx = -1;
			if (!connected.serialNumber.empty())
			{
				for (std::size_t r = 0; r < enumeratedRtlDevices.size(); ++r)
				{
					if (!rtlIndexClaimed[r] && enumeratedRtlDevices[r].serial == connected.serialNumber)
					{
						matchedRtlIdx = static_cast<int>(r);
						break;
					}
				}
			}
			if (matchedRtlIdx < 0)
			{
				for (std::size_t r = 0; r < enumeratedRtlDevices.size(); ++r)
				{
					if (!rtlIndexClaimed[r])
					{
						matchedRtlIdx = static_cast<int>(r);
						break;
					}
				}
			}
			if (matchedRtlIdx >= 0)
			{
				rtlIndexClaimed[static_cast<std::size_t>(matchedRtlIdx)] = true;
				connected.rtlSdrDeviceIndex = static_cast<int>(
					enumeratedRtlDevices[static_cast<std::size_t>(matchedRtlIdx)].index);
				const RtlSdrDeviceInfo& rtlInfo =
					enumeratedRtlDevices[static_cast<std::size_t>(matchedRtlIdx)];
				if (!rtlInfo.serial.empty()) connected.serialNumber = rtlInfo.serial;
				const std::string usbStringsHint = rtlInfo.manufacturer + " " + rtlInfo.product;
				const UsbSdrCatalogEntry* refined = MatchUsbSdrCatalogEntry(vid, pid, usbStringsHint);
				if (refined) connected.catalogEntry = *refined;
				if (!rtlInfo.product.empty())
					connected.usbDisplayName = rtlInfo.manufacturer.empty() ?
						rtlInfo.product : (rtlInfo.manufacturer + " " + rtlInfo.product);
			}
		}

		// Determine connection & driver readiness state
		if (catalogMatch->pdwMode == USB_SDR_MODE_DIRECT_RTLSDR)
		{
			if (IsWinUsbService(serviceLower) && !node.hasProblem)
			{
				if (hasCompatibleRtlPackage)
				{
					connected.state = USB_SDR_STATUS_READY;
					char msg[192];
					if (connected.rtlSdrDeviceIndex >= 0)
					{
						std::snprintf(msg, sizeof(msg),
							"Ready (WinUSB active; librtlsdr device #%d).",
							connected.rtlSdrDeviceIndex);
					}
					else
					{
						std::snprintf(msg, sizeof(msg),
							"Ready (WinUSB active; device may be in use by another process).");
					}
					connected.statusSummary = msg;
				}
				else
				{
					connected.state = USB_SDR_STATUS_NEEDS_PACKAGE;
					connected.statusSummary =
						"WinUSB driver is ready; import a matching-architecture rtlsdr.dll package (or use 32-bit PDW / RTL-TCP).";
				}
			}
			else
			{
				connected.state = USB_SDR_STATUS_NEEDS_WINUSB;
				if (IsConflictingDvbService(serviceLower))
				{
					connected.statusSummary =
						"Conflicting DVB-T TV driver (" + node.serviceName +
						") loaded; select 'Install / Setup Driver...' to replace with WinUSB.";
				}
				else
				{
					connected.statusSummary =
						"WinUSB driver not installed; select 'Install / Setup Driver...' to set up WinUSB on Interface 0.";
				}
			}
		}
		else if (catalogMatch->driverKind == USB_SDR_DRIVER_USB_AUDIO_HID)
		{
			if ((IsUsbAudioOrHidService(serviceLower) || node.driverLoaded) && !node.hasProblem)
			{
				connected.state = USB_SDR_STATUS_READY;
				connected.statusSummary = "Ready (Windows USB Audio/HID driver active; select Local Audio input).";
			}
			else
			{
				connected.state = USB_SDR_STATUS_NEEDS_VENDOR_DRIVER;
				connected.statusSummary = "Reconnect device so Windows loads the standard USB Audio driver.";
			}
		}
		else if (catalogMatch->driverKind == USB_SDR_DRIVER_VENDOR_API)
		{
			if (IsWinUsbService(serviceLower))
			{
				connected.state = USB_SDR_STATUS_READY;
				connected.statusSummary = "WinUSB active (open-source bridge mode); connect via RTL-TCP bridge.";
			}
			else if (node.driverLoaded && !node.hasProblem)
			{
				connected.state = USB_SDR_STATUS_READY;
				connected.statusSummary = "Ready (Vendor driver active; connect via rsp_tcp / RTL-TCP or Virtual Audio).";
			}
			else
			{
				connected.state = USB_SDR_STATUS_NEEDS_VENDOR_DRIVER;
				connected.statusSummary = "Vendor API driver required (install official vendor driver; do NOT replace with WinUSB).";
			}
		}
		else
		{
			// WinUSB / Inbox WinUSB wideband SDRs (Airspy, HackRF, Pluto, bladeRF, LimeSDR, USRP, RX888)
			if (IsWinUsbService(serviceLower) && !node.hasProblem)
			{
				connected.state = USB_SDR_STATUS_READY;
				connected.statusSummary = catalogMatch->pdwMode == USB_SDR_MODE_RTL_TCP ?
					"Ready (WinUSB active; start device RTL-TCP bridge or SDR host)." :
					"Ready (WinUSB active; route demodulated audio to PDW Local Audio).";
			}
			else
			{
				connected.state = USB_SDR_STATUS_NEEDS_WINUSB;
				connected.statusSummary = "WinUSB driver required; select 'Install / Setup Driver...' to configure WinUSB.";
			}
		}

		results.push_back(connected);
	}

	return results;
}

std::vector<ConnectedUsbSdrDevice> ScanConnectedUsbSdrDevices(
	const std::string& receiverRoot,
	const std::string& preferredReceiverId,
	std::string& error)
{
	error.clear();
	const std::vector<RawUsbPnpNode> rawNodes = EnumerateRawPresentUsbNodes(error);
	if (!error.empty()) return std::vector<ConnectedUsbSdrDevice>();

	const std::vector<ReceiverPackage> packages = EnumerateRtlReceiverPackages(receiverRoot);
	std::string libraryPath;
	std::string resolveError;
	std::vector<RtlSdrDeviceInfo> rtlDevices;
	if (ResolveRtlReceiverLibrary(preferredReceiverId, libraryPath, resolveError, receiverRoot))
	{
		std::string enumError;
		rtlDevices = EnumerateRtlSdrDevices(libraryPath, enumError);
	}
	return ClassifyConnectedUsbSdrNodes(rawNodes, packages, rtlDevices);
}

UsbSdrAutoDetectResult AutoDetectBestUsbSdr(
	const std::vector<ConnectedUsbSdrDevice>& connectedDevices,
	const std::vector<ReceiverPackage>& receiverPackages,
	const std::string& preferredReceiverId)
{
	UsbSdrAutoDetectResult result;
	if (connectedDevices.empty())
	{
		result.summary = "No supported HF/VHF/UHF USB SDR hardware was detected on USB. Connect a receiver and click Scan USB, or browse the Worldwide Supported Devices list.";
		return result;
	}

	std::string bestPackageId;
	for (std::size_t i = 0; i < receiverPackages.size(); ++i)
	{
		if (!receiverPackages[i].compatible) continue;
		if (receiverPackages[i].id == preferredReceiverId)
		{
			bestPackageId = receiverPackages[i].id;
			break;
		}
		if (bestPackageId.empty()) bestPackageId = receiverPackages[i].id;
	}

	auto scoreDevice = [](const ConnectedUsbSdrDevice& dev) -> int
	{
		if (dev.catalogEntry.pdwMode == USB_SDR_MODE_DIRECT_RTLSDR &&
			dev.state == USB_SDR_STATUS_READY && dev.rtlSdrDeviceIndex >= 0) return 100;
		if (dev.catalogEntry.pdwMode == USB_SDR_MODE_DIRECT_RTLSDR &&
			dev.state == USB_SDR_STATUS_READY) return 90;
		if (dev.state == USB_SDR_STATUS_READY &&
			dev.catalogEntry.pdwMode == USB_SDR_MODE_RTL_TCP) return 75;
		if (dev.state == USB_SDR_STATUS_READY &&
			dev.catalogEntry.pdwMode == USB_SDR_MODE_LOCAL_AUDIO) return 70;
		if (dev.catalogEntry.pdwMode == USB_SDR_MODE_DIRECT_RTLSDR &&
			dev.state == USB_SDR_STATUS_NEEDS_PACKAGE) return 60;
		if (dev.catalogEntry.pdwMode == USB_SDR_MODE_DIRECT_RTLSDR &&
			dev.state == USB_SDR_STATUS_NEEDS_WINUSB) return 50;
		return 30;
	};

	std::size_t bestIdx = 0;
	int bestScore = scoreDevice(connectedDevices[0]);
	for (std::size_t i = 1; i < connectedDevices.size(); ++i)
	{
		const int candidate = scoreDevice(connectedDevices[i]);
		if (candidate > bestScore)
		{
			bestScore = candidate;
			bestIdx = i;
		}
	}

	const ConnectedUsbSdrDevice& chosen = connectedDevices[bestIdx];
	result.foundConnectedDevice = true;
	result.device = chosen;
	result.recommendedReceiverId = bestPackageId;
	result.recommendedRtlDeviceIndex = chosen.rtlSdrDeviceIndex >= 0 ? chosen.rtlSdrDeviceIndex : 0;

	const std::string chosenDisplayModel = FormatUsbSdrVendorAndModel(
		chosen.catalogEntry.vendor, chosen.catalogEntry.model);
	if (chosen.catalogEntry.pdwMode == USB_SDR_MODE_DIRECT_RTLSDR)
	{
		result.recommendedAudioSource = 2; // AUDIO_SOURCE_RTL_SDR
		result.readyToStart = (chosen.state == USB_SDR_STATUS_READY);
		char summary[512];
		if (chosen.state == USB_SDR_STATUS_READY)
		{
			std::snprintf(summary, sizeof(summary),
				"Auto-detected %s (%s) on Direct RTL-SDR USB (device index %d).",
				chosenDisplayModel.c_str(),
				FormatUsbVidPid(chosen.vid, chosen.pid).c_str(),
				result.recommendedRtlDeviceIndex);
		}
		else if (chosen.state == USB_SDR_STATUS_NEEDS_WINUSB)
		{
			std::snprintf(summary, sizeof(summary),
				"Detected %s (%s), but WinUSB is not installed yet. Click 'Install / Setup Driver...' first.",
				chosenDisplayModel.c_str(),
				FormatUsbVidPid(chosen.vid, chosen.pid).c_str());
		}
		else
		{
			std::snprintf(summary, sizeof(summary),
				"Detected %s (%s) with WinUSB ready, but no matching-architecture rtlsdr.dll package is installed. Click 'Import Receiver DLL...' (or use 32-bit PDW).",
				chosenDisplayModel.c_str(),
				FormatUsbVidPid(chosen.vid, chosen.pid).c_str());
		}
		result.summary = summary;
	}
	else if (chosen.catalogEntry.pdwMode == USB_SDR_MODE_RTL_TCP)
	{
		result.recommendedAudioSource = 1; // AUDIO_SOURCE_RTL_TCP
		result.readyToStart = (chosen.state == USB_SDR_STATUS_READY);
		result.summary = "Auto-detected " + chosenDisplayModel + " (" +
			FormatUsbVidPid(chosen.vid, chosen.pid) +
			"). Selected RTL-TCP network receiver mode; run its RTL-TCP bridge on 127.0.0.1:1234.";
	}
	else
	{
		result.recommendedAudioSource = 0; // AUDIO_SOURCE_LOCAL
		result.readyToStart = (chosen.state == USB_SDR_STATUS_READY);
		result.summary = "Auto-detected " + chosenDisplayModel + " (" +
			FormatUsbVidPid(chosen.vid, chosen.pid) +
			"). Selected Local Windows Audio input mode.";
	}

	return result;
}

std::string FormatUsbVidPid(std::uint16_t vid, std::uint16_t pid)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%04X:%04X",
		static_cast<unsigned int>(vid), static_cast<unsigned int>(pid));
	return text;
}

std::string FormatUsbSdrVendorAndModel(const std::string& vendor, const std::string& model)
{
	if (vendor.empty()) return model;
	if (model.empty()) return vendor;
	const std::string vendorLower = Lowercase(vendor);
	const std::string modelLower = Lowercase(model);
	if (modelLower.compare(0, vendorLower.size(), vendorLower) == 0 &&
		(modelLower.size() == vendorLower.size() || modelLower[vendorLower.size()] == ' '))
	{
		return model;
	}
	const std::string::size_type slash = vendorLower.rfind('/');
	if (slash != std::string::npos)
	{
		std::string::size_type start = slash + 1;
		while (start < vendorLower.size() && vendorLower[start] == ' ') ++start;
		const std::string suffix = vendorLower.substr(start);
		if (!suffix.empty() && modelLower.compare(0, suffix.size(), suffix) == 0 &&
			(modelLower.size() == suffix.size() || modelLower[suffix.size()] == ' '))
		{
			return vendor + model.substr(suffix.size());
		}
	}
	return vendor + " " + model;
}

std::string FormatUsbSdrBands(unsigned int bandFlags)
{
	std::string out;
	if (bandFlags & USB_SDR_BAND_HF) out = "HF";
	if (bandFlags & USB_SDR_BAND_VHF) out += (out.empty() ? "VHF" : " / VHF");
	if (bandFlags & USB_SDR_BAND_UHF) out += (out.empty() ? "UHF" : " / UHF");
	return out.empty() ? "Unspecified" : out;
}

std::string FormatUsbSdrFrequencyRange(std::uint64_t minHz, std::uint64_t maxHz)
{
	auto formatOne = [](std::uint64_t hz) -> std::string
	{
		char buf[32];
		if (hz >= 1000000000ULL)
			std::snprintf(buf, sizeof(buf), "%.3g GHz", static_cast<double>(hz) / 1.0e9);
		else if (hz >= 1000000ULL)
			std::snprintf(buf, sizeof(buf), "%.4g MHz", static_cast<double>(hz) / 1.0e6);
		else if (hz >= 1000ULL)
			std::snprintf(buf, sizeof(buf), "%.4g kHz", static_cast<double>(hz) / 1.0e3);
		else
			std::snprintf(buf, sizeof(buf), "%llu Hz", static_cast<unsigned long long>(hz));
		return buf;
	};
	return formatOne(minHz) + " - " + formatOne(maxHz);
}

const char* UsbSdrPdwModeLabel(UsbSdrPdwMode mode)
{
	switch (mode)
	{
		case USB_SDR_MODE_DIRECT_RTLSDR: return "Direct RTL-SDR USB";
		case USB_SDR_MODE_RTL_TCP:       return "RTL-TCP Bridge";
		case USB_SDR_MODE_LOCAL_AUDIO:   return "Local / USB Audio";
		default:                         return "Unknown";
	}
}

const char* UsbSdrDriverKindLabel(UsbSdrDriverKind kind)
{
	switch (kind)
	{
		case USB_SDR_DRIVER_WINUSB:        return "WinUSB (Zadig / INF)";
		case USB_SDR_DRIVER_INBOX_WINUSB:  return "Windows Inbox WinUSB";
		case USB_SDR_DRIVER_USB_AUDIO_HID: return "Windows Inbox USB Audio";
		case USB_SDR_DRIVER_VENDOR_API:    return "Official Vendor Driver";
		default:                           return "Unknown";
	}
}

const char* UsbSdrConnectionStateLabel(UsbSdrConnectionState state)
{
	switch (state)
	{
		case USB_SDR_STATUS_NOT_CONNECTED:       return "Catalog (Not connected)";
		case USB_SDR_STATUS_READY:               return "Connected - Ready";
		case USB_SDR_STATUS_NEEDS_WINUSB:        return "Connected - Needs WinUSB";
		case USB_SDR_STATUS_NEEDS_PACKAGE:       return "Connected - Needs DLL Package";
		case USB_SDR_STATUS_NEEDS_VENDOR_DRIVER: return "Connected - Needs Vendor Driver";
		default:                                 return "Unknown";
	}
}

std::string FindBundledZadigExecutable(const std::string& receiverRoot)
{
	const std::string root = receiverRoot.empty() ? GetReceiverRootDirectory() : receiverRoot;
	const std::string driverTools = JoinPath(root, "Driver Tools");
	const std::string primary = JoinPath(driverTools, "zadig-2.9.exe");
	if (IsRegularFile(primary)) return primary;

	WIN32_FIND_DATAA data = {0};
	HANDLE find = FindFirstFileA(JoinPath(driverTools, "zadig*.exe").c_str(), &data);
	if (find != INVALID_HANDLE_VALUE)
	{
		std::string found;
		do
		{
			if ((data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0)
			{
				found = JoinPath(driverTools, data.cFileName);
				break;
			}
		} while (FindNextFileA(find, &data));
		FindClose(find);
		if (!found.empty()) return found;
	}
	return std::string();
}

bool GenerateWinUsbDriverPackage(
	const UsbSdrCatalogEntry& entry,
	std::string& generatedInfPath,
	std::string& instructions,
	std::string& error,
	const std::string& receiverRoot)
{
	generatedInfPath.clear();
	instructions.clear();
	error.clear();

	if (entry.vid == 0 || entry.pid == 0 || !MatchUsbSdrCatalogEntry(entry.vid, entry.pid, entry.productKeyword))
	{
		error = "Driver package generation is restricted to verified USB SDR catalog entries.";
		return false;
	}
	if (entry.driverKind == USB_SDR_DRIVER_VENDOR_API)
	{
		error = entry.vendor + " " + entry.model +
			" uses an official vendor API service (such as SDRplay API). Do NOT overwrite it with WinUSB; install the vendor's official driver package instead.";
		return false;
	}
	if (entry.driverKind == USB_SDR_DRIVER_USB_AUDIO_HID)
	{
		error = entry.vendor + " " + entry.model +
			" uses built-in Windows USB Audio and HID drivers automatically; no WinUSB driver installation is needed.";
		return false;
	}

	const std::string root = receiverRoot.empty() ? GetReceiverRootDirectory() : receiverRoot;
	const std::string slug = SanitizeSlug(entry.id.empty() ? entry.model : entry.id);
	const std::string outDir = JoinPath(JoinPath(JoinPath(root, "Driver Tools"), "Generated"), slug);
	if (SHCreateDirectoryExA(NULL, outDir.c_str(), NULL) != ERROR_SUCCESS && !IsDirectory(outDir))
	{
		error = "PDW could not create the driver staging folder under Receivers\\Driver Tools\\Generated.";
		return false;
	}

	char hwComposite[64];
	char hwSingle[64];
	if (entry.preferredInterface >= 0)
	{
		std::snprintf(hwComposite, sizeof(hwComposite), "USB\\VID_%04X&PID_%04X&MI_%02X",
			static_cast<unsigned int>(entry.vid), static_cast<unsigned int>(entry.pid),
			static_cast<unsigned int>(entry.preferredInterface));
	}
	else
	{
		hwComposite[0] = '\0';
	}
	std::snprintf(hwSingle, sizeof(hwSingle), "USB\\VID_%04X&PID_%04X",
		static_cast<unsigned int>(entry.vid), static_cast<unsigned int>(entry.pid));

	std::string safeDesc = entry.vendor + " " + entry.model + " (WinUSB SDR)";
	for (std::size_t i = 0; i < safeDesc.size(); ++i)
	{
		if (safeDesc[i] == '"' || safeDesc[i] == '\r' || safeDesc[i] == '\n')
			safeDesc[i] = ' ';
	}

	std::string inf;
	inf.reserve(2048);
	inf += "; Windows 10/11 Inbox WinUSB Driver Specification generated by PDW\r\n";
	inf += "; Device: " + safeDesc + " [" + FormatUsbVidPid(entry.vid, entry.pid) + "]\r\n\r\n";
	inf += "[Version]\r\n";
	inf += "Signature   = \"$Windows NT$\"\r\n";
	inf += "Class       = USBDevice\r\n";
	inf += "ClassGuid   = {88BAE032-5A81-49f0-BC3D-A4FF138216D6}\r\n";
	inf += "Provider    = %ProviderName%\r\n";
	inf += "DriverVer   = 11/27/2026,1.0.0.0\r\n\r\n";
	inf += "[Manufacturer]\r\n";
	inf += "%MfgName% = Standard,NTx86,NTamd64\r\n\r\n";
	inf += "[Standard.NTx86]\r\n";
	if (hwComposite[0])
		inf += "%DeviceName% = USB_Install, " + std::string(hwComposite) + "\r\n";
	inf += "%DeviceNameSingle% = USB_Install, " + std::string(hwSingle) + "\r\n\r\n";
	inf += "[Standard.NTamd64]\r\n";
	if (hwComposite[0])
		inf += "%DeviceName% = USB_Install, " + std::string(hwComposite) + "\r\n";
	inf += "%DeviceNameSingle% = USB_Install, " + std::string(hwSingle) + "\r\n\r\n";
	inf += "[USB_Install]\r\n";
	inf += "Include = winusb.inf\r\n";
	inf += "Needs   = WINUSB.NT\r\n\r\n";
	inf += "[USB_Install.Services]\r\n";
	inf += "Include = winusb.inf\r\n";
	inf += "Needs   = WINUSB.NT.Services\r\n\r\n";
	inf += "[USB_Install.HW]\r\n";
	inf += "AddReg = Dev_AddReg\r\n\r\n";
	inf += "[Dev_AddReg]\r\n";
	inf += "HKR,,DeviceInterfaceGUIDs,0x10000,\"{DEE824EF-729B-4A0E-9C14-B7117D33A817}\"\r\n\r\n";
	inf += "[Strings]\r\n";
	inf += "ProviderName     = \"PDW Open Source Project\"\r\n";
	inf += "MfgName          = \"" + entry.vendor + "\"\r\n";
	inf += "DeviceName       = \"" + safeDesc + " (Interface 0)\"\r\n";
	inf += "DeviceNameSingle = \"" + safeDesc + "\"\r\n";

	const std::string infPath = JoinPath(outDir, slug + "-winusb.inf");
	HANDLE file = CreateFileA(infPath.c_str(), GENERIC_WRITE, 0, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
	{
		error = "PDW could not write the WinUSB .inf file.";
		return false;
	}
	DWORD written = 0;
	const BOOL writeOk = WriteFile(file, inf.data(), static_cast<DWORD>(inf.size()), &written, NULL);
	CloseHandle(file);
	if (!writeOk || written != static_cast<DWORD>(inf.size()))
	{
		DeleteFileA(infPath.c_str());
		error = "PDW could not finish writing the WinUSB .inf file.";
		return false;
	}

	const std::string zadigPath = FindBundledZadigExecutable(root);
	std::string readme =
		"PDW WinUSB Setup Guide for " + safeDesc + "\r\n"
		"==========================================================\r\n"
		"USB VID:PID: " + FormatUsbVidPid(entry.vid, entry.pid) +
		(hwComposite[0] ? (" (Primary SDR Interface: " + std::string(hwComposite) + ")") : "") + "\r\n\r\n"
		"Recommended Secure-Boot Method (Bundled Zadig 2.9):\r\n"
		"1. Launch Receivers\\Driver Tools\\zadig-2.9.exe (requires Administrator approval).\r\n"
		"2. In Zadig, choose Options -> List All Devices.\r\n"
		"3. Select the device matching USB ID " + FormatUsbVidPid(entry.vid, entry.pid) +
		(entry.preferredInterface >= 0 ? " (Bulk-In, Interface 0 / MI_00 - do NOT select Interface 1 IR or USB hubs/mice!).\r\n" : ".\r\n") +
		"4. Confirm target driver is 'WinUSB' and click Install Driver / Replace Driver.\r\n\r\n"
		"Generated Inbox WinUSB INF:\r\n" + infPath + "\r\n"
		"(Note: Uncatalogued .inf files require Windows test-signing or Zadig's self-signed libwdi catalog on Secure Boot systems.)\r\n";

	const std::string readmePath = JoinPath(outDir, "README-Install.txt");
	HANDLE readmeFile = CreateFileA(readmePath.c_str(), GENERIC_WRITE, 0, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (readmeFile != INVALID_HANDLE_VALUE)
	{
		DWORD rw = 0;
		WriteFile(readmeFile, readme.data(), static_cast<DWORD>(readme.size()), &rw, NULL);
		CloseHandle(readmeFile);
	}

	generatedInfPath = infPath;
	instructions = readme;
	(void)zadigPath;
	return true;
}

} // namespace signal
} // namespace pdw
