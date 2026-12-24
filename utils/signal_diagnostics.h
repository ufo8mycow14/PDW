#ifndef PDW_SIGNAL_DIAGNOSTICS_H
#define PDW_SIGNAL_DIAGNOSTICS_H

#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pdw
{
namespace signal
{

struct SignalMetrics
{
	float rmsLevel;
	float peakLevel;
	float dcOffset;
	float noiseLevel;
	float clippingPercent;
	float eyeOpening;
	float signalQuality;
	float multipathRisk;
	std::uint64_t sampleCount;
	std::uint64_t correctedBchBits;
	std::uint64_t correctedBchWords;
	std::uint64_t uncorrectableBchWords;
	std::uint64_t otherFlaggedChecks;
	std::uint64_t phaseFlaggedWords[4];
	int lastCycle;
	int lastFrame;

	SignalMetrics();
};

struct CalibrationResult
{
	int thresholdIndex;
	int centeringIndex;
	int resyncIndex;
	float score;
	float measuredDcOffset;
	float measuredNoise;
	bool clippingDetected;

	CalibrationResult();
};

class SignalDiagnostics
{
public:
	SignalDiagnostics();
	~SignalDiagnostics();

	void Reset();
	void Observe(const float* samples, std::size_t sampleCount);
	void RecordDecodeResult(int errors, bool pagingBch, int flexPhase, int cycle, int frame,
		float decoderQuality);
	SignalMetrics Snapshot(std::vector<float>* waveform = NULL,
		std::vector<float>* qualityHistory = NULL,
		std::vector<float>* spectrum = NULL,
		std::vector<float>* waterfall = NULL) const;

private:
	SignalDiagnostics(const SignalDiagnostics&);
	SignalDiagnostics& operator=(const SignalDiagnostics&);
	void ObserveWindowLocked(const float* samples, std::size_t sampleCount);

	mutable CRITICAL_SECTION lock_;
	std::vector<float> pendingSamples_;
	bool haveMeasuredWindow_;
	SignalMetrics metrics_;
	std::vector<float> waveform_;
	std::size_t waveformPosition_;
	bool waveformWrapped_;
	std::vector<float> qualityHistory_;
	std::vector<float> spectrum_;
	std::vector<float> waterfall_;
	std::uint64_t spectrumSamplesPending_;
};

// Evaluates all 1,000 legacy custom threshold/centering/resync combinations
// against a recording. It is signal-based and does not replace protocol-level
// A/B validation; the user explicitly chooses whether to apply the suggestion.
CalibrationResult CalibrateLegacySlicer(const std::vector<float>& samples);

// Bounded sliding-window RX quality estimator for PDW's header RX-Q readout.
// Distinguishes BCH-repaired 1-bit/2-bit words from uncorrectable word loss so
// healthy simulcast channels do not monotonically sink from ~92% to ~72% over
// time while genuine word errors and protocol penalties remain prominent.
class DecodeQualityTracker
{
public:
	explicit DecodeQualityTracker(double maxWindowChecks = 500.0);
	~DecodeQualityTracker();

	void Reset();
	double Observe(int errors, bool pagingBch);
	double quality() const;

private:
	DecodeQualityTracker(const DecodeQualityTracker&);
	DecodeQualityTracker& operator=(const DecodeQualityTracker&);

	mutable CRITICAL_SECTION lock_;
	double maxWindowChecks_;
	double weightedErrors_;
	double weightedChecks_;
	double quality_;
};

} // namespace signal
} // namespace pdw

#endif
