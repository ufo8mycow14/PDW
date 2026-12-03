#include "audio_signal_core.h"

#include <algorithm>
#include <cmath>

namespace pdw
{
namespace signal
{

namespace
{
float Clamp(float value, float minimum, float maximum)
{
	return std::max(minimum, std::min(maximum, value));
}
}

float NormalizePcm8(std::uint8_t sample)
{
	return ClampNormalized((static_cast<int>(sample) - 128) / 128.0f);
}

int LegacyPcm8Value(std::uint8_t sample)
{
	return static_cast<int>(sample) - 128;
}

double ResyncSymbolClock(double wantedCentre, double currentCentre,
	double symbolPeriod, bool trackLockedFrame)
{
	if (!trackLockedFrame || currentCentre == -1 || symbolPeriod <= 0)
		return wantedCentre;
	// Compare phase modulo one symbol: an edge can refer to the centre
	// after the pending sample. Never jump a full symbol or follow one
	// noisy crossing all the way away from the established sampling eye.
	double error = wantedCentre - currentCentre;
	error -= std::floor(error / symbolPeriod + 0.5) * symbolPeriod;
	return currentCentre + 0.08 * error;
}

unsigned char HybridFourLevelSymbol(unsigned char legacyTwoLevelSymbol,
	unsigned char enhancedFourLevelSymbol)
{
	const bool legacyPositive = legacyTwoLevelSymbol < 2;
	const bool enhancedOuter = enhancedFourLevelSymbol == 0 || enhancedFourLevelSymbol == 3;
	if (legacyPositive) return enhancedOuter ? 0 : 1;
	return enhancedOuter ? 3 : 2;
}

float NormalizePcm16(std::int16_t sample)
{
	return ClampNormalized(static_cast<float>(sample) / 32768.0f);
}

float ClampNormalized(float sample)
{
	if (std::isnan(sample)) return 0.0f;
	return Clamp(sample, -1.0f, 1.0f);
}

AdaptiveSlicerConfig::AdaptiveSlicerConfig()
	// Track symmetric positive and negative outer FSK rails so carrier/simulcast
	// DC offsets settle rapidly during preamble without letting random 2-level
	// or 4-level payload symbol runs shift the decision midpoint.
	: dcTrackingRate(0.00025f),
	  envelopeAttackRate(0.03f),
	  envelopeReleaseRate(0.00025f),
	  minimumEnvelope(0.02f)
{
}

AdaptiveSlicer::AdaptiveSlicer(const AdaptiveSlicerConfig& config)
	: config_(config),
	  posRail_(config.minimumEnvelope),
	  negRail_(-config.minimumEnvelope),
	  recentMax_(0.0f),
	  recentMin_(0.0f),
	  prevCentered_(0.0f),
	  havePrevCentered_(false),
	  clockTrimPpm_(0.0)
{
	Reset();
}

void AdaptiveSlicer::Reset()
{
	state_.dcOffset = 0.0f;
	state_.envelope = config_.minimumEnvelope;
	state_.normalizedLevel = 0.0f;
	state_.confidence = 0.0f;
	posRail_ = config_.minimumEnvelope;
	negRail_ = -config_.minimumEnvelope;
	recentMax_ = 0.0f;
	recentMin_ = 0.0f;
	prevCentered_ = 0.0f;
	havePrevCentered_ = false;
	clockTrimPpm_ = 0.0;
}

void AdaptiveSlicer::ResetClockTrim()
{
	clockTrimPpm_ = 0.0;
}

AdaptiveSlicerState AdaptiveSlicer::Observe(float sample, bool track)
{
	sample = ClampNormalized(sample);
	if (track)
	{
		recentMax_ = std::max(sample, recentMax_ - 0.002f);
		recentMin_ = std::min(sample, recentMin_ + 0.002f);
		const bool activeModulation = (recentMax_ - recentMin_) >=
			(config_.minimumEnvelope * 1.5f);

		const float currentMid = 0.5f * (posRail_ + negRail_);
		const float currentHalf = std::max(config_.minimumEnvelope,
			0.5f * (posRail_ - negRail_));

		if (sample > posRail_ || (state_.confidence > 0.25f &&
			sample > currentMid + 0.55f * currentHalf))
		{
			// Symmetric tracking inside the upper outer-rail zone averages out
			// zero-mean discriminator noise instead of riding noise peaks.
			float step = config_.envelopeAttackRate * (sample - posRail_);
			if (state_.confidence > 0.25f)
				step = Clamp(step, -0.04f, 0.04f);
			posRail_ += step;
		}
		else if (activeModulation)
		{
			posRail_ += config_.envelopeReleaseRate * (sample - posRail_);
		}

		if (sample < negRail_ || (state_.confidence > 0.25f &&
			sample < currentMid - 0.55f * currentHalf))
		{
			float step = config_.envelopeAttackRate * (sample - negRail_);
			if (state_.confidence > 0.25f)
				step = Clamp(step, -0.04f, 0.04f);
			negRail_ += step;
		}
		else if (activeModulation)
		{
			negRail_ += config_.envelopeReleaseRate * (sample - negRail_);
		}

		const float midpoint = 0.5f * (posRail_ + negRail_);
		const float halfSpan = std::max(config_.minimumEnvelope,
			0.5f * (posRail_ - negRail_));
		posRail_ = midpoint + halfSpan;
		negRail_ = midpoint - halfSpan;
		state_.dcOffset = midpoint;
		state_.envelope = halfSpan;
	}

	state_.normalizedLevel = Clamp((sample - state_.dcOffset) / state_.envelope, -1.5f, 1.5f);
	state_.confidence = Clamp((state_.envelope - config_.minimumEnvelope) /
		(0.14f - config_.minimumEnvelope), 0.0f, 1.0f);
	return state_;
}

float AdaptiveSlicer::CenteredSample(float sample) const
{
	return ClampNormalized(sample) - state_.dcOffset;
}

float AdaptiveSlicer::previousCentered() const
{
	return prevCentered_;
}

void AdaptiveSlicer::UpdatePreviousCentered(float centered)
{
	prevCentered_ = centered;
	havePrevCentered_ = true;
}

double AdaptiveSlicer::InterpolateZeroCrossing(float previousCenteredSample,
	float currentCentered, long currentIndex) const
{
	if (!havePrevCentered_) return static_cast<double>(currentIndex);
	const double delta = static_cast<double>(currentCentered) -
		static_cast<double>(previousCenteredSample);
	if (std::fabs(delta) < 1.0e-6) return static_cast<double>(currentIndex);
	// Project linearly from previous sample (currentIndex - 1) to 0.0 crossing
	// so Schmitt-trigger hysteresis never introduces timing phase lag.
	const double fraction = Clamp(
		static_cast<float>(-static_cast<double>(previousCenteredSample) / delta),
		0.0f, 1.0f);
	return static_cast<double>(currentIndex - 1) + fraction;
}

double AdaptiveSlicer::ResyncLockedClock(double wantedCentre,
	double currentCentre, double nominalSymbolPeriod, bool trackLockedFrame,
	bool twoLevelModulation)
{
	const double effectivePeriod = AdjustedSymbolPeriod(nominalSymbolPeriod);
	if (!trackLockedFrame || currentCentre == -1 || effectivePeriod <= 0.0)
		return wantedCentre;
	double error = wantedCentre - currentCentre;
	error -= std::floor(error / effectivePeriod + 0.5) * effectivePeriod;
	// Critically-damped 2nd-order timing loop:
	// - 2-FSK: alpha=0.10, beta=1200 ppm/symbol (zeta ~ 0.9, 20-edge lock)
	// - 4-FSK: alpha=0.05, beta=400 ppm/symbol (zeta ~ 0.9, 40-edge lock) so
	//   asymmetric +3/-1 zero crossings (+/-0.25 symbol) average out cleanly
	//   without perturbing the narrow 4-level sampling eye.
	const double phaseGain = twoLevelModulation ? 0.08 : 0.05;
	const double rateGainPpm = twoLevelModulation ? 450.0 : 250.0;
	const double ppmDelta = rateGainPpm * (error / nominalSymbolPeriod);
	clockTrimPpm_ = std::max(-1500.0, std::min(1500.0, clockTrimPpm_ + ppmDelta));
	return currentCentre + phaseGain * error;
}

double AdaptiveSlicer::AdjustedSymbolPeriod(double nominalSymbolPeriod) const
{
	if (nominalSymbolPeriod <= 0.0) return nominalSymbolPeriod;
	return nominalSymbolPeriod * (1.0 + clockTrimPpm_ * 1.0e-6);
}

unsigned char AdaptiveSlicer::SliceTwoLevel(float sample)
{
	Observe(sample);
	return CurrentTwoLevelSymbol();
}

unsigned char AdaptiveSlicer::SliceFourLevel(float sample)
{
	Observe(sample);
	return CurrentFourLevelSymbol();
}

unsigned char AdaptiveSlicer::CurrentTwoLevelSymbol() const
{
	return state_.normalizedLevel >= 0.0f ? 0 : 3;
}

unsigned char AdaptiveSlicer::CurrentFourLevelSymbol() const
{
	const float level = state_.normalizedLevel;
	if (level >= 2.0f / 3.0f) return 0;
	if (level >= 0.0f) return 1;
	if (level >= -2.0f / 3.0f) return 2;
	return 3;
}

const AdaptiveSlicerState& AdaptiveSlicer::state() const
{
	return state_;
}

PagingBasebandFilter::PagingBasebandFilter()
	: position_(0), cutoffHz_(0.0f)
{
	Configure(44100);
}

void PagingBasebandFilter::Configure(std::uint32_t sampleRate)
{
	const std::uint32_t rate = sampleRate ? sampleRate : 44100;
	const unsigned int taps = 41;
	cutoffHz_ = (std::min)(4000.0f, static_cast<float>(rate) * 0.42f);
	coefficients_.assign(taps, 0.0f);
	const double centre = (static_cast<double>(taps) - 1.0) / 2.0;
	const double normalized = 2.0 * static_cast<double>(cutoffHz_) /
		static_cast<double>(rate);
	double sum = 0.0;
	for (unsigned int tap = 0; tap < taps; ++tap)
	{
		const double offset = static_cast<double>(tap) - centre;
		const double sinc = offset == 0.0 ? normalized :
			std::sin(3.14159265358979323846 * normalized * offset) /
			(3.14159265358979323846 * offset);
		const double window = 0.5 - 0.5 * std::cos(
			2.0 * 3.14159265358979323846 * static_cast<double>(tap) /
			static_cast<double>(taps - 1));
		coefficients_[tap] = static_cast<float>(sinc * window);
		sum += coefficients_[tap];
	}
	if (std::fabs(sum) > 0.0)
		for (unsigned int tap = 0; tap < taps; ++tap)
			coefficients_[tap] = static_cast<float>(coefficients_[tap] / sum);
	Reset();
}

void PagingBasebandFilter::Reset()
{
	history_.assign(coefficients_.size() * 2, 0.0f);
	position_ = 0;
}

void PagingBasebandFilter::Process(float* samples, std::size_t sampleCount)
{
	const std::size_t taps = coefficients_.size();
	if (!samples || taps == 0 || history_.size() != taps * 2) return;
	const float* const coeff = &coefficients_[0];
	std::size_t pos = position_;
	for (std::size_t index = 0; index < sampleCount; ++index)
	{
		const float clamped = ClampNormalized(samples[index]);
		history_[pos] = clamped;
		history_[pos + taps] = clamped;
		// Mirrored 2*taps ring buffer keeps the oldest..newest window contiguous at
		// history_[pos + 1 .. pos + taps]; symmetric linear-phase taps eliminate
		// per-tap modulo divisions and enable 4-way SIMD float accumulation.
		const float* const hist = &history_[pos + 1];
		if (++pos == taps) pos = 0;

		float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
		std::size_t tap = 0;
		for (; tap + 4 <= taps; tap += 4)
		{
			s0 += coeff[tap] * hist[tap];
			s1 += coeff[tap + 1] * hist[tap + 1];
			s2 += coeff[tap + 2] * hist[tap + 2];
			s3 += coeff[tap + 3] * hist[tap + 3];
		}
		float total = (s0 + s1) + (s2 + s3);
		for (; tap < taps; ++tap)
			total += coeff[tap] * hist[tap];
		samples[index] = ClampNormalized(total);
	}
	position_ = pos;
}

float PagingBasebandFilter::cutoffHz() const
{
	return cutoffHz_;
}

unsigned int PagingBasebandFilter::tapCount() const
{
	return static_cast<unsigned int>(coefficients_.size());
}

unsigned int PagingBasebandFilter::groupDelaySamples() const
{
	return coefficients_.empty() ? 0 :
		static_cast<unsigned int>((coefficients_.size() - 1) / 2);
}

} // namespace signal
} // namespace pdw
