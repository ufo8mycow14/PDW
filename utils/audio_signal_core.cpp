#include "audio_signal_core.h"

#include <algorithm>
#include <cmath>
#include <cstring>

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
	  haveLastZeroCrossing_(false),
	  lastZeroCrossingPos_(0.0),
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
	haveLastZeroCrossing_ = false;
	lastZeroCrossingPos_ = 0.0;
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

		const float currentMid = 0.5f * (posRail_ + negRail_);
		const float currentHalf = std::max(config_.minimumEnvelope,
			0.5f * (posRail_ - negRail_));
		// Require genuine bipolar excursions around the midpoint (or a large
		// span change after retuning) before releasing rails inward. One-sided
		// constant FLEX idle fill with small FM discriminator noise must never
		// collapse the opposite rail and drag dcOffset onto the idle carrier.
		const float recentSpan = recentMax_ - recentMin_;
		const bool crossesMid = (recentMax_ > currentMid) && (recentMin_ < currentMid);
		const bool strongModulation = recentSpan >= std::max(
			config_.minimumEnvelope * 3.0f, currentHalf * 0.50f);
		const bool activeModulation = recentSpan >= (config_.minimumEnvelope * 1.5f) &&
			(crossesMid || strongModulation);
		// When both recent peaks sit well inside the current rails while crossing
		// midpoint (e.g. transitioning from wideband unkeyed noise to a clean FSK
		// preamble), contract both rails faster so Sync-1 locks cleanly without
		// disturbing normal 4-FSK outer-rail tracking.
		const bool railsOverexpanded = crossesMid &&
			(recentMax_ < currentMid + 0.70f * currentHalf) &&
			(recentMin_ > currentMid - 0.70f * currentHalf);
		const float releaseRate = railsOverexpanded
			? (config_.envelopeReleaseRate * 10.0f)
			: config_.envelopeReleaseRate;

		if (sample > posRail_ || (state_.confidence > 0.25f &&
			sample > currentMid + 0.55f * currentHalf))
		{
			// Fast outward attack grabs true signal amplitude immediately, while
			// gentler inward settling inside the outer zone keeps positive and
			// negative rails balanced when stepping down from wideband noise.
			const float rate = (sample >= posRail_)
				? config_.envelopeAttackRate
				: (config_.envelopeAttackRate * 0.25f);
			float step = rate * (sample - posRail_);
			if (state_.confidence > 0.25f)
				step = Clamp(step, -0.04f, 0.04f);
			posRail_ += step;
		}
		else if (activeModulation)
		{
			posRail_ += releaseRate * (recentMax_ - posRail_);
		}

		if (sample < negRail_ || (state_.confidence > 0.25f &&
			sample < currentMid - 0.55f * currentHalf))
		{
			const float rate = (sample <= negRail_)
				? config_.envelopeAttackRate
				: (config_.envelopeAttackRate * 0.25f);
			float step = rate * (sample - negRail_);
			if (state_.confidence > 0.25f)
				step = Clamp(step, -0.04f, 0.04f);
			negRail_ += step;
		}
		else if (activeModulation)
		{
			negRail_ += releaseRate * (recentMin_ - negRail_);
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

void AdaptiveSlicer::UpdatePreviousCentered(float centered, long currentIndex)
{
	if (havePrevCentered_ &&
		((prevCentered_ <= 0.0f && centered > 0.0f) ||
		 (prevCentered_ >= 0.0f && centered < 0.0f)))
	{
		const double delta = static_cast<double>(centered) -
			static_cast<double>(prevCentered_);
		const double fraction = (std::fabs(delta) >= 1.0e-6)
			? Clamp(static_cast<float>(-static_cast<double>(prevCentered_) / delta),
				0.0f, 1.0f)
			: 0.5;
		lastZeroCrossingPos_ = static_cast<double>(currentIndex - 1) + fraction;
		haveLastZeroCrossing_ = true;
	}
	prevCentered_ = centered;
	havePrevCentered_ = true;
}

void AdaptiveSlicer::ShiftSampleOrigin(double deltaSamples)
{
	if (haveLastZeroCrossing_)
	{
		lastZeroCrossingPos_ -= deltaSamples;
		if (lastZeroCrossingPos_ < -12.0) haveLastZeroCrossing_ = false;
	}
}

double AdaptiveSlicer::InterpolateZeroCrossing(float previousCenteredSample,
	float currentCentered, long currentIndex) const
{
	// Hysteresis triggers a few samples after the waveform actually crossed 0.0,
	// so prefer the true interpolated 0.0 crossing recorded on sign change when
	// it occurred within the recent edge window.
	if (haveLastZeroCrossing_ &&
		static_cast<double>(currentIndex) >= lastZeroCrossingPos_ &&
		(static_cast<double>(currentIndex) - lastZeroCrossingPos_) <= 12.0)
	{
		return lastZeroCrossingPos_;
	}
	if (!havePrevCentered_) return static_cast<double>(currentIndex);
	const double delta = static_cast<double>(currentCentered) -
		static_cast<double>(previousCenteredSample);
	if (std::fabs(delta) < 1.0e-6) return static_cast<double>(currentIndex);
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
	// In 2-FSK all genuine +/-outer transitions cross at the exact symbol boundary;
	// mid-symbol crossings (> 0.40 symbol from the established eye) come from
	// brief simulcast carrier-cancellation clicks and are ignored completely so
	// they cannot nudge phase or wind up clockTrimPpm_. (4-FSK retains full range
	// because +3/-1 asymmetric crossings sit +/-0.25 symbol off midpoint.)
	if (twoLevelModulation && std::fabs(error) > 0.40 * effectivePeriod)
	{
		return currentCentre;
	}
	// Critically-damped 2nd-order timing loop:
	// - 2-FSK: alpha=0.08, beta=450 ppm/symbol
	// - 4-FSK: alpha=0.05, beta=250 ppm/symbol so asymmetric +3/-1 zero
	//   crossings (+/-0.25 symbol) average out cleanly without perturbing the
	//   narrow 4-level sampling eye.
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

std::uint8_t AdaptiveSlicer::QuantizeSymbolReliability(float centeredSample) const
{
	if (state_.confidence < 0.25f) return 0;
	const float denom = std::max(config_.minimumEnvelope, state_.envelope);
	const float scaled = (std::fabs(centeredSample) / denom) * 170.0f;
	const int rounded = static_cast<int>(Clamp(scaled, 1.0f, 255.0f) + 0.5f);
	return static_cast<std::uint8_t>(std::max(1, std::min(255, rounded)));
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

namespace
{
thread_local std::uint8_t g_currentPagingSymbolReliability = 0;
thread_local bool g_hasStagedCodewordReliability = false;
thread_local std::uint8_t g_stagedCodewordReliability[32] = {};

int PopCount10(int value)
{
	int count = 0;
	for (int bit = 0; bit < 10; ++bit)
	{
		count += (value & 1);
		value >>= 1;
	}
	return count;
}

bool IsValidExtendedBchCodeword(const char cand[32], const unsigned int ecsTable[25])
{
	int ecc = 0;
	int acc = 0;
	int parity = 0;
	for (int i = 0; i <= 20; ++i)
	{
		if (cand[i] == 1)
		{
			ecc ^= static_cast<int>(ecsTable[i]);
			parity ^= 1;
		}
	}
	for (int i = 21; i <= 30; ++i)
	{
		acc = (acc << 1) ^ (cand[i] == 1 ? 1 : 0);
	}
	if ((ecc ^ acc) != 0) return false;
	return ((parity + PopCount10(ecc)) & 1) == (cand[31] == 1 ? 1 : 0);
}

int CanonicalHardDecodeBch3221(char cand[32],
	const unsigned int bchTable[1025],
	const unsigned int ecsTable[25])
{
	int ecc = 0;
	int acc = 0;
	int errors = 0;
	int parity = 0;
	for (int i = 0; i <= 20; ++i)
	{
		if (cand[i] == 1)
		{
			ecc ^= static_cast<int>(ecsTable[i]);
			parity ^= 1;
		}
	}
	for (int i = 21; i <= 30; ++i)
	{
		acc = (acc << 1) ^ (cand[i] == 1 ? 1 : 0);
	}
	const int synd = ecc ^ acc;
	if (synd != 0)
	{
		const unsigned int entry = bchTable[synd & 0x3ff];
		if (entry != 0)
		{
			const int b1 = static_cast<int>(entry & 0x1fu);
			const int b2 = static_cast<int>((entry >> 5) & 0x1fu);
			if (b2 != 0x1f)
			{
				cand[b2] ^= 1;
				ecc ^= static_cast<int>(ecsTable[b2]);
				parity ^= 1;
			}
			if (b1 != 0x1f)
			{
				cand[b1] ^= 1;
				ecc ^= static_cast<int>(ecsTable[b1]);
				parity ^= 1;
			}
			for (int j = 0; j < 10; ++j)
			{
				cand[21 + j] = static_cast<char>((ecc >> (9 - j)) & 1);
			}
			errors = static_cast<int>(entry >> 12);
		}
		else
		{
			return 3;
		}
	}
	parity = (parity + PopCount10(ecc)) & 1;
	if (parity != cand[31])
	{
		if (errors <= 1)
		{
			cand[31] = static_cast<char>(parity);
			++errors;
		}
		else
		{
			return 3;
		}
	}
	return std::min(3, errors);
}
} // namespace

void SetCurrentPagingSymbolReliability(std::uint8_t reliability)
{
	g_currentPagingSymbolReliability = reliability;
}

std::uint8_t CurrentPagingSymbolReliability()
{
	return g_currentPagingSymbolReliability;
}

void StageCodewordReliability(const std::uint8_t reliability[32])
{
	if (!reliability)
	{
		g_hasStagedCodewordReliability = false;
		return;
	}
	bool anyNonZero = false;
	for (int i = 0; i < 32; ++i)
	{
		g_stagedCodewordReliability[i] = reliability[i];
		if (reliability[i] != 0) anyNonZero = true;
	}
	g_hasStagedCodewordReliability = anyNonZero;
}

void ClearStagedCodewordReliability()
{
	g_hasStagedCodewordReliability = false;
}

void ClearPagingSoftReliability()
{
	g_currentPagingSymbolReliability = 0;
	g_hasStagedCodewordReliability = false;
	std::memset(g_stagedCodewordReliability, 0, sizeof(g_stagedCodewordReliability));
}

bool TrySoftRecoverBch3221(
	const char rawOb[32],
	char currentOb[32],
	int currentErrors,
	const std::uint8_t reliability[32],
	const unsigned int bchTable[1025],
	const unsigned int ecsTable[25])
{
	if (!rawOb || !currentOb || !reliability || !bchTable || !ecsTable) return false;
	if (currentErrors < 2) return false;

	int order[32];
	for (int i = 0; i < 32; ++i) order[i] = i;
	std::sort(order, order + 32, [&](int a, int b) {
		return reliability[a] < reliability[b];
	});

	const int medianRel = static_cast<int>(reliability[order[16]]);
	// Require an active, well-formed FSK eye across at least 25 of the 32 symbols
	// so Half-Normal AWGN noise and unmodulated idle blocks cannot false-accept.
	if (medianRel < 115) return false;
	if (static_cast<int>(reliability[order[7]]) * 100 < medianRel * 74) return false;
	if (static_cast<int>(reliability[order[0]]) * 10 > medianRel * 6) return false;

	int secondPenalty = 1000000;
	char canonicalHard[32] = {};
	if (currentErrors == 2)
	{
		// Extended BCH(32,21,6) has d_min=6, so 51.7% of 4-bit erasure patterns
		// collide with a 2-bit syndrome of another codeword (4+2=6, even parity).
		// Reconstruct the full 32-bit canonical codeword (including check/parity bits)
		// and only challenge a 2-bit hard correction when it flips high-eye bits.
		int hardEcc = 0;
		int hardPar = 0;
		for (int i = 0; i <= 20; ++i)
		{
			canonicalHard[i] = currentOb[i];
			if (canonicalHard[i] == 1)
			{
				hardEcc ^= static_cast<int>(ecsTable[i]);
				hardPar ^= 1;
			}
		}
		for (int j = 0; j < 10; ++j)
		{
			canonicalHard[21 + j] = static_cast<char>((hardEcc >> (9 - j)) & 1);
		}
		canonicalHard[31] = static_cast<char>((hardPar + PopCount10(hardEcc)) & 1);

		int hardPenalty = 0;
		for (int i = 0; i < 32; ++i)
		{
			if (canonicalHard[i] != rawOb[i])
			{
				hardPenalty += static_cast<int>(reliability[i]);
			}
		}
		if (hardPenalty * 100 <= medianRel * 115) return false;
		secondPenalty = hardPenalty;
	}

	const int kErasures = 5;
	int bestPenalty = 1000000;
	char bestWord[32] = {};
	bool haveBest = false;

	for (int mask = 1; mask < (1 << kErasures); ++mask)
	{
		char cand[32];
		std::memcpy(cand, rawOb, 32);
		for (int b = 0; b < kErasures; ++b)
		{
			if ((mask & (1 << b)) != 0) cand[order[b]] ^= 1;
		}
		if (CanonicalHardDecodeBch3221(cand, bchTable, ecsTable) > 2 ||
			!IsValidExtendedBchCodeword(cand, ecsTable))
		{
			continue;
		}
		if (currentErrors == 2 && std::memcmp(cand, canonicalHard, 32) == 0)
		{
			continue;
		}

		int hammingDist = 0;
		int penalty = 0;
		for (int i = 0; i < 32; ++i)
		{
			if (cand[i] != rawOb[i])
			{
				++hammingDist;
				penalty += static_cast<int>(reliability[i]);
			}
		}
		if (hammingDist < 3 || hammingDist > 4) continue;

		if (haveBest && std::memcmp(cand, bestWord, 32) == 0)
		{
			if (penalty < bestPenalty) bestPenalty = penalty;
			continue;
		}

		if (!haveBest || penalty < bestPenalty)
		{
			if (haveBest) secondPenalty = std::min(secondPenalty, bestPenalty);
			bestPenalty = penalty;
			std::memcpy(bestWord, cand, 32);
			haveBest = true;
		}
		else if (penalty < secondPenalty)
		{
			secondPenalty = penalty;
		}
	}

	if (haveBest && bestPenalty * 100 < medianRel * 95 &&
		(secondPenalty - bestPenalty) * 100 > medianRel * 45)
	{
		std::memcpy(currentOb, bestWord, 32);
		return true;
	}
	return false;
}

bool TrySoftRecoverStagedBch3221(
	const char rawOb[32],
	char currentOb[32],
	int currentErrors,
	const unsigned int bchTable[1025],
	const unsigned int ecsTable[25])
{
	if (!g_hasStagedCodewordReliability) return false;
	const bool recovered = TrySoftRecoverBch3221(
		rawOb, currentOb, currentErrors, g_stagedCodewordReliability, bchTable, ecsTable);
	g_hasStagedCodewordReliability = false;
	return recovered;
}

} // namespace signal
} // namespace pdw
