#ifndef PDW_AUDIO_SIGNAL_CORE_H
#define PDW_AUDIO_SIGNAL_CORE_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pdw
{
namespace signal
{

// Canonical sample conversion for modern capture backends. The legacy WinMM
// path intentionally remains unchanged until recording-based comparisons exist.
float NormalizePcm8(std::uint8_t sample);
float NormalizePcm16(std::int16_t sample);
float ClampNormalized(float sample);
int LegacyPcm8Value(std::uint8_t sample);

// Track crossing jitter only after a validated frame has locked. Acquisition
// and legacy inputs retain their immediate edge-based clock placement.
double ResyncSymbolClock(double wantedCentre, double currentCentre,
	double symbolPeriod, bool trackLockedFrame);

// Combines PDW's field-tested two-level sign decision with the enhanced
// slicer's inner/outer decision. This keeps legacy FLEX phases A/C on their
// original bit path while enabling four-level phases B/D alongside them.
unsigned char HybridFourLevelSymbol(unsigned char legacyTwoLevelSymbol,
	unsigned char enhancedFourLevelSymbol);

struct AdaptiveSlicerConfig
{
	float dcTrackingRate;
	float envelopeAttackRate;
	float envelopeReleaseRate;
	float minimumEnvelope;

	AdaptiveSlicerConfig();
};

struct AdaptiveSlicerState
{
	float dcOffset;
	float envelope;
	float normalizedLevel;
	float confidence;
};

// Tracks slow DC drift and signal amplitude independently of the protocol
// parser. Symbol numbering matches PDW's existing FLEX frame input: positive
// outer level is 0 and negative outer level is 3.
class AdaptiveSlicer
{
public:
	explicit AdaptiveSlicer(const AdaptiveSlicerConfig& config = AdaptiveSlicerConfig());

	void Reset();
	void ResetClockTrim();
	// A validated FLEX/POCSAG header trains the thresholds at the outer levels.
	// Hold them during its payload so biased data cannot become a DC estimate.
	AdaptiveSlicerState Observe(float sample, bool track = true);
	float CenteredSample(float sample) const;
	float previousCentered() const;
	void UpdatePreviousCentered(float centered);
	double InterpolateZeroCrossing(float previousCenteredSample,
		float currentCentered, long currentIndex) const;
	double ResyncLockedClock(double wantedCentre, double currentCentre,
		double nominalSymbolPeriod, bool trackLockedFrame,
		bool twoLevelModulation = true);
	double AdjustedSymbolPeriod(double nominalSymbolPeriod) const;
	unsigned char SliceTwoLevel(float sample);
	unsigned char SliceFourLevel(float sample);
	unsigned char CurrentTwoLevelSymbol() const;
	unsigned char CurrentFourLevelSymbol() const;
	const AdaptiveSlicerState& state() const;

private:
	AdaptiveSlicerConfig config_;
	AdaptiveSlicerState state_;
	float posRail_;
	float negRail_;
	float recentMax_;
	float recentMin_;
	float prevCentered_;
	bool havePrevCentered_;
	double clockTrimPpm_;
};

// Linear-phase low-pass that band-limits discriminator audio to paging-data
// bandwidth before slicing. FM discriminator noise power rises with the
// square of frequency, so the unfiltered 12.5 kHz discriminator stream is
// dominated by high-frequency noise that no symbol-rate decision needs.
// Filtering is applied only on the enhanced RTL paging route; established
// local audio, serial and compatibility paths never pass through it.
class PagingBasebandFilter
{
public:
	PagingBasebandFilter();

	void Configure(std::uint32_t sampleRate);
	void Reset();
	void Process(float* samples, std::size_t sampleCount);
	float cutoffHz() const;
	unsigned int tapCount() const;
	unsigned int groupDelaySamples() const;

private:
	std::vector<float> coefficients_;
	std::vector<float> history_;
	std::size_t position_;
	float cutoffHz_;
};

} // namespace signal
} // namespace pdw

#endif
