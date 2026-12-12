#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include "../utils/receiver_frequency.h"

namespace
{
typedef std::pair<std::string, std::string> IniKey;
typedef std::map<IniKey, std::string> IniValues;

std::string Trim(const std::string& value)
{
	std::string::size_type first = 0;
	while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
	std::string::size_type last = value.size();
	while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1]))) --last;
	return value.substr(first, last - first);
}

std::string Lower(std::string value)
{
	std::transform(value.begin(), value.end(), value.begin(),
		[](unsigned char character) { return static_cast<char>(std::tolower(character)); });
	return value;
}

void Require(bool condition, const std::string& message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
		std::exit(1);
	}
}

IniValues ReadIni(const char* path)
{
	std::ifstream input(path, std::ios::binary);
	Require(input.good(), std::string("could not open packaged profile: ") + path);
	IniValues values;
	std::set<std::string> sections;
	std::set<IniKey> keys;
	std::string section;
	std::string line;
	while (std::getline(input, line))
	{
		if (!line.empty() && line[line.size() - 1] == '\r') line.resize(line.size() - 1);
		const std::string trimmed = Trim(line);
		if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') continue;
		if (trimmed.size() >= 2 && trimmed[0] == '[' && trimmed[trimmed.size() - 1] == ']')
		{
			section = Lower(Trim(trimmed.substr(1, trimmed.size() - 2)));
			Require(!section.empty(), std::string("empty INI section in ") + path);
			Require(sections.insert(section).second,
				std::string("duplicate INI section [") + section + "] in " + path);
			continue;
		}
		const std::string::size_type equals = trimmed.find('=');
		if (equals == std::string::npos) continue;
		const IniKey key(section, Lower(Trim(trimmed.substr(0, equals))));
		Require(!key.first.empty() && !key.second.empty(),
			std::string("setting outside a named section or with an empty key in ") + path);
		Require(keys.insert(key).second, std::string("duplicate INI key [") +
			key.first + "] " + key.second + " in " + path);
		values[key] = Trim(trimmed.substr(equals + 1));
	}
	return values;
}

std::string Value(const IniValues& values, const char* sectionName, const char* keyName)
{
	const IniValues::const_iterator found =
		values.find(IniKey(Lower(sectionName), Lower(keyName)));
	Require(found != values.end(), std::string("missing packaged setting [") +
		sectionName + "] " + keyName);
	return found->second;
}

void RequireZero(const IniValues& values, const char* sectionName, const char* keyName)
{
	Require(Value(values, sectionName, keyName) == "0",
		std::string("packaged setting must default off: [") + sectionName + "] " + keyName);
}

void RequireSafeOutputs(const IniValues& values)
{
	RequireZero(values, "SMTP", "Enable");
	RequireZero(values, "Apprise", "Enable");
	RequireZero(values, "FTP", "Enable");
	RequireZero(values, "Publishing", "Enable");
	RequireZero(values, "Publishing", "PermissionAcknowledged");
	RequireZero(values, "DataOutputs", "Enable");
	RequireZero(values, "DataOutputs", "PermissionAcknowledged");
	RequireZero(values, "MQTT", "Enable");
	RequireZero(values, "MQTT", "AllowInsecure");
	RequireZero(values, "SQLiteOutput", "Enable");
	RequireZero(values, "MySQLOdbc", "Enable");
	RequireZero(values, "TelnetOutput", "Enable");
	RequireZero(values, "TelnetOutput", "AllowRemote");
	RequireZero(values, "WindowsToast", "Enable");
	RequireZero(values, "PDW", "FlexFragmentReassembly");
	RequireZero(values, "PDW", "RtlSignalConditioner");
	RequireZero(values, "PDW", "RtlDemodulation");
	Require(Value(values, "PDW", "RtlBandwidthHz") == "12500", "packaged NFM bandwidth must be 12500 Hz");
	RequireZero(values, "PDW", "RtlSquelch");
	RequireZero(values, "PDW", "RtlDeEmphasis");
	RequireZero(values, "PDW", "RtlSpeechFilter");
	RequireZero(values, "PDW", "RtlNoiseReduction");
	RequireZero(values, "PDW", "RtlDcBlock");
	RequireZero(values, "PDW", "RtlAudioGainEnabled");
	RequireZero(values, "PDW", "RtlAudioAgc");
	RequireZero(values, "PDW", "RtlAudioLimiter");
	RequireZero(values, "MessageArchive", "EnableHistory");
	RequireZero(values, "MessageArchive", "IncludeMessage");
	RequireZero(values, "LiveDashboard", "Enable");
	RequireZero(values, "GatewayOutbox", "Enable");
	Require(Value(values, "GatewayOutbox", "ReceiverId").empty(),
		"gateway receiver identity must be operator-approved, not packaged");

	Require(Value(values, "Publishing", "FilteredOnly") == "1", "publishing must default to filtered messages");
	Require(Value(values, "DataOutputs", "FilteredOnly") == "1", "data outputs must default to filtered messages");
	Require(Value(values, "DataOutputs", "MaskAddress") == "1", "data outputs must mask addresses by default");
	Require(Value(values, "DataOutputs", "IncludeMessage") == "0", "data outputs must omit message text by default");
	Require(Value(values, "TelnetOutput", "BindAddress") == "127.0.0.1", "Telnet must bind to loopback by default");
	Require(Value(values, "SMTP", "Password").empty(), "packaged SMTP password must be empty");
	Require(Value(values, "Publishing", "WebhookUrl").empty(), "packaged webhook URL must be empty");
	Require(Value(values, "FTP", "Server").empty(), "packaged FTP server must be empty");
	Require(Value(values, "MQTT", "Username").empty(), "packaged MQTT username must be empty");
	Require(Value(values, "MySQLOdbc", "Username").empty(), "packaged ODBC username must be empty");
}
}

int main(int argc, char** argv)
{
	Require(argc == 3, "expected packaged and first-run profile paths");
	Require(ReadIni(argv[1]).empty(), "the installation must ship no settings");
	const auto saved = ReadIni(argv[2]);
	RequireSafeOutputs(saved);
	RequireZero(saved, "PDW", "AudioEnabled");
	RequireZero(saved, "PDW", "ComPortEnabled");
	RequireZero(saved, "PDW", "LogFileEnabled");
	RequireZero(saved, "Filter", "FilterFileEnabled");
	RequireZero(saved, "Publishing", "IncludeMessage");
	Require(Value(saved, "Publishing", "MaskAddress") == "1", "publishing must mask addresses");
	RequireZero(saved, "InputProfile", "IdentityInvalid");
	for (const char* key : {"PresetId", "PresetName", "DeviceEndpointId", "DeviceFriendlyName"})
		Require(Value(saved, "InputProfile", key).empty(), "clean input must be unconfigured");
	for (const auto& entry : saved)
		Require(entry.first.second != "rtlfrequencyhz" && entry.first.second != "frequencyhz", "inherited receiver frequency");
	for (const char* invalid : {"", "99999", "100000x", "-100000", "+100000", "2000000001", "4295067296", "000000000100000"})
		Require(!pdw::signal::ReadFrequency(invalid), "invalid frequency must not select a receiver");
	Require(pdw::signal::ReadFrequency("100000") == 100000 && pdw::signal::ReadFrequency("2000000000") == 2000000000,
		"valid receiver range includes both endpoints");
	std::cout << "blank release and safe first-run defaults passed\n";
	return 0;
}
