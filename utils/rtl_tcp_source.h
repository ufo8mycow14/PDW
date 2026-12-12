#ifndef PDW_RTL_TCP_SOURCE_H
#define PDW_RTL_TCP_SOURCE_H

#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "audio_capture_core.h"
#include "rtl_signal_conditioner.h"

namespace pdw
{
namespace signal
{

struct RtlTcpConfig
{
	std::string host;
	std::uint16_t port;
	std::uint32_t frequencyHz;
	std::uint32_t sampleRate;
	std::uint32_t audioSampleRate;
	int gainTenthsDb;
	int frequencyCorrectionPpm;
	std::uint32_t nfmBandwidthHz;
	bool automaticGain;
	bool signalConditionerEnabled;
	RadioProcessingSettings processing;
	std::string receiverLibraryPath;

	RtlTcpConfig();
};

class RtlFmDemodulator
{
public:
	RtlFmDemodulator(std::uint32_t iqSampleRate = 1024000,
		std::uint32_t audioSampleRate = 48000,
		std::uint32_t nfmBandwidthHz = DefaultNfmBandwidthHz,
		bool signalConditionerEnabled = false,
		const RadioProcessingSettings& processing = DefaultRadioProcessingSettings());

	void Reset();
	void Configure(std::uint32_t iqSampleRate, std::uint32_t audioSampleRate,
		std::uint32_t nfmBandwidthHz = DefaultNfmBandwidthHz,
		bool signalConditionerEnabled = false,
		const RadioProcessingSettings& processing = DefaultRadioProcessingSettings());
	void ProcessUnsignedIq(const unsigned char* iqBytes,
		std::size_t byteCount,
		std::vector<float>& audio);

private:
	std::uint32_t iqSampleRate_;
	std::uint32_t audioSampleRate_;
	std::uint64_t resamplePhase_;
	float previousI_;
	float previousQ_;
	float accumulator_;
	unsigned int accumulatorCount_;
	bool havePrevious_;
	bool havePendingI_;
	unsigned char pendingI_;
	std::uint32_t nfmBandwidthHz_;
	float lowPassAlpha_;
	float lowPassState_;
	bool signalConditionerEnabled_;
	RtlSignalConditioner signalConditioner_;
	RadioProcessingSettings processing_;
	RadioAudioProcessor audioProcessor_;
	RadioSquelch squelch_;
	std::vector<unsigned char> squelchMask_;
};

enum RtlTcpState
{
	RTL_TCP_STOPPED,
	RTL_TCP_CONNECTING,
	RTL_TCP_RUNNING,
	RTL_TCP_RECONNECTING,
	RTL_TCP_FAILED
};

// Thread-owned handles and callback state may be released only after Windows
// has positively confirmed that the source thread exited. Keep this policy
// shared by RTL-TCP and direct RTL-SDR so neither source can detach a live
// thread after a bounded stop wait.
bool RtlThreadResourcesMayBeReleased(DWORD waitResult);

// Direct USB sample loss is silent: librtlsdr drops whole bulk buffers
// when its ring overruns, and one missing 16 ms buffer otherwise shifts
// every later symbol in the current frame. A callback cadence far beyond
// the buffer duration is therefore treated as a stream gap so demodulator
// and decoder framing reset at the loss instead of decoding misaligned
// data. Arrival timing on the RTL-TCP route proves nothing (TCP retains
// every byte), so this check is used only by the direct USB source.
bool RtlUsbCallbackGap(std::uint64_t previousTickMs, std::uint64_t nowTickMs,
	std::uint32_t bufferBytes, std::uint32_t iqSampleRate);

inline DWORD ReceiverAgeMs(std::uint64_t now, std::uint64_t observed)
{
	if (!observed || observed >= now) return 0;
	const auto elapsed = now - observed;
	return elapsed > MAXDWORD ? MAXDWORD : static_cast<DWORD>(elapsed);
}

// Choose a 512-byte-aligned USB async transfer size (~128 ms of IQ) so the
// RTL2832U 4 KB hardware bulk FIFO does not starve on shared USB host controllers.
std::uint32_t ChooseRtlAsyncTransferBytes(std::uint32_t iqSampleRate);

#if defined(PDW_RTL_SOURCE_TEST_HOOKS)
typedef DWORD (WINAPI *RtlStopThreadWaitFunction)(HANDLE, DWORD);
void SetRtlStopThreadWaitFunctionForTesting(RtlStopThreadWaitFunction waitFunction);
#endif

class RtlTcpSource
{
public:
	RtlTcpSource();
	~RtlTcpSource();

	bool Start(const RtlTcpConfig& config, AudioSampleSink* sink);
	bool Stop();
	// Final process-shutdown barrier. Unlike bounded UI Stop, this may block
	// until the source thread exits so callback-reachable state can be destroyed.
	void FinalizeForShutdown();
	RtlTcpState state() const;
	std::string lastError() const;

private:
	RtlTcpSource(const RtlTcpSource&);
	RtlTcpSource& operator=(const RtlTcpSource&);

	static DWORD WINAPI ThreadEntry(LPVOID context);
	DWORD NetworkThread();
	bool ConnectAndReceive();
	void CleanupStoppedThread();
	void PublishSocket(UINT_PTR socketValue);
	void RetireSocket(UINT_PTR socketValue);
	void ShutdownCurrentSocket();
	void SetState(RtlTcpState state, const char* error);

	mutable CRITICAL_SECTION lock_;
	HANDLE stopEvent_;
	HANDLE readyEvent_;
	HANDLE thread_;
	UINT_PTR socketValue_;
	RtlTcpConfig config_;
	AudioSampleSink* sink_;
	RtlTcpState state_;
	std::string lastError_;
};

class RtlSdrSource
{
public:
	RtlSdrSource();
	~RtlSdrSource();

	bool Start(const RtlTcpConfig& config, unsigned int deviceIndex, AudioSampleSink* sink);
	bool Stop();
	// Final process-shutdown barrier; do not use for routine source switching.
	void FinalizeForShutdown();
	RtlTcpState state() const;
	std::string lastError() const;
	std::uint64_t lastIqCallbackTick() const;

private:
	RtlSdrSource(const RtlSdrSource&);
	RtlSdrSource& operator=(const RtlSdrSource&);

	static DWORD WINAPI ThreadEntry(LPVOID context);
	static void __cdecl ReadCallback(unsigned char* buffer, std::uint32_t length, void* context);
	DWORD DeviceThread();
	void CleanupStoppedThread();
	void RequestDeviceCancellation();
	DWORD WaitForDeviceStop(DWORD timeout);
	void SetState(RtlTcpState state, const char* error);

	mutable CRITICAL_SECTION lock_;
	HANDLE stopEvent_;
	HANDLE readyEvent_;
	HANDLE thread_;
	HMODULE library_;
	void* device_;
	void* cancelFunction_;
	RtlTcpConfig config_;
	unsigned int deviceIndex_;
	AudioSampleSink* sink_;
	RtlFmDemodulator demodulator_;
	std::vector<float> callbackAudio_;
	RtlTcpState state_;
	std::string lastError_;
	std::atomic<std::uint64_t> lastIqCallbackTick_;
	bool midrailBlock_;
	bool pendingGap_;
};

// Optional in-process support is loaded dynamically so absence of rtlsdr.dll
// cannot prevent PDW or any legacy input from starting.
bool IsRtlSdrLibraryAvailable(const std::string& libraryPath = std::string(),
	std::string* loadedPath = NULL);

} // namespace signal
} // namespace pdw

#endif
