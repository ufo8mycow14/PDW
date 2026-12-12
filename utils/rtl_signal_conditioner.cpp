#include "rtl_signal_conditioner.h"

#include "audio_signal_core.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pdw
{
namespace signal
{

namespace
{
const double PI = 3.1415926535897932384626433832795;

double BesselI0(double value)
{
	double sum = 1.0;
	double term = 1.0;
	const double quarterValueSquared = value * value * 0.25;
	for (unsigned int order = 1; order < 32; ++order)
	{
		term *= quarterValueSquared /
			(static_cast<double>(order) * static_cast<double>(order));
		sum += term;
		if (term <= sum * 1.0e-14) break;
	}
	return sum;
}

double Sinc(double value)
{
	if (std::fabs(value) < 1.0e-12) return 1.0;
	const double angle = PI * value;
	return std::sin(angle) / angle;
}

float ClampCutoff(float cutoffHz, std::uint32_t inputSampleRate,
	std::uint32_t outputSampleRate)
{
	const float limitingRate = static_cast<float>((std::min)(inputSampleRate,
		outputSampleRate));
	const float maximumCutoff = limitingRate * 0.45f;
	return (std::max)(10.0f, (std::min)(cutoffHz, maximumCutoff));
}

unsigned int EstimateTapCount(std::uint32_t inputSampleRate,
	std::uint32_t outputSampleRate, float cutoffHz, float attenuationDb,
	float transitionBandwidthHz = 0.0f)
{
	const double stopBandEdge = 0.5 * static_cast<double>((std::min)(
		inputSampleRate, outputSampleRate));
	double transitionHz = (std::max)(100.0,
		stopBandEdge - static_cast<double>(cutoffHz));
	if (transitionBandwidthHz > 0.0f)
	{
		transitionHz = (std::max)(100.0, (std::min)(transitionHz,
			static_cast<double>(transitionBandwidthHz)));
	}
	const double estimate = (static_cast<double>(attenuationDb) - 8.0) *
		static_cast<double>(inputSampleRate) / (14.36 * transitionHz);
	unsigned int taps = static_cast<unsigned int>(std::ceil((std::max)(31.0, estimate)));
	if (taps > 511) taps = 511;
	if ((taps & 1U) == 0) ++taps;
	if (taps > 511) taps = 511;
	return taps;
}

std::uint32_t ChooseDemodulatorRate(std::uint32_t iqSampleRate,
	std::uint32_t audioSampleRate, std::uint32_t nfmCutoffHz)
{
	std::uint64_t requested = 96000;
	requested = (std::max)(requested, static_cast<std::uint64_t>(audioSampleRate));
	requested = (std::max)(requested, static_cast<std::uint64_t>(nfmCutoffHz) * 4U);
	requested = (std::min)(requested, static_cast<std::uint64_t>(iqSampleRate));
	return static_cast<std::uint32_t>(requested);
}
}

PolyphaseFirResampler::PolyphaseFirResampler()
	: inputSampleRate_(1), outputSampleRate_(1), tapCount_(31),
	  halfTapCount_(15), phaseCount_(64), nextOutputIndex_(0),
	  nextOutputRemainder_(0), readOffset_(0)
{
	BuildPhaseBank(0.45f, 60.0f);
}

void PolyphaseFirResampler::Configure(std::uint32_t inputSampleRate,
	std::uint32_t outputSampleRate, float cutoffHz,
	float stopBandAttenuationDb, unsigned int phaseCount,
	float transitionBandwidthHz)
{
	inputSampleRate_ = inputSampleRate ? inputSampleRate : 1;
	outputSampleRate_ = outputSampleRate ? outputSampleRate : inputSampleRate_;
	phaseCount_ = (std::max)(static_cast<unsigned int>(8),
		(std::min)(phaseCount, static_cast<unsigned int>(256)));
	stopBandAttenuationDb = (std::max)(30.0f,
		(std::min)(stopBandAttenuationDb, 100.0f));
	cutoffHz = ClampCutoff(cutoffHz, inputSampleRate_, outputSampleRate_);
	tapCount_ = EstimateTapCount(inputSampleRate_, outputSampleRate_, cutoffHz,
		stopBandAttenuationDb, transitionBandwidthHz);
	halfTapCount_ = tapCount_ / 2;
	BuildPhaseBank(cutoffHz, stopBandAttenuationDb);
	Reset();
}

void PolyphaseFirResampler::BuildPhaseBank(float cutoffHz,
	float stopBandAttenuationDb)
{
	coefficients_.assign(static_cast<std::size_t>(phaseCount_) * tapCount_, 0.0f);
	const double normalizedCutoff = static_cast<double>(cutoffHz) /
		static_cast<double>(inputSampleRate_);
	double beta = 0.0;
	if (stopBandAttenuationDb > 50.0f)
		beta = 0.1102 * (static_cast<double>(stopBandAttenuationDb) - 8.7);
	else if (stopBandAttenuationDb >= 21.0f)
		beta = 0.5842 * std::pow(static_cast<double>(stopBandAttenuationDb) - 21.0, 0.4) +
			0.07886 * (static_cast<double>(stopBandAttenuationDb) - 21.0);
	const double windowScale = BesselI0(beta);

	for (unsigned int phase = 0; phase < phaseCount_; ++phase)
	{
		const double fraction = static_cast<double>(phase) /
			static_cast<double>(phaseCount_);
		double coefficientSum = 0.0;
		for (unsigned int tap = 0; tap < tapCount_; ++tap)
		{
			const double offset = static_cast<double>(static_cast<int>(tap) -
				static_cast<int>(halfTapCount_)) - fraction;
			const double windowPosition = tapCount_ > 1
				? (2.0 * static_cast<double>(tap) /
					static_cast<double>(tapCount_ - 1) - 1.0)
				: 0.0;
			const double windowArgument = (std::max)(0.0,
				1.0 - windowPosition * windowPosition);
			const double window = BesselI0(beta * std::sqrt(windowArgument)) /
				windowScale;
			const double coefficient = 2.0 * normalizedCutoff *
				Sinc(2.0 * normalizedCutoff * offset) * window;
			coefficients_[static_cast<std::size_t>(phase) * tapCount_ + tap] =
				static_cast<float>(coefficient);
			coefficientSum += coefficient;
		}
		if (std::fabs(coefficientSum) > std::numeric_limits<double>::epsilon())
		{
			for (unsigned int tap = 0; tap < tapCount_; ++tap)
				coefficients_[static_cast<std::size_t>(phase) * tapCount_ + tap] =
					static_cast<float>(coefficients_[static_cast<std::size_t>(phase) *
						tapCount_ + tap] / coefficientSum);
		}
	}
}

void PolyphaseFirResampler::Reset()
{
	nextOutputIndex_ = 0;
	nextOutputRemainder_ = 0;
	readOffset_ = 0;
	buffer_.clear();
}

void PolyphaseFirResampler::Process(const ComplexSample* samples,
	std::size_t sampleCount, std::vector<ComplexSample>& output, bool realOnly)
{
	if (!samples || sampleCount == 0) return;
	if (readOffset_ == buffer_.size())
	{
		buffer_.clear();
		readOffset_ = 0;
	}
	buffer_.insert(buffer_.end(), samples, samples + sampleCount);

	const std::size_t activeSamples = buffer_.size() - readOffset_;
	if (activeSamples == 0) return;
	const std::int64_t lastAvailableIndex = static_cast<std::int64_t>(activeSamples) - 1;
	const std::uint64_t inRate = static_cast<std::uint64_t>(inputSampleRate_);
	const std::uint64_t outRate = static_cast<std::uint64_t>(outputSampleRate_);
	const std::int64_t stride = static_cast<std::int64_t>(inRate / outRate);
	const std::uint64_t remainder = inRate % outRate;
	for (;;)
	{
		std::int64_t centerIndex = nextOutputIndex_;
		if (centerIndex + static_cast<std::int64_t>(halfTapCount_) >
			lastAvailableIndex) break;

		const double fractionalPart = static_cast<double>(nextOutputRemainder_) /
			static_cast<double>(outRate);
		unsigned int phase = static_cast<unsigned int>(std::floor(
			fractionalPart * phaseCount_ + 0.5));
		if (phase >= phaseCount_)
		{
			phase = 0;
			++centerIndex;
			if (centerIndex + static_cast<std::int64_t>(halfTapCount_) >
				lastAvailableIndex) break;
		}

		float sumI = 0.0f;
		float sumQ = 0.0f;
		const std::size_t coefficientBase = static_cast<std::size_t>(phase) *
			tapCount_;
		const std::int64_t firstSampleOffset = centerIndex -
			static_cast<std::int64_t>(halfTapCount_);
		const unsigned int firstTap = static_cast<unsigned int>((std::min)(
			static_cast<std::int64_t>(tapCount_),
			(std::max)(std::int64_t(0), -firstSampleOffset)));
		if (firstTap < tapCount_)
		{
			const ComplexSample* sample = &buffer_[readOffset_ +
				static_cast<std::size_t>(firstSampleOffset + firstTap)];
			const float* coefficient = &coefficients_[coefficientBase + firstTap];
			const unsigned int count = tapCount_ - firstTap;
			unsigned int idx = 0;
			if (realOnly)
			{
				float i0 = 0.0f, i1 = 0.0f, i2 = 0.0f, i3 = 0.0f;
				for (; idx + 4 <= count; idx += 4)
				{
					i0 += sample[idx].i * coefficient[idx];
					i1 += sample[idx + 1].i * coefficient[idx + 1];
					i2 += sample[idx + 2].i * coefficient[idx + 2];
					i3 += sample[idx + 3].i * coefficient[idx + 3];
				}
				sumI = (i0 + i1) + (i2 + i3);
				for (; idx < count; ++idx)
					sumI += sample[idx].i * coefficient[idx];
			}
			else
			{
				float i0 = 0.0f, i1 = 0.0f, i2 = 0.0f, i3 = 0.0f;
				float q0 = 0.0f, q1 = 0.0f, q2 = 0.0f, q3 = 0.0f;
				for (; idx + 4 <= count; idx += 4)
				{
					const float c0 = coefficient[idx];
					const float c1 = coefficient[idx + 1];
					const float c2 = coefficient[idx + 2];
					const float c3 = coefficient[idx + 3];
					i0 += sample[idx].i * c0;
					q0 += sample[idx].q * c0;
					i1 += sample[idx + 1].i * c1;
					q1 += sample[idx + 1].q * c1;
					i2 += sample[idx + 2].i * c2;
					q2 += sample[idx + 2].q * c2;
					i3 += sample[idx + 3].i * c3;
					q3 += sample[idx + 3].q * c3;
				}
				sumI = (i0 + i1) + (i2 + i3);
				sumQ = (q0 + q1) + (q2 + q3);
				for (; idx < count; ++idx)
				{
					const float c = coefficient[idx];
					sumI += sample[idx].i * c;
					sumQ += sample[idx].q * c;
				}
			}
		}
		ComplexSample filtered;
		filtered.i = sumI;
		filtered.q = sumQ;
		output.push_back(filtered);
		// Exact integer-ratio stepping rebased against the active buffer keeps
		// resampling phase drift-free over arbitrarily long continuous runs.
		nextOutputIndex_ += stride;
		nextOutputRemainder_ += remainder;
		if (nextOutputRemainder_ >= outRate)
		{
			++nextOutputIndex_;
			nextOutputRemainder_ -= outRate;
		}
	}

	const std::int64_t earliestNeeded = nextOutputIndex_ -
		static_cast<std::int64_t>(halfTapCount_) - 2;
	if (earliestNeeded > 0)
	{
		const std::size_t currentActive = buffer_.size() - readOffset_;
		const std::size_t removeCount = static_cast<std::size_t>((std::min)(
			static_cast<std::uint64_t>(earliestNeeded),
			static_cast<std::uint64_t>(currentActive)));
		readOffset_ += removeCount;
		nextOutputIndex_ -= static_cast<std::int64_t>(removeCount);
		if (readOffset_ == buffer_.size())
		{
			buffer_.clear();
			readOffset_ = 0;
		}
		else if (readOffset_ >= 4096 && readOffset_ * 2 >= buffer_.size())
		{
			buffer_.erase(buffer_.begin(), buffer_.begin() + readOffset_);
			readOffset_ = 0;
		}
	}
}

std::uint32_t PolyphaseFirResampler::inputSampleRate() const
{
	return inputSampleRate_;
}

std::uint32_t PolyphaseFirResampler::outputSampleRate() const
{
	return outputSampleRate_;
}

unsigned int PolyphaseFirResampler::tapCount() const
{
	return tapCount_;
}

unsigned int PolyphaseFirResampler::phaseCount() const
{
	return phaseCount_;
}

RtlSignalConditioner::RtlSignalConditioner()
	: iqSampleRate_(1024000), audioSampleRate_(48000), nfmCutoffHz_(DefaultNfmBandwidthHz),
	  demodulatorSampleRate_(96000), channelFilterEnabled_(false), havePreviousIq_(false)
{
	previousIq_.i = 0.0f;
	previousIq_.q = 0.0f;
	Configure(iqSampleRate_, audioSampleRate_, nfmCutoffHz_);
}

RtlSignalConditioner::RtlSignalConditioner(std::uint32_t iqSampleRate,
	std::uint32_t audioSampleRate, std::uint32_t nfmCutoffHz)
	: iqSampleRate_(iqSampleRate), audioSampleRate_(audioSampleRate),
	  nfmCutoffHz_(nfmCutoffHz), demodulatorSampleRate_(96000),
	  channelFilterEnabled_(false), havePreviousIq_(false)
{
	previousIq_.i = 0.0f;
	previousIq_.q = 0.0f;
	Configure(iqSampleRate, audioSampleRate, nfmCutoffHz);
}

void RtlSignalConditioner::Configure(std::uint32_t iqSampleRate,
	std::uint32_t audioSampleRate, std::uint32_t nfmCutoffHz,
	const RadioProcessingSettings& processing)
{
	processing_ = processing;
	NormalizeRadioProcessingSettings(processing_);
	iqSampleRate_ = iqSampleRate ? iqSampleRate : 1024000;
	audioSampleRate_ = audioSampleRate && audioSampleRate <= iqSampleRate_
		? audioSampleRate : 48000;
	nfmCutoffHz_ = (std::max)(static_cast<std::uint32_t>(5000),
		(std::min)(static_cast<std::uint32_t>(25000), nfmCutoffHz));
	if (processing_.demodulation == RADIO_WFM) nfmCutoffHz_ = processing_.wfmCutoffHz;
	if (processing_.demodulation == RADIO_AM) nfmCutoffHz_ = processing_.amCutoffHz;
	demodulatorSampleRate_ = ChooseDemodulatorRate(iqSampleRate_,
		audioSampleRate_, nfmCutoffHz_);

	const float iqCutoff = (std::min)(static_cast<float>(nfmCutoffHz_),
		static_cast<float>(demodulatorSampleRate_) * 0.40f);
	iqResampler_.Configure(iqSampleRate_, demodulatorSampleRate_, iqCutoff);

	// The decimation stage rejects aliases around demodulatorSampleRate_, but
	// its transition band extends to 0.5 * demodulatorSampleRate_ (48 kHz).
	// Apply a steep linear-phase complex channel filter at the intermediate
	// rate before the non-linear atan2 discriminator so adjacent-channel energy
	// and wideband RF noise cannot trigger FM threshold phase clicks.
	channelFilterEnabled_ = processing_.demodulation != RADIO_WFM &&
		demodulatorSampleRate_ >= 32000;
	if (channelFilterEnabled_)
	{
		const float desiredCutoff = processing_.demodulation == RADIO_AM
			? static_cast<float>(nfmCutoffHz_)
			: (std::max)(6800.0f, static_cast<float>(nfmCutoffHz_) * 0.60f);
		const float channelCutoff = (std::min)(desiredCutoff,
			static_cast<float>(demodulatorSampleRate_) * 0.40f);
		const float channelTransition = (std::max)(2000.0f,
			(std::min)(4000.0f, channelCutoff * 0.48f));
		channelFilter_.Configure(demodulatorSampleRate_, demodulatorSampleRate_,
			channelCutoff, 60.0f, 8, channelTransition);
	}
	const std::uint32_t limitingAudioRate = (std::min)(demodulatorSampleRate_,
		audioSampleRate_);
	const float audioCutoff = (std::min)(processing_.demodulation == RADIO_WFM
		? 15000.0f : static_cast<float>(nfmCutoffHz_),
		static_cast<float>(limitingAudioRate) * 0.42f);
	audioResampler_.Configure(demodulatorSampleRate_, audioSampleRate_, audioCutoff);
	audioProcessor_.Configure(audioSampleRate_, processing_);
	squelch_.Configure(demodulatorSampleRate_, processing_);
	Reset();
}

void RtlSignalConditioner::Reset()
{
	iqResampler_.Reset();
	channelFilter_.Reset();
	audioResampler_.Reset();
	previousIq_.i = 0.0f;
	previousIq_.q = 0.0f;
	havePreviousIq_ = false;
	havePendingI_ = false;
	pendingI_ = 0;
	amCarrier_ = 0.0f;
	rfNoiseFloor_ = 0.02f;
	rfAvgEnvelope_ = 0.0f;
	heldDemod_ = 0.0f;
	audioProcessor_.Reset();
	squelch_.Reset();
}

void RtlSignalConditioner::ProcessUnsignedIq(const unsigned char* iqBytes,
	std::size_t byteCount, std::vector<float>& audio)
{
	audio.clear();
	if (!iqBytes || !byteCount) return;

	struct ByteLut
	{
		float values[256];
		ByteLut()
		{
			for (int index = 0; index < 256; ++index)
				values[index] = (static_cast<float>(index) - 127.5f) * (1.0f / 128.0f);
		}
	};
	static const ByteLut kByteLut;

	const std::size_t totalBytesWithPending = byteCount + (havePendingI_ ? 1u : 0u);
	const std::size_t pairCount = totalBytesWithPending / 2u;
	inputScratch_.resize(pairCount);
	std::size_t byte = 0;
	std::size_t outPair = 0;
	if (havePendingI_ && byte < byteCount)
	{
		inputScratch_[outPair].i = kByteLut.values[pendingI_];
		inputScratch_[outPair].q = kByteLut.values[iqBytes[byte++]];
		++outPair;
		havePendingI_ = false;
	}
	const std::size_t remainingPairs = (byteCount - byte) / 2u;
	if (remainingPairs > 0)
	{
		ComplexSample* dst = &inputScratch_[outPair];
		const unsigned char* src = iqBytes + byte;
		for (std::size_t index = 0; index < remainingPairs; ++index)
		{
			dst[index].i = kByteLut.values[src[index * 2]];
			dst[index].q = kByteLut.values[src[index * 2 + 1]];
		}
		byte += remainingPairs * 2u;
	}
	if (byte < byteCount)
	{
		pendingI_ = iqBytes[byte];
		havePendingI_ = true;
	}
	if (inputScratch_.empty()) return;

	if (channelFilterEnabled_)
	{
		decimatedIqScratch_.clear();
		decimatedIqScratch_.reserve(static_cast<std::size_t>(
			static_cast<std::uint64_t>(inputScratch_.size()) *
			demodulatorSampleRate_ / iqSampleRate_ + 2u));
		iqResampler_.Process(&inputScratch_[0], inputScratch_.size(), decimatedIqScratch_);
		if (decimatedIqScratch_.empty()) return;
		filteredIqScratch_.clear();
		filteredIqScratch_.reserve(decimatedIqScratch_.size());
		channelFilter_.Process(&decimatedIqScratch_[0], decimatedIqScratch_.size(),
			filteredIqScratch_);
	}
	else
	{
		filteredIqScratch_.clear();
		filteredIqScratch_.reserve(static_cast<std::size_t>(
			static_cast<std::uint64_t>(inputScratch_.size()) *
			demodulatorSampleRate_ / iqSampleRate_ + 2u));
		iqResampler_.Process(&inputScratch_[0], inputScratch_.size(), filteredIqScratch_);
	}
	if (filteredIqScratch_.empty()) return;

	const std::size_t iqCount = filteredIqScratch_.size();
	const std::size_t demodCount = havePreviousIq_ ? iqCount : (iqCount - 1u);
	if (demodCount == 0)
	{
		previousIq_ = filteredIqScratch_[0];
		havePreviousIq_ = true;
		return;
	}
	discriminatorScratch_.resize(demodCount);
	const bool isAm = processing_.demodulation == RADIO_AM;
	const bool isNfm = processing_.demodulation == RADIO_NFM;
	const bool squelchEnabled = processing_.squelchEnabled;
	// Express discriminator output as a fraction of the configured NFM cutoff.
	const float discriminatorScale = static_cast<float>(
		static_cast<double>(demodulatorSampleRate_) /
		(2.0 * PI * static_cast<double>(nfmCutoffHz_)));
	const float amAlpha = isAm
		? (1.0f - std::exp(-2.0f * static_cast<float>(PI) * 20.0f /
			static_cast<float>(demodulatorSampleRate_)))
		: 0.0f;
	// Scale envelope and noise-floor time constants by demodulatorSampleRate_
	// so simulcast anti-phase null attenuation stays active across full
	// multi-frame bursts and slow (0.5-2 Hz) tower beat fades instead of
	// letting rfNoiseFloor_ climb into the steady FM carrier after ~0.3 s.
	const float demodRate = static_cast<float>(demodulatorSampleRate_);
	const float nfDownAlpha = isNfm
		? (1.0f - std::exp(-1.0f / (demodRate * 0.005f)))
		: 0.0f;
	const float nfUpAlpha = isNfm
		? (1.0f - std::exp(-1.0f / (demodRate * 10.0f)))
		: 0.0f;
	const float envAttackAlpha = isNfm
		? (1.0f - std::exp(-1.0f / (demodRate * 0.001f)))
		: 0.0f;
	const float envReleaseAlpha = isNfm
		? (1.0f - std::exp(-1.0f / (demodRate * 0.080f)))
		: 0.0f;

	std::size_t writeIndex = 0;
	for (std::size_t index = 0; index < iqCount; ++index)
	{
		const ComplexSample current = filteredIqScratch_[index];
		const float currentEnv = (isAm || isNfm)
			? std::sqrt(current.i * current.i + current.q * current.q)
			: 0.0f;
		if (isNfm)
		{
			const float envAlpha = (currentEnv > rfAvgEnvelope_) ? envAttackAlpha : envReleaseAlpha;
			rfAvgEnvelope_ += envAlpha * (currentEnv - rfAvgEnvelope_);
			if (currentEnv < rfNoiseFloor_)
			{
				rfNoiseFloor_ += nfDownAlpha * (currentEnv - rfNoiseFloor_);
			}
			else if (currentEnv < rfAvgEnvelope_ * 0.75f)
			{
				// Only allow slow upward noise-floor adaptation during
				// fluctuating noise, never while locked onto a constant-
				// envelope active FM carrier.
				rfNoiseFloor_ += nfUpAlpha * (currentEnv - rfNoiseFloor_);
			}
		}
		const bool gateOpen = squelchEnabled ? squelch_.Observe(current.i, current.q) : true;
		if (havePreviousIq_)
		{
			ComplexSample demodulated;
			if (isAm)
			{
				amCarrier_ += amAlpha * (currentEnv - amCarrier_);
				demodulated.i = currentEnv - amCarrier_;
			}
			else
			{
				const float cross = previousIq_.i * current.q - previousIq_.q * current.i;
				const float dot = previousIq_.i * current.i + previousIq_.q * current.q;
				float d = std::atan2f(cross, dot) * discriminatorScale;
				if (isNfm)
				{
					// Limit Rice/simulcast 2-pi phase clicks before the post-detection
					// FIR resampler so +/-48 kHz impulses cannot smear across symbols,
					// and attenuate deep anti-phase simulcast envelope nulls toward 0.0
					// rather than holding stale polarity across alternating Sync-1 edges.
					d = (std::max)(-1.15f, (std::min)(1.15f, d));
					const float activeFloor = (std::max)(0.004f, rfNoiseFloor_ * 2.2f);
					if (rfAvgEnvelope_ > activeFloor)
					{
						const float prevEnv = std::sqrt(
							previousIq_.i * previousIq_.i + previousIq_.q * previousIq_.q);
						const float minPairEnv = (std::min)(currentEnv, prevEnv);
						const float ratio = minPairEnv / (rfAvgEnvelope_ * 0.20f);
						if (ratio < 1.0f)
						{
							d *= ratio * ratio;
						}
					}
					heldDemod_ = 0.0f;
				}
				demodulated.i = d;
			}
			demodulated.q = squelchEnabled && gateOpen ? 1.0f : 0.0f;
			discriminatorScratch_[writeIndex++] = demodulated;
		}
		previousIq_ = current;
		havePreviousIq_ = true;
	}

	resampledAudioScratch_.clear();
	resampledAudioScratch_.reserve(static_cast<std::size_t>(
		static_cast<std::uint64_t>(discriminatorScratch_.size()) *
		audioSampleRate_ / demodulatorSampleRate_ + 2u));
	audioResampler_.Process(&discriminatorScratch_[0], discriminatorScratch_.size(),
		resampledAudioScratch_, !squelchEnabled);
	const std::size_t outCount = resampledAudioScratch_.size();
	audio.resize(outCount);
	for (std::size_t index = 0; index < outCount; ++index)
		audio[index] = ClampNormalized(resampledAudioScratch_[index].i);
	audioProcessor_.Process(audio);
	if (squelchEnabled)
		for (std::size_t index = 0; index < outCount; ++index)
			if (resampledAudioScratch_[index].q < 0.5f) audio[index] = 0.0f;
}

std::uint32_t RtlSignalConditioner::demodulatorSampleRate() const
{
	return demodulatorSampleRate_;
}

unsigned int RtlSignalConditioner::iqFilterTapCount() const
{
	return iqResampler_.tapCount();
}

unsigned int RtlSignalConditioner::audioFilterTapCount() const
{
	return audioResampler_.tapCount();
}

} // namespace signal
} // namespace pdw
