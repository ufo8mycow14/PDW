#include <winsock2.h>
#include <ws2tcpip.h>

#include "rtl_tcp_source.h"
#include "receiver_frequency.h"

#include "audio_signal_core.h"

#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <memory>

namespace pdw
{
namespace signal
{

namespace
{
const UINT_PTR INVALID_SOCKET_VALUE = static_cast<UINT_PTR>(INVALID_SOCKET);

#if defined(PDW_RTL_SOURCE_TEST_HOOKS)
RtlStopThreadWaitFunction g_stopThreadWaitFunction = NULL;
#endif

DWORD WaitForSourceThread(HANDLE thread, DWORD milliseconds)
{
#if defined(PDW_RTL_SOURCE_TEST_HOOKS)
	if (g_stopThreadWaitFunction)
		return g_stopThreadWaitFunction(thread, milliseconds);
#endif
	return WaitForSingleObject(thread, milliseconds);
}

bool StopRequested(HANDLE eventHandle)
{
	return eventHandle && WaitForSingleObject(eventHandle, 0) == WAIT_OBJECT_0;
}

bool ReceiveExact(SOCKET socketValue, unsigned char* destination, int bytes, HANDLE stopEvent)
{
	int received = 0;
	while (received < bytes && !StopRequested(stopEvent))
	{
		const int result = recv(socketValue, reinterpret_cast<char*>(destination + received), bytes - received, 0);
		if (result <= 0) return false;
		received += result;
	}
	return received == bytes;
}

bool SendCommand(SOCKET socketValue, unsigned char command, std::uint32_t value)
{
	unsigned char packet[5] = {
		command,
		static_cast<unsigned char>((value >> 24) & 0xff),
		static_cast<unsigned char>((value >> 16) & 0xff),
		static_cast<unsigned char>((value >> 8) & 0xff),
		static_cast<unsigned char>(value & 0xff)
	};
	int sent = 0;
	while (sent < 5)
	{
		const int result = send(socketValue, reinterpret_cast<const char*>(packet + sent), 5 - sent, 0);
		if (result <= 0) return false;
		sent += result;
	}
	return true;
}
}

bool RtlThreadResourcesMayBeReleased(DWORD waitResult)
{
	return waitResult == WAIT_OBJECT_0;
}

#if defined(PDW_RTL_SOURCE_TEST_HOOKS)
void SetRtlStopThreadWaitFunctionForTesting(RtlStopThreadWaitFunction waitFunction)
{
	g_stopThreadWaitFunction = waitFunction;
}
#endif

RtlTcpConfig::RtlTcpConfig()
	: host("127.0.0.1"), port(1234), frequencyHz(0),
	  sampleRate(1024000), audioSampleRate(48000), gainTenthsDb(0),
	  frequencyCorrectionPpm(0), nfmBandwidthHz(DefaultNfmBandwidthHz), automaticGain(true),
	  signalConditionerEnabled(false), processing(DefaultRadioProcessingSettings())
{
}

RtlFmDemodulator::RtlFmDemodulator(std::uint32_t iqSampleRate,
	std::uint32_t audioSampleRate, std::uint32_t nfmBandwidthHz,
	bool signalConditionerEnabled, const RadioProcessingSettings& processing)
{
	Configure(iqSampleRate, audioSampleRate, nfmBandwidthHz,
		signalConditionerEnabled, processing);
}

void RtlFmDemodulator::Configure(std::uint32_t iqSampleRate, std::uint32_t audioSampleRate,
	std::uint32_t nfmBandwidthHz, bool signalConditionerEnabled,
	const RadioProcessingSettings& processing)
{
	processing_ = processing;
	NormalizeRadioProcessingSettings(processing_);
	iqSampleRate_ = iqSampleRate ? iqSampleRate : 1024000;
	audioSampleRate_ = audioSampleRate && audioSampleRate <= iqSampleRate_
		? audioSampleRate : 48000;
	nfmBandwidthHz_ = (std::max)(static_cast<std::uint32_t>(5000),
		(std::min)(static_cast<std::uint32_t>(25000), nfmBandwidthHz));
	const float cutoff = (std::min)(static_cast<float>(nfmBandwidthHz_),
		static_cast<float>(iqSampleRate_) * 0.45f);
	lowPassAlpha_ = 1.0f - std::exp(-2.0f * 3.14159265358979323846f * cutoff /
		static_cast<float>(iqSampleRate_));
	// AM and WFM require channel filtering before demodulation. The NFM
	// compatibility path is preserved exactly when optional processing is off.
	signalConditionerEnabled_ = signalConditionerEnabled || processing_.demodulation != RADIO_NFM;
	if (signalConditionerEnabled_)
		signalConditioner_.Configure(iqSampleRate_, audioSampleRate_, nfmBandwidthHz_, processing_);
	audioProcessor_.Configure(audioSampleRate_, processing_);
	squelch_.Configure(iqSampleRate_, processing_);
	Reset();
}

void RtlFmDemodulator::Reset()
{
	resamplePhase_ = 0;
	previousI_ = 0.0f;
	previousQ_ = 0.0f;
	accumulator_ = 0.0f;
	accumulatorCount_ = 0;
	havePrevious_ = false;
	havePendingI_ = false;
	pendingI_ = 0;
	lowPassState_ = 0.0f;
	signalConditioner_.Reset();
	audioProcessor_.Reset();
	squelch_.Reset();
}

void RtlFmDemodulator::ProcessUnsignedIq(const unsigned char* iqBytes,
	std::size_t byteCount,
	std::vector<float>& audio)
{
	if (signalConditionerEnabled_)
	{
		signalConditioner_.ProcessUnsignedIq(iqBytes, byteCount, audio);
		return;
	}

	audio.clear();
	squelchMask_.clear();
	if (!iqBytes || !byteCount) return;
	audio.reserve(static_cast<std::size_t>(
		static_cast<std::uint64_t>(byteCount / 2) * audioSampleRate_ / iqSampleRate_ + 2u));
	for (std::size_t byte = 0; byte < byteCount;)
	{
		if (!havePendingI_) { pendingI_ = iqBytes[byte++]; havePendingI_ = true; }
		if (byte == byteCount) break;
		const float currentI = (static_cast<int>(pendingI_) - 127.5f) / 128.0f;
		const float currentQ = (static_cast<int>(iqBytes[byte++]) - 127.5f) / 128.0f;
		havePendingI_ = false;
		const bool gateOpen = squelch_.Observe(currentI, currentQ);
		if (havePrevious_)
		{
			const float cross = previousI_ * currentQ - previousQ_ * currentI;
			const float dot = previousI_ * currentI + previousQ_ * currentQ;
			const float discriminator = static_cast<float>(std::atan2(cross, dot) / 3.14159265358979323846);
			lowPassState_ += lowPassAlpha_ * (discriminator - lowPassState_);
			accumulator_ += lowPassState_;
			accumulatorCount_++;
			resamplePhase_ += audioSampleRate_;
			if (resamplePhase_ >= iqSampleRate_)
			{
				resamplePhase_ -= iqSampleRate_;
				audio.push_back(ClampNormalized(accumulator_ / accumulatorCount_));
				if (processing_.squelchEnabled) squelchMask_.push_back(gateOpen ? 1 : 0);
				accumulator_ = 0.0f;
				accumulatorCount_ = 0;
			}
		}
		previousI_ = currentI;
		previousQ_ = currentQ;
		havePrevious_ = true;
	}
	audioProcessor_.Process(audio);
	if (processing_.squelchEnabled)
		for (std::size_t index = 0; index < audio.size(); ++index)
			if (!squelchMask_[index]) audio[index] = 0.0f;
}

RtlTcpSource::RtlTcpSource()
	: stopEvent_(NULL), readyEvent_(NULL), thread_(NULL),
	  socketValue_(INVALID_SOCKET_VALUE), sink_(NULL), state_(RTL_TCP_STOPPED)
{
	InitializeCriticalSection(&lock_);
}

RtlTcpSource::~RtlTcpSource()
{
	if (!Stop()) FinalizeForShutdown();
	DeleteCriticalSection(&lock_);
}

bool RtlTcpSource::Start(const RtlTcpConfig& config, AudioSampleSink* sink)
{
	if (!sink || !ValidFrequency(config.frequencyHz) || config.host.empty() || config.port == 0 || config.sampleRate < 48000)
		return false;
	if (!config.automaticGain && (config.gainTenthsDb < 0 || config.gainTenthsDb > 600))
	{
		SetState(RTL_TCP_FAILED, "Manual RTL-TCP gain must be between 0 and 600 (0.0 to 60.0 dB).");
		return false;
	}
	if (!Stop()) return false;
	std::string processingError;
	if (!ValidateRadioProcessingSettings(config.processing, config.audioSampleRate, processingError))
	{
		SetState(RTL_TCP_FAILED, processingError.c_str());
		return false;
	}
	config_ = config;
	sink_ = sink;
	stopEvent_ = CreateEvent(NULL, TRUE, FALSE, NULL);
	readyEvent_ = CreateEvent(NULL, TRUE, FALSE, NULL);
	if (!stopEvent_ || !readyEvent_)
	{
		SetState(RTL_TCP_FAILED, "Unable to create RTL-TCP synchronization events.");
		Stop();
		return false;
	}
	SetState(RTL_TCP_CONNECTING, NULL);
	thread_ = CreateThread(NULL, 0, ThreadEntry, this, 0, NULL);
	if (!thread_)
	{
		SetState(RTL_TCP_FAILED, "Unable to create the RTL-TCP network thread.");
		Stop();
		return false;
	}
	if (WaitForSingleObject(readyEvent_, 5000) != WAIT_OBJECT_0)
	{
		SetState(RTL_TCP_FAILED, "RTL-TCP did not connect in time.");
		Stop();
		return false;
	}
	const bool running = state() == RTL_TCP_RUNNING;
	if (!running) Stop();
	return running;
}

bool RtlTcpSource::Stop()
{
	if (stopEvent_) SetEvent(stopEvent_);
	ShutdownCurrentSocket();
	if (thread_)
	{
		const DWORD waitResult = WaitForSourceThread(thread_, 5000);
		if (!RtlThreadResourcesMayBeReleased(waitResult))
		{
			SetState(RTL_TCP_FAILED,
				waitResult == WAIT_TIMEOUT ?
				"RTL-TCP network capture did not stop in time; the source is quarantined and will not be reused." :
				"Windows could not confirm that the RTL-TCP network thread stopped; the source is quarantined and will not be reused.");
			return false;
		}
	}
	CleanupStoppedThread();
	if (state() != RTL_TCP_FAILED) SetState(RTL_TCP_STOPPED, NULL);
	return true;
}

void RtlTcpSource::FinalizeForShutdown()
{
	// UI Stop remains bounded. Final process shutdown is the ownership boundary
	// for this object and its non-owning sink, so it must join rather than permit
	// either to be destroyed while the network thread can still call back.
	if (stopEvent_) SetEvent(stopEvent_);
	ShutdownCurrentSocket();
	if (thread_)
	{
		OutputDebugStringA(
			"PDW RTL-TCP source is finalizing; waiting for a safe network-thread exit.\n");
		const DWORD waitResult = WaitForSingleObject(thread_, INFINITE);
		if (!RtlThreadResourcesMayBeReleased(waitResult))
			RaiseFailFastException(NULL, NULL, 0);
	}
	CleanupStoppedThread();
	if (state() != RTL_TCP_FAILED) SetState(RTL_TCP_STOPPED, NULL);
}

void RtlTcpSource::CleanupStoppedThread()
{
	// The caller must have positively observed a signalled thread handle (or no
	// thread at all). The quarantine path retains every handle and the sink.
	if (thread_) { CloseHandle(thread_); thread_ = NULL; }
	if (readyEvent_) { CloseHandle(readyEvent_); readyEvent_ = NULL; }
	if (stopEvent_) { CloseHandle(stopEvent_); stopEvent_ = NULL; }
	EnterCriticalSection(&lock_);
	socketValue_ = INVALID_SOCKET_VALUE;
	LeaveCriticalSection(&lock_);
	sink_ = NULL;
}

void RtlTcpSource::PublishSocket(UINT_PTR socketValue)
{
	EnterCriticalSection(&lock_);
	socketValue_ = socketValue;
	LeaveCriticalSection(&lock_);
}

void RtlTcpSource::RetireSocket(UINT_PTR socketValue)
{
	EnterCriticalSection(&lock_);
	if (socketValue_ == socketValue) socketValue_ = INVALID_SOCKET_VALUE;
	LeaveCriticalSection(&lock_);
}

void RtlTcpSource::ShutdownCurrentSocket()
{
	// Hold the lock until shutdown has consumed the published value. The network
	// thread retires the value under the same lock before closing it, preventing
	// a stale SOCKET value from targeting a subsequently reused handle.
	EnterCriticalSection(&lock_);
	if (socketValue_ != INVALID_SOCKET_VALUE)
		shutdown(static_cast<SOCKET>(socketValue_), SD_BOTH);
	LeaveCriticalSection(&lock_);
}

RtlTcpState RtlTcpSource::state() const
{
	EnterCriticalSection(&lock_);
	const RtlTcpState value = state_;
	LeaveCriticalSection(&lock_);
	return value;
}

std::string RtlTcpSource::lastError() const
{
	EnterCriticalSection(&lock_);
	const std::string value = lastError_;
	LeaveCriticalSection(&lock_);
	return value;
}

void RtlTcpSource::SetState(RtlTcpState state, const char* error)
{
	EnterCriticalSection(&lock_);
	state_ = state;
	if (error) lastError_ = error;
	else if (state == RTL_TCP_CONNECTING || state == RTL_TCP_RUNNING || state == RTL_TCP_STOPPED)
		lastError_.clear();
	LeaveCriticalSection(&lock_);
}

DWORD WINAPI RtlTcpSource::ThreadEntry(LPVOID context)
{
	return static_cast<RtlTcpSource*>(context)->NetworkThread();
}

DWORD RtlTcpSource::NetworkThread()
{
	// Above-normal is deliberately below time-critical priorities: capture must
	// survive desktop rendering bursts without starving Windows or UI threads.
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
	WSADATA winsock = {};
	if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
	{
		SetState(RTL_TCP_FAILED, "Windows networking could not initialize.");
		SetEvent(readyEvent_);
		return 1;
	}
	bool firstConnection = true;
	while (!StopRequested(stopEvent_))
	{
		ConnectAndReceive();
		if (StopRequested(stopEvent_)) break;
		if (firstConnection && state() != RTL_TCP_RUNNING) break;
		firstConnection = false;
		SetState(RTL_TCP_RECONNECTING, "RTL-TCP connection ended; reconnecting.");
		if (WaitForSingleObject(stopEvent_, 2000) != WAIT_TIMEOUT) break;
	}
	WSACleanup();
	return 0;
}

namespace
{
struct DnsQuery
{
	std::string host;
	std::string port;
	addrinfo hints;
	HANDLE doneEvent;
	int status;
	addrinfo* addresses;

	DnsQuery() : hints(), doneEvent(NULL), status(EAI_FAIL), addresses(NULL) {}
	~DnsQuery()
	{
		if (addresses) freeaddrinfo(addresses);
		if (doneEvent) CloseHandle(doneEvent);
	}
};

DWORD WINAPI DnsLookupThread(LPVOID context)
{
	std::unique_ptr<std::shared_ptr<DnsQuery>> holder(
		static_cast<std::shared_ptr<DnsQuery>*>(context));
	std::shared_ptr<DnsQuery> query = *holder;
	WSADATA winsock = {};
	if (WSAStartup(MAKEWORD(2, 2), &winsock) == 0)
	{
		addrinfo* resolved = NULL;
		query->status = getaddrinfo(query->host.c_str(), query->port.c_str(),
			&query->hints, &resolved);
		query->addresses = resolved;
		WSACleanup();
	}
	if (query->doneEvent) SetEvent(query->doneEvent);
	return 0;
}

bool ResolveHostCancellable(const std::string& host, const char* portText,
	const addrinfo& hints, HANDLE stopEvent, ULONGLONG deadlineTick,
	addrinfo** outAddresses)
{
	*outAddresses = NULL;
	addrinfo numericHints = hints;
	numericHints.ai_flags |= AI_NUMERICHOST;
	if (getaddrinfo(host.c_str(), portText, &numericHints, outAddresses) == 0)
		return true;

	std::shared_ptr<DnsQuery> query(new (std::nothrow) DnsQuery());
	if (!query) return false;
	query->host = host;
	query->port = portText;
	query->hints = hints;
	query->doneEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
	if (!query->doneEvent) return false;

	auto* param = new (std::nothrow) std::shared_ptr<DnsQuery>(query);
	if (!param) return false;
	HANDLE lookupThread = CreateThread(NULL, 0, DnsLookupThread, param, 0, NULL);
	if (!lookupThread)
	{
		delete param;
		return false;
	}
	CloseHandle(lookupThread);

	const ULONGLONG now = GetTickCount64();
	const DWORD waitMs = now < deadlineTick ?
		static_cast<DWORD>((std::min)(deadlineTick - now, static_cast<ULONGLONG>(3000))) : 0;
	HANDLE waitHandles[2] = { stopEvent, query->doneEvent };
	const DWORD waitResult = WaitForMultipleObjects(stopEvent ? 2 : 1,
		stopEvent ? waitHandles : &query->doneEvent, FALSE, waitMs);
	if ((stopEvent && waitResult != WAIT_OBJECT_0 + 1) ||
		(!stopEvent && waitResult != WAIT_OBJECT_0))
	{
		return false;
	}
	if (query->status != 0 || !query->addresses) return false;
	*outAddresses = query->addresses;
	query->addresses = NULL;
	return true;
}
}

bool RtlTcpSource::ConnectAndReceive()
{
	char portText[16];
	snprintf(portText, sizeof(portText), "%u", static_cast<unsigned int>(config_.port));
	addrinfo hints = {};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	const ULONGLONG connectDeadline = GetTickCount64() + 4000;
	addrinfo* addresses = NULL;
	if (!ResolveHostCancellable(config_.host, portText, hints, stopEvent_, connectDeadline, &addresses))
	{
		SetState(RTL_TCP_FAILED, StopRequested(stopEvent_) ?
			"RTL-TCP connection cancelled." :
			"RTL-TCP host name could not be resolved.");
		SetEvent(readyEvent_);
		return false;
	}

	SOCKET socketValue = INVALID_SOCKET;
	for (addrinfo* address = addresses; address && socketValue == INVALID_SOCKET; address = address->ai_next)
	{
		if (StopRequested(stopEvent_) || GetTickCount64() >= connectDeadline) break;
		SOCKET candidate = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
		if (candidate == INVALID_SOCKET) continue;
		u_long nonBlocking = 1;
		if (ioctlsocket(candidate, FIONBIO, &nonBlocking) == SOCKET_ERROR)
		{
			closesocket(candidate);
			continue;
		}
		WSAEVENT connectEvent = WSACreateEvent();
		if (connectEvent == WSA_INVALID_EVENT)
		{
			closesocket(candidate);
			continue;
		}
		if (WSAEventSelect(candidate, connectEvent, FD_CONNECT) == SOCKET_ERROR)
		{
			WSACloseEvent(connectEvent);
			closesocket(candidate);
			continue;
		}
		bool connected = false;
		const int connectResult = connect(candidate, address->ai_addr,
			static_cast<int>(address->ai_addrlen));
		if (connectResult == 0)
		{
			connected = true;
		}
		else if (WSAGetLastError() == WSAEWOULDBLOCK)
		{
			const ULONGLONG now = GetTickCount64();
			const DWORD waitMs = now < connectDeadline ?
				static_cast<DWORD>((std::min)(connectDeadline - now, static_cast<ULONGLONG>(2500))) : 0;
			WSAEVENT events[2] = { stopEvent_, connectEvent };
			const DWORD eventCount = stopEvent_ ? 2 : 1;
			const DWORD waitResult = WSAWaitForMultipleEvents(eventCount,
				stopEvent_ ? events : &connectEvent, FALSE, waitMs, FALSE);
			if ((stopEvent_ && waitResult == WSA_WAIT_EVENT_0 + 1) ||
				(!stopEvent_ && waitResult == WSA_WAIT_EVENT_0))
			{
				WSANETWORKEVENTS netEvents = {};
				if (WSAEnumNetworkEvents(candidate, connectEvent, &netEvents) == 0 &&
					(netEvents.lNetworkEvents & FD_CONNECT) != 0 &&
					netEvents.iErrorCode[FD_CONNECT_BIT] == 0)
				{
					connected = true;
				}
			}
		}
		WSAEventSelect(candidate, NULL, 0);
		WSACloseEvent(connectEvent);
		if (connected)
		{
			nonBlocking = 0;
			ioctlsocket(candidate, FIONBIO, &nonBlocking);
			DWORD timeout = 2000;
			setsockopt(candidate, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
			setsockopt(candidate, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
			socketValue = candidate;
		}
		else
		{
			closesocket(candidate);
		}
	}
	freeaddrinfo(addresses);
	if (socketValue == INVALID_SOCKET)
	{
		SetState(RTL_TCP_FAILED, "Unable to connect to the RTL-TCP server.");
		SetEvent(readyEvent_);
		return false;
	}
	PublishSocket(static_cast<UINT_PTR>(socketValue));

	unsigned char dongleInfo[12];
	if (!ReceiveExact(socketValue, dongleInfo, sizeof(dongleInfo), stopEvent_) ||
		std::memcmp(dongleInfo, "RTL0", 4) != 0)
	{
		SetState(RTL_TCP_FAILED, "The server did not provide a valid RTL-TCP header.");
		SetEvent(readyEvent_);
		RetireSocket(static_cast<UINT_PTR>(socketValue));
		closesocket(socketValue);
		return false;
	}

	const bool manualGainValid = config_.automaticGain ||
		(config_.gainTenthsDb >= 0 && config_.gainTenthsDb <= 600);
	const bool configured = manualGainValid &&
		SendCommand(socketValue, 0x01, config_.frequencyHz) &&
		SendCommand(socketValue, 0x02, config_.sampleRate) &&
		SendCommand(socketValue, 0x03, config_.automaticGain ? 0u : 1u) &&
		(config_.automaticGain || SendCommand(socketValue, 0x04,
			static_cast<std::uint32_t>(config_.gainTenthsDb))) &&
		SendCommand(socketValue, 0x08, config_.automaticGain ? 1u : 0u) &&
		SendCommand(socketValue, 0x05, static_cast<std::uint32_t>(config_.frequencyCorrectionPpm));
	if (!configured)
	{
		SetState(RTL_TCP_FAILED, "RTL-TCP rejected the tuner configuration.");
		SetEvent(readyEvent_);
		RetireSocket(static_cast<UINT_PTR>(socketValue));
		closesocket(socketValue);
		return false;
	}

	SetState(RTL_TCP_RUNNING, NULL);
	SetEvent(readyEvent_);
	RtlFmDemodulator demodulator(config_.sampleRate, config_.audioSampleRate,
		config_.nfmBandwidthHz, config_.signalConditionerEnabled, config_.processing);
	std::vector<unsigned char> iqBytes(32768);
	std::vector<float> audio;
	bool discontinuity = true;
	while (!StopRequested(stopEvent_))
	{
		const int bytes = recv(socketValue, reinterpret_cast<char*>(&iqBytes[0]),
			static_cast<int>(iqBytes.size()), 0);
		if (bytes > 0)
		{
			demodulator.ProcessUnsignedIq(&iqBytes[0], static_cast<std::size_t>(bytes), audio);
			if (sink_ && !audio.empty())
				sink_->OnAudioSamples(&audio[0], audio.size(), config_.audioSampleRate, discontinuity);
			discontinuity = false;
		}
		else if (bytes == 0)
		{
			break;
		}
		else if (WSAGetLastError() != WSAETIMEDOUT)
		{
			break;
		}
	}
	RetireSocket(static_cast<UINT_PTR>(socketValue));
	closesocket(socketValue);
	return StopRequested(stopEvent_);
}

namespace
{
	typedef int (__cdecl *RtlOpenFunction)(void**, std::uint32_t);
	typedef std::uint32_t (__cdecl *RtlDeviceCountFunction)();
	typedef int (__cdecl *RtlCloseFunction)(void*);
	typedef int (__cdecl *RtlSetUnsignedFunction)(void*, std::uint32_t);
	typedef int (__cdecl *RtlSetIntegerFunction)(void*, int);
	typedef int (__cdecl *RtlReadAsyncFunction)(void*, void (__cdecl *)(unsigned char*, std::uint32_t, void*),
		void*, std::uint32_t, std::uint32_t);
	typedef int (__cdecl *RtlCancelAsyncFunction)(void*);

	HMODULE LoadRtlLibrary(const std::string& configuredPath)
	{
		if (!configuredPath.empty())
		{
			HMODULE configured = LoadLibraryExA(configuredPath.c_str(), NULL,
				LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (!configured && GetLastError() == ERROR_INVALID_PARAMETER)
				configured = LoadLibraryExA(configuredPath.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			return configured;
		}
		const char* names[] = { "rtlsdr.dll", "librtlsdr.dll" };
		char modulePath[MAX_PATH] = {};
		const DWORD moduleLength = GetModuleFileNameA(NULL, modulePath, MAX_PATH);
		std::string appDirectory;
		if (moduleLength > 0 && moduleLength < MAX_PATH)
		{
			const std::string fullModule(modulePath, moduleLength);
			const std::string::size_type slash = fullModule.find_last_of("\\/");
			if (slash != std::string::npos) appDirectory = fullModule.substr(0, slash);
		}
		for (std::size_t index = 0; index < sizeof(names) / sizeof(names[0]); ++index)
		{
			HMODULE library = LoadLibraryExA(names[index], NULL,
				LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (!library && GetLastError() == ERROR_INVALID_PARAMETER && !appDirectory.empty())
			{
				const std::string fullPath = appDirectory + "\\" + names[index];
				library = LoadLibraryExA(fullPath.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
			}
			if (library) return library;
		}
		return NULL;
	}
}

RtlSdrSource::RtlSdrSource()
	: stopEvent_(NULL), readyEvent_(NULL), thread_(NULL), library_(NULL),
	  device_(NULL), cancelFunction_(NULL), deviceIndex_(0), sink_(NULL),
	  demodulator_(1024000, 48000), state_(RTL_TCP_STOPPED), lastIqCallbackTick_(0),
	  midrailBlock_(false), pendingGap_(false)
{
	InitializeCriticalSection(&lock_);
}

RtlSdrSource::~RtlSdrSource()
{
	if (!Stop()) FinalizeForShutdown();
	DeleteCriticalSection(&lock_);
}

bool RtlSdrSource::Start(const RtlTcpConfig& config, unsigned int deviceIndex, AudioSampleSink* sink)
{
	if (!sink || !ValidFrequency(config.frequencyHz) || config.sampleRate < 48000) return false;
	if (!config.automaticGain && (config.gainTenthsDb < 0 || config.gainTenthsDb > 600))
	{
		SetState(RTL_TCP_FAILED, "Manual RTL-SDR gain must be between 0 and 600 (0.0 to 60.0 dB).");
		return false;
	}
	if (!Stop()) return false;
	std::string processingError;
	if (!ValidateRadioProcessingSettings(config.processing, config.audioSampleRate, processingError))
	{
		SetState(RTL_TCP_FAILED, processingError.c_str());
		return false;
	}
	config_ = config;
	deviceIndex_ = deviceIndex;
	sink_ = sink;
	lastIqCallbackTick_.store(0);
	midrailBlock_ = pendingGap_ = false;
	demodulator_.Configure(config.sampleRate, config.audioSampleRate,
		config.nfmBandwidthHz, config.signalConditionerEnabled, config.processing);
	callbackAudio_.clear();
	const std::uint32_t asyncBytes = ChooseRtlAsyncTransferBytes(config.sampleRate);
	callbackAudio_.reserve(static_cast<std::size_t>(
		static_cast<std::uint64_t>(asyncBytes / 2u) * config.audioSampleRate /
		config.sampleRate + 16u));
	stopEvent_ = CreateEvent(NULL, TRUE, FALSE, NULL);
	readyEvent_ = CreateEvent(NULL, TRUE, FALSE, NULL);
	if (!stopEvent_ || !readyEvent_)
	{
		SetState(RTL_TCP_FAILED, "Unable to create RTL-SDR synchronization events.");
		Stop();
		return false;
	}
	SetState(RTL_TCP_CONNECTING, NULL);
	thread_ = CreateThread(NULL, 0, ThreadEntry, this, 0, NULL);
	if (!thread_)
	{
		SetState(RTL_TCP_FAILED, "Unable to create the RTL-SDR capture thread.");
		Stop();
		return false;
	}
	if (WaitForSingleObject(readyEvent_, 5000) != WAIT_OBJECT_0)
	{
		SetState(RTL_TCP_FAILED, "RTL-SDR did not start in time.");
		Stop();
		return false;
	}
	const bool running = state() == RTL_TCP_RUNNING;
	if (!running) Stop();
	return running;
}

bool RtlSdrSource::Stop()
{
	if (stopEvent_) SetEvent(stopEvent_);
	if (thread_)
	{
		const DWORD waitResult = WaitForDeviceStop(5000);
		if (!RtlThreadResourcesMayBeReleased(waitResult))
		{
			SetState(RTL_TCP_FAILED,
				waitResult == WAIT_TIMEOUT ?
				"RTL-SDR capture did not stop in time; the source is quarantined and will not be reused." :
				"Windows could not confirm that the RTL-SDR capture thread stopped; the source is quarantined and will not be reused.");
			return false;
		}
	}
	CleanupStoppedThread();
	if (state() != RTL_TCP_FAILED) SetState(RTL_TCP_STOPPED, NULL);
	return true;
}

void RtlSdrSource::FinalizeForShutdown()
{
	if (stopEvent_) SetEvent(stopEvent_);
	if (thread_)
	{
		OutputDebugStringA(
			"PDW RTL-SDR source is finalizing; waiting for a safe device-thread exit.\n");
		const DWORD waitResult = WaitForDeviceStop(INFINITE);
		if (!RtlThreadResourcesMayBeReleased(waitResult))
			RaiseFailFastException(NULL, NULL, 0);
	}
	CleanupStoppedThread();
	if (state() != RTL_TCP_FAILED) SetState(RTL_TCP_STOPPED, NULL);
}

DWORD RtlSdrSource::WaitForDeviceStop(DWORD timeout)
{
	const auto start = GetTickCount64();
	for (;;)
	{
		RequestDeviceCancellation();
		const auto elapsed = GetTickCount64() - start;
		if (timeout != INFINITE && elapsed >= timeout) return WaitForSourceThread(thread_, 0);
		const DWORD slice = timeout == INFINITE || timeout - elapsed > 200 ? 200 : static_cast<DWORD>(timeout - elapsed);
		const DWORD result = timeout == INFINITE ? WaitForSingleObject(thread_, slice) : WaitForSourceThread(thread_, slice);
		if (result != WAIT_TIMEOUT) return result;
	}
}

void RtlSdrSource::RequestDeviceCancellation()
{
	// The worker publishes the DLL function and device under this lock, then
	// clears them under the same lock before closing the device and unloading the
	// DLL. Keep the lock through the call so neither borrowed value can be retired
	// while Stop is invoking it.
	EnterCriticalSection(&lock_);
	RtlCancelAsyncFunction cancel = reinterpret_cast<RtlCancelAsyncFunction>(cancelFunction_);
	void* device = device_;
	if (cancel && device) cancel(device);
	LeaveCriticalSection(&lock_);
}

void RtlSdrSource::CleanupStoppedThread()
{
	// The direct receiver thread owns the DLL, device and callback lifecycle.
	// Only a confirmed join permits release of the containing handles and sink.
	if (thread_) { CloseHandle(thread_); thread_ = NULL; }
	if (readyEvent_) { CloseHandle(readyEvent_); readyEvent_ = NULL; }
	if (stopEvent_) { CloseHandle(stopEvent_); stopEvent_ = NULL; }
	sink_ = NULL;
}

RtlTcpState RtlSdrSource::state() const
{
	EnterCriticalSection(&lock_);
	const RtlTcpState value = state_;
	LeaveCriticalSection(&lock_);
	return value;
}

std::string RtlSdrSource::lastError() const
{
	EnterCriticalSection(&lock_);
	const std::string value = lastError_;
	LeaveCriticalSection(&lock_);
	return value;
}

std::uint64_t RtlSdrSource::lastIqCallbackTick() const
{
	return lastIqCallbackTick_.load();
}

void RtlSdrSource::SetState(RtlTcpState state, const char* error)
{
	EnterCriticalSection(&lock_);
	state_ = state;
	if (error) lastError_ = error;
	else if (state == RTL_TCP_CONNECTING || state == RTL_TCP_RUNNING || state == RTL_TCP_STOPPED)
		lastError_.clear();
	LeaveCriticalSection(&lock_);
}

DWORD WINAPI RtlSdrSource::ThreadEntry(LPVOID context)
{
	return static_cast<RtlSdrSource*>(context)->DeviceThread();
}

bool RtlUsbCallbackGap(std::uint64_t previousTickMs, std::uint64_t nowTickMs,
	std::uint32_t bufferBytes, std::uint32_t iqSampleRate)
{
	if (!previousTickMs || bufferBytes < 2 || !iqSampleRate) return false;
	if (nowTickMs < previousTickMs && previousTickMs <= UINT32_MAX) nowTickMs += 1ULL << 32;
	const auto elapsedMs = nowTickMs - previousTickMs;
	const std::uint64_t expectedMs =
		static_cast<std::uint64_t>(bufferBytes / 2) * 1000u / iqSampleRate;
	// The async ring holds many buffers, so only a stall far longer than
	// one buffer can mean samples were dropped before this callback.
	return elapsedMs > expectedMs * 6u + 50u;
}

std::uint32_t ChooseRtlAsyncTransferBytes(std::uint32_t iqSampleRate)
{
	if (iqSampleRate <= 320000u) return 65536u;
	if (iqSampleRate <= 640000u) return 131072u;
	return 262144u;
}

void __cdecl RtlSdrSource::ReadCallback(unsigned char* buffer, std::uint32_t length, void* context)
{
	RtlSdrSource* source = static_cast<RtlSdrSource*>(context);
	if (!source || !buffer || !length || StopRequested(source->stopEvent_)) return;
	const auto nowTick = GetTickCount64();
	const auto previousTick = source->lastIqCallbackTick_.exchange(nowTick);
	const bool timedGap = RtlUsbCallbackGap(previousTick, nowTick, length, source->config_.sampleRate);
	const bool midrail = length >= 512 && std::all_of(buffer, buffer + length,
		[](unsigned char value) { return value == 128; });
	const bool midrailChanged = midrail != source->midrailBlock_;
	if (midrailChanged) source->midrailBlock_ = midrail;
	if (midrailChanged || timedGap)
	{
		source->pendingGap_ = true;
		source->demodulator_.Reset();
	}
	source->demodulator_.ProcessUnsignedIq(buffer, length, source->callbackAudio_);
	if (source->sink_ && !source->callbackAudio_.empty())
	{
		source->sink_->OnAudioSamples(&source->callbackAudio_[0],
			source->callbackAudio_.size(), source->config_.audioSampleRate, source->pendingGap_);
		source->pendingGap_ = false;
	}
}

DWORD RtlSdrSource::DeviceThread()
{
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
	library_ = LoadRtlLibrary(config_.receiverLibraryPath);
	if (!library_)
	{
		SetState(RTL_TCP_FAILED, "Compatible rtlsdr.dll or librtlsdr.dll was not found.");
		SetEvent(readyEvent_);
		return 1;
	}

#define PDW_RTL_FUNCTION(type, name) reinterpret_cast<type>(GetProcAddress(library_, name))
	RtlOpenFunction openDevice = PDW_RTL_FUNCTION(RtlOpenFunction, "rtlsdr_open");
	RtlDeviceCountFunction getDeviceCount = PDW_RTL_FUNCTION(RtlDeviceCountFunction, "rtlsdr_get_device_count");
	RtlCloseFunction closeDevice = PDW_RTL_FUNCTION(RtlCloseFunction, "rtlsdr_close");
	RtlSetUnsignedFunction setFrequency = PDW_RTL_FUNCTION(RtlSetUnsignedFunction, "rtlsdr_set_center_freq");
	RtlSetUnsignedFunction setSampleRate = PDW_RTL_FUNCTION(RtlSetUnsignedFunction, "rtlsdr_set_sample_rate");
	RtlSetUnsignedFunction setTunerBandwidth = PDW_RTL_FUNCTION(RtlSetUnsignedFunction, "rtlsdr_set_tuner_bandwidth");
	RtlSetIntegerFunction setGainMode = PDW_RTL_FUNCTION(RtlSetIntegerFunction, "rtlsdr_set_tuner_gain_mode");
	RtlSetIntegerFunction setGain = PDW_RTL_FUNCTION(RtlSetIntegerFunction, "rtlsdr_set_tuner_gain");
	RtlSetIntegerFunction setAgcMode = PDW_RTL_FUNCTION(RtlSetIntegerFunction, "rtlsdr_set_agc_mode");
	RtlSetIntegerFunction setCorrection = PDW_RTL_FUNCTION(RtlSetIntegerFunction, "rtlsdr_set_freq_correction");
	RtlCloseFunction resetBuffer = PDW_RTL_FUNCTION(RtlCloseFunction, "rtlsdr_reset_buffer");
	RtlReadAsyncFunction readAsync = PDW_RTL_FUNCTION(RtlReadAsyncFunction, "rtlsdr_read_async");
	RtlCancelAsyncFunction cancelAsync = PDW_RTL_FUNCTION(RtlCancelAsyncFunction, "rtlsdr_cancel_async");
#undef PDW_RTL_FUNCTION

	if (!getDeviceCount || !openDevice || !closeDevice || !setFrequency || !setSampleRate || !setGainMode ||
		!setGain || !setCorrection || !resetBuffer || !readAsync || !cancelAsync)
	{
		SetState(RTL_TCP_FAILED, "RTL-SDR DLL is missing required API functions.");
		SetEvent(readyEvent_);
		FreeLibrary(library_);
		library_ = NULL;
		return 1;
	}
	const std::uint32_t deviceCount = getDeviceCount();
	if (deviceCount == 0 || deviceIndex_ >= deviceCount)
	{
		SetState(RTL_TCP_FAILED, deviceCount == 0 ?
			"No compatible RTL-SDR USB receiver was detected. Connect it and install WinUSB for that receiver if required." :
			"The selected RTL-SDR USB device index is not available. Choose a connected receiver from the list.");
		SetEvent(readyEvent_);
		FreeLibrary(library_);
		library_ = NULL;
		return 1;
	}

	void* device = NULL;
	int result = openDevice(&device, deviceIndex_);
	const bool deviceOpened = result == 0 && device != NULL;
	if (result == 0) result = setSampleRate(device, config_.sampleRate);
	if (result == 0 && setTunerBandwidth != NULL && config_.processing.demodulation != RADIO_WFM)
	{
		// Narrow the R820T/R828D analog IF filter to 250 kHz on narrowband NFM/AM
		// paging channels to attenuate strong adjacent VHF blockers before the 8-bit
		// ADC. Older DLLs or tuner chips that reject custom bandwidth stay non-fatal.
		(void)setTunerBandwidth(device, 250000u);
	}
	if (result == 0) result = setFrequency(device, config_.frequencyHz);
	if (result == 0)
	{
		const int correctionResult = setCorrection(device, config_.frequencyCorrectionPpm);
		result = (config_.frequencyCorrectionPpm == 0 && correctionResult == -2) ? 0 : correctionResult;
	}
	if (result == 0) result = setGainMode(device, config_.automaticGain ? 0 : 1);
	if (result == 0 && !config_.automaticGain) result = setGain(device, config_.gainTenthsDb);
	if (result == 0 && setAgcMode != NULL)
	{
		// Keep RTL2832U digital AGC aligned with the gain mode so bursty keyed
		// paging carriers do not pump digital gain when manual gain is active.
		(void)setAgcMode(device, config_.automaticGain ? 1 : 0);
	}
	if (result == 0) result = resetBuffer(device);
	if (result != 0)
	{
		if (device) closeDevice(device);
		char configurationError[256];
		if (deviceOpened)
			snprintf(configurationError, sizeof(configurationError),
				"RTL-SDR receiver opened but rejected a tuner setting (error %d). Check frequency, IQ rate, gain and PPM.", result);
		else
			snprintf(configurationError, sizeof(configurationError),
				"RTL-SDR receiver could not be opened (error %d). Check its WinUSB driver and close other SDR programs using it.", result);
		SetState(RTL_TCP_FAILED, configurationError);
		SetEvent(readyEvent_);
		FreeLibrary(library_);
		library_ = NULL;
		return 1;
	}

	EnterCriticalSection(&lock_);
	device_ = device;
	cancelFunction_ = reinterpret_cast<void*>(cancelAsync);
	LeaveCriticalSection(&lock_);
	SetState(RTL_TCP_RUNNING, NULL);
	SetEvent(readyEvent_);
	const std::uint32_t asyncTransferBytes = ChooseRtlAsyncTransferBytes(config_.sampleRate);
	const int readResult = readAsync(device, ReadCallback, this, 32u, asyncTransferBytes);

	EnterCriticalSection(&lock_);
	device_ = NULL;
	cancelFunction_ = NULL;
	LeaveCriticalSection(&lock_);
	closeDevice(device);
	FreeLibrary(library_);
	library_ = NULL;
	if (readResult != 0)
	{
		char trace[128];
		snprintf(trace, sizeof(trace), "PDW RTL-SDR: rtlsdr_read_async returned %d\r\n", readResult);
		OutputDebugStringA(trace);
	}
	if (!StopRequested(stopEvent_))
	{
		char message[160];
		if (readResult != 0)
			snprintf(message, sizeof(message),
				"RTL-SDR capture ended unexpectedly (error %d).", readResult);
		else
			snprintf(message, sizeof(message), "RTL-SDR capture ended unexpectedly.");
		SetState(RTL_TCP_FAILED, message);
	}
	return 0;
}

bool IsRtlSdrLibraryAvailable(const std::string& libraryPath, std::string* loadedPath)
{
	HMODULE library = LoadRtlLibrary(libraryPath);
	if (library)
	{
		const bool compatible = GetProcAddress(library, "rtlsdr_get_device_count") != NULL &&
			GetProcAddress(library, "rtlsdr_open") != NULL &&
			GetProcAddress(library, "rtlsdr_read_async") != NULL;
		if (compatible && loadedPath) *loadedPath = libraryPath.empty() ?
			"RTL-SDR application DLL" : libraryPath;
		FreeLibrary(library);
		if (compatible) return true;
	}
	return false;
}

} // namespace signal
} // namespace pdw
