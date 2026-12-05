// Sound_in.cpp
//
//  This file does the following:
//
//   1.Opens the audio device.
//   2.Captures audio data.
//   3.Converts audio data to bits based on baud rate.
//   4.Calls required routines to process data bits.
//   5.Closes the audio device.
//
//
#ifndef STRICT
#define STRICT 1
#endif

#include "utils/profile_snapshot.h"
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include "headers\resource.h"
#include "headers\PDW.h"
#include "headers\initapp.h"
#include "headers\sigind.h"
#include "headers\decode.h"
#include "headers/misc.h"
#include "headers\sound_in.h"
#include "headers\acars.h"
#include "headers\mobitex.h"
#include "headers\ermes.h"		// PH: new
#include "headers\startup.h"
#include "headers\menu.h"
#include "headers\live_signal_meter.h"
#include "headers\ui_theme.h"
#include "utils\multi_channel_manager.h"
#include "utils\audio_signal_core.h"
#include "utils/decoder_audio_adapter.h"
#include "utils\bounded_audio_decode_worker.h"
#include "utils\signal_recording_core.h"
#include "utils\signal_diagnostics.h"
#include "utils\local_audio_profile.h"
#include "utils\winmm_capture_cleanup.h"
#include "utils\wasapi_capture.h"
#include "utils\rtl_tcp_source.h"
#include "utils\receiver_catalog.h"
#include "utils\usb_sdr_catalog.h"
#include "utils\usb_sdr_dialog.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

// #define AU_ACARS_BIT_TEST  1
// #define AU_PF_BIT_TEST     1

#define NUMBER_BUFFERS            10      // Number of buffers to place in input queue
#define SIZEOF_AUDIOBUFFER        8192    // Size of buffers used to store audio data
//#define SAMPLESPERSECOND_DEFAULT  44100
//#define NUM_BITS_PER_SAMPLE       8

#define COURSE_CLKT_HI            2.02     // Course clock for
#define COURSE_CLKT_LO            0.18     // POCSAG 512.
#define FINE_CLKT_HI              1.90     // Fine clock for
#define FINE_CLKT_LO              0.32     // 1200/2400/1600 baud rates.
#define FINE_CLKT3200_HI          1.92     // Fine clock for
#define FINE_CLKT3200_LO          0.34     // 3200 baud rate(6400 flex).


// These help decide when we cross the zero line.
int au_threshold[10] = {0, 1, 2, 5, 9, 14, 17, 24, 30, 44};

// Used for offsetting bit center / zero center
int au_offset_center[10] = { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5 };

HWAVEIN  hWaveIn = NULL;             // Handle to audio device
HWAVEOUT hWaveOut = NULL;            // Handle to audio device
WAVEHDR WaveHeader[NUMBER_BUFFERS];  // Audio buffers to be put into audio queue
volatile LONG buffers_ready=0;       // Used by callback function to indicate buffer(s) ready
int last_buff_processed = -1;        // Used for predicting next buffer to be filled.
bool bCapturing=false;               // Used to check to see if capturing is enabled.
bool bUsingWasapiFallback=false;
bool g_modernCaptureQuarantined=false;
bool g_winmmCaptureQuarantined=false;
char high_audio=DEFAULT_HI_AUDIO;
char low_audio =DEFAULT_LO_AUDIO;

// Preamble search variables - Used by Audio_To_Bits()
static int val=0;
int nSamples=0;
int preamble_count[3]={0};
int flex_cnt_1600=0;
int sync_bit=DEFAULT_LO_AUDIO;
int crossing=0;
int pre_threshold=0;

// Main loop variables - Used by Audio_To_Bits()
long atb_ctr;
char atb_bit=0;
int atb_value;
int atb_len=0;
long double WatchStep;
long double clkt_hi = FINE_CLKT_HI;
long double clkt_lo = FINE_CLKT_LO;
double WatchCtr;
long BaudRate = 1600;	// default
long last_baud_rate = 0;
int atb_sig_cnt=0;           // When to update signal indicator.
int atb_center[5];           // Used for centering bit stream.
int atb_threshold[5];
int atb_sample_offset[5];
int config_index = 1;
int cross_over = 0;
int skipped_sc = 0;

// pocsag globals
extern POCSAG pocsag;
extern int pocsag_baud_rate, pocbit;
extern bool bMode_IDLE;
extern bool bFlexActive;
extern bool bPauseFlag;
extern int nDriverLoaded;

// ACARS globals
int process_acars_bit = 0;

HGLOBAL h_audio_memory_block[NUMBER_BUFFERS];
int audio_buffer_cnt = 0;

namespace
{
	volatile LONG g_acceptedDecodeRows = 0;
	volatile LONG g_lastAcceptedDecodeTick = 0;
}

void SignalDiagnosticsRecordAcceptedDecodeRow(void)
{
	InterlockedIncrement(&g_acceptedDecodeRows);
	InterlockedExchange(&g_lastAcceptedDecodeTick, static_cast<LONG>(GetTickCount()));
}

namespace
{
	pdw::signal::WasapiCaptureSource g_wasapiFallbackSource;
	pdw::signal::RtlTcpSource g_rtlTcpSource;
	pdw::signal::RtlSdrSource g_rtlSdrSource;
	pdw::signal::AdaptiveSlicer g_enhancedAudioSlicer;
	pdw::signal::SignalDiagnostics g_signalDiagnostics;
	std::vector<char> g_pcm8Scratch(
		pdw::signal::BoundedAudioDecodeWorker::DEFAULT_SAMPLES_PER_BLOCK);
	std::uint32_t g_activeAudioSampleRate = 44100;
	int g_modernCaptureKind = 0; // 0=none, 1=WASAPI fallback, 2=rtl_tcp, 3=RTL-SDR
	bool g_wasapiUsesConfiguredEndpoint = false;
	std::string g_wasapiConfiguredEndpointId;
	std::string g_wasapiStartError;
	std::string g_receiverStartError;
	std::string g_lastReceiverError;
	std::string g_receiverStatus = "Not started";
	DWORD g_lastModernStartAttempt = 0;
	DWORD g_directReceiverOpened = 0;
	DWORD g_lastReceiverStopAttempt = 0;
	bool g_suppressCaptureError = false;
	std::size_t g_winmmPreparedHeaderCount = 0;
	pdw::signal::SignalRecording g_diagnosticRecording;
	std::string g_diagnosticRecordingPath;
	bool g_diagnosticRecordingActive = false;
	bool g_diagnosticRecordingTruncated = false;
	pdw::signal::SignalRecording g_diagnosticReplay;
	std::size_t g_diagnosticReplayPosition = 0;
	bool g_diagnosticReplayActive = false;
	bool g_diagnosticReplayResumeAudio = false;
	bool g_diagnosticReplayResumeSerial = false;
	const std::size_t MAX_DIAGNOSTIC_SAMPLES = 25u * 1000u * 1000u;

	void CopyDiagnosticError(char* destination, std::size_t destinationSize,
		const std::string& error)
	{
		if (!destination || destinationSize == 0) return;
		strncpy(destination, error.c_str(), destinationSize - 1);
		destination[destinationSize - 1] = '\0';
	}

	std::string LowercasePath(const std::string& path)
	{
		std::string lowered(path);
		std::transform(lowered.begin(), lowered.end(), lowered.begin(),
			[](unsigned char value) { return static_cast<char>(std::tolower(value)); });
		return lowered;
	}

	bool EndsWith(const std::string& value, const char* suffix)
	{
		const std::size_t suffixLength = strlen(suffix);
		return value.size() >= suffixLength &&
			value.compare(value.size() - suffixLength, suffixLength, suffix) == 0;
	}

	std::string SigMfBasePath(const std::string& path)
	{
		const std::string lowered = LowercasePath(path);
		if (EndsWith(lowered, ".sigmf-meta")) return path.substr(0, path.size() - 11);
		if (EndsWith(lowered, ".sigmf-data")) return path.substr(0, path.size() - 11);
		if (EndsWith(lowered, ".sigmf")) return path.substr(0, path.size() - 6);
		return path;
	}

	void AppendDiagnosticSamples(const float* samples, std::size_t sampleCount,
		std::uint32_t sampleRate)
	{
		if (!g_diagnosticRecordingActive || !samples || sampleCount == 0) return;
		if (g_diagnosticRecording.samples.empty())
			g_diagnosticRecording.sampleRate = sampleRate;
		if (sampleRate != g_diagnosticRecording.sampleRate)
		{
			g_diagnosticRecordingTruncated = true;
			return;
		}
		const std::size_t remaining = MAX_DIAGNOSTIC_SAMPLES -
			(std::min)(MAX_DIAGNOSTIC_SAMPLES, g_diagnosticRecording.samples.size());
		const std::size_t appendCount = (std::min)(remaining, sampleCount);
		g_diagnosticRecording.samples.insert(g_diagnosticRecording.samples.end(),
			samples, samples + appendCount);
		if (appendCount != sampleCount) g_diagnosticRecordingTruncated = true;
	}

	thread_local bool g_referenceRateInput = false;
	pdw::signal::DecoderAudioAdapter g_decoderAudioAdapter;
	pdw::signal::PagingBasebandFilter g_pagingBasebandFilter;
	std::vector<float> g_referenceAudio;
	void ServiceDecoderProtocolTimers();

	void FeedNormalizedSamples(const float* samples, std::size_t sampleCount, bool discontinuity = false,
		bool endOfStream = false, std::size_t* pagingTickSamples = NULL)
	{
		if (!samples || sampleCount == 0) return;
		PdwSignalDecoderStateGuard decoderGuard;
		g_signalDiagnostics.Observe(samples, sampleCount);
		struct ReferenceRateScope
		{
			bool previous;
			ReferenceRateScope() : previous(g_referenceRateInput) { g_referenceRateInput = true; }
			~ReferenceRateScope() { g_referenceRateInput = previous; }
		} referenceRate;
		bool reset = false;
		if (!g_decoderAudioAdapter.Process(samples, sampleCount, g_activeAudioSampleRate,
			discontinuity, g_referenceAudio, reset)) return;
		if (endOfStream)
		{
			std::vector<float> tail;
			g_decoderAudioAdapter.Flush(tail);
			g_referenceAudio.insert(g_referenceAudio.end(), tail.begin(), tail.end());
		}
		if (reset)
		{
			if (pagingTickSamples) *pagingTickSamples = 0;
			// Reset the stream, not just its sample clock: no pre-gap frame may
			// consume post-gap samples or emit a stale partial message.
			pd_reset_all();
			pocbit = 0;
			SuppressCurrentMessage();
			Reset_ATB();
			g_pagingBasebandFilter.Reset();
		}
		if (g_referenceAudio.empty()) return;
		// Enhanced RTL paging only: band-limit the discriminator stream to
		// data bandwidth before the legacy 8-bit slicer. Local audio, replay,
		// serial, ACARS/MOBITEX and the RTL compatibility demodulator keep
		// their established unfiltered sample paths.
		if (Profile.monitor_paging && Profile.rtlSignalConditionerEnabled &&
			(g_modernCaptureKind == 2 || g_modernCaptureKind == 3))
			g_pagingBasebandFilter.Process(g_referenceAudio.data(),
				g_referenceAudio.size());
		samples = g_referenceAudio.data();
		sampleCount = g_referenceAudio.size();
		g_pcm8Scratch.resize(sampleCount);
		for (std::size_t index = 0; index < sampleCount; ++index)
		{
			const float clamped = pdw::signal::ClampNormalized(samples[index]);
			int value = static_cast<int>(clamped * 128.0f + 128.0f);
			if (value < 0) value = 0;
			if (value > 255) value = 255;
			g_pcm8Scratch[index] = static_cast<char>(static_cast<unsigned char>(value));
		}
		if (Profile.monitor_paging && pagingTickSamples)
		{
			const std::size_t tickSamples = pdw::signal::DecoderAudioAdapter::ReferenceRate / 10;
			for (std::size_t offset = 0; offset < sampleCount;)
			{
				const std::size_t count = (std::min)(sampleCount - offset, tickSamples - *pagingTickSamples);
				Audio_To_Bits(g_pcm8Scratch.data() + offset, static_cast<long>(count));
				offset += count;
				*pagingTickSamples += count;
				if (*pagingTickSamples == tickSamples)
				{
					*pagingTickSamples = 0;
					ServiceDecoderProtocolTimers();
				}
			}
		}
		else if (Profile.monitor_paging)
			Audio_To_Bits(&g_pcm8Scratch[0], static_cast<long>(g_pcm8Scratch.size()));
		else if (Profile.monitor_acars)
			ACARS_To_Bits(&g_pcm8Scratch[0], static_cast<long>(g_pcm8Scratch.size()));
		else if (Profile.monitor_mobitex)
			MOBITEX_To_Bits(&g_pcm8Scratch[0], static_cast<long>(g_pcm8Scratch.size()));
		else if (Profile.monitor_ermes)
			ERMES_To_Bits(&g_pcm8Scratch[0], static_cast<long>(g_pcm8Scratch.size()));
	}

	std::uint32_t ActiveAudioSampleRate()
	{
		if (g_referenceRateInput) return pdw::signal::DecoderAudioAdapter::ReferenceRate;
		return g_activeAudioSampleRate ? g_activeAudioSampleRate : 44100;
	}

	void ServiceDecoderProtocolTimers()
	{
		if (flex_timer)
		{
			bMode_IDLE = false;
			flex_timer--;
			if (flex_timer == 0)
			{
				bMode_IDLE = true;
				if (!pocbit)
				{
					BaudRate = 1600;
					config_index = INDEX1600;
					display_showmo(MODE_IDLE);
				}
			}
		}
		else if (mb.timer)
		{
			mb.timer--;
			if (mb.timer == 0) display_showmo(MODE_IDLE);
		}
		else if (em.timer)
		{
			em.timer--;
			if (em.timer == 0) display_showmo(MODE_IDLE);
		}
	}

	class PdwModernDecodeConsumer : public pdw::signal::AudioDecodeConsumer
	{
	public:
		PdwModernDecodeConsumer() : paused_(false), pagingTickSamples_(0), lastRadioAudioTick_(0) {}

		void OnDecodeAudioBlock(const float* samples, std::size_t sampleCount,
			std::uint32_t sampleRate, bool discontinuity)
		{
			PdwSignalDecoderStateGuard decoderGuard;
			if (bPauseFlag)
			{
				paused_ = true;
				return;
			}
			if (paused_)
			{
				discontinuity = true;
				paused_ = false;
			}
			if (sampleRate != g_activeAudioSampleRate || discontinuity)
			{
				g_activeAudioSampleRate = sampleRate;
			}
			AppendDiagnosticSamples(samples, sampleCount, sampleRate);
			const bool radioPaging = UsesRadioPagingClock();
			FeedNormalizedSamples(samples, sampleCount, discontinuity, false, radioPaging ? &pagingTickSamples_ : NULL);
			if (radioPaging) lastRadioAudioTick_ = GetTickCount64();
		}

		void OnDecodeServiceTick()
		{
			PdwSignalDecoderStateGuard decoderGuard;
			if (bPauseFlag) return;
			if (!UsesRadioPagingClock()) ServiceDecoderProtocolTimers();
			else if (lastRadioAudioTick_ && GetTickCount64() - lastRadioAudioTick_ >= 2000 && !bMode_IDLE)
				display_showmo(MODE_IDLE);
			flex_fragment_reassembly_service(false);
			multipart_message_reassembly_service(false);
			check_save_data();
		}

	private:
		static bool UsesRadioPagingClock()
		{
			return Profile.monitor_paging && (Profile.audioSource == AUDIO_SOURCE_RTL_SDR || Profile.audioSource == AUDIO_SOURCE_RTL_TCP);
		}
		bool paused_;
		std::size_t pagingTickSamples_;
		ULONGLONG lastRadioAudioTick_;
	};

	PdwModernDecodeConsumer g_modernDecodeConsumer;
	pdw::signal::BoundedAudioDecodeWorker g_modernDecodeWorker;

	bool StartModernDecodeWorker(std::string& error)
	{
		if (g_modernDecodeWorker.Start(&g_modernDecodeConsumer)) return true;
		error = "PDW could not start its bounded audio decoder worker.";
		return false;
	}

	bool StopModernDecodeWorker(bool drain)
	{
		return g_modernDecodeWorker.Stop(drain);
	}

	bool StopDiagnosticReplayInternal(bool resumeInput)
	{
		if (!g_diagnosticReplayActive) return true;
		g_diagnosticReplayActive = false;
		g_diagnosticReplay.samples.clear();
		g_diagnosticReplayPosition = 0;
		bCapturing = false;
		Reset_ATB();
		bool inputRestored = true;
		if (resumeInput)
		{
			if (g_diagnosticReplayResumeSerial) inputRestored = LoadDriver();
			else if (g_diagnosticReplayResumeAudio)
				inputRestored = Start_Capturing() != FALSE;
			if (inputRestored) SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
		}
		g_diagnosticReplayResumeAudio = false;
		g_diagnosticReplayResumeSerial = false;
		return inputRestored;
	}

	bool TryStartWasapiFallback(const std::string* configuredEndpointId)
	{
		if (g_winmmCaptureQuarantined || hWaveIn || hWaveOut || audio_buffer_cnt != 0)
		{
			g_wasapiStartError =
				"A previous WinMM input still owns audio resources; WASAPI fallback was blocked.";
			return false;
		}
		g_wasapiStartError.clear();
		const bool useConfiguredEndpoint = configuredEndpointId != NULL;
		if (useConfiguredEndpoint && configuredEndpointId->empty())
		{
			g_wasapiStartError =
				"PDW could not obtain a stable Windows endpoint identifier for this device.";
			return false;
		}
		g_activeAudioSampleRate = static_cast<std::uint32_t>(Profile.audioSampleRate);
		Reset_ATB();
		if (!StartModernDecodeWorker(g_wasapiStartError)) return false;
		const bool started = useConfiguredEndpoint ?
			g_wasapiFallbackSource.StartEndpoint(*configuredEndpointId, &g_modernDecodeWorker) :
			g_wasapiFallbackSource.StartDefault(&g_modernDecodeWorker);
		if (!started)
		{
			g_wasapiStartError = g_wasapiFallbackSource.lastError();
			if (!g_wasapiFallbackSource.Stop())
			{
				// A failed start can still own a live thread (for example, a ready
				// timeout followed by a stop timeout). Preserve the shared sink and
				// source ownership so no alternate producer can be started.
				g_modernCaptureQuarantined = true;
				g_wasapiUsesConfiguredEndpoint = useConfiguredEndpoint;
				g_wasapiConfiguredEndpointId = useConfiguredEndpoint ?
					*configuredEndpointId : std::string();
				bUsingWasapiFallback = true;
				g_modernCaptureKind = 1;
				bCapturing = true;
			}
			else if (!StopModernDecodeWorker(false))
			{
				g_modernCaptureQuarantined = true;
				bUsingWasapiFallback = true;
				g_modernCaptureKind = 1;
				bCapturing = true;
			}
			return false;
		}
		g_modernCaptureQuarantined = false;
		g_wasapiUsesConfiguredEndpoint = useConfiguredEndpoint;
		g_wasapiConfiguredEndpointId = useConfiguredEndpoint ?
			*configuredEndpointId : std::string();
		bUsingWasapiFallback = true;
		g_modernCaptureKind = 1;
		bCapturing = true;
		return true;
	}

	pdw::signal::WinmmCaptureCleanupApi WinmmCleanupApi()
	{
		pdw::signal::WinmmCaptureCleanupApi api = {
			waveInReset, waveInUnprepareHeader, waveInClose
		};
		return api;
	}

	bool ReleaseWinmmResourcesFailClosed()
	{
		if (hWaveIn && !pdw::signal::ReleaseWinmmCaptureFailClosed(hWaveIn,
			WaveHeader, g_winmmPreparedHeaderCount, WinmmCleanupApi()))
		{
			g_winmmCaptureQuarantined = true;
			bCapturing = true;
			return false;
		}
		if (hWaveIn)
		{
			hWaveIn = NULL;
			g_winmmPreparedHeaderCount = 0;
		}
		if (audio_buffer_cnt != 0) free_audio_buffers();

		if (hWaveOut && !pdw::signal::ReleaseWinmmOutputFailClosed(hWaveOut, waveOutClose))
		{
			g_winmmCaptureQuarantined = true;
			bCapturing = true;
			return false;
		}
		if (hWaveOut) hWaveOut = NULL;
		g_winmmCaptureQuarantined = false;
		bCapturing = false;
		InterlockedExchange(&buffers_ready, 0);
		last_buff_processed = -1;
		return true;
	}

	void ReportWinmmCleanupFailure()
	{
		const char* message =
			"Windows did not confirm that the previous WinMM audio input released all handles and buffers. PDW retained ownership and blocked every fallback or replacement source. Try Stop again; if it still fails, restart PDW before selecting another input.";
		lstrcpynA(szDialogErrorMsg, message, static_cast<int>(_countof(szDialogErrorMsg)));
		if (!g_suppressCaptureError)
			MessageBoxA(ghWnd, message, "PDW Soundcard", MB_ICONERROR);
	}

	void ReportConfiguredCaptureFailure(const char* reason)
	{
		std::string message = reason ? reason :
			"The configured audio capture endpoint could not be started.";
		const std::string wasapiError = g_wasapiStartError;
		if (!wasapiError.empty()) message += std::string("\n\nWindows audio: ") + wasapiError;
		lstrcpynA(szDialogErrorMsg, message.c_str(), static_cast<int>(_countof(szDialogErrorMsg)));
		if (!g_suppressCaptureError)
			MessageBoxA(ghWnd, message.c_str(), "PDW Soundcard", MB_ICONERROR);
	}

	void CommitStableCaptureDevice(
		const pdw::audio_profile::DeviceResolution& resolution)
	{
		if (pdw::audio_profile::CommitCaptureDeviceResolution(resolution)) return;
		if (!g_suppressCaptureError)
			MessageBoxA(ghWnd,
				"Audio capture started, but PDW could not remember the stable Windows endpoint. Check the endpoint name and settings file permissions.",
				"PDW Soundcard", MB_ICONWARNING);
	}

	bool TryStartRtlTcp()
	{
		g_receiverStartError.clear();
		pdw::signal::RtlTcpConfig config;
		config.host = Profile.rtlTcpHost;
		config.port = static_cast<std::uint16_t>(Profile.rtlTcpPort);
		config.frequencyHz = Profile.rtlFrequencyHz;
		config.sampleRate = Profile.rtlSampleRate;
		config.audioSampleRate = Profile.rtlAudioSampleRate;
		config.gainTenthsDb = Profile.rtlGainTenthsDb;
		config.frequencyCorrectionPpm = Profile.rtlFrequencyCorrectionPpm;
		config.nfmBandwidthHz = static_cast<std::uint32_t>(Profile.rtlBandwidthHz);
		config.automaticGain = Profile.rtlAutomaticGain != 0;
		config.signalConditionerEnabled = Profile.rtlSignalConditionerEnabled != 0;
		config.processing = Profile.rtlProcessing;
		g_activeAudioSampleRate = config.audioSampleRate;
		Reset_ATB();
		if (!StartModernDecodeWorker(g_receiverStartError)) return false;
		if (!g_rtlTcpSource.Start(config, &g_modernDecodeWorker))
		{
			if (!g_rtlTcpSource.Stop())
			{
				g_modernCaptureQuarantined = true;
				bUsingWasapiFallback = true;
				g_modernCaptureKind = 2;
				bCapturing = true;
			}
			else if (!StopModernDecodeWorker(false))
			{
				g_modernCaptureQuarantined = true;
				bUsingWasapiFallback = true;
				g_modernCaptureKind = 2;
				bCapturing = true;
			}
			return false;
		}
		g_modernCaptureQuarantined = false;
		bUsingWasapiFallback = true;
		g_modernCaptureKind = 2;
		bCapturing = true;
		return true;
	}

	bool TryStartRtlSdr()
	{
		g_receiverStartError.clear();
		pdw::signal::RtlTcpConfig config;
		std::string receiverError;
		if (!pdw::signal::ResolveRtlReceiverLibrary(Profile.rtlReceiverId,
			config.receiverLibraryPath, receiverError))
		{
			g_receiverStartError = receiverError;
			return false;
		}
		config.frequencyHz = Profile.rtlFrequencyHz;
		config.sampleRate = Profile.rtlSampleRate;
		config.audioSampleRate = Profile.rtlAudioSampleRate;
		config.gainTenthsDb = Profile.rtlGainTenthsDb;
		config.frequencyCorrectionPpm = Profile.rtlFrequencyCorrectionPpm;
		config.nfmBandwidthHz = static_cast<std::uint32_t>(Profile.rtlBandwidthHz);
		config.automaticGain = Profile.rtlAutomaticGain != 0;
		config.signalConditionerEnabled = Profile.rtlSignalConditionerEnabled != 0;
		config.processing = Profile.rtlProcessing;
		g_activeAudioSampleRate = config.audioSampleRate;
		Reset_ATB();
		if (!StartModernDecodeWorker(g_receiverStartError)) return false;
		if (!g_rtlSdrSource.Start(config, static_cast<unsigned int>(Profile.rtlDeviceIndex),
			&g_modernDecodeWorker))
		{
			if (!g_rtlSdrSource.Stop())
			{
				g_modernCaptureQuarantined = true;
				bUsingWasapiFallback = true;
				g_modernCaptureKind = 3;
				bCapturing = true;
			}
			else if (!StopModernDecodeWorker(false))
			{
				g_modernCaptureQuarantined = true;
				bUsingWasapiFallback = true;
				g_modernCaptureKind = 3;
				bCapturing = true;
			}
			return false;
		}
		g_modernCaptureQuarantined = false;
		bUsingWasapiFallback = true;
		g_modernCaptureKind = 3;
		bCapturing = true;
		return true;
	}

	const char* ReceiverSourceName()
	{
		return Profile.audioSource == AUDIO_SOURCE_RTL_SDR ? "RTL-SDR" : "RTL-TCP";
	}

	void TraceReceiverStartup(bool success, const std::string& error)
	{
		char detail[768];
		snprintf(detail, sizeof(detail),
			"PDW receiver: source=%s result=%s receiver=%s device=%d frequency=%u iq-rate=%u audio-rate=%u bandwidth=%d gain=%d ppm=%d%s%s\r\n",
			ReceiverSourceName(), success ? "running" : "failed",
			Profile.rtlReceiverId, Profile.rtlDeviceIndex, Profile.rtlFrequencyHz,
			Profile.rtlSampleRate, Profile.rtlAudioSampleRate, Profile.rtlBandwidthHz,
			Profile.rtlGainTenthsDb, Profile.rtlFrequencyCorrectionPpm,
			error.empty() ? "" : " error=", error.empty() ? "" : error.c_str());
		OutputDebugStringA(detail);
	}

	pdw::signal::RtlTcpState ConfiguredReceiverState()
	{
		if (Profile.audioSource == AUDIO_SOURCE_RTL_SDR) return g_rtlSdrSource.state();
		if (Profile.audioSource == AUDIO_SOURCE_RTL_TCP) return g_rtlTcpSource.state();
		return pdw::signal::RTL_TCP_STOPPED;
	}

	std::string ConfiguredReceiverError()
	{
		if (Profile.audioSource == AUDIO_SOURCE_RTL_SDR)
			return g_receiverStartError.empty() ? g_rtlSdrSource.lastError() : g_receiverStartError;
		if (Profile.audioSource == AUDIO_SOURCE_RTL_TCP)
			return g_receiverStartError.empty() ? g_rtlTcpSource.lastError() : g_receiverStartError;
		return std::string();
	}

	void TraceModernDecodeHealth()
	{
		static std::uint64_t lastDrops = 0;
		static std::uint64_t lastMaximumLag = 0;
		const pdw::signal::AudioDecodeWorkerMetrics metrics = g_modernDecodeWorker.Snapshot();
		if (metrics.droppedBlocks == lastDrops &&
			metrics.maximumDecoderLagMs <= lastMaximumLag + 250) return;
		lastDrops = metrics.droppedBlocks;
		lastMaximumLag = metrics.maximumDecoderLagMs;
		char detail[384];
		snprintf(detail, sizeof(detail),
			"PDW decoder health: queue=%zu/%zu high-water=%zu drops=%llu dropped-samples=%llu lag-ms=%llu max-lag-ms=%llu worker=%s handles=%u\r\n",
			metrics.queueDepth, metrics.queueCapacity, metrics.queueHighWater,
			static_cast<unsigned long long>(metrics.droppedBlocks),
			static_cast<unsigned long long>(metrics.droppedSamples),
			static_cast<unsigned long long>(metrics.currentDecoderLagMs),
			static_cast<unsigned long long>(metrics.maximumDecoderLagMs),
			metrics.running ? "running" : "stopped", metrics.currentOwnedHandles);
		OutputDebugStringA(detail);
	}
}

// Routines and variables used for debugging.
#ifdef AUDIO_IN_DEBUG
void Display_Sync(char bit);
void Debug_MSG(char *msg);
BOOL Test_Sync(int next_bit);
void Debug_BIT_MSG(char *msg_bit);
#endif

void PublishReceiverHealthIfRequested()
{
	char name[64];
	snprintf(name, sizeof(name), "Local\\PDW.ReceiverHealth.%lu", GetCurrentProcessId());
	HANDLE section = OpenFileMappingA(FILE_MAP_WRITE, FALSE, name);
	if (!section) return;
	char* view = static_cast<char*>(MapViewOfFile(section, FILE_MAP_WRITE, 0, 0, 1024));
	if (view)
	{
		const auto worker = g_modernDecodeWorker.Snapshot();
		const auto signal = g_signalDiagnostics.Snapshot();
		const DWORD iq = g_rtlSdrSource.lastIqCallbackTick();
		const LONG rows = InterlockedCompareExchange(&g_acceptedDecodeRows, 0, 0);
		const DWORD lastRow = static_cast<DWORD>(InterlockedCompareExchange(&g_lastAcceptedDecodeTick, 0, 0));
		const DWORD now = GetTickCount();
		static DWORD sequence = 0;
		sequence += 2;
		if (!sequence) sequence = 2;
		volatile LONG* stamp = reinterpret_cast<volatile LONG*>(view);
		InterlockedExchange(stamp, static_cast<LONG>(sequence - 1));
		snprintf(view + sizeof(LONG), 1024 - sizeof(LONG),
			"{\"pid\":%lu,\"source\":%d,\"capture\":%d,\"paused\":%d,\"iqSeen\":%d,\"iqAgeMs\":%lu,"
			"\"worker\":%d,\"quarantined\":%d,\"samples\":%llu,\"queue\":%zu,\"drops\":%llu,"
			"\"resetDiscard\":%llu,\"lagMs\":%llu,\"maxLagMs\":%llu,\"rows\":%lu,\"rowAgeMs\":%lu,"
			"\"correctedWords\":%llu,\"uncorrectableWords\":%llu}",
			GetCurrentProcessId(), g_modernCaptureKind, bCapturing ? 1 : 0, bPauseFlag ? 1 : 0,
			iq ? 1 : 0, iq ? now - iq : 0, worker.running ? 1 : 0,
			worker.quarantined || g_modernCaptureQuarantined ? 1 : 0,
			static_cast<unsigned long long>(worker.decodedSamples), worker.queueDepth,
			static_cast<unsigned long long>(worker.droppedBlocks),
			static_cast<unsigned long long>(worker.resetDiscardedBlocks),
			static_cast<unsigned long long>(worker.currentDecoderLagMs),
			static_cast<unsigned long long>(worker.maximumDecoderLagMs), static_cast<unsigned long>(rows),
			lastRow ? now - lastRow : 0, static_cast<unsigned long long>(signal.correctedBchWords),
			static_cast<unsigned long long>(signal.uncorrectableBchWords));
		InterlockedExchange(stamp, static_cast<LONG>(sequence));
		UnmapViewOfFile(view);
	}
	CloseHandle(section);
}

bool SignalDiagnosticsGetLiveSnapshot(PdwLiveSignalSnapshot* snapshot)
{
	if (!snapshot) return false;
	ZeroMemory(snapshot, sizeof(*snapshot));
	std::vector<float> waveform;
	const pdw::signal::SignalMetrics metrics = g_signalDiagnostics.Snapshot(&waveform, NULL);
	snapshot->rmsLevel = metrics.rmsLevel;
	snapshot->peakLevel = metrics.peakLevel;
	snapshot->noiseLevel = metrics.noiseLevel;
	snapshot->clippingPercent = metrics.clippingPercent;
	snapshot->signalQuality = metrics.signalQuality;
	snapshot->sampleCount = static_cast<unsigned long long>(metrics.sampleCount);
	snapshot->sampleRate = g_activeAudioSampleRate;
	snapshot->sourceKind = g_modernCaptureKind;
	snapshot->configuredSource = Profile.audioSource;
	snapshot->receiverState = static_cast<int>(ConfiguredReceiverState());
	snapshot->captureActive = bCapturing ? 1 : 0;
	const DWORD now = GetTickCount();
	const pdw::signal::AudioDecodeWorkerMetrics decoder = g_modernDecodeWorker.Snapshot();
	snapshot->decodeQueueDepth = static_cast<unsigned int>(decoder.queueDepth);
	snapshot->decodeQueueCapacity = static_cast<unsigned int>(decoder.queueCapacity);
	snapshot->decodeQueueHighWater = static_cast<unsigned int>(decoder.queueHighWater);
	snapshot->decodeQueueDrops = static_cast<unsigned long long>(decoder.droppedBlocks);
	snapshot->decodeDroppedSamples = static_cast<unsigned long long>(decoder.droppedSamples);
	snapshot->decodeResetDiscardedBlocks = static_cast<unsigned long long>(
		decoder.resetDiscardedBlocks);
	snapshot->decodeResetDiscardedSamples = static_cast<unsigned long long>(
		decoder.resetDiscardedSamples);
	snapshot->decodeQueuePreallocatedBytes = static_cast<unsigned long long>(
		decoder.preallocatedBytes);
	snapshot->decodedAudioSamples = static_cast<unsigned long long>(decoder.decodedSamples);
	snapshot->decoderLagMs = static_cast<unsigned long long>(decoder.currentDecoderLagMs);
	snapshot->maximumDecoderLagMs = static_cast<unsigned long long>(decoder.maximumDecoderLagMs);
	snapshot->decoderThreadStarts = static_cast<unsigned long long>(decoder.threadStarts);
	snapshot->decoderThreadStops = static_cast<unsigned long long>(decoder.threadStops);
	snapshot->decoderHandlesCreated = static_cast<unsigned long long>(decoder.handlesCreated);
	snapshot->decoderHandlesClosed = static_cast<unsigned long long>(decoder.handlesClosed);
	snapshot->decoderStopTimeouts = static_cast<unsigned long long>(decoder.stopTimeouts);
	snapshot->decoderOwnedHandles = decoder.currentOwnedHandles;
	snapshot->decoderWorkerRunning = decoder.running ? 1 : 0;
	snapshot->decoderPriorityElevated = decoder.priorityElevated ? 1 : 0;
	snapshot->decoderQuarantined = decoder.quarantined ? 1 : 0;
	snapshot->acceptedDecodeRows = static_cast<unsigned long>(InterlockedCompareExchange(
		&g_acceptedDecodeRows, 0, 0));
	snapshot->lastAcceptedDecodeTick = static_cast<unsigned long>(InterlockedCompareExchange(
		&g_lastAcceptedDecodeTick, 0, 0));
	if (snapshot->lastAcceptedDecodeTick)
		snapshot->lastAcceptedDecodeAgeMs = now - snapshot->lastAcceptedDecodeTick;
	DWORD processHandles = 0;
	if (GetProcessHandleCount(GetCurrentProcess(), &processHandles))
		snapshot->processHandleCount = processHandles;
	snapshot->processGdiObjectCount = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
	snapshot->processUserObjectCount = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
	PdwLiveSignalMeterTelemetry meterTelemetry = {};
	LiveSignalMeterGetTelemetry(&meterTelemetry);
	snapshot->meterPaintCount = meterTelemetry.paintCount;
	snapshot->meterSkippedUpdateCount = meterTelemetry.skippedUpdateCount;
	snapshot->meterSuspendedUpdateCount = meterTelemetry.suspendedUpdateCount;
	snapshot->meterTooltipUpdateCount = meterTelemetry.tooltipUpdateCount;
	snapshot->meterBackbufferCreateCount = meterTelemetry.backbufferCreateCount;
	snapshot->meterBackbufferDeleteCount = meterTelemetry.backbufferDeleteCount;
	snapshot->meterActiveBackbufferObjects = meterTelemetry.activeBackbufferObjects;
	if (Profile.audioSource == AUDIO_SOURCE_RTL_SDR)
	{
		snapshot->lastIqCallbackTick = g_rtlSdrSource.lastIqCallbackTick();
		if (snapshot->lastIqCallbackTick)
			snapshot->lastIqAgeMs = now - snapshot->lastIqCallbackTick;
	}
	if (Profile.audioEnabled && Profile.audioSource != AUDIO_SOURCE_LOCAL && !bCapturing)
	{
		const DWORD elapsed = now - g_lastModernStartAttempt;
		snapshot->retryInMs = elapsed >= 2000 ? 0 : 2000 - elapsed;
	}
	strncpy(snapshot->receiverStatus, g_receiverStatus.c_str(),
		sizeof(snapshot->receiverStatus) - 1);
	strncpy(snapshot->lastReceiverError, g_lastReceiverError.c_str(),
		sizeof(snapshot->lastReceiverError) - 1);
	snapshot->diagnosticRecording = g_diagnosticRecordingActive ? 1 : 0;
	snapshot->diagnosticReplay = g_diagnosticReplayActive ? 1 : 0;

	const std::size_t count = (std::min)(waveform.size(),
		static_cast<std::size_t>(PDW_LIVE_SIGNAL_WAVEFORM_COUNT));
	const std::size_t start = waveform.size() - count;
	snapshot->waveformCount = static_cast<unsigned int>(count);
	for (std::size_t index = 0; index < count; ++index)
		snapshot->waveform[index] = waveform[start + index];
	return true;
}

bool SignalDiagnosticToggleRecording(HWND owner)
{
	char error[384] = { 0 };
	if (SignalDiagnosticIsRecording())
	{
		if (!SignalDiagnosticStopRecording(error, sizeof(error)))
		{
			MessageBoxA(owner, error, "PDW Signal Recording", MB_OK | MB_ICONERROR);
			return false;
		}
		return true;
	}
	if (!bCapturing)
	{
		MessageBoxA(owner, "Start an audio or radio source before recording its signal.",
			"PDW Signal Recording", MB_OK | MB_ICONINFORMATION);
		return false;
	}

	char path[MAX_PATH] = "PDW signal.wav";
	static const char filter[] =
		"WAV signal recording (*.wav)\0*.wav\0SigMF recording (*.sigmf-meta)\0*.sigmf-meta\0\0";
	OPENFILENAMEA dialog;
	ZeroMemory(&dialog, sizeof(dialog));
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = owner;
	dialog.lpstrFilter = filter;
	dialog.lpstrFile = path;
	dialog.nMaxFile = sizeof(path);
	dialog.lpstrDefExt = "wav";
	dialog.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
	if (!GetSaveFileNameA(&dialog)) return false;
	if (!SignalDiagnosticStartRecording(path, error, sizeof(error)))
	{
		MessageBoxA(owner, error, "PDW Signal Recording", MB_OK | MB_ICONERROR);
		return false;
	}
	return true;
}

//   Start_Capturing
//
//   Starts capturing audio data from the soundcard.
//
BOOL Start_Capturing_Initial(bool unattendedStartup)
{
	const bool hasExplicitAudioIdentity =
		pdw::audio_profile::IsAdelaideFlexPresetSelected() ||
		Profile.audioDeviceEndpointId[0] != '\0' ||
		Profile.audioDeviceName[0] != '\0' ||
		Profile.audioProfileId[0] != '\0' ||
		Profile.audioProfileName[0] != '\0' ||
		Profile.audioDeviceIdentityInvalid != 0;
	const bool suppressModal = unattendedStartup ||
		(Profile.audioSource == AUDIO_SOURCE_LOCAL && !hasExplicitAudioIdentity &&
			waveInGetNumDevs() == 0);
	const bool previousSuppress = g_suppressCaptureError;
	if (suppressModal) g_suppressCaptureError = true;
	const BOOL started = Start_Capturing();
	g_suppressCaptureError = previousSuppress;
	return started;
}

BOOL Start_Capturing(void)
{
	WAVEFORMATEX my_wave_format={0};
	HGLOBAL h_memory_block = NULL;
	LPSTR  lp_memory_block = NULL;
	MMRESULT result;
	char *msg;

	if (g_modernCaptureQuarantined)
	{
		if (!g_suppressCaptureError)
			MessageBoxA(ghWnd,
				"The previous capture thread is still stopping. PDW will not start or mix another input until Windows confirms it has exited.",
				"PDW Soundcard", MB_ICONERROR);
		return(FALSE);
	}
	if (g_winmmCaptureQuarantined || hWaveIn || hWaveOut || audio_buffer_cnt != 0)
	{
		if (!g_suppressCaptureError)
			MessageBoxA(ghWnd,
				"The previous WinMM audio input has not released every handle and buffer safely. PDW will not start another input until Stop confirms cleanup or PDW is restarted.",
				"PDW Soundcard", MB_ICONERROR);
		return(FALSE);
	}
	bCapturing = false;
	bUsingWasapiFallback = false;
	g_modernCaptureKind = 0;
	g_wasapiUsesConfiguredEndpoint = false;
	g_wasapiConfiguredEndpointId.clear();
	g_wasapiStartError.clear();
	g_activeAudioSampleRate = static_cast<std::uint32_t>(Profile.audioSampleRate);
	if (Profile.audioSource == AUDIO_SOURCE_RTL_TCP)
	{
		g_lastModernStartAttempt = GetTickCount();
		g_receiverStartError.clear();
		g_receiverStatus = "Connecting to configured RTL-TCP receiver";
		if (TryStartRtlTcp())
		{
			g_lastReceiverError.clear();
			g_receiverStatus = "RTL-TCP receiver running";
			TraceReceiverStartup(true, std::string());
			return(TRUE);
		}
		g_lastReceiverError = g_receiverStartError.empty() ?
			g_rtlTcpSource.lastError() : g_receiverStartError;
		g_receiverStatus = "RTL-TCP start failed; retry scheduled";
		TraceReceiverStartup(false, g_lastReceiverError);
		if (!g_suppressCaptureError)
			MessageBox(ghWnd, g_lastReceiverError.c_str(), "PDW RTL-TCP", MB_ICONERROR);
		return(FALSE);
	}
	if (Profile.audioSource == AUDIO_SOURCE_RTL_SDR)
	{
		g_lastModernStartAttempt = GetTickCount();
		g_receiverStatus = "Opening configured RTL-SDR receiver";
		if (TryStartRtlSdr())
		{
			g_directReceiverOpened = GetTickCount();
			g_lastReceiverError.clear();
			g_receiverStatus = "RTL-SDR receiver running";
			TraceReceiverStartup(true, std::string());
			return(TRUE);
		}
		const std::string rtlError = g_receiverStartError.empty() ?
			g_rtlSdrSource.lastError() : g_receiverStartError;
		g_lastReceiverError = rtlError;
		g_receiverStatus = "RTL-SDR start failed; retry scheduled";
		TraceReceiverStartup(false, rtlError);
		if (!g_suppressCaptureError)
			MessageBox(ghWnd, rtlError.c_str(), "PDW RTL-SDR", MB_ICONERROR);
		return(FALSE);
	}

	const bool namedAudioSelection = pdw::audio_profile::IsAdelaideFlexPresetSelected();
	const bool hasStableAudioIdentity =
		Profile.audioDeviceEndpointId[0] != '\0' || Profile.audioDeviceName[0] != '\0';
	const bool hasAudioProfileIdentity =
		Profile.audioProfileId[0] != '\0' || Profile.audioProfileName[0] != '\0';
	const bool stableAudioSelection = namedAudioSelection || hasStableAudioIdentity ||
		hasAudioProfileIdentity || Profile.audioDeviceIdentityInvalid != 0;
	pdw::audio_profile::DeviceResolution configuredDevice;
	std::string configuredEndpointId;
	UINT_PTR captureDevice = static_cast<UINT_PTR>(Profile.audioDevice);
	if (stableAudioSelection)
	{
		if (!hasStableAudioIdentity)
		{
			ReportConfiguredCaptureFailure(
				"The named audio profile does not contain a Windows capture endpoint. Open Interface Setup and choose its input.");
			return(FALSE);
		}
		std::string resolutionError;
		if (!pdw::audio_profile::ResolveConfiguredCaptureDevice(configuredDevice,
			resolutionError))
		{
			if (resolutionError.empty())
				resolutionError = "The configured audio capture endpoint is not available.";
			lstrcpynA(szDialogErrorMsg, resolutionError.c_str(),
				static_cast<int>(_countof(szDialogErrorMsg)));
			if (!g_suppressCaptureError)
				MessageBoxA(ghWnd, resolutionError.c_str(), "PDW Soundcard", MB_ICONERROR);
			return(FALSE);
		}
		configuredEndpointId = configuredDevice.endpointId;
		if (configuredEndpointId.empty())
		{
			ReportConfiguredCaptureFailure(
				"PDW could not obtain a stable Windows endpoint identifier for the configured device.");
			return(FALSE);
		}
		if (!Profile.audioDeviceEndpointId[0] &&
			!pdw::audio_profile::CommitCaptureDeviceResolution(configuredDevice))
		{
			ReportConfiguredCaptureFailure(
				"PDW resolved the configured recording device but could not save its stable Windows identity. Capture was not started. Check PDW.INI permissions, then try again.");
			return(FALSE);
		}
		// A saved endpoint ID is authoritative. WinMM can open only by a mutable
		// ordinal, so every stable selection uses endpoint-specific WASAPI to
		// prevent a hot-plug reorder from opening a different recording device.
		if (TryStartWasapiFallback(&configuredEndpointId))
		{
			CommitStableCaptureDevice(configuredDevice);
			return(TRUE);
		}
		ReportConfiguredCaptureFailure(
			"The configured audio capture endpoint could not be opened by exact Windows identity through WASAPI.");
		return(FALSE);
	}

	// Describe the type of audio connection we want to open
	my_wave_format.wFormatTag		= WAVE_FORMAT_PCM;
	my_wave_format.nChannels		= 1;
	my_wave_format.nSamplesPerSec	= Profile.audioSampleRate;
	my_wave_format.nAvgBytesPerSec	= (DWORD)Profile.audioSampleRate;
	my_wave_format.nBlockAlign		= 1;
	my_wave_format.wBitsPerSample	= 8;
	my_wave_format.cbSize			= 0;

	// The output handle is optional, but it must never retain an invalid value.
	if (waveOutOpen(&hWaveOut, WAVE_MAPPER, &my_wave_format,
			(DWORD_PTR)Callback_Function, 0, CALLBACK_FUNCTION) != MMSYSERR_NOERROR)
	{
		hWaveOut = NULL;
	}

	result = waveInOpen(&hWaveIn, captureDevice, &my_wave_format,
			(DWORD_PTR)Callback_Function, 0, CALLBACK_FUNCTION);

	if (result) // error?
	{
		switch(result)
		{
			case MMSYSERR_ALLOCATED:
				msg = "Selected audio recording device is already in use by another application.";
				break;
			case MMSYSERR_BADDEVICEID:
				msg = "No Windows audio recording device is available. Connect an audio input or open Source to select a radio receiver.";
				break;
			case MMSYSERR_NODRIVER:
				msg = "No Windows audio driver is installed for the selected input.";
				break;
			case MMSYSERR_NOMEM:
				msg = "Windows ran out of memory while opening the audio input.";
				break;
			case WAVERR_BADFORMAT:
				msg = "Selected audio input does not support the requested PCM sample rate.";
				break;
			default:
				msg = "Unable to open the selected Windows audio recording device.";
				break;
		}

		if (!ReleaseWinmmResourcesFailClosed())
		{
			ReportWinmmCleanupFailure();
			return(FALSE);
		}

		if (TryStartWasapiFallback(stableAudioSelection ? &configuredEndpointId : NULL))
		{
			if (stableAudioSelection) CommitStableCaptureDevice(configuredDevice);
			return(TRUE);
		}

		if (stableAudioSelection)
		{
			ReportConfiguredCaptureFailure(
				"The configured audio capture endpoint could not be opened through WinMM or WASAPI.");
		}
		else
		{
			lstrcpy(szDialogErrorMsg, TEXT(msg));
			if (!g_suppressCaptureError)
				MessageBox(ghWnd, msg, "PDW Soundcard",MB_ICONERROR);
		}

		return(FALSE);
	}
	g_winmmPreparedHeaderCount = 0;
    
	// Prepare buffers and add them to the input queue for the Audio API to fill.
	for (int ctr=0; ctr<NUMBER_BUFFERS; ctr++)
	{
		h_memory_block = (HGLOBAL)GlobalAlloc(GHND, SIZEOF_AUDIOBUFFER);

		if(!h_memory_block)
		{
			if (!ReleaseWinmmResourcesFailClosed()) ReportWinmmCleanupFailure();
			return(FALSE);
		}
		lp_memory_block = (LPSTR)GlobalLock(h_memory_block);

		if(!lp_memory_block)
		{
			GlobalFree(h_memory_block);
			if (!ReleaseWinmmResourcesFailClosed()) ReportWinmmCleanupFailure();
			return(FALSE);
		}

		// Keep track of buffers allocated.
		h_audio_memory_block[ctr] = h_memory_block;
		audio_buffer_cnt++;

		WaveHeader[ctr].dwFlags			= 0;
		WaveHeader[ctr].dwLoops			= 0;
		WaveHeader[ctr].dwUser			= 0;
		WaveHeader[ctr].lpNext			= 0;
		WaveHeader[ctr].dwBufferLength	= SIZEOF_AUDIOBUFFER;
		WaveHeader[ctr].dwBytesRecorded	= 0;
		WaveHeader[ctr].lpData			= (LPSTR)lp_memory_block;

		const MMRESULT prepareResult = waveInPrepareHeader(hWaveIn, &WaveHeader[ctr],
			(UINT)sizeof(WaveHeader[ctr]));
		if (prepareResult == MMSYSERR_NOERROR)
			g_winmmPreparedHeaderCount = static_cast<std::size_t>(ctr + 1);
		const MMRESULT addResult = prepareResult == MMSYSERR_NOERROR ?
			waveInAddBuffer(hWaveIn, &WaveHeader[ctr], (UINT)sizeof(WaveHeader[ctr])) :
			prepareResult;
		if (prepareResult != MMSYSERR_NOERROR || addResult != MMSYSERR_NOERROR)
		{
			if (!ReleaseWinmmResourcesFailClosed())
			{
				ReportWinmmCleanupFailure();
				return(FALSE);
			}
			if (TryStartWasapiFallback(stableAudioSelection ? &configuredEndpointId : NULL))
			{
				if (stableAudioSelection) CommitStableCaptureDevice(configuredDevice);
				return(TRUE);
			}
			if (stableAudioSelection)
				ReportConfiguredCaptureFailure(
					"The configured audio capture endpoint could not prepare its input buffers.");
			return(FALSE);
		}
	}
    
	last_buff_processed = -1;

	Reset_ATB(); // Reset all variables used by Audio_To_Bits().

	// Start capturing audio
	if (waveInStart(hWaveIn) == MMSYSERR_NOERROR)
	{
		bCapturing = true;
		if (stableAudioSelection) CommitStableCaptureDevice(configuredDevice);
		return(TRUE);     // OK!
	}
	if (!ReleaseWinmmResourcesFailClosed())
	{
		ReportWinmmCleanupFailure();
		return(FALSE);
	}
	if (TryStartWasapiFallback(stableAudioSelection ? &configuredEndpointId : NULL))
	{
		if (stableAudioSelection) CommitStableCaptureDevice(configuredDevice);
		return(TRUE);
	}
	if (stableAudioSelection)
		ReportConfiguredCaptureFailure(
			"The configured audio capture endpoint could not start through WinMM or WASAPI.");
	return(FALSE);
}

void SignalSourceService(void)
{
	if (!Profile.audioEnabled || Profile.audioSource == AUDIO_SOURCE_LOCAL ||
		g_diagnosticReplayActive) return;

	const pdw::signal::RtlTcpState receiverState = ConfiguredReceiverState();
	TraceModernDecodeHealth();
	const bool configuredCaptureActive = bUsingWasapiFallback &&
		((Profile.audioSource == AUDIO_SOURCE_RTL_SDR && g_modernCaptureKind == 3) ||
		 (Profile.audioSource == AUDIO_SOURCE_RTL_TCP && g_modernCaptureKind == 2));
	if (configuredCaptureActive)
	{
		bool stalled = false;
		if (receiverState == pdw::signal::RTL_TCP_RUNNING && !g_modernCaptureQuarantined)
		{
			if (Profile.audioSource != AUDIO_SOURCE_RTL_SDR) return;
			const DWORD lastIq = g_rtlSdrSource.lastIqCallbackTick();
			if (GetTickCount() - (lastIq ? lastIq : g_directReceiverOpened) < 8000) return;
			stalled = true;
		}
		const std::string error = stalled ? "No USB IQ callbacks for eight seconds." : ConfiguredReceiverError();
		if (!error.empty()) g_lastReceiverError = error;
		g_receiverStatus = std::string(ReceiverSourceName()) +
			" capture stopped; retry scheduled";
		TraceReceiverStartup(false, g_lastReceiverError);
		if (g_modernCaptureQuarantined && GetTickCount() - g_lastReceiverStopAttempt < 2000) return;
		if (!Stop_Capturing())
		{
			g_lastReceiverStopAttempt = GetTickCount();
			return;
		}
	}

	if (bCapturing) return;
	const DWORD now = GetTickCount();
	if (now - g_lastModernStartAttempt < 2000) return;
	g_suppressCaptureError = true;
	Start_Capturing();
	g_suppressCaptureError = false;
}

//   Stop_Capturing
//
//   Resets the connection to the audio device and closes it.
//
BOOL Stop_Capturing(void)
{   
	if (g_diagnosticReplayActive)
	{
		StopDiagnosticReplayInternal(false);
		return(TRUE);
	}
	if (bUsingWasapiFallback)
	{
		bool stopped = true;
		if (g_modernCaptureKind == 2) stopped = g_rtlTcpSource.Stop();
		else if (g_modernCaptureKind == 3) stopped = g_rtlSdrSource.Stop();
		else stopped = g_wasapiFallbackSource.Stop();
		if (!stopped)
		{
			// The capture thread may still call the shared sink. Preserve every
			// ownership flag and buffer until a later Stop positively observes the
			// thread exit; alternate producers are blocked by the quarantine flag.
			g_modernCaptureQuarantined = true;
			return(FALSE);
		}
		if (!StopModernDecodeWorker(true))
		{
			g_modernCaptureQuarantined = true;
			return(FALSE);
		}
		g_modernCaptureQuarantined = false;
		bCapturing = false;
		bUsingWasapiFallback = false;
		g_modernCaptureKind = 0;
		g_wasapiUsesConfiguredEndpoint = false;
		g_wasapiConfiguredEndpointId.clear();
		g_wasapiStartError.clear();
		InterlockedExchange(&buffers_ready, 0);
		last_buff_processed = -1;
		return(TRUE);
	}
	if (!hWaveIn)
	{
		if (!ReleaseWinmmResourcesFailClosed()) return(FALSE);
		g_wasapiUsesConfiguredEndpoint = false;
		g_wasapiConfiguredEndpointId.clear();
		g_wasapiStartError.clear();
		bCapturing = false;
		return(TRUE);
	}

	if (!ReleaseWinmmResourcesFailClosed()) return(FALSE);
	g_wasapiUsesConfiguredEndpoint = false;
	g_wasapiConfiguredEndpointId.clear();
	g_wasapiStartError.clear();

	return(TRUE);
}

bool FinalizeCaptureForShutdown(void)
{
	if (g_diagnosticReplayActive) StopDiagnosticReplayInternal(false);

	// Final shutdown is a stricter ownership boundary than the bounded UI Stop.
	// Call every modern source finalizer even if a global kind flag drifted: each
	// finalizer is idempotent and joins its worker before releasing its sink.
	const bool wasapiFinalized = g_wasapiFallbackSource.FinalizeForShutdown();
	g_rtlTcpSource.FinalizeForShutdown();
	g_rtlSdrSource.FinalizeForShutdown();
	g_modernDecodeWorker.FinalizeForShutdown();
	const bool winmmFinalized = ReleaseWinmmResourcesFailClosed();
	if (!wasapiFinalized || !winmmFinalized)
		return false;

	g_modernCaptureQuarantined = false;
	bUsingWasapiFallback = false;
	g_modernCaptureKind = 0;
	g_wasapiUsesConfiguredEndpoint = false;
	g_wasapiConfiguredEndpointId.clear();
	g_wasapiStartError.clear();
	bCapturing = false;
	return true;
}

// Freeup audio buffers and reset "audio_buffer_cnt".
void free_audio_buffers(void)
{
	if (!audio_buffer_cnt) return;	// Were any buffers allocated?

	for (int i=0; i<audio_buffer_cnt; i++)
	{
		GlobalUnlock(h_audio_memory_block[i]);
		GlobalFree(h_audio_memory_block[i]);
		h_audio_memory_block[i] = NULL;
	}
	audio_buffer_cnt = 0;
	InterlockedExchange(&buffers_ready, 0);
}

//   Process_ReadyBuffers
//
//   Called by the timer control when buffers have been filled
//   and are ready to be processed. Calls Audio_To_Bits() to convert
//   digital audio data contained in the buffers into data bits.
//
//   This function also checks if messages want logging.
//
void Process_ReadyBuffers(HWND hwnd)
{
	int old_buffs_ready;

	if (!bUsingWasapiFallback)
	{
		PdwSignalDecoderStateGuard decoderGuard;
		ServiceDecoderProtocolTimers();
		check_save_data();      // Log messages/status info.
	}
	if (g_diagnosticReplayActive)
	{
		const std::size_t remaining = g_diagnosticReplay.samples.size() -
			g_diagnosticReplayPosition;
		const std::size_t desired = (std::max)(static_cast<std::size_t>(1),
			static_cast<std::size_t>(g_diagnosticReplay.sampleRate / 10u));
		const std::size_t chunk = (std::min)(remaining, desired);
		if (chunk)
		{
			const float* samples = &g_diagnosticReplay.samples[g_diagnosticReplayPosition];
			AppendDiagnosticSamples(samples, chunk, g_diagnosticReplay.sampleRate);
			FeedNormalizedSamples(samples, chunk, g_diagnosticReplayPosition == 0, chunk == remaining);
			g_diagnosticReplayPosition += chunk;
		}
		if (g_diagnosticReplayPosition >= g_diagnosticReplay.samples.size() &&
			!StopDiagnosticReplayInternal(true))
		{
			MessageBoxA(hwnd,
				"Replay completed, but PDW could not restart the previous live input. Review Interface Setup and Radio and Signal Sources.",
				"PDW Signal Replay", MB_ICONERROR);
		}
		return;
	}
	if (bUsingWasapiFallback)
	{
		if (g_modernCaptureQuarantined) return;
		const pdw::signal::WasapiCaptureState wasapiState = g_wasapiFallbackSource.state();
		if (!g_modernCaptureQuarantined && g_modernCaptureKind == 1 &&
			(wasapiState == pdw::signal::WASAPI_CAPTURE_DEVICE_LOST ||
			wasapiState == pdw::signal::WASAPI_CAPTURE_FAILED))
		{
			static DWORD lastRestartAttempt = 0;
			const DWORD now = GetTickCount();
			if (now - lastRestartAttempt >= 2000)
			{
				lastRestartAttempt = now;
				g_modernDecodeWorker.ResetQueueForDiscontinuity();
				bool restarted = false;
				if (g_wasapiUsesConfiguredEndpoint)
					restarted = g_wasapiFallbackSource.StartEndpoint(g_wasapiConfiguredEndpointId,
						&g_modernDecodeWorker);
				else restarted = g_wasapiFallbackSource.StartDefault(&g_modernDecodeWorker);
				if (restarted) g_modernDecodeWorker.ResetQueueForDiscontinuity();
				else
				{
					g_wasapiStartError = g_wasapiFallbackSource.lastError();
					if (!g_wasapiFallbackSource.Stop())
					{
						// A failed device-loss restart can still own a capture
						// thread. Preserve the existing global ownership and block
						// all further producers until a confirmed Stop.
						g_modernCaptureQuarantined = true;
						bUsingWasapiFallback = true;
						g_modernCaptureKind = 1;
						bCapturing = true;
					}
				}
			}
		}
		return;
	}
	if (g_winmmCaptureQuarantined) return;
	old_buffs_ready = (int)InterlockedExchange(&buffers_ready, 0);
	if (old_buffs_ready > NUMBER_BUFFERS) old_buffs_ready = NUMBER_BUFFERS;
	bool requeueFailed = false;

	for (int ctr=0; ctr<old_buffs_ready; ctr++)
	{
		last_buff_processed++;

		if (last_buff_processed > (NUMBER_BUFFERS-1)) last_buff_processed = 0;

		const DWORD recordedBytes = (std::min)(
			WaveHeader[last_buff_processed].dwBytesRecorded,
			static_cast<DWORD>(WaveHeader[last_buff_processed].dwBufferLength));
		// Do main data processing.
		if (recordedBytes > 0)
		{
			std::vector<float> diagnosticSamples(recordedBytes);
			for (std::size_t sample = 0; sample < diagnosticSamples.size(); ++sample)
			{
				const unsigned char value = static_cast<unsigned char>(
					WaveHeader[last_buff_processed].lpData[sample]);
				diagnosticSamples[sample] = pdw::signal::NormalizePcm8(value);
			}
			if (g_diagnosticRecordingActive)
			{
				AppendDiagnosticSamples(&diagnosticSamples[0], diagnosticSamples.size(),
					static_cast<std::uint32_t>(Profile.audioSampleRate));
			}
			g_signalDiagnostics.Observe(&diagnosticSamples[0], diagnosticSamples.size());
		}
 
		if (recordedBytes > 0 && Profile.monitor_paging)		// POCSAG/FLEX decoding?
		{
			Audio_To_Bits(WaveHeader[last_buff_processed].lpData,
			static_cast<long>(recordedBytes));
		}
		else if (recordedBytes > 0 && Profile.monitor_acars)	// ACARS..
		{
			ACARS_To_Bits(WaveHeader[last_buff_processed].lpData,
			static_cast<long>(recordedBytes));
		}
		else if (recordedBytes > 0 && Profile.monitor_mobitex)// or MOBITEX....
		{
			MOBITEX_To_Bits(WaveHeader[last_buff_processed].lpData,
			static_cast<long>(recordedBytes));
		}
		else if (recordedBytes > 0 && Profile.monitor_ermes)
		{
			ERMES_To_Bits(WaveHeader[last_buff_processed].lpData,
			static_cast<long>(recordedBytes));
		}
            
		// Add audio buffer back to input queue
		if (waveInAddBuffer(hWaveIn, &WaveHeader[last_buff_processed],
			(UINT)sizeof(WaveHeader[last_buff_processed])) != MMSYSERR_NOERROR)
		{
			requeueFailed = true;
			break;
		}
	}
	if (requeueFailed)
	{
		const bool stoppedSafely = Stop_Capturing() != FALSE;
		KillTimer(ghWnd, PDW_TIMER);
		MessageBox(hwnd, stoppedSafely ?
			"The audio capture device stopped accepting buffers.\n\nCapture has been stopped safely; select or reconnect the source and try again." :
			"The audio capture device stopped accepting buffers, but Windows did not confirm a safe close. PDW will not start another input. Try Stop again; if it still fails, restart PDW before selecting a source.",
			"PDW audio capture", MB_ICONWARNING);
	}
}

bool SignalDiagnosticStartRecording(const char *path, char *error, size_t errorSize)
{
	PdwSignalDecoderStateGuard decoderGuard;
	CopyDiagnosticError(error, errorSize, "");
	if (g_diagnosticRecordingActive)
	{
		CopyDiagnosticError(error, errorSize, "A diagnostic recording is already active.");
		return false;
	}
	if (!path || !path[0])
	{
		CopyDiagnosticError(error, errorSize, "Choose a WAV or SigMF recording path first.");
		return false;
	}
	if (!bCapturing)
	{
		CopyDiagnosticError(error, errorSize,
			"Recording requires an active audio, radio, or replay source.");
		return false;
	}
	g_diagnosticRecording.samples.clear();
	g_diagnosticRecording.sampleRate = ActiveAudioSampleRate();
	g_diagnosticRecordingPath = path;
	g_diagnosticRecordingTruncated = false;
	g_diagnosticRecordingActive = true;
	return true;
}

bool SignalDiagnosticStopRecording(char *error, size_t errorSize)
{
	CopyDiagnosticError(error, errorSize, "");
	pdw::signal::SignalRecording recording;
	std::string recordingPath;
	bool recordingTruncated = false;
	{
		PdwSignalDecoderStateGuard decoderGuard;
		if (!g_diagnosticRecordingActive)
		{
			CopyDiagnosticError(error, errorSize, "No diagnostic recording is active.");
			return false;
		}
		g_diagnosticRecordingActive = false;
		recording.sampleRate = g_diagnosticRecording.sampleRate;
		recording.samples.swap(g_diagnosticRecording.samples);
		recordingPath.swap(g_diagnosticRecordingPath);
		recordingTruncated = g_diagnosticRecordingTruncated;
		g_diagnosticRecordingTruncated = false;
	}

	std::string writeError;
	const std::string lowered = LowercasePath(recordingPath);
	bool written = false;
	if (EndsWith(lowered, ".wav"))
		written = pdw::signal::WriteWav16Mono(recordingPath,
			recording, writeError);
	else
		written = pdw::signal::WriteSigMfReal32(SigMfBasePath(recordingPath),
			recording, writeError);
	if (written && recordingTruncated)
		writeError = "Recording saved, but capture stopped at the 25-million-sample safety limit.";
	CopyDiagnosticError(error, errorSize, writeError);
	return written;
}

bool SignalDiagnosticStartReplay(const char *path, char *error, size_t errorSize)
{
	CopyDiagnosticError(error, errorSize, "");
	if (g_diagnosticRecordingActive)
	{
		CopyDiagnosticError(error, errorSize,
			"Stop the current diagnostic recording before starting replay.");
		return false;
	}
	if (g_diagnosticReplayActive)
	{
		CopyDiagnosticError(error, errorSize, "A diagnostic replay is already active.");
		return false;
	}
	if (!path || !path[0])
	{
		CopyDiagnosticError(error, errorSize, "Choose a WAV or SigMF recording first.");
		return false;
	}
	pdw::signal::SignalRecording recording;
	std::string readError;
	const std::string lowered = LowercasePath(path);
	const bool loaded = EndsWith(lowered, ".wav") ?
		pdw::signal::ReadWavMono(path, recording, readError) :
		pdw::signal::ReadSigMfReal32(SigMfBasePath(path), recording, readError);
	if (!loaded)
	{
		CopyDiagnosticError(error, errorSize, readError);
		return false;
	}
	if (!pdw::signal::DecoderAudioAdapter::SupportsRate(recording.sampleRate))
	{
		CopyDiagnosticError(error, errorSize, "Replay supports sample rates from 8000 to 192000 Hz.");
		return false;
	}

	const bool resumeSerial = nDriverLoaded != 0;
	const bool resumeAudio = bCapturing;
	if (resumeSerial)
	{
		UnloadDriver();
		if (nDriverLoaded != 0)
		{
			CopyDiagnosticError(error, errorSize,
				"PDW could not stop the current serial input safely; replay was not started.");
			return false;
		}
	}
	else if (resumeAudio && !Stop_Capturing())
	{
		CopyDiagnosticError(error, errorSize,
			"PDW could not stop the current audio input safely; replay was not started.");
		return false;
	}
	g_diagnosticReplayResumeSerial = resumeSerial;
	g_diagnosticReplayResumeAudio = resumeAudio;
	g_diagnosticReplay = recording;
	g_diagnosticReplayPosition = 0;
	g_diagnosticReplayActive = true;
	bUsingWasapiFallback = false;
	g_modernCaptureKind = 0;
	g_activeAudioSampleRate = recording.sampleRate;
	bCapturing = true;
	Reset_ATB();
	SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
	return true;
}

bool SignalDiagnosticStopReplay(void)
{
	return StopDiagnosticReplayInternal(true);
}

bool SignalDiagnosticIsRecording(void)
{
	return g_diagnosticRecordingActive;
}

bool SignalDiagnosticIsReplaying(void)
{
	return g_diagnosticReplayActive;
}

void SignalDiagnosticsRecordDecodeResult(int errors, bool pagingBch)
{
	extern double dRX_Quality;
	extern char phase;
	extern int iCurrentCycle;
	extern int iCurrentFrame;
	int phaseIndex = -1;
	extern int flex_blk;
	if (pagingBch && bFlexActive && flex_blk > 0 && !pocbit && phase >= 'A' && phase <= 'D') phaseIndex = phase - 'A';
	g_signalDiagnostics.RecordDecodeResult(errors, pagingBch, phaseIndex, iCurrentCycle,
		iCurrentFrame, static_cast<float>(dRX_Quality));
}

//   Callback_Function
//
//   Called with uMsg equal to WIM_DATA by the audio API when a data block
//   has been filled with digital audio data.
//   As we don't have much time here, we just keep track of how many
//   wave buffers are ready.
//
void CALLBACK Callback_Function(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2)
{
	(void)hwi;
	(void)dwInstance;
	(void)dwParam1;
	(void)dwParam2;
	if (uMsg == WIM_DATA) InterlockedIncrement(&buffers_ready);
}


// When new call is made to Start_Capturing()
// this resets all required variables for Audio_To_Bits().
void Reset_ATB(void)
{
	PdwSignalDecoderStateGuard decoderGuard;
	memset(preamble_count, 0, sizeof(preamble_count));
	nSamples = 0;
	flex_cnt_1600 = 0;
	WatchCtr = -1;
	atb_len = 0;
	crossing = 0;
	sync_bit = low_audio;
	atb_bit = low_audio;
	config_index=INDEX1600;
	cross_over = 0;
	skipped_sc = 0;
	process_acars_bit = 0;
	g_enhancedAudioSlicer.Reset();
	g_pagingBasebandFilter.Reset();
	pdw::signal::ClearPagingSoftReliability();

	if (Profile.monitor_mobitex)
	{
		clkt_hi = COURSE_CLKT_HI;
		clkt_lo = COURSE_CLKT_LO;       
		BaudRate = mb.bitrate;
		last_baud_rate = mb.bitrate;
	}
	else if (Profile.monitor_ermes)
	{
		clkt_hi = FINE_CLKT3200_HI;
		clkt_lo = FINE_CLKT3200_LO;
		BaudRate = 3125;
		last_baud_rate = 3125;
	}
	else
	{
		clkt_hi = FINE_CLKT_HI;
		clkt_lo = FINE_CLKT_LO;       
		BaudRate = 1600;
		last_baud_rate = 1600;
	}

	// WatchStep is how often to check for bit in buffer
	WatchStep = (long double) ActiveAudioSampleRate() / (long double) BaudRate;
}

/* Audio_To_Bits
 *
 * This routine does the following:
 *
 *   1.Takes the digitized audio captured by the Wave API and converts it to data bits.
 *   2.Calls the required routine to decode the data bits.
 *
 * (Used for decoding  POCSAG/FLEX signals)
 */
void Audio_To_Bits(char *lpAudioBuffer, long LenAudioBuffer)
{
	atb_sig_cnt = 0;

	// Loop through audio buffer turning audio samples into bits.
	for (atb_ctr = 0; atb_ctr < LenAudioBuffer; atb_ctr++)
	{
		// If this is the first time being called or if the baudrate rate has changed
		// since the last time we were called recalculate WatchStep.
		if (BaudRate != last_baud_rate)
		{
			// WatchStep is how often to check for bit in buffer
			WatchStep = (long double) ActiveAudioSampleRate() / (long double) BaudRate;

			if (BaudRate > 2400)	// 3200 baud = 6400 FLEX.
			{
				config_index=INDEX3200;
				clkt_hi = FINE_CLKT3200_HI;
				clkt_lo = FINE_CLKT3200_LO;                                      
			}
			else if (BaudRate == 1600)	// Variables for dealing with 1600/3200 crossover (see flex.cpp)
			{
				cross_over = 0;
				g_sps2 = 1600;
				skipped_sc = 0;
				config_index=INDEX1600;
				clkt_hi = FINE_CLKT_HI;
				clkt_lo = FINE_CLKT_LO;                                      
			}
			else WatchCtr = -1;			// If flex don't reset..

			last_baud_rate = BaudRate;
		}

		const bool enhancedRtlPaging = Profile.rtlSignalConditionerEnabled &&
			(g_modernCaptureKind == 2 || g_modernCaptureKind == 3);

		// Get a sample and correct it.
		val = pdw::signal::LegacyPcm8Value(
			static_cast<unsigned char>(lpAudioBuffer[atb_ctr]));
		const float normalizedSample = static_cast<float>(val) / 128.0f;
		// The two-level sync/preamble trains both DC and outer-symbol rails.
		// Freeze them during locked FLEX or POCSAG payloads so biased data
		// cannot shift the slicing midpoint or four-level thresholds.
		g_enhancedAudioSlicer.Observe(normalizedSample,
			enhancedRtlPaging ? (!bFlexActive && !pocbit) : (!bFlexActive || level != 4));
		const float centeredFloat = enhancedRtlPaging
			? g_enhancedAudioSlicer.CenteredSample(normalizedSample)
			: normalizedSample;
		const float prevCenteredFloat = g_enhancedAudioSlicer.previousCentered();
		const bool hadPrevCentered = atb_ctr > 0 || prevCenteredFloat != 0.0f;
		(void)hadPrevCentered;
		const int preambleVal = enhancedRtlPaging
			? static_cast<int>(centeredFloat * 128.0f + (centeredFloat >= 0.0f ? 0.5f : -0.5f))
			: val;

		// ****** Need to find preamble!.  ***************

		nSamples++;

		// check for preamble every 0/1 or 1/0 crossing.
		if ((preambleVal < (-pre_threshold)) && (sync_bit == high_audio))
		{
			sync_bit = low_audio;
			crossing=1;
		}
		else if ((preambleVal > pre_threshold) && (sync_bit == low_audio))
		{
			sync_bit = high_audio;
			crossing=1;
		}

		if (crossing && !pocbit && !bFlexActive)	// Look for POCSAG preamble (never preempt active FLEX frame)
		{
			crossing=0;

			if (!flex_timer)
			{
				if (atb_sig_cnt < 3)		// Update signal indicator.
				{
					UpdateSigInd(0);		// Move signal indicator left 1
					atb_sig_cnt++;
				}
			}

			if (Profile.decodepocsag)
			{
				// Check for 512 Preamble.
				if ((nSamples > 64) && (nSamples < 108)) preamble_count[INDEX512]++;
				else									 preamble_count[INDEX512]=0;

				if (preamble_count[INDEX512] > 50)
				{
					preamble_count[INDEX512]=0;

					if (Profile.pocsag_512)
					{
						BaudRate = 512;							// used by audio_to_bits
						display_showmo(MODE_POCSAG+MODE_P512);
						pocsag_baud_rate = STAT_POCSAG512;	//used by POCSAG routines
						nSamples = 0;
						pocbit=1300;
						config_index=INDEX512;
						clkt_hi = COURSE_CLKT_HI;
						clkt_lo = COURSE_CLKT_LO;
						g_enhancedAudioSlicer.UpdatePreviousCentered(centeredFloat, atb_ctr);
						continue;
					}
				}
        
				// Check for 1200 Preamble.
				if ((nSamples > 28) && (nSamples < 44)) preamble_count[INDEX1200]++;
				else									preamble_count[INDEX1200]=0;

				if (preamble_count[INDEX1200] > 50)	// Found  1200 POCSAG?
				{
					preamble_count[INDEX1200]=0;
					if (Profile.pocsag_1200)
					{
						BaudRate = 1200;
						display_showmo(MODE_POCSAG+MODE_P1200);
						pocsag_baud_rate = STAT_POCSAG1200;
						nSamples = 0;
						pocbit=1250;
						config_index=INDEX1200;
						g_enhancedAudioSlicer.UpdatePreviousCentered(centeredFloat, atb_ctr);
						continue;
					}
				}

				// Check for 2400 Preamble.
				if ((nSamples > 14) && (nSamples < 22)) preamble_count[INDEX2400]++;
				else									preamble_count[INDEX2400]=0;

				if (preamble_count[INDEX2400] > 50)	// Found  2400 POCSAG?
				{
					preamble_count[INDEX2400]=0;
					if (Profile.pocsag_2400)
					{
						BaudRate = 2400;
						display_showmo(MODE_POCSAG+MODE_P2400);
						pocsag_baud_rate = STAT_POCSAG2400;
						nSamples = 0;
						pocbit=1250;
						config_index=INDEX2400;
						g_enhancedAudioSlicer.UpdatePreviousCentered(centeredFloat, atb_ctr);
						continue;
					}
				}                
			}
			nSamples=0;
		}

		/***endof preamble search****/

		/*** Process data bits *****/

		atb_value = enhancedRtlPaging ? preambleVal : val;

		if (pocbit || flex_timer)
		{
			bMode_IDLE = false;

			if (atb_sig_cnt < 3)			// Update signal indicator.
			{
				UpdateSigInd(1);	// Move signal indicator right 1
				atb_sig_cnt++;
			}
		}
		else bMode_IDLE = true;

		atb_len++; // Keep count of number of 1/0 samples.

		// Update the true 0.0 crossing tracker before hysteresis edge resync so
		// InterpolateZeroCrossing sees the exact zero crossing even when hysteresis
		// triggers on the same sample or several samples later.
		g_enhancedAudioSlicer.UpdatePreviousCentered(centeredFloat, atb_ctr);

		// Resync on 0/1 and 1/0 crossings.
		if (enhancedRtlPaging)
		{
			const float configuredHyst = static_cast<float>(atb_threshold[config_index]) / 128.0f;
			const float adaptiveHyst = (std::min)(configuredHyst,
				(std::max)(0.012f, g_enhancedAudioSlicer.state().envelope * 0.22f));
			const bool fallingEdge = (centeredFloat < -adaptiveHyst) && (atb_bit == high_audio);
			const bool risingEdge = !fallingEdge && (centeredFloat > adaptiveHyst) && (atb_bit == low_audio);
			if (fallingEdge || risingEdge)
			{
				atb_bit = fallingEdge ? low_audio : high_audio;
				const double crossingPos = g_enhancedAudioSlicer.InterpolateZeroCrossing(
					prevCenteredFloat, centeredFloat, atb_ctr);
				const bool lockedFrame = (bFlexActive && !pocbit) || (pocbit > 0 && WatchCtr != -1);
				const double effectiveStep = lockedFrame
					? g_enhancedAudioSlicer.AdjustedSymbolPeriod(static_cast<double>(WatchStep))
					: static_cast<double>(WatchStep);
				const bool validAcquisitionEdge = !lockedFrame &&
					(atb_len < WatchStep * 2) && ((atb_len / WatchStep) > clkt_lo) &&
					((atb_len / WatchStep) < clkt_hi) && (risingEdge || BaudRate < 3200);
				const bool twoLevelClock = pocbit > 0 || level != 4;
				const double minLockedRun = twoLevelClock ? 0.45 : 0.24;
				const bool validLockedEdge = lockedFrame &&
					(atb_len >= effectiveStep * minLockedRun) && (atb_len <= effectiveStep * 8.5);
				if (validAcquisitionEdge || validLockedEdge)
				{
					WatchCtr = g_enhancedAudioSlicer.ResyncLockedClock(
						crossingPos + (effectiveStep * 0.5) + atb_sample_offset[config_index],
						WatchCtr, static_cast<double>(WatchStep), lockedFrame,
						twoLevelClock);
				}
				atb_len = 0;
			}
		}
		else if ((atb_value < (atb_center[config_index] + (-atb_threshold[config_index]))) && (atb_bit == high_audio))
		{
			atb_bit = low_audio;
			if (BaudRate < 3200)
			{
				if ((atb_len < WatchStep * 2) && ((atb_len / WatchStep) > clkt_lo) && ((atb_len / WatchStep) < clkt_hi))
				{
					// center of bit == 1/2 data bit.
					WatchCtr = pdw::signal::ResyncSymbolClock(
						atb_ctr + (WatchStep / 2) + atb_sample_offset[config_index],
						WatchCtr, WatchStep, false);
				}
			}             
			atb_len=0;
		}
		else if ((atb_value > (atb_center[config_index] + atb_threshold[config_index])) && (atb_bit == low_audio))
		{
			atb_bit = high_audio;

			if ((atb_len < WatchStep * 2) && ((atb_len / WatchStep) > clkt_lo) && ((atb_len / WatchStep) < clkt_hi))
			{
				// center of bit == 1/2 data bit.
				WatchCtr = pdw::signal::ResyncSymbolClock(
					atb_ctr + (WatchStep / 2) + atb_sample_offset[config_index],
					WatchCtr, WatchStep, false);
			}
			atb_len=0;
		}

		// If found 1600/3200 crossover point, increment counter to skip unreadable data.
		// This unreadble data consists of around 80 bits of (3200 baud) two/four level data.

		if (cross_over)
		{                
			if (skipped_sc < 39) frame_flex(3);		// If skipping unreadable data, still need to keep flex routines happy!
			// The crossover is raised at the centre of the first Sync-2
			// 1600-sps interval. Wait the remaining 39.5 intervals of its
			// 25 ms duration, then sample half a 3200-sps symbol into data.
			// The old 1080-sample delay could consume one Sync-2 symbol as
			// payload, swapping A/C and B/D despite mostly clean BCH words.
			const int crossoverSamples = static_cast<int>(ActiveAudioSampleRate() * 79u / 3200u);
			if (skipped_sc < crossoverSamples)
			{
				skipped_sc++;
				continue;
			}
			else
			{
				cross_over = 0;
				const double crossoverStep = enhancedRtlPaging
					? g_enhancedAudioSlicer.AdjustedSymbolPeriod(static_cast<double>(WatchStep))
					: static_cast<double>(WatchStep);
				WatchCtr = atb_ctr + (crossoverStep / 2.0);
				WatchCtr += atb_sample_offset[config_index];
				atb_bit = low_audio;
			}
		}

		// Get sample value and process it if on WatchStep
		if (WatchCtr - atb_ctr < 1 && WatchCtr != -1)
		{
			const char sampledBit = (enhancedRtlPaging &&
				g_enhancedAudioSlicer.state().confidence >= 0.15f)
				? ((centeredFloat >= 0.0f) ? high_audio : low_audio)
				: atb_bit;
			const bool softReliabilityEligible = enhancedRtlPaging &&
				(pocbit > 0 || level == 2) &&
				g_enhancedAudioSlicer.state().confidence >= 0.25f;
			pdw::signal::SetCurrentPagingSymbolReliability(softReliabilityEligible
				? g_enhancedAudioSlicer.QuantizeSymbolReliability(centeredFloat)
				: 0u);

			// Decode POCSAG?
			if (pocbit)
			{
				pocsag.frame(sampledBit);
				pocbit--;

				if (pocbit == 0)	// If pocbit==0, end of pocsag signal.
				{
					display_showmo(MODE_IDLE);
					pocsag.frame(-1);
					BaudRate = 1600;        // Allow flex sync-ups again.
					config_index=INDEX1600;
				}
			}
			else	// Decode FLEX
			{
				if (Profile.decodeflex)
				{
					if (level == 4 && g_enhancedAudioSlicer.state().confidence >= 0.2f)
					{
						unsigned char legacySymbol = sampledBit ? 0 : 3;
						unsigned char enhancedSymbol = g_enhancedAudioSlicer.CurrentFourLevelSymbol();
						if (Profile.invert) enhancedSymbol ^= 0x03;
						const unsigned char symbol = pdw::signal::HybridFourLevelSymbol(
							legacySymbol, enhancedSymbol);
						frame_flex(static_cast<char>(symbol));
					}
					else
					{
						frame_flex(sampledBit ? 0 : 3);
					}
				}
				exc = 0.0;  // Not used by soundcard input-keep as 0.0 see - flex.cpp.
			}

#ifdef AU_PF_BIT_TEST
			if (sampledBit) misc_debug_msg("1");
			else		 misc_debug_msg("0");
#endif

			if (enhancedRtlPaging && (bFlexActive || pocbit))
			{
				WatchCtr += g_enhancedAudioSlicer.AdjustedSymbolPeriod(
					static_cast<double>(WatchStep));
			}
			else
			{
				if (enhancedRtlPaging) g_enhancedAudioSlicer.ResetClockTrim();
				WatchCtr += WatchStep;
			}
		}
	} // endof main "for" loop.
	if (WatchCtr != -1) WatchCtr -= static_cast<double>(LenAudioBuffer);
	g_enhancedAudioSlicer.ShiftSampleOrigin(static_cast<double>(LenAudioBuffer));
}

/* MOBITEX To Bits
 *
 * This routine does the following:
 *
 *   1.Takes the digitized audio captured by the Wave API and converts it to data bits.
 *   2.Calls the required routine to decode the data bits.
 */
void MOBITEX_To_Bits(char *lpAudioBuffer, long LenAudioBuffer)
{
	atb_sig_cnt = 0;

	// Loop through audio buffer turning audio samples into bits.
	for (atb_ctr = 0; atb_ctr < LenAudioBuffer; atb_ctr++)
	{
     // If this is the first time being called or if the baudrate rate has changed
     // since the last time we were called recalculate WatchStep.
		if (BaudRate != last_baud_rate) 
		{
			// WatchStep is how often to check for bit in buffer
			WatchStep = (long double) ActiveAudioSampleRate() / (long double) BaudRate;
			WatchCtr = -1;
			last_baud_rate = BaudRate;
		}

		// Get a sample and correct it.
		val = pdw::signal::LegacyPcm8Value(
			static_cast<unsigned char>(lpAudioBuffer[atb_ctr]));

		/*** Process data bits *****/

		if (!mb.timer && ((val > 2) || (val < -2)))
		{
			if (atb_sig_cnt < 3)			// Update signal indicator.
			{
				UpdateSigInd(0);	// Move signal indicator left 1
				atb_sig_cnt++;
			}
		}
		else if (atb_sig_cnt < 3)		// Update signal indicator.
		{
			UpdateSigInd(1);		// Move signal indicator right 1
			atb_sig_cnt++;
		}
		atb_value = val;
		atb_len++; // Keep count of number of 1/0 samples.

		// Resync on 0/1 and 1/0 crossings.
		// Only resync if last sample count was equal to a single 1/0 bit.
		if ((atb_value < -1) && (atb_bit == high_audio))
		{
			atb_bit = low_audio;

			if (((atb_len < WatchStep * 2) &&
				((atb_len / WatchStep) > clkt_lo) &&
				((atb_len / WatchStep) < clkt_hi)))
			{
				WatchCtr = atb_ctr + (WatchStep / 2);		// center of bit == 1/2 data bit.
			}
			atb_len=0;
		}
		else if ((atb_value > -1) && (atb_bit == low_audio))
		{
			atb_bit = high_audio;

			if (((atb_len < WatchStep * 2) &&
				((atb_len / WatchStep) > clkt_lo) &&
				((atb_len / WatchStep) < clkt_hi)))
			{
				WatchCtr = atb_ctr + (WatchStep / 2);
			}
			atb_len=0;
		}
      
		// Get sample value and process it if on WatchStep
		if (WatchCtr - atb_ctr < 1 && WatchCtr != -1)
		{
			mb.frame_sync(atb_bit);

			WatchCtr += WatchStep;
		}
	} // endof main "for" loop.
	if (WatchCtr != -1) WatchCtr = WatchCtr - (double)LenAudioBuffer;
	g_enhancedAudioSlicer.ShiftSampleOrigin(static_cast<double>(LenAudioBuffer));
}


/* ACARS to bits
 *
 * This routine does the following:
 *
 *   1.Takes the digitized audio captured by the Wave API and converts it to data bits.
 *   2.Call the required routine to decode the data bits.
 */
void ACARS_To_Bits(char *lpAudioBuffer, long LenAudioBuffer)
{ 
	atb_sig_cnt = 0;

	// Loop through audio buffer turning audio samples into bits.
	for (atb_ctr = 0; atb_ctr < LenAudioBuffer; atb_ctr++)
	{
		// Get a sample and correct it.
		val = pdw::signal::LegacyPcm8Value(
			static_cast<unsigned char>(lpAudioBuffer[atb_ctr]));

		if ((!acars.ac_alive) && ((val > 2) || (val < -2)))
		{
			if (atb_sig_cnt < 3)			// Update signal indicator.
			{
				UpdateSigInd(0);	// Move signal indicator left 1
				atb_sig_cnt++;
			}
		}
		else if (acars.ac_alive)
		{
			if (atb_sig_cnt < 3)			// Update signal indicator.
			{
				UpdateSigInd(1);	// Move signal indicator right 1
				atb_sig_cnt++;
			}
			bMode_IDLE=false;
		}
		atb_value = val;
		atb_len++;			// Keep count of number of 1/0 samples.

      
		// Process bit on 1/0 or 0/1 crossing
		if ((atb_value < 0) && (atb_bit == high_audio))
		{    
			atb_bit = low_audio;

			if (atb_len < 12) continue;   // Check if on full or half wave. Skip if on half wave.

			process_acars_bit=1;				// get bit
			atb_len=0;
		}
		else if ((atb_value > 0) && (atb_bit == low_audio))
		{
			atb_bit = high_audio;

			if (atb_len < 12) continue;	// Check if on full or half wave. Skip if on half wave.              

			process_acars_bit=1; // get bit
			atb_len=0;
		}

		// If here we have a bit to process

		if (process_acars_bit)
		{
			process_acars_bit=0;

#ifdef AU_ACARS_BIT_TEST
			if (atb_bit) misc_debug_msg("1");	// Show raw bits.
			else		 misc_debug_msg("0");
#endif

			acars.frame(atb_bit);  // Decode acars packets.
		}
	} // endof main "for" loop.
}

void ERMES_To_Bits(char *lpAudioBuffer, long LenAudioBuffer)
{
	atb_sig_cnt = 0;

	for (atb_ctr = 0; atb_ctr < LenAudioBuffer; atb_ctr++)
	{
		if (BaudRate != last_baud_rate)
		{
			WatchStep = (long double) ActiveAudioSampleRate() / (long double) BaudRate;
			WatchCtr = -1;
			last_baud_rate = BaudRate;
		}

		val = pdw::signal::LegacyPcm8Value(
			static_cast<unsigned char>(lpAudioBuffer[atb_ctr]));
		const float normalizedSample = static_cast<float>(val) / 128.0f;
		g_enhancedAudioSlicer.Observe(normalizedSample, em.timer == 0);
		const float centeredFloat = g_enhancedAudioSlicer.CenteredSample(normalizedSample);
		const float prevCenteredFloat = g_enhancedAudioSlicer.previousCentered();

		if ((!em.timer) && ((val > 2) || (val < -2)))
		{
			if (atb_sig_cnt < 3)
			{
				UpdateSigInd(0);
				atb_sig_cnt++;
			}
		}
		else if (atb_sig_cnt < 3)
		{
			UpdateSigInd(1);
			atb_sig_cnt++;
		}
		atb_value = val;
		atb_len++;

		g_enhancedAudioSlicer.UpdatePreviousCentered(centeredFloat, atb_ctr);

		const float adaptiveHyst = (std::max)(0.015f, g_enhancedAudioSlicer.state().envelope * 0.20f);
		const bool fallingEdge = (centeredFloat < -adaptiveHyst) && (atb_bit == high_audio);
		const bool risingEdge = !fallingEdge && (centeredFloat > adaptiveHyst) && (atb_bit == low_audio);
		if (fallingEdge || risingEdge)
		{
			atb_bit = fallingEdge ? low_audio : high_audio;
			const double crossingPos = g_enhancedAudioSlicer.InterpolateZeroCrossing(
				prevCenteredFloat, centeredFloat, atb_ctr);
			const bool lockedBatch = em.timer != 0 && WatchCtr != -1;
			const double effectiveStep = lockedBatch ?
				g_enhancedAudioSlicer.AdjustedSymbolPeriod(static_cast<double>(WatchStep)) :
				static_cast<double>(WatchStep);
			const bool validEdge = lockedBatch ?
				(atb_len >= effectiveStep * 0.24 && atb_len <= effectiveStep * 8.5) :
				(atb_len < WatchStep * 2 && (atb_len / WatchStep) > clkt_lo && (atb_len / WatchStep) < clkt_hi);
			if (validEdge)
			{
				WatchCtr = g_enhancedAudioSlicer.ResyncLockedClock(
					crossingPos + (effectiveStep * 0.5),
					WatchCtr, static_cast<double>(WatchStep), lockedBatch, false);
			}
			atb_len = 0;
		}

		if (WatchCtr - atb_ctr < 1 && WatchCtr != -1)
		{
			int gin = atb_bit ? 3 : 0;
			if (g_enhancedAudioSlicer.state().confidence >= 0.2f)
			{
				const unsigned char enhancedSymbol = g_enhancedAudioSlicer.CurrentFourLevelSymbol();
				// CurrentFourLevelSymbol maps +outer..+inner..-inner..-outer to 0..1..2..3;
				// ERMES frame() expects 0..1..2..3 from lowest (-3.125 kHz) to highest (+3.125 kHz).
				gin = static_cast<int>(3u - enhancedSymbol);
				if (Profile.invert) gin ^= 0x03;
			}
			em.frame(gin);
			WatchCtr += (em.timer != 0) ?
				g_enhancedAudioSlicer.AdjustedSymbolPeriod(static_cast<double>(WatchStep)) :
				static_cast<double>(WatchStep);
		}
	}
	if (WatchCtr != -1) WatchCtr = WatchCtr - (double)LenAudioBuffer;
	g_enhancedAudioSlicer.ShiftSampleOrigin(static_cast<double>(LenAudioBuffer));
}

// Sets the correct audio input configuration based on users selection from Interface dialog.
void SetAudioConfig(int sac_type)
{
	atb_center[INDEX512]  = 0;
	atb_center[INDEX1200] = 0;
	atb_center[INDEX1600] = 0;
	atb_center[INDEX2400] = 0;
	atb_center[INDEX3200] = 0;

	atb_sample_offset[INDEX512]  = 0;
	atb_sample_offset[INDEX1200] = 0;
	atb_sample_offset[INDEX1600] = 0;
	atb_sample_offset[INDEX2400] = 0;
	atb_sample_offset[INDEX3200] = 0;

	switch(sac_type)
	{
		case 0:       // Custom (3200 set to same as 2400)
		atb_threshold[INDEX512]  = au_threshold[Profile.audioThreshold[INDEX512]];
		atb_threshold[INDEX1200] = au_threshold[Profile.audioThreshold[INDEX1200]];
		atb_threshold[INDEX1600] = au_threshold[Profile.audioThreshold[INDEX1600]];
		atb_threshold[INDEX2400] = au_threshold[Profile.audioThreshold[INDEX2400]];
		atb_threshold[INDEX3200] = au_threshold[Profile.audioThreshold[INDEX2400]];

		atb_sample_offset[INDEX512]  = au_offset_center[Profile.audioResync[INDEX512]];
		atb_sample_offset[INDEX1200] = au_offset_center[Profile.audioResync[INDEX1200]];
		atb_sample_offset[INDEX1600] = au_offset_center[Profile.audioResync[INDEX1600]];
		atb_sample_offset[INDEX2400] = au_offset_center[Profile.audioResync[INDEX2400]];
		atb_sample_offset[INDEX3200] = au_offset_center[Profile.audioResync[INDEX2400]];

		atb_center[INDEX512]  = au_offset_center[Profile.audioCentering[INDEX512]];
		atb_center[INDEX1200] = au_offset_center[Profile.audioCentering[INDEX1200]];
		atb_center[INDEX1600] = au_offset_center[Profile.audioCentering[INDEX1600]];
		atb_center[INDEX2400] = au_offset_center[Profile.audioCentering[INDEX2400]];
		atb_center[INDEX3200] = au_offset_center[Profile.audioCentering[INDEX2400]];

		pre_threshold = 7;
		break;

		case 1:       // Discriminator 1
		atb_threshold[INDEX512]  = 16;
		atb_threshold[INDEX1200] = 16;
		atb_threshold[INDEX1600] = 16;
		atb_threshold[INDEX2400] = 16;
		atb_threshold[INDEX3200] = 6;

		pre_threshold = 11;
		break;

		case 2:       // Discriminator 2
		atb_threshold[INDEX512]  = 6;
		atb_threshold[INDEX1200] = 6;
		atb_threshold[INDEX1600] = 6;
		atb_threshold[INDEX2400] = 6;
		atb_threshold[INDEX3200] = 5;

		pre_threshold = 6;
		break;

		case 3:       // Discriminator 3
		atb_threshold[INDEX512]  = 44;
		atb_threshold[INDEX1200] = 44;
		atb_threshold[INDEX1600] = 44;
		atb_threshold[INDEX2400] = 44;
		atb_threshold[INDEX3200] = 22;

		pre_threshold = 15;
		break;

		case 4:       // Discriminator 4
		atb_threshold[INDEX512]  = 2;
		atb_threshold[INDEX1200] = 2;
		atb_threshold[INDEX1600] = 2;
		atb_threshold[INDEX2400] = 2;
		atb_threshold[INDEX3200] = 2;

		pre_threshold = 4;
		break;

		case 5:       // Earphone 1
		atb_threshold[INDEX512]  = 7;
		atb_threshold[INDEX1200] = 7;
		atb_threshold[INDEX1600] = 7;
		atb_threshold[INDEX2400] = 7;
		atb_threshold[INDEX3200] = 4;

		pre_threshold = 7;
		break;

		case 6:       // Earphone 2
		atb_threshold[INDEX512]  = 9;
		atb_threshold[INDEX1200] = 9;
		atb_threshold[INDEX1600] = 9;
		atb_threshold[INDEX2400] = 9;
		atb_threshold[INDEX3200] = 5;

		pre_threshold = 8;
		break;

		case 7:       // Earphone 3
		atb_threshold[INDEX512]  = 14;
		atb_threshold[INDEX1200] = 14;
		atb_threshold[INDEX1600] = 14;
		atb_threshold[INDEX2400] = 14;
		atb_threshold[INDEX3200] = 7;

		pre_threshold = 9;
		break;

		case 8:       // Speaker out 1
		atb_threshold[INDEX512]  = 14;
		atb_threshold[INDEX1200] = 14;
		atb_threshold[INDEX1600] = 14;
		atb_threshold[INDEX2400] = 14;
		atb_threshold[INDEX3200] = 7;

		pre_threshold = 10;
		break;

		case 9:       // Speaker out 2
		atb_threshold[INDEX512]  = 9;
		atb_threshold[INDEX1200] = 9;
		atb_threshold[INDEX1600] = 9;
		atb_threshold[INDEX2400] = 9;
		atb_threshold[INDEX3200] = 5;

		pre_threshold = 8;
		break;

		case 10:       // Speaker out 3
		atb_threshold[INDEX512]  = 34;
		atb_threshold[INDEX1200] = 34;
		atb_threshold[INDEX1600] = 34;
		atb_threshold[INDEX2400] = 34;
		atb_threshold[INDEX3200] = 14;

		pre_threshold = 14;
		break;

		case 11:       // Tape/Rec out 1
		atb_threshold[INDEX512]  = 7;
		atb_threshold[INDEX1200] = 7;
		atb_threshold[INDEX1600] = 7;
		atb_threshold[INDEX2400] = 7;
		atb_threshold[INDEX3200] = 3;

		pre_threshold = 7;
		break;

		case 12:       // Tape/Rec out 2
		atb_threshold[INDEX512]  = 5;
		atb_threshold[INDEX1200] = 5;
		atb_threshold[INDEX1600] = 5;
		atb_threshold[INDEX2400] = 5;
		atb_threshold[INDEX3200] = 3;

		pre_threshold = 6;
		break;

		case 13:       // Tape/Rec out 3
		atb_threshold[INDEX512]  = 15;
		atb_threshold[INDEX1200] = 15;
		atb_threshold[INDEX1600] = 15;
		atb_threshold[INDEX2400] = 15;
		atb_threshold[INDEX3200] = 7;

		pre_threshold = 10;
		break;

		default:
		atb_threshold[INDEX512]  = 8;
		atb_threshold[INDEX1200] = 8;
		atb_threshold[INDEX1600] = 8;
		atb_threshold[INDEX2400] = 8;
		atb_threshold[INDEX3200] = 4;

		pre_threshold = 8;
		break;
	}
}

namespace
{
	class SignalSourceTestSink : public pdw::signal::AudioSampleSink
	{
	public:
		void OnAudioSamples(const float*, std::size_t, std::uint32_t, bool) {}
	};

	struct ReceiverDialogState
	{
		std::vector<pdw::signal::ReceiverPackage> packages;
		pdw::signal::RadioProcessingSettings processing;
		ReceiverDialogState() : processing(Profile.rtlProcessing) {}
	};

	bool GetIntegerControl(HWND dialog, int control, long minimum, long maximum,
		long& value, const char* label);

	ReceiverDialogState* GetReceiverDialogState(HWND dialog)
	{
		return reinterpret_cast<ReceiverDialogState*>(GetWindowLongPtr(dialog, GWLP_USERDATA));
	}

	const pdw::signal::ReceiverPackage* GetSelectedReceiverPackage(HWND dialog)
	{
		ReceiverDialogState* state = GetReceiverDialogState(dialog);
		if (!state) return NULL;
		const LRESULT selection = SendDlgItemMessage(dialog, IDC_RTL_RECEIVER_PACKAGE,
			CB_GETCURSEL, 0, 0);
		if (selection == CB_ERR) return NULL;
		const LRESULT packageIndex = SendDlgItemMessage(dialog, IDC_RTL_RECEIVER_PACKAGE,
			CB_GETITEMDATA, static_cast<WPARAM>(selection), 0);
		if (packageIndex == CB_ERR || packageIndex < 0 ||
			static_cast<std::size_t>(packageIndex) >= state->packages.size()) return NULL;
		return &state->packages[static_cast<std::size_t>(packageIndex)];
	}

	void RefreshReceiverDevices(HWND dialog)
	{
		const pdw::signal::ReceiverPackage* package = GetSelectedReceiverPackage(dialog);
		SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_RESETCONTENT, 0, 0);
		std::string status;
		std::vector<pdw::signal::RtlSdrDeviceInfo> devices;
		if (package && package->compatible)
			devices = pdw::signal::EnumerateRtlSdrDevices(package->libraryPath, status);
		for (std::size_t index = 0; index < devices.size(); ++index)
		{
			char label[384];
			const std::string deviceName = !devices[index].product.empty() ?
				devices[index].product : devices[index].name;
			snprintf(label, sizeof(label), "%u - %s", devices[index].index,
				deviceName.empty() ? "RTL-SDR receiver" : deviceName.c_str());
			const LRESULT item = SendDlgItemMessage(dialog, IDC_RTL_DEVICE,
				CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
			if (item != CB_ERR && item != CB_ERRSPACE)
			{
				SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_SETITEMDATA,
					static_cast<WPARAM>(item), devices[index].index);
				if (devices[index].index == static_cast<unsigned int>(Profile.rtlDeviceIndex))
					SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_SETCURSEL,
						static_cast<WPARAM>(item), 0);
			}
		}
		if (SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_GETCURSEL, 0, 0) == CB_ERR)
			SetDlgItemInt(dialog, IDC_RTL_DEVICE, Profile.rtlDeviceIndex, FALSE);
		if (package)
		{
			if (!package->compatible) status = package->status;
			else if (devices.empty()) status = "Receiver package is ready. Connect a compatible USB receiver and install WinUSB if needed.";
			else
			{
				char ready[160];
				snprintf(ready, sizeof(ready), "%u compatible USB receiver%s found.",
					static_cast<unsigned int>(devices.size()), devices.size() == 1 ? "" : "s");
				status = ready;
			}
			SetDlgItemText(dialog, IDC_RTL_STATUS, status.c_str());
		}
	}

	void RefreshReceiverPackages(HWND dialog, const char* preferredId)
	{
		ReceiverDialogState* state = GetReceiverDialogState(dialog);
		if (!state) return;
		state->packages = pdw::signal::EnumerateRtlReceiverPackages();
		SendDlgItemMessage(dialog, IDC_RTL_RECEIVER_PACKAGE, CB_RESETCONTENT, 0, 0);
		int selected = -1;
		for (std::size_t index = 0; index < state->packages.size(); ++index)
		{
			std::string label = state->packages[index].displayName;
			if (!state->packages[index].compatible) label += " (unavailable)";
			const LRESULT item = SendDlgItemMessage(dialog, IDC_RTL_RECEIVER_PACKAGE,
				CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
			if (item == CB_ERR || item == CB_ERRSPACE) continue;
			SendDlgItemMessage(dialog, IDC_RTL_RECEIVER_PACKAGE, CB_SETITEMDATA,
				static_cast<WPARAM>(item), static_cast<LPARAM>(index));
			if (preferredId && state->packages[index].id == preferredId) selected = static_cast<int>(item);
		}
		if (selected < 0 && !state->packages.empty()) selected = 0;
		if (selected >= 0) SendDlgItemMessage(dialog, IDC_RTL_RECEIVER_PACKAGE,
			CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
		RefreshReceiverDevices(dialog);
	}

	bool GetDeviceControl(HWND dialog, int& deviceIndex)
	{
		const LRESULT selection = SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_GETCURSEL, 0, 0);
		if (selection != CB_ERR)
		{
			const LRESULT data = SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_GETITEMDATA,
				static_cast<WPARAM>(selection), 0);
			if (data != CB_ERR && data >= 0 && data <= 255)
			{
				deviceIndex = static_cast<int>(data);
				return true;
			}
		}
		long parsed = 0;
		if (!GetIntegerControl(dialog, IDC_RTL_DEVICE, 0, 255, parsed, "USB device index")) return false;
		deviceIndex = static_cast<int>(parsed);
		return true;
	}

	void SetUnsignedControl(HWND dialog, int control, unsigned int value)
	{
		char text[32];
		snprintf(text, sizeof(text), "%u", value);
		SetDlgItemText(dialog, control, text);
	}

	bool GetIntegerControl(HWND dialog, int control, long minimum, long maximum,
		long& value, const char* label)
	{
		char text[64];
		GetDlgItemText(dialog, control, text, sizeof(text));
		char* end = NULL;
		value = strtol(text, &end, 10);
		if (!text[0] || !end || *end || value < minimum || value > maximum)
		{
			char message[160];
			snprintf(message, sizeof(message), "%s must be between %ld and %ld.", label, minimum, maximum);
			MessageBox(dialog, message, "PDW Signal Source", MB_ICONERROR);
			SetFocus(GetDlgItem(dialog, control));
			return false;
		}
		return true;
	}

	struct RadioProcessingDialogState
	{
		pdw::signal::RadioProcessingSettings settings;
		std::uint32_t audioRate;
	};
	bool IsRadioCheckbox(int control)
	{
		switch (control)
		{
			case IDC_RADIO_SQUELCHENABLED:
			case IDC_RADIO_SPEECHENABLED:
			case IDC_RADIO_NOISEREDUCTIONENABLED:
			case IDC_RADIO_DCBLOCKENABLED:
			case IDC_RADIO_AUDIOGAINENABLED:
			case IDC_RADIO_AGCENABLED:
			case IDC_RADIO_LIMITERENABLED:
				return true;
			default: return false;
		}
	}
	void EnableRadioProcessingControls(HWND dialog)
	{
		const int mode = static_cast<int>(SendDlgItemMessage(dialog, IDC_RADIO_DEMODULATION, CB_GETCURSEL, 0, 0));
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_WFMCUTOFFHZ), mode == pdw::signal::RADIO_WFM);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_AMCUTOFFHZ), mode == pdw::signal::RADIO_AM);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_SQUELCHTHRESHOLDDBFS), IsDlgButtonChecked(dialog, IDC_RADIO_SQUELCHENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_SQUELCHHYSTERESISDB), IsDlgButtonChecked(dialog, IDC_RADIO_SQUELCHENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_SQUELCHHANGMS), IsDlgButtonChecked(dialog, IDC_RADIO_SQUELCHENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_SPEECHHIGHPASSHZ), IsDlgButtonChecked(dialog, IDC_RADIO_SPEECHENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_SPEECHLOWPASSHZ), IsDlgButtonChecked(dialog, IDC_RADIO_SPEECHENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_NOISETHRESHOLDDBFS), IsDlgButtonChecked(dialog, IDC_RADIO_NOISEREDUCTIONENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_NOISEREDUCTIONDB), IsDlgButtonChecked(dialog, IDC_RADIO_NOISEREDUCTIONENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_NOISEATTACKMS), IsDlgButtonChecked(dialog, IDC_RADIO_NOISEREDUCTIONENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_NOISERELEASEMS), IsDlgButtonChecked(dialog, IDC_RADIO_NOISEREDUCTIONENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_AUDIOGAINDB), IsDlgButtonChecked(dialog, IDC_RADIO_AUDIOGAINENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_AGCTARGETDBFS), IsDlgButtonChecked(dialog, IDC_RADIO_AGCENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_AGCMAXGAINDB), IsDlgButtonChecked(dialog, IDC_RADIO_AGCENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_AGCATTACKMS), IsDlgButtonChecked(dialog, IDC_RADIO_AGCENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_AGCRELEASEMS), IsDlgButtonChecked(dialog, IDC_RADIO_AGCENABLED) == BST_CHECKED);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_LIMITERCEILINGDBFS), IsDlgButtonChecked(dialog, IDC_RADIO_LIMITERENABLED) == BST_CHECKED);
	}
	void PopulateRadioProcessingControls(HWND dialog, const pdw::signal::RadioProcessingSettings& settings)
	{
		std::size_t count = 0;
		const pdw::signal::RadioSetting* fields = pdw::signal::RadioSettings(count);
		for (std::size_t index = 0; index < count; ++index)
		{
			const int control = IDC_RADIO_DEMODULATION + static_cast<int>(index);
			const int value = settings.*(fields[index].member);
			if (IsRadioCheckbox(control)) CheckDlgButton(dialog, control, value ? BST_CHECKED : BST_UNCHECKED);
			else if (control == IDC_RADIO_DEMODULATION || control == IDC_RADIO_DEEMPHASIS)
				SendDlgItemMessage(dialog, control, CB_SETCURSEL, value, 0);
			else SetDlgItemInt(dialog, control, value, TRUE);
		}
		EnableRadioProcessingControls(dialog);
	}
	INT_PTR CALLBACK RadioProcessingDlgProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
	{
		RadioProcessingDialogState* state = reinterpret_cast<RadioProcessingDialogState*>(
			GetWindowLongPtr(dialog, GWLP_USERDATA));
		if (message == WM_INITDIALOG)
		{
			state = reinterpret_cast<RadioProcessingDialogState*>(lParam);
			SetWindowLongPtr(dialog, GWLP_USERDATA, lParam);
			for (int mode = 0; mode <= pdw::signal::RADIO_AM; ++mode)
				SendDlgItemMessage(dialog, IDC_RADIO_DEMODULATION, CB_ADDSTRING, 0,
					reinterpret_cast<LPARAM>(pdw::signal::RadioDemodulationName(mode)));
			const char* emphasis[] = { "Off", "50 microseconds", "75 microseconds" };
			for (const char* label : emphasis)
				SendDlgItemMessage(dialog, IDC_RADIO_DEEMPHASIS, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
			PopulateRadioProcessingControls(dialog, state->settings);
			CenterWindow(dialog);
			PdwThemeApplyToWindow(dialog);
			return TRUE;
		}
		if (message == WM_COMMAND && state)
		{
			const int control = LOWORD(wParam);
			if (control == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
			if (control == IDC_RADIO_DEFAULTS)
			{
				PopulateRadioProcessingControls(dialog, pdw::signal::DefaultRadioProcessingSettings());
				return TRUE;
			}
			if (control == IDOK)
			{
				auto draft = state->settings;
				std::size_t count = 0;
				const pdw::signal::RadioSetting* fields = pdw::signal::RadioSettings(count);
				for (std::size_t index = 0; index < count; ++index)
				{
					const int item = IDC_RADIO_DEMODULATION + static_cast<int>(index);
					long value = 0;
					if (IsRadioCheckbox(item)) value = IsDlgButtonChecked(dialog, item) == BST_CHECKED ? 1 : 0;
					else if (item == IDC_RADIO_DEMODULATION || item == IDC_RADIO_DEEMPHASIS)
						value = static_cast<long>(SendDlgItemMessage(dialog, item, CB_GETCURSEL, 0, 0));
					else if (!GetIntegerControl(dialog, item, fields[index].minimum, fields[index].maximum,
						value, fields[index].label)) return TRUE;
					draft.*(fields[index].member) = static_cast<int>(value);
				}
				std::string error;
				if (!pdw::signal::ValidateRadioProcessingSettings(draft, state->audioRate, error))
				{
					MessageBoxA(dialog, error.c_str(), "PDW Radio Processing", MB_ICONERROR);
					return TRUE;
				}
				state->settings = draft;
				EndDialog(dialog, IDOK);
				return TRUE;
			}
			if (IsRadioCheckbox(control) || control == IDC_RADIO_DEMODULATION)
				EnableRadioProcessingControls(dialog);
		}
		return FALSE;
	}
	void UpdateRadioProcessingSummary(HWND dialog)
	{
		const ReceiverDialogState* state = GetReceiverDialogState(dialog);
		if (!state) return;
		char summary[160];
		snprintf(summary, sizeof(summary), "%s | Squelch %s | Audio processing %s",
			pdw::signal::RadioDemodulationName(state->processing.demodulation),
			state->processing.squelchEnabled ? "ON" : "OFF",
			pdw::signal::RadioAudioProcessingEnabled(state->processing) ? "ON" : "OFF");
		SetDlgItemTextA(dialog, IDC_RADIO_SUMMARY, summary);
	}

	void UpdateManualGainPreview(HWND dialog)
	{
		const int source = static_cast<int>(
			SendDlgItemMessage(dialog, IDC_SIGNAL_SOURCE, CB_GETCURSEL, 0, 0));
		const bool rtlAny = (source == AUDIO_SOURCE_RTL_TCP || source == AUDIO_SOURCE_RTL_SDR);
		if (!rtlAny)
		{
			SetDlgItemTextA(dialog, IDC_RTL_GAIN_PREVIEW, "");
			return;
		}
		if (IsDlgButtonChecked(dialog, IDC_RTL_AUTOMATIC_GAIN))
		{
			SetDlgItemTextA(dialog, IDC_RTL_GAIN_PREVIEW, "Auto (AGC)");
			return;
		}
		char raw[32] = {};
		GetDlgItemTextA(dialog, IDC_RTL_GAIN, raw, sizeof(raw));
		char* end = NULL;
		const long tenths = strtol(raw, &end, 10);
		if (raw[0] == '\0' || end == raw || *end != '\0' || tenths < -1000 || tenths > 1000)
		{
			SetDlgItemTextA(dialog, IDC_RTL_GAIN_PREVIEW, "Range: -1000..1000");
			return;
		}
		char preview[48] = {};
		_snprintf_s(preview, sizeof(preview), _TRUNCATE, "= %+.1f dB",
			static_cast<double>(tenths) / 10.0);
		SetDlgItemTextA(dialog, IDC_RTL_GAIN_PREVIEW, preview);
	}

	void EnableRtlControls(HWND dialog, int source);

	void ApplyUsbSdrSelectionToDialog(HWND dialog, const PdwUsbSdrSelectionResult& selection)
	{
		if (!selection.accepted) return;
		SendDlgItemMessage(dialog, IDC_SIGNAL_SOURCE, CB_SETCURSEL,
			selection.recommendedAudioSource, 0);
		if (!selection.receiverPackageId.empty())
			RefreshReceiverPackages(dialog, selection.receiverPackageId.c_str());
		const LRESULT count = SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_GETCOUNT, 0, 0);
		bool matchedCombo = false;
		for (LRESULT idx = 0; idx < count; ++idx)
		{
			if (SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_GETITEMDATA,
				static_cast<WPARAM>(idx), 0) == selection.rtlDeviceIndex)
			{
				SendDlgItemMessage(dialog, IDC_RTL_DEVICE, CB_SETCURSEL,
					static_cast<WPARAM>(idx), 0);
				matchedCombo = true;
				break;
			}
		}
		if (!matchedCombo)
			SetDlgItemInt(dialog, IDC_RTL_DEVICE, static_cast<UINT>(selection.rtlDeviceIndex), FALSE);
		EnableRtlControls(dialog, selection.recommendedAudioSource);
		if (!selection.summary.empty())
			SetDlgItemTextA(dialog, IDC_RTL_STATUS, selection.summary.c_str());
		else
			SetDlgItemTextA(dialog, IDC_RTL_STATUS,
				"USB SDR selection loaded into draft. Click Test source or Apply / OK to activate.");
	}

	void EnableRtlControls(HWND dialog, int source)
	{
		const BOOL rtlTcp = source == AUDIO_SOURCE_RTL_TCP;
		const BOOL rtlAny = source == AUDIO_SOURCE_RTL_TCP || source == AUDIO_SOURCE_RTL_SDR;
		EnableWindow(GetDlgItem(dialog, IDC_RTL_HOST), rtlTcp);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_PORT), rtlTcp);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_RECEIVER_PACKAGE), source == AUDIO_SOURCE_RTL_SDR);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_RECEIVER_ADD), source == AUDIO_SOURCE_RTL_SDR);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_RECEIVER_FOLDER), TRUE);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_DEVICE), source == AUDIO_SOURCE_RTL_SDR);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_FREQUENCY), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_SAMPLE_RATE), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_AUDIO_RATE), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_AUTOMATIC_GAIN), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_GAIN), rtlAny && !IsDlgButtonChecked(dialog, IDC_RTL_AUTOMATIC_GAIN));
		EnableWindow(GetDlgItem(dialog, IDC_RTL_PPM), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_BANDWIDTH), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RTL_SIGNAL_CONDITIONER), rtlAny);
		EnableWindow(GetDlgItem(dialog, IDC_RADIO_PROCESSING), rtlAny);
		UpdateManualGainPreview(dialog);
	}

	bool ReadRtlDialog(HWND dialog, pdw::signal::RtlTcpConfig& config, int& deviceIndex)
	{
		char host[RTL_TCP_HOST_LEN+1];
		GetDlgItemText(dialog, IDC_RTL_HOST, host, sizeof(host));
		long port, frequency, iqRate, audioRate, gain, ppm, bandwidth;
		if (!GetIntegerControl(dialog, IDC_RTL_PORT, 1, 65535, port, "Port") ||
			!GetIntegerControl(dialog, IDC_RTL_FREQUENCY, 100000, 2000000000L, frequency, "Frequency (Hz)") ||
			!GetIntegerControl(dialog, IDC_RTL_SAMPLE_RATE, 240000, 3200000, iqRate, "IQ sample rate (Hz)") ||
			!GetIntegerControl(dialog, IDC_RTL_AUDIO_RATE, 8000, 192000, audioRate, "Audio sample rate (Hz)") ||
			!GetIntegerControl(dialog, IDC_RTL_GAIN, -1000, 1000, gain, "Manual gain (0.1 dB units, e.g. 280 = 28.0 dB)") ||
			!GetIntegerControl(dialog, IDC_RTL_PPM, -1000, 1000, ppm, "Frequency correction (ppm)") ||
			!GetIntegerControl(dialog, IDC_RTL_BANDWIDTH, 5000, 25000, bandwidth, "NFM bandwidth (Hz)") ||
			!GetDeviceControl(dialog, deviceIndex))
			return false;
		if (audioRate > iqRate)
		{
			MessageBox(dialog, "Audio sample rate cannot exceed the IQ sample rate.",
				"PDW Signal Source", MB_ICONERROR);
			return false;
		}
		if (!host[0]) strcpy(host, "127.0.0.1");
		config.host = host;
		config.port = static_cast<std::uint16_t>(port);
		config.frequencyHz = static_cast<std::uint32_t>(frequency);
		config.sampleRate = static_cast<std::uint32_t>(iqRate);
		config.audioSampleRate = static_cast<std::uint32_t>(audioRate);
		config.gainTenthsDb = static_cast<int>(gain);
		config.frequencyCorrectionPpm = static_cast<int>(ppm);
		config.nfmBandwidthHz = static_cast<std::uint32_t>(bandwidth);
		config.automaticGain = IsDlgButtonChecked(dialog, IDC_RTL_AUTOMATIC_GAIN) != 0;
		config.signalConditionerEnabled =
			IsDlgButtonChecked(dialog, IDC_RTL_SIGNAL_CONDITIONER) != 0;
		config.processing = GetReceiverDialogState(dialog)->processing;
		std::string processingError;
		if (!pdw::signal::ValidateRadioProcessingSettings(config.processing, config.audioSampleRate, processingError))
		{
			MessageBoxA(dialog, processingError.c_str(), "PDW Radio Processing", MB_ICONERROR);
			return false;
		}
		return true;
	}

	void UpdateDiagnosticControls(HWND dialog)
	{
		const BOOL recording = SignalDiagnosticIsRecording() ? TRUE : FALSE;
		const BOOL replaying = SignalDiagnosticIsReplaying() ? TRUE : FALSE;
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_RECORD_START), !recording && !replaying);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_RECORD_STOP), recording);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_RECORD_BROWSE), !recording);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_RECORD_PATH), !recording);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_REPLAY_START), !replaying && !recording);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_REPLAY_STOP), replaying);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_REPLAY_BROWSE), !replaying);
		EnableWindow(GetDlgItem(dialog, IDC_SIGNAL_REPLAY_PATH), !replaying);
	}

	bool BrowseDiagnosticPath(HWND dialog, int control, bool save)
	{
		char path[MAX_PATH] = {0};
		GetDlgItemText(dialog, control, path, sizeof(path));
		static const char saveFilter[] =
			"Wave audio (*.wav)\0*.wav\0SigMF recording (*.sigmf)\0*.sigmf\0All files (*.*)\0*.*\0\0";
		static const char openFilter[] =
			"Signal recordings (*.wav;*.sigmf;*.sigmf-meta;*.sigmf-data)\0*.wav;*.sigmf;*.sigmf-meta;*.sigmf-data\0All files (*.*)\0*.*\0\0";
		OPENFILENAMEA fileDialog = {0};
		fileDialog.lStructSize = sizeof(fileDialog);
		fileDialog.hwndOwner = dialog;
		fileDialog.lpstrFilter = save ? saveFilter : openFilter;
		fileDialog.lpstrFile = path;
		fileDialog.nMaxFile = sizeof(path);
		fileDialog.lpstrDefExt = "wav";
		fileDialog.Flags = OFN_EXPLORER | OFN_HIDEREADONLY |
			(save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
		const BOOL selected = save ? GetSaveFileNameA(&fileDialog) : GetOpenFileNameA(&fileDialog);
		if (selected) SetDlgItemText(dialog, control, path);
		return selected != FALSE;
	}

	bool AddReceiverPackage(HWND dialog)
	{
		char path[MAX_PATH] = {0};
		static const char filter[] =
			"RTL-SDR receiver DLL (rtlsdr.dll;librtlsdr.dll)\0rtlsdr.dll;librtlsdr.dll\0Windows DLL (*.dll)\0*.dll\0\0";
		OPENFILENAMEA fileDialog = {0};
		fileDialog.lStructSize = sizeof(fileDialog);
		fileDialog.hwndOwner = dialog;
		fileDialog.lpstrFilter = filter;
		fileDialog.lpstrFile = path;
		fileDialog.nMaxFile = sizeof(path);
		fileDialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
		if (!GetOpenFileNameA(&fileDialog)) return false;

		pdw::signal::ReceiverPackage imported;
		std::string error;
		if (!pdw::signal::ImportRtlReceiverPackage(path, std::string(), imported, error))
		{
			MessageBox(dialog, error.c_str(), "PDW Add Receiver", MB_ICONERROR);
			return false;
		}
		RefreshReceiverPackages(dialog, imported.id.c_str());
		SetDlgItemText(dialog, IDC_RTL_STATUS,
			"Receiver package imported. Its DLLs are now kept together in PDW's Receivers folder.");
		return true;
	}

	std::string SelectedReceiverId(HWND dialog)
	{
		const pdw::signal::ReceiverPackage* package = GetSelectedReceiverPackage(dialog);
		return package ? package->id : std::string();
	}

	void UpdateLiveDiagnostics(HWND dialog)
	{
		const pdw::signal::SignalMetrics metrics = g_signalDiagnostics.Snapshot();
		PdwLiveSignalSnapshot receiver;
		SignalDiagnosticsGetLiveSnapshot(&receiver);
		char receiverDetail[520] = { 0 };
		if (receiver.configuredSource != AUDIO_SOURCE_LOCAL)
		{
			if (receiver.configuredSource == AUDIO_SOURCE_RTL_SDR && receiver.lastIqCallbackTick)
				snprintf(receiverDetail, sizeof(receiverDetail),
					"  Receiver: %s; last IQ callback %lu ms ago%s%s",
					receiver.receiverStatus, receiver.lastIqAgeMs,
					receiver.lastReceiverError[0] ? "; last error: " : "",
					receiver.lastReceiverError);
			else
				snprintf(receiverDetail, sizeof(receiverDetail),
					"  Receiver: %s%s%s", receiver.receiverStatus,
					receiver.lastReceiverError[0] ? "; last error: " : "",
					receiver.lastReceiverError);
		}
		char acceptedDetail[96];
		if (receiver.lastAcceptedDecodeTick)
			snprintf(acceptedDetail, sizeof(acceptedDetail), "%lu ms ago",
				receiver.lastAcceptedDecodeAgeMs);
		else lstrcpyA(acceptedDetail, "none since startup");
		char text[2048];
		snprintf(text, sizeof(text),
			"Level %.0f%%  Noise %.0f%%  Clip %.2f%%  Eye %.0f%%  Audio score %.0f%%%s\r\n"
			"Paging BCH: %llu corrected bits in %llu words; %llu uncorrectable words. Other flagged checks: %llu. FLEX payload words with errors: A:%llu B:%llu C:%llu D:%llu\r\n"
			"Decoder queue %u/%u (high-water %u; %llu bytes fixed), drops %llu blocks/%llu samples, reset-discard %llu/%llu, lag %llu ms (max %llu), decoded %llu samples, worker %s/%s%s, stop timeouts %llu. Threads %llu started/%llu stopped; worker handles %llu created/%llu closed/%u owned. Accepted rows %lu; latest %s. Process handles %lu, GDI %lu, USER %lu. Meter paints %lu, skipped %lu, suspended %lu, tooltips %lu, backbuffer objects %lu (%lu created/%lu deleted).",
			metrics.rmsLevel * 100.0f, metrics.noiseLevel * 100.0f,
			metrics.clippingPercent, metrics.eyeOpening, metrics.signalQuality, receiverDetail,
			static_cast<unsigned long long>(metrics.correctedBchBits),
			static_cast<unsigned long long>(metrics.correctedBchWords),
			static_cast<unsigned long long>(metrics.uncorrectableBchWords),
			static_cast<unsigned long long>(metrics.otherFlaggedChecks),
			static_cast<unsigned long long>(metrics.phaseFlaggedWords[0]),
			static_cast<unsigned long long>(metrics.phaseFlaggedWords[1]),
			static_cast<unsigned long long>(metrics.phaseFlaggedWords[2]),
			static_cast<unsigned long long>(metrics.phaseFlaggedWords[3]),
			receiver.decodeQueueDepth, receiver.decodeQueueCapacity,
			receiver.decodeQueueHighWater, receiver.decodeQueuePreallocatedBytes,
			receiver.decodeQueueDrops, receiver.decodeDroppedSamples,
			receiver.decodeResetDiscardedBlocks, receiver.decodeResetDiscardedSamples,
			receiver.decoderLagMs,
			receiver.maximumDecoderLagMs, receiver.decodedAudioSamples,
			receiver.decoderWorkerRunning ? "running" : "stopped",
			receiver.decoderPriorityElevated ? "above-normal" : "normal",
			receiver.decoderQuarantined ? "/quarantined" : "",
			receiver.decoderStopTimeouts,
			receiver.decoderThreadStarts, receiver.decoderThreadStops,
			receiver.decoderHandlesCreated, receiver.decoderHandlesClosed,
			receiver.decoderOwnedHandles,
			receiver.acceptedDecodeRows, acceptedDetail,
			receiver.processHandleCount, receiver.processGdiObjectCount,
			receiver.processUserObjectCount, receiver.meterPaintCount,
			receiver.meterSkippedUpdateCount, receiver.meterSuspendedUpdateCount,
			receiver.meterTooltipUpdateCount,
			receiver.meterActiveBackbufferObjects,
			receiver.meterBackbufferCreateCount, receiver.meterBackbufferDeleteCount);
		const LRESULT firstLine = SendDlgItemMessage(dialog, IDC_SIGNAL_METRICS, EM_GETFIRSTVISIBLELINE, 0, 0);
		DWORD selectionStart = 0, selectionEnd = 0;
		SendDlgItemMessage(dialog, IDC_SIGNAL_METRICS, EM_GETSEL,
			reinterpret_cast<WPARAM>(&selectionStart), reinterpret_cast<LPARAM>(&selectionEnd));
		SetDlgItemText(dialog, IDC_SIGNAL_METRICS, text);
		SendDlgItemMessage(dialog, IDC_SIGNAL_METRICS, EM_SETSEL, selectionStart, selectionEnd);
		SendDlgItemMessage(dialog, IDC_SIGNAL_METRICS, EM_LINESCROLL, 0, firstLine -
			SendDlgItemMessage(dialog, IDC_SIGNAL_METRICS, EM_GETFIRSTVISIBLELINE, 0, 0));
		InvalidateRect(GetDlgItem(dialog, IDC_SIGNAL_WAVEFORM), NULL, FALSE);
		InvalidateRect(GetDlgItem(dialog, IDC_SIGNAL_QUALITY_HISTORY), NULL, FALSE);
		InvalidateRect(GetDlgItem(dialog, IDC_SIGNAL_SPECTRUM), NULL, FALSE);
		InvalidateRect(GetDlgItem(dialog, IDC_SIGNAL_WATERFALL), NULL, FALSE);
	}

	void DrawSignalDiagnosticControl(const DRAWITEMSTRUCT* item)
	{
		if (!item) return;
		RECT bounds = item->rcItem;
		HBRUSH background = CreateSolidBrush(PdwThemeSurfaceColor());
		FillRect(item->hDC, &bounds, background);
		DeleteObject(background);
		std::vector<float> waveform, history, spectrum, waterfall;
		g_signalDiagnostics.Snapshot(&waveform, &history, &spectrum, &waterfall);
		if (item->CtlID == IDC_SIGNAL_WATERFALL)
		{
			const std::size_t columns = 64;
			const std::size_t rows = waterfall.size() / columns;
			if (!rows) return;
			HBRUSH cellBrush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
			for (std::size_t row = 0; row < rows; ++row)
			{
				for (std::size_t column = 0; column < columns; ++column)
				{
					const float level = (std::max)(0.0f, (std::min)(1.0f,
						waterfall[row * columns + column]));
					const int red = static_cast<int>(255.0f * (std::max)(0.0f, (level - 0.45f) / 0.55f));
					const int green = static_cast<int>(255.0f * (std::min)(1.0f, level * 1.8f));
					const int blue = static_cast<int>(190.0f * (1.0f - level));
					SetDCBrushColor(item->hDC, RGB(red, green, blue));
					RECT cell = {
						bounds.left + static_cast<int>((bounds.right - bounds.left) * column / columns),
						bounds.top + static_cast<int>((bounds.bottom - bounds.top) * row / rows),
						bounds.left + static_cast<int>((bounds.right - bounds.left) * (column + 1) / columns),
						bounds.top + static_cast<int>((bounds.bottom - bounds.top) * (row + 1) / rows)
					};
					FillRect(item->hDC, &cell, cellBrush);
				}
			}
			return;
		}

		HPEN grid = CreatePen(PS_SOLID, 1, PdwThemeBorderColor());
		HGDIOBJ previousPen = SelectObject(item->hDC, grid);
		const int middle = (bounds.top + bounds.bottom) / 2;
		MoveToEx(item->hDC, bounds.left, middle, NULL);
		LineTo(item->hDC, bounds.right, middle);
		DeleteObject(SelectObject(item->hDC, previousPen));

		const std::vector<float>& values = item->CtlID == IDC_SIGNAL_WAVEFORM ? waveform :
			(item->CtlID == IDC_SIGNAL_SPECTRUM ? spectrum : history);
		if (values.size() < 2) return;
		HPEN plot = CreatePen(PS_SOLID, 1, item->CtlID == IDC_SIGNAL_WAVEFORM ?
			PdwThemeAccentColor() : (item->CtlID == IDC_SIGNAL_SPECTRUM ?
			RGB(240, 170, 30) : RGB(16, 150, 80)));
		previousPen = SelectObject(item->hDC, plot);
		for (std::size_t index = 0; index < values.size(); ++index)
		{
			const int x = bounds.left + 1 + static_cast<int>((bounds.right - bounds.left - 2) *
				index / (values.size() - 1));
			const float normalized = item->CtlID == IDC_SIGNAL_WAVEFORM ?
				(values[index] + 1.0f) * 0.5f : (item->CtlID == IDC_SIGNAL_SPECTRUM ?
				values[index] : values[index] / 100.0f);
			const int y = bounds.bottom - 2 - static_cast<int>((bounds.bottom - bounds.top - 3) *
				(std::max)(0.0f, (std::min)(1.0f, normalized)));
			if (index == 0) MoveToEx(item->hDC, x, y, NULL);
			else LineTo(item->hDC, x, y);
		}
		DeleteObject(SelectObject(item->hDC, previousPen));
	}

	bool CalibrateReplayRecording(HWND dialog)
	{
		char path[MAX_PATH] = {0};
		GetDlgItemText(dialog, IDC_SIGNAL_REPLAY_PATH, path, sizeof(path));
		if (!path[0])
		{
			MessageBox(dialog, "Choose a WAV or SigMF replay recording first.",
				"PDW Signal Calibration", MB_ICONINFORMATION);
			return false;
		}
		pdw::signal::SignalRecording recording;
		std::string error;
		const std::string lowered = LowercasePath(path);
		const bool loaded = EndsWith(lowered, ".wav") ?
			pdw::signal::ReadWavMono(path, recording, error) :
			pdw::signal::ReadSigMfReal32(SigMfBasePath(path), recording, error);
		if (!loaded)
		{
			MessageBox(dialog, error.c_str(), "PDW Signal Calibration", MB_ICONERROR);
			return false;
		}
		if (recording.samples.size() < 256)
		{
			MessageBox(dialog, "The recording is too short for calibration.",
				"PDW Signal Calibration", MB_ICONERROR);
			return false;
		}
		const pdw::signal::CalibrationResult result =
			pdw::signal::CalibrateLegacySlicer(recording.samples);
		char message[768];
		snprintf(message, sizeof(message),
			"PDW tested all 1,000 custom threshold, centering and resync combinations against this recording.\n\n"
			"Suggested threshold: %d\nSuggested centering: %d\nSuggested resync: %d\n"
			"Signal score: %.1f%%\nDC offset: %.3f\nNoise: %.3f%s\n\n"
			"This signal-based A/B test does not replace protocol frame/error validation. Apply it as PDW's Custom audio configuration? All legacy presets remain available.",
			result.thresholdIndex, result.centeringIndex, result.resyncIndex,
			result.score, result.measuredDcOffset, result.measuredNoise,
			result.clippingDetected ? "\nClipping was detected; reduce receiver gain or Windows input level." : "");
		if (MessageBox(dialog, message, "PDW Signal Calibration",
			MB_ICONINFORMATION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return true;
		const PROFILE previousProfile = SnapshotProfile(Profile);
		for (int index = 0; index < AUDIO_CUSTOM_RATE_COUNT; ++index)
		{
			Profile.audioThreshold[index] = result.thresholdIndex;
			Profile.audioCentering[index] = result.centeringIndex;
			Profile.audioResync[index] = result.resyncIndex;
		}
		Profile.audioConfig = 0;
		SetAudioConfig(Profile.audioConfig);
		if (!TryWriteSettings())
		{
			RestoreProfile(Profile, previousProfile);
			SetAudioConfig(Profile.audioConfig);
			SetDlgItemText(dialog, IDC_SIGNAL_DIAGNOSTIC_STATUS,
				"Calibration was not applied because PDW.INI could not be saved; the previous audio configuration remains active.");
			MessageBoxA(dialog,
				"PDW could not save the calibrated Custom audio configuration. The previous audio configuration remains active and this dialog was left open. Choose a writable portable folder or correct PDW.INI permissions, then try again.",
				"PDW Signal Calibration", MB_ICONERROR);
			return false;
		}
		SetDlgItemText(dialog, IDC_SIGNAL_DIAGNOSTIC_STATUS,
			"Calibration applied as Custom; legacy receiver presets remain available in Interface settings.");
		return true;
	}

	bool ApplyAdelaideFlexFromDialog(HWND dialog)
	{
		pdw::audio_profile::DeviceResolution resolution;
		std::string error;
		if (!pdw::audio_profile::ResolveAdelaideFlexCaptureDevice(resolution, error))
		{
			MessageBoxA(dialog, error.c_str(), "PDW Adelaide FLEX profile", MB_ICONERROR);
			return true;
		}

		const std::string preview =
			"Apply the SDR# + VB-Audio Cable (Adelaide FLEX) profile?\n\n"
			"PDW will use this exact recording endpoint:\n" + resolution.friendlyName +
			"\n\nThe verified settings transaction will:\n"
			"- select local Windows audio at 44.1 kHz and disable serial input;\n"
			"- enable POCSAG and FLEX display, FLEX 1600, both POCSAG views and CFS;\n"
			"- set Audio Configuration=Custom, bit sync=13107, minimum message length=15, "
			"invert=1, pane split=69 and FLEX 1600 threshold=2;\n"
			"- reset only the Custom slicer threshold/centering/resync values used by this preset; and\n"
			"- save the exact Windows endpoint identity in ASCII-safe form.\n\n"
			"PDW.INI is backed up byte-for-byte first. Capcode Directory data, message history, "
			"receivers, WAV files and any legacy filters recovery file are not changed.\n\n"
			"SDR# and VB-Audio Cable are external products and are not installed or configured by PDW.";
		if (MessageBoxA(dialog, preview.c_str(), "PDW Adelaide FLEX profile",
			MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return true;

		const PROFILE previousProfile = SnapshotProfile(Profile);
		const int previousBitSync = mb.bitsync;
		const int previousBitSyncReverse = mb.bitsync_rev;
		const int previousMinimumMessageLength = mb.min_msg_len;
		const bool previousCaptureWasRunning = bCapturing;
		const bool previousSerialWasRunning = nDriverLoaded != 0;

		auto restorePreviousInput = [&]() -> bool
		{
			RestoreProfile(Profile, previousProfile);
			low_audio = Profile.invert ? DEFAULT_HI_AUDIO : DEFAULT_LO_AUDIO;
			high_audio = Profile.invert ? DEFAULT_LO_AUDIO : DEFAULT_HI_AUDIO;
			mb.bitsync = previousBitSync;
			mb.bitsync_rev = previousBitSyncReverse;
			mb.min_msg_len = previousMinimumMessageLength;
			SetAudioConfig(Profile.audioConfig);
			bool restored = !bCapturing && nDriverLoaded == 0;
			if (restored && previousSerialWasRunning) restored = LoadDriver();
			else if (restored && previousCaptureWasRunning && Profile.audioEnabled)
				restored = Start_Capturing() != FALSE;
			if (restored && (previousSerialWasRunning || previousCaptureWasRunning))
				SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
			return restored;
		};

		// Probe the exact endpoint before touching PDW.INI. This catches an
		// unavailable or non-openable VB-Cable endpoint while the byte-exact
		// settings backup and current configuration are still untouched.
		KillTimer(ghWnd, PDW_TIMER);
		bool previousCaptureStopped = true;
		if (bCapturing) previousCaptureStopped = Stop_Capturing() != FALSE;
		if (nDriverLoaded) UnloadDriver();
		if (!previousCaptureStopped || bCapturing || nDriverLoaded != 0)
		{
			if (previousSerialWasRunning || previousCaptureWasRunning)
				SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
			MessageBoxA(dialog,
				"PDW could not stop the current input safely, so no profile changes were made.",
				"PDW Adelaide FLEX profile", MB_ICONERROR);
			return true;
		}

		if (!TryStartWasapiFallback(&resolution.endpointId))
		{
			const std::string probeError = g_wasapiStartError;
			const bool previousInputRestored = restorePreviousInput();
			std::string message =
				"The selected VB-Cable endpoint could not be opened by exact Windows identity. No settings were changed.";
			if (!probeError.empty()) message += "\n\nWindows audio: " + probeError;
			if (!previousInputRestored)
				message += "\n\nThe previous live input also could not be restarted; review Radio and Signal Sources.";
			MessageBoxA(dialog, message.c_str(), "PDW Adelaide FLEX profile", MB_ICONERROR);
			return true;
		}
		if (!Stop_Capturing())
		{
			MessageBoxA(dialog,
				"The VB-Cable probe opened, but Windows did not confirm that its audio thread stopped. No settings were changed and PDW will not start another input until Windows confirms exit or PDW is restarted.",
				"PDW Adelaide FLEX profile", MB_ICONERROR);
			return true;
		}

		std::string backupPath;
		const pdw::audio_profile::SettingsTransactionOutcome presetOutcome =
			pdw::audio_profile::ApplyAdelaideFlexPreset(resolution, backupPath, error);
		if (!pdw::audio_profile::SettingsTransactionCommitted(presetOutcome))
		{
			const bool previousInputRestored = restorePreviousInput();
			std::string message = error.empty() ?
				"PDW did not change the input profile." : error;
			if (!previousInputRestored)
				message += "\n\nThe previous live input also could not be restarted; review Radio and Signal Sources.";
			MessageBoxA(dialog, message.c_str(),
				"PDW Adelaide FLEX profile", MB_ICONERROR);
			return true;
		}
		const std::string presetWarning =
			presetOutcome == pdw::audio_profile::SETTINGS_TRANSACTION_COMMITTED_WITH_WARNING ?
			error : std::string();

		if (!Start_Capturing())
		{
			if (bCapturing)
			{
				std::string message =
					"The selected VB-Cable endpoint did not finish starting, and Windows did "
					"not confirm that its input resources were released. The committed "
					"Adelaide profile remains in PDW.INI and in memory; PDW will not restore "
					"or start another input while this source is quarantined. Restart PDW "
					"before selecting another signal source.";
				if (!presetWarning.empty())
					message += "\n\nInitial settings warning: " + presetWarning;
				MessageBoxA(dialog, message.c_str(), "PDW Adelaide FLEX profile",
					MB_ICONERROR);
				return true;
			}
			std::string restoreError;
			const pdw::audio_profile::SettingsTransactionOutcome restoreOutcome =
				pdw::audio_profile::RestoreAudioProfileBackup(backupPath, restoreError);
			const bool restored =
				pdw::audio_profile::SettingsTransactionCommitted(restoreOutcome);
			std::string message = "The selected VB-Cable endpoint could not be started.";
			if (restored)
			{
				const bool previousInputRestored = restorePreviousInput();
				message += " The Adelaide profile was not retained; PDW.INI was restored "
					"from the verified backup.";
				if (!presetWarning.empty())
					message += "\n\nInitial settings warning: " + presetWarning;
				if (restoreOutcome ==
					pdw::audio_profile::SETTINGS_TRANSACTION_COMMITTED_WITH_WARNING)
					message += "\n\nRestore warning: " + restoreError;
				if (!previousInputRestored)
					message += "\n\nThe previous live input also could not be restarted; review Radio and Signal Sources.";
			}
			else
			{
				message +=
					" PDW could not restore the verified backup, so the committed Adelaide "
					"profile remains in PDW.INI and in memory. PDW did not overwrite it or "
					"restart another input. Repair the reported settings issue, then restart "
					"PDW or select a working signal source.";
				if (!restoreError.empty())
					message += "\n\nBackup restore error: " + restoreError;
				if (!presetWarning.empty())
					message += "\n\nInitial settings warning: " + presetWarning;
			}
			MessageBoxA(dialog, message.c_str(), "PDW Adelaide FLEX profile", MB_ICONERROR);
			return true;
		}

		DisarmReceiverRecovery();
		SetWindowPaneSize(WINDOW_SIZE);
		set_menu_items();
		SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
		SendDlgItemMessage(dialog, IDC_SIGNAL_SOURCE, CB_SETCURSEL, AUDIO_SOURCE_LOCAL, 0);
		EnableRtlControls(dialog, AUDIO_SOURCE_LOCAL);
		SetDlgItemTextA(dialog, IDC_RTL_STATUS,
			"Adelaide FLEX profile applied; the exact VB-Cable endpoint is running.");
		std::string confirmation =
			"The Adelaide FLEX profile is active on the exact saved VB-Cable endpoint.\n\n"
			"Verified settings backup:\n" + backupPath;
		if (!presetWarning.empty())
			confirmation += "\n\nSettings warning:\n" + presetWarning;
		MessageBoxA(dialog, confirmation.c_str(), "PDW Adelaide FLEX profile",
			(presetWarning.empty() ? MB_ICONINFORMATION : MB_ICONWARNING) | MB_OK);
		return true;
	}
}

BOOL FAR PASCAL SignalSourceDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg)
	{
		case WM_INITDIALOG:
			SetWindowLongPtr(hDlg, GWLP_USERDATA,
				reinterpret_cast<LONG_PTR>(new ReceiverDialogState()));
			CenterWindow(hDlg);
			SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_ADDSTRING, 0, (LPARAM)"Legacy discriminator, local audio or serial");
			SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_ADDSTRING, 0, (LPARAM)"RTL-TCP compatible network receiver");
			SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_ADDSTRING, 0, (LPARAM)"Direct RTL-SDR USB receiver");
			SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_SETCURSEL, Profile.audioSource, 0);
			SetDlgItemText(hDlg, IDC_RTL_HOST, Profile.rtlTcpHost);
			SetUnsignedControl(hDlg, IDC_RTL_PORT, static_cast<unsigned int>(Profile.rtlTcpPort));
			SetUnsignedControl(hDlg, IDC_RTL_FREQUENCY, Profile.rtlFrequencyHz);
			SetUnsignedControl(hDlg, IDC_RTL_SAMPLE_RATE, Profile.rtlSampleRate);
			SetUnsignedControl(hDlg, IDC_RTL_AUDIO_RATE, Profile.rtlAudioSampleRate);
			SetDlgItemInt(hDlg, IDC_RTL_GAIN, Profile.rtlGainTenthsDb, TRUE);
			SetDlgItemInt(hDlg, IDC_RTL_PPM, Profile.rtlFrequencyCorrectionPpm, TRUE);
			SetDlgItemInt(hDlg, IDC_RTL_BANDWIDTH, Profile.rtlBandwidthHz, FALSE);
			SetDlgItemInt(hDlg, IDC_RTL_DEVICE, Profile.rtlDeviceIndex, FALSE);
			CheckDlgButton(hDlg, IDC_RTL_AUTOMATIC_GAIN, Profile.rtlAutomaticGain ? BST_CHECKED : BST_UNCHECKED);
			CheckDlgButton(hDlg, IDC_RTL_SIGNAL_CONDITIONER,
				Profile.rtlSignalConditionerEnabled ? BST_CHECKED : BST_UNCHECKED);
			RefreshReceiverPackages(hDlg, Profile.rtlReceiverId);
			EnableRtlControls(hDlg, Profile.audioSource);
			if (ghWnd)
			{
				const PdwUsbSdrSelectionResult* pendingSelection =
					reinterpret_cast<const PdwUsbSdrSelectionResult*>(
						GetPropA(ghWnd, "PDW.PendingUsbSdrSelection"));
				if (pendingSelection && pendingSelection->accepted)
				{
					ApplyUsbSdrSelectionToDialog(hDlg, *pendingSelection);
				}
			}
			UpdateRadioProcessingSummary(hDlg);
			SetDlgItemText(hDlg, IDC_SIGNAL_RECORD_PATH, "PDW-signal.wav");
			SetDlgItemText(hDlg, IDC_SIGNAL_REPLAY_PATH, "PDW-signal.wav");
			UpdateDiagnosticControls(hDlg);
			SetTimer(hDlg, 1, 250, NULL);
			UpdateLiveDiagnostics(hDlg);
			return TRUE;

		case WM_COMMAND:
			switch (LOWORD(wParam))
			{
				case IDC_RADIO_PROCESSING:
				{
					long audioRate = 0;
					if (!GetIntegerControl(hDlg, IDC_RTL_AUDIO_RATE, 8000, 192000,
						audioRate, "Audio sample rate")) return TRUE;
					RadioProcessingDialogState draft = { GetReceiverDialogState(hDlg)->processing,
						static_cast<std::uint32_t>(audioRate) };
					if (GoModalDialogBoxParam(ghInstance, MAKEINTRESOURCE(RADIO_PROCESSING_DLGBOX), hDlg,
						RadioProcessingDlgProc, reinterpret_cast<LPARAM>(&draft)) == IDOK)
					{
						GetReceiverDialogState(hDlg)->processing = draft.settings;
						UpdateRadioProcessingSummary(hDlg);
					}
					return TRUE;
				}
				case IDC_AUDIO_PROFILE_APPLY:
					return ApplyAdelaideFlexFromDialog(hDlg) ? TRUE : FALSE;

				case IDC_SIGNAL_SOURCE:
					if (HIWORD(wParam) == CBN_SELCHANGE)
					{
						const int source = static_cast<int>(SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_GETCURSEL, 0, 0));
						EnableRtlControls(hDlg, source);
					}
					return TRUE;

				case IDC_RTL_AUTOMATIC_GAIN:
					EnableRtlControls(hDlg, static_cast<int>(SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_GETCURSEL, 0, 0)));
					return TRUE;

				case IDC_RTL_GAIN:
					if (HIWORD(wParam) == EN_CHANGE) UpdateManualGainPreview(hDlg);
					return TRUE;

				case IDC_RTL_RECEIVER_PACKAGE:
					if (HIWORD(wParam) == CBN_SELCHANGE) RefreshReceiverDevices(hDlg);
					return TRUE;

				case IDC_RTL_RECEIVER_ADD:
					AddReceiverPackage(hDlg);
					return TRUE;

				case IDC_RTL_USB_SCAN:
				{
					PdwUsbSdrSelectionResult selection;
					if (ShowUsbSdrCatalogDialog(hDlg, SelectedReceiverId(hDlg).c_str(), &selection) &&
						selection.accepted)
					{
						ApplyUsbSdrSelectionToDialog(hDlg, selection);
					}
					return TRUE;
				}

				case IDC_RTL_AUTO_DETECT:
				{
					ReceiverDialogState* state = GetReceiverDialogState(hDlg);
					if (state) state->packages = pdw::signal::EnumerateRtlReceiverPackages();
					std::string scanError;
					const std::string prefPkg = SelectedReceiverId(hDlg);
					const std::vector<pdw::signal::ConnectedUsbSdrDevice> connected =
						pdw::signal::ScanConnectedUsbSdrDevices(std::string(), prefPkg, scanError);
					if (!scanError.empty())
					{
						SetDlgItemTextA(hDlg, IDC_RTL_STATUS, scanError.c_str());
						return TRUE;
					}
					const pdw::signal::UsbSdrAutoDetectResult autoRes =
						pdw::signal::AutoDetectBestUsbSdr(connected,
							state ? state->packages : std::vector<pdw::signal::ReceiverPackage>(),
							prefPkg);
					if (autoRes.foundConnectedDevice)
					{
						SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_SETCURSEL,
							autoRes.recommendedAudioSource, 0);
						if (!autoRes.recommendedReceiverId.empty())
							RefreshReceiverPackages(hDlg, autoRes.recommendedReceiverId.c_str());
						const LRESULT count = SendDlgItemMessage(hDlg, IDC_RTL_DEVICE, CB_GETCOUNT, 0, 0);
						bool matchedCombo = false;
						for (LRESULT idx = 0; idx < count; ++idx)
						{
							if (SendDlgItemMessage(hDlg, IDC_RTL_DEVICE, CB_GETITEMDATA,
								static_cast<WPARAM>(idx), 0) == autoRes.recommendedRtlDeviceIndex)
							{
								SendDlgItemMessage(hDlg, IDC_RTL_DEVICE, CB_SETCURSEL,
									static_cast<WPARAM>(idx), 0);
								matchedCombo = true;
								break;
							}
						}
						if (!matchedCombo)
							SetDlgItemInt(hDlg, IDC_RTL_DEVICE,
								static_cast<UINT>(autoRes.recommendedRtlDeviceIndex), FALSE);
						EnableRtlControls(hDlg, autoRes.recommendedAudioSource);
					}
					SetDlgItemTextA(hDlg, IDC_RTL_STATUS, autoRes.summary.c_str());
					if (autoRes.foundConnectedDevice && !autoRes.readyToStart)
					{
						if (MessageBoxA(hDlg,
							(autoRes.summary + "\n\nOpen USB SDR Devices and Drivers now?").c_str(),
							"PDW USB Auto-Detect", MB_YESNO | MB_ICONQUESTION) == IDYES)
						{
							SendMessage(hDlg, WM_COMMAND, MAKEWPARAM(IDC_RTL_USB_SCAN, 0), 0);
						}
					}
					return TRUE;
				}

				case IDC_RTL_RECEIVER_FOLDER:
				{
					const std::string folder = pdw::signal::GetReceiverRootDirectory();
					SHCreateDirectoryExA(hDlg, folder.c_str(), NULL);
					ShellExecuteA(hDlg, "open", folder.c_str(), NULL, NULL, SW_SHOWNORMAL);
					return TRUE;
				}

				case IDC_RTL_TEST:
				{
					const int source = static_cast<int>(SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_GETCURSEL, 0, 0));
					if (source == AUDIO_SOURCE_LOCAL)
					{
						pdw::audio_profile::DeviceResolution device;
						std::string error;
						if (!pdw::audio_profile::ResolveConfiguredCaptureDevice(device, error))
						{
							SetDlgItemText(hDlg, IDC_RTL_STATUS, error.c_str());
							return TRUE;
						}
						std::string status = "Resolved local capture endpoint: " +
							(device.friendlyName.empty() ? std::string("Windows audio input") :
								device.friendlyName) +
							". This identity check does not prove decoder traffic; verify the live meter and real messages.";
						SetDlgItemText(hDlg, IDC_RTL_STATUS, status.c_str());
						return TRUE;
					}
					pdw::signal::RtlTcpConfig config;
					int deviceIndex = 0;
					if (!ReadRtlDialog(hDlg, config, deviceIndex)) return TRUE;
					SetDlgItemText(hDlg, IDC_RTL_STATUS,
						source == AUDIO_SOURCE_RTL_SDR ? "Opening RTL-SDR device..." : "Connecting to RTL-TCP...");
					SignalSourceTestSink sink;
					if (source == AUDIO_SOURCE_RTL_SDR)
					{
						const pdw::signal::ReceiverPackage* package = GetSelectedReceiverPackage(hDlg);
						if (!package || !package->compatible)
						{
							SetDlgItemText(hDlg, IDC_RTL_STATUS,
								package ? package->status.c_str() : "Select a compatible receiver package first.");
							return TRUE;
						}
						config.receiverLibraryPath = package->libraryPath;
						pdw::signal::RtlSdrSource test;
						if (test.Start(config, static_cast<unsigned int>(deviceIndex), &sink))
						{
							if (test.Stop())
								SetDlgItemText(hDlg, IDC_RTL_STATUS, "RTL-SDR device opened, accepted the tuner configuration and stopped safely.");
							else SetDlgItemText(hDlg, IDC_RTL_STATUS, test.lastError().c_str());
						}
						else SetDlgItemText(hDlg, IDC_RTL_STATUS, test.lastError().c_str());
					}
					else
					{
						pdw::signal::RtlTcpSource test;
						if (test.Start(config, &sink))
						{
							if (test.Stop())
								SetDlgItemText(hDlg, IDC_RTL_STATUS, "RTL-TCP connected, accepted the tuner configuration and stopped safely.");
							else SetDlgItemText(hDlg, IDC_RTL_STATUS, test.lastError().c_str());
						}
						else SetDlgItemText(hDlg, IDC_RTL_STATUS, test.lastError().c_str());
					}
					return TRUE;
				}

				case IDC_SIGNAL_RECORD_BROWSE:
					BrowseDiagnosticPath(hDlg, IDC_SIGNAL_RECORD_PATH, true);
					return TRUE;

				case IDC_SIGNAL_REPLAY_BROWSE:
					BrowseDiagnosticPath(hDlg, IDC_SIGNAL_REPLAY_PATH, false);
					return TRUE;

				case IDC_SIGNAL_RECORD_START:
				{
					char path[MAX_PATH], error[256];
					GetDlgItemText(hDlg, IDC_SIGNAL_RECORD_PATH, path, sizeof(path));
					if (SignalDiagnosticStartRecording(path, error, sizeof(error)))
						SetDlgItemText(hDlg, IDC_SIGNAL_DIAGNOSTIC_STATUS,
							"Recording the normalized signal without changing the live decoder path...");
					else MessageBox(hDlg, error, "PDW Signal Recording", MB_ICONERROR);
					UpdateDiagnosticControls(hDlg);
					return TRUE;
				}

				case IDC_SIGNAL_RECORD_STOP:
				{
					char error[256];
					if (SignalDiagnosticStopRecording(error, sizeof(error)))
						SetDlgItemText(hDlg, IDC_SIGNAL_DIAGNOSTIC_STATUS,
							error[0] ? error : "Recording saved successfully.");
					else MessageBox(hDlg, error, "PDW Signal Recording", MB_ICONERROR);
					UpdateDiagnosticControls(hDlg);
					return TRUE;
				}

				case IDC_SIGNAL_REPLAY_START:
				{
					char path[MAX_PATH], error[256];
					GetDlgItemText(hDlg, IDC_SIGNAL_REPLAY_PATH, path, sizeof(path));
					if (SignalDiagnosticStartReplay(path, error, sizeof(error)))
						SetDlgItemText(hDlg, IDC_SIGNAL_DIAGNOSTIC_STATUS,
							"Replaying through the existing PDW decoders; live input will resume automatically.");
					else MessageBox(hDlg, error, "PDW Signal Replay", MB_ICONERROR);
					UpdateDiagnosticControls(hDlg);
					return TRUE;
				}

				case IDC_SIGNAL_REPLAY_STOP:
					if (SignalDiagnosticStopReplay())
						SetDlgItemText(hDlg, IDC_SIGNAL_DIAGNOSTIC_STATUS,
							"Replay stopped and the previous live input was restored.");
					else
					{
						SetDlgItemText(hDlg, IDC_SIGNAL_DIAGNOSTIC_STATUS,
							"Replay stopped, but the previous live input could not be restored.");
						MessageBoxA(hDlg,
							"Replay stopped, but PDW could not restart the previous live input. Review Interface Setup and Radio and Signal Sources.",
							"PDW Signal Replay", MB_ICONERROR);
					}
					UpdateDiagnosticControls(hDlg);
					return TRUE;

				case IDC_SIGNAL_CALIBRATE:
					CalibrateReplayRecording(hDlg);
					return TRUE;

				case IDC_RADIO_APPLY:
				case IDOK:
				{
					const bool closeAfterApply = LOWORD(wParam) == IDOK;
					const int source = static_cast<int>(SendDlgItemMessage(hDlg, IDC_SIGNAL_SOURCE, CB_GETCURSEL, 0, 0));
					pdw::signal::RtlTcpConfig config;
					int deviceIndex = Profile.rtlDeviceIndex;
					if (source != AUDIO_SOURCE_LOCAL && !ReadRtlDialog(hDlg, config, deviceIndex)) return TRUE;

					const PROFILE previousProfile = SnapshotProfile(Profile);
					const bool previousCaptureWasRunning = bCapturing;
					const bool previousSerialWasRunning = nDriverLoaded != 0;
					KillTimer(ghWnd, PDW_TIMER);
					if (bCapturing && !Stop_Capturing())
					{
						SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
						MessageBoxA(hDlg,
							"PDW could not stop the current audio input safely. The signal source was not changed.",
							"PDW Signal Source", MB_ICONERROR);
						return TRUE;
					}
					if (source != AUDIO_SOURCE_LOCAL && nDriverLoaded)
					{
						UnloadDriver();
						if (nDriverLoaded)
						{
							SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
							MessageBoxA(hDlg,
								"PDW could not stop the current serial input safely. The signal source was not changed.",
								"PDW Signal Source", MB_ICONERROR);
							return TRUE;
						}
					}
					Profile.audioSource = source;
					if (source != AUDIO_SOURCE_LOCAL)
					{
						Profile.audioEnabled = 1;
						Profile.comPortEnabled = 0;
						strncpy(Profile.rtlTcpHost, config.host.c_str(), sizeof(Profile.rtlTcpHost)-1);
						Profile.rtlTcpHost[sizeof(Profile.rtlTcpHost)-1] = '\0';
						Profile.rtlTcpPort = config.port;
						Profile.rtlFrequencyHz = config.frequencyHz;
						Profile.rtlSampleRate = config.sampleRate;
						Profile.rtlAudioSampleRate = config.audioSampleRate;
						Profile.rtlGainTenthsDb = config.gainTenthsDb;
						Profile.rtlFrequencyCorrectionPpm = config.frequencyCorrectionPpm;
						Profile.rtlBandwidthHz = static_cast<int>(config.nfmBandwidthHz);
						Profile.rtlAutomaticGain = config.automaticGain ? 1 : 0;
						Profile.rtlSignalConditionerEnabled =
							config.signalConditionerEnabled ? 1 : 0;
						Profile.rtlProcessing = config.processing;
						Profile.rtlDeviceIndex = deviceIndex;
						if (source == AUDIO_SOURCE_RTL_SDR)
						{
							const std::string receiverId = SelectedReceiverId(hDlg);
							strncpy(Profile.rtlReceiverId, receiverId.c_str(), sizeof(Profile.rtlReceiverId)-1);
							Profile.rtlReceiverId[sizeof(Profile.rtlReceiverId)-1] = '\0';
						}
					}

					bool started = true;
					if (Profile.audioEnabled) started = Start_Capturing() != FALSE;
					const bool settingsSaved = started && TryWriteSettings();
					if (!started || !settingsSaved)
					{
						bool selectedInputReleased = true;
						if (bCapturing)
							selectedInputReleased = Stop_Capturing() != FALSE;
						if (!selectedInputReleased || bCapturing)
						{
							MessageBoxA(hDlg,
								"PDW could not confirm that the selected signal source released its resources. The current in-memory source and ownership were preserved, no previous source was started, and the unsaved change will not be retried automatically. Restart PDW before selecting another source.",
								"PDW Signal Source", MB_ICONERROR);
							return TRUE;
						}
						if (nDriverLoaded && !previousSerialWasRunning) UnloadDriver();
						if (nDriverLoaded && !previousSerialWasRunning)
						{
							MessageBoxA(hDlg,
								"PDW could not confirm that the selected serial input released its resources. The current in-memory source was preserved and no previous source was started. Restart PDW before selecting another source.",
								"PDW Signal Source", MB_ICONERROR);
							return TRUE;
						}
						RestoreProfile(Profile, previousProfile);
						SetAudioConfig(Profile.audioConfig);
						bool previousInputRestored = !bCapturing &&
							(nDriverLoaded == 0 || previousSerialWasRunning);
						if (previousInputRestored && previousSerialWasRunning && !nDriverLoaded)
							previousInputRestored = LoadDriver();
						else if (previousInputRestored && previousCaptureWasRunning)
							previousInputRestored = Start_Capturing() != FALSE;
						if (previousInputRestored && Profile.audioEnabled &&
							(Profile.audioSource == AUDIO_SOURCE_RTL_SDR || Profile.audioSource == AUDIO_SOURCE_RTL_TCP))
							ArmReceiverRecovery(0);
						else
							DisarmReceiverRecovery();
						if (previousInputRestored &&
							(previousSerialWasRunning || previousCaptureWasRunning))
							SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
						std::string message = started ?
							"PDW could not save the signal-source settings. The previous source was restored." :
							"PDW could not start the selected signal source. The change was not retained.";
						if (!previousInputRestored)
							message += "\n\nThe previous live input also could not be restarted; review Interface Setup.";
						MessageBoxA(hDlg, message.c_str(), "PDW Signal Source", MB_ICONERROR);
						return TRUE;
					}
					if (Profile.audioEnabled &&
						(Profile.audioSource == AUDIO_SOURCE_RTL_SDR || Profile.audioSource == AUDIO_SOURCE_RTL_TCP))
						ArmReceiverRecovery(0);
					else
						DisarmReceiverRecovery();
					SetTimer(ghWnd, PDW_TIMER, 100, (TIMERPROC)NULL);
					if (closeAfterApply) EndDialog(hDlg, TRUE);
					else
					{
						SetDlgItemTextA(hDlg, IDC_RTL_STATUS, "Settings applied.");
						UpdateLiveDiagnostics(hDlg);
					}
					return TRUE;
				}

				case IDCANCEL:
					EndDialog(hDlg, FALSE);
					return TRUE;
			}
			break;

		case WM_CLOSE:
			EndDialog(hDlg, FALSE);
			return TRUE;

		case WM_NCDESTROY:
			delete GetReceiverDialogState(hDlg);
			SetWindowLongPtr(hDlg, GWLP_USERDATA, 0);
			return FALSE;

		case WM_TIMER:
			UpdateDiagnosticControls(hDlg);
			UpdateLiveDiagnostics(hDlg);
			return TRUE;

		case WM_DRAWITEM:
			if (wParam == IDC_SIGNAL_WAVEFORM || wParam == IDC_SIGNAL_QUALITY_HISTORY ||
				wParam == IDC_SIGNAL_SPECTRUM || wParam == IDC_SIGNAL_WATERFALL)
			{
				DrawSignalDiagnosticControl(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
				return TRUE;
			}
			break;

		case WM_DESTROY:
			KillTimer(hDlg, 1);
			return TRUE;
	}
	return FALSE;
}
