#include "multi_channel_core.h"
#include "multi_channel_manager.h"
#include "headers/pdw.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

PROFILE Profile = {};
TCHAR szIniPathName[MAX_PATH] = {};

namespace
{
	void Expect(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << "FAILED: " << message << '\n';
		std::exit(1);
	}
}

int main()
{
	using namespace pdw::multichannel;
	std::string error;
	std::vector<ChannelConfig> channels(4);
	channels[0].enabled = true;
	channels[0].host = "127.0.0.1";
	channels[0].port = 1234;
	Expect(!channels[0].frequencyHz && !ValidateChannels(channels, NULL, error), "no channel can start without tuning");
	channels[0].frequencyHz = 1000000;
	Expect(ValidateChannels(channels, NULL, error), "one valid rtl_tcp channel accepted");

	channels[1] = channels[0];
	channels[1].enabled = true;
	Expect(!ValidateChannels(channels, NULL, error), "duplicate rtl_tcp endpoint rejected");
	channels[0].host = "localhost";
	channels[1].host = "LOCALHOST.";
	Expect(!ValidateChannels(channels, NULL, error), "localhost case and root-dot aliases rejected");
	channels[1].host = "127.0.0.1";
	Expect(!ValidateChannels(channels, NULL, error), "localhost and IPv4 loopback aliases rejected");
	channels[0].host = "Receiver.Example";
	channels[1].host = "receiver.example";
	Expect(!ValidateChannels(channels, NULL, error), "DNS host case cannot bypass duplicate detection");
	channels[1].port = 1235;
	Expect(ValidateChannels(channels, NULL, error), "distinct rtl_tcp endpoints accepted");
	Expect(NormalizeRtlTcpHost("  [::1]  ") == "127.0.0.1",
		"bracketed IPv6 loopback has a deterministic local canonical form");
	Expect(NormalizeRtlTcpHost("Receiver.Example.") == "receiver.example",
		"DNS host normalization is case-insensitive and removes the root dot");

	ActiveReceiver mainReceiver;
	mainReceiver.active = true;
	mainReceiver.source = RECEIVER_SOURCE_RTL_TCP;
	mainReceiver.host = "LOCALHOST";
	mainReceiver.port = 1234;
	channels[0].host = "127.0.0.1";
	Expect(!ValidateChannels(channels, &mainReceiver, error), "main rtl_tcp endpoint cannot be reused");

	channels[0].source = RECEIVER_SOURCE_RTL_SDR;
	channels[0].deviceIndex = 2;
	channels[1].enabled = false;
	mainReceiver.source = RECEIVER_SOURCE_RTL_SDR;
	mainReceiver.deviceIndex = 2;
	Expect(!ValidateChannels(channels, &mainReceiver, error), "main RTL-SDR device cannot be reused");
	mainReceiver.deviceIndex = 3;
	Expect(ValidateChannels(channels, &mainReceiver, error), "different RTL-SDR device accepted");

	channels[0].frequencyHz = 1;
	Expect(!ValidateChannels(channels, NULL, error), "out-of-range frequency rejected");
	channels[0].frequencyHz = 148000000;
	channels[0].source = 99;
	Expect(!ValidateChannels(channels, NULL, error), "unknown receiver source rejected");
	Expect(!ValidateChannels(std::vector<ChannelConfig>(3), NULL, error), "wrong slot count rejected");
	const std::string mainMutex = BuildInstanceMutexName("C:\\PDW Update\\PDW-source", 0);
	const std::string workerMutex = BuildInstanceMutexName("C:\\PDW Update\\PDW-source", 2);
	Expect(mainMutex.find("Local\\PDW-") == 0 && mainMutex.find("PDW Update") == std::string::npos,
		"main mutex uses a valid hashed kernel-object name");
	Expect(workerMutex != mainMutex && workerMutex.find("-channel-2") != std::string::npos,
		"worker mutex is isolated by slot");

	// Regression test for SaveChannels() + LoadChannels() + ConfigureWorkerFromCommandLine():
	// WritePrivateProfileStringA(NULL, NULL, NULL, file) always returns FALSE when flushing
	// Windows' INI cache and must not cause SaveChannels() to fail.
	char cwd[MAX_PATH] = {};
	Expect(GetCurrentDirectoryA(MAX_PATH, cwd) != 0, "cwd available for multi-channel INI regression test");
	std::snprintf(szIniPathName, sizeof(szIniPathName), "%s\\multi-channel-test-%lu.ini",
		cwd, static_cast<unsigned long>(GetCurrentProcessId()));
	DeleteFileA(szIniPathName);

	std::vector<ChannelConfig> toSave(4);
	toSave[0].enabled = true;
	toSave[0].source = RECEIVER_SOURCE_RTL_SDR;
	toSave[0].label = "SAGRN-CH1";
	toSave[0].deviceIndex = 1;
	toSave[0].frequencyHz = 148812500;
	toSave[1].enabled = false;
	toSave[1].source = RECEIVER_SOURCE_RTL_TCP;
	toSave[1].label = "BACKUP-TCP";
	toSave[1].host = "127.0.0.1";
	toSave[1].port = 1235;
	toSave[1].frequencyHz = 148562500;

	Expect(SaveChannels(toSave, error), "SaveChannels persists INI slots without false INI-flush failure");
	const std::vector<ChannelConfig> loaded = LoadChannels();
	Expect(loaded.size() == 4 && loaded[0].enabled && loaded[0].label == "SAGRN-CH1" &&
		loaded[0].frequencyHz == 148812500 && loaded[1].label == "BACKUP-TCP",
		"LoadChannels reads back exact saved multi-channel configuration");

	Profile.audioEnabled = 0;
	Profile.publishingEnabled = 1;
	Profile.dataOutputsEnabled = 1;
	Expect(ConfigureWorkerFromCommandLine("\"PDW.exe\" /channel-worker=1"),
		"ConfigureWorkerFromCommandLine activates valid enabled slot 1");
	Expect(WorkerActive() && WorkerIndex() == 0 && Profile.publishingEnabled == 0 &&
		Profile.dataOutputsEnabled == 0 && Profile.rtlFrequencyHz == 148812500,
		"worker slot enforces output isolation and applies slot frequency");
	Expect(!ConfigureWorkerFromCommandLine("\"PDW.exe\" /channel-worker=99") && WorkerCommandRequested(),
		"out-of-range worker slot rejected with WorkerCommandRequested=true");

	DeleteFileA(szIniPathName);
	std::cout << "Multi-channel core and persistence tests passed\n";
	return 0;
}
