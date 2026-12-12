#include "audio_signal_core.h"
#include "decoder_audio_adapter.h"

#include <cmath>
#include <limits>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{
void Expect(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
		std::exit(1);
	}
}

void Warm(pdw::signal::AdaptiveSlicer& slicer, float value, int count = 200)
{
	for (int i = 0; i < count; ++i) slicer.Observe(value);
}

// Exercise symbol-duration runs, rather than one sample per alternating level.
// Tracking the random data's short-term mean as DC corrupts the inner/outer
// decision even when the waveform has no noise and the sign bit is correct.
unsigned FourLevelSequenceErrors(unsigned baud, float dc)
{
	pdw::signal::AdaptiveSlicer slicer;
	const double samplesPerSymbol = 44100.0 / baud;
	const float levels[] = { 0.375f, 0.125f, -0.125f, -0.375f };
	std::uint32_t random = 554;
	unsigned errors = 0;
	for (unsigned symbol = 0; symbol < 4352; ++symbol)
	{
		random = random * 1664525u + 1013904223u;
		const unsigned expected = symbol < 256 ? (symbol & 1 ? 0 : 3) : random >> 30;
		const unsigned start = static_cast<unsigned>(symbol * samplesPerSymbol);
		const unsigned end = static_cast<unsigned>((symbol + 1) * samplesPerSymbol);
		const float value = levels[expected] + dc;
		for (unsigned sample = start; sample < end; ++sample)
		{
			slicer.Observe(value);
			if (symbol >= 256 && sample == (start + end) / 2 &&
				slicer.CurrentFourLevelSymbol() != expected) ++errors;
		}
	}
	return errors;
}
}

int main()
{
	using pdw::signal::HybridFourLevelSymbol;
	Expect(HybridFourLevelSymbol(0, 0) == 0, "legacy positive plus enhanced outer maps to symbol 0");
	Expect(HybridFourLevelSymbol(0, 1) == 1, "legacy positive plus enhanced inner maps to symbol 1");
	Expect(HybridFourLevelSymbol(3, 2) == 2, "legacy negative plus enhanced inner maps to symbol 2");
	Expect(HybridFourLevelSymbol(3, 3) == 3, "legacy negative plus enhanced outer maps to symbol 3");
	for (unsigned char enhanced = 0; enhanced < 4; ++enhanced)
	{
		Expect(HybridFourLevelSymbol(0, enhanced) < 2,
			"hybrid symbol must preserve the positive legacy phase bit");
		Expect(HybridFourLevelSymbol(3, enhanced) >= 2,
			"hybrid symbol must preserve the negative legacy phase bit");
	}
	using namespace pdw::signal;

	Expect(ResyncSymbolClock(29, 15, 28, false) == 29,
		"legacy and acquisition timing retain immediate edge placement");
	Expect(ResyncSymbolClock(29, -1, 28, true) == 29,
		"an uninitialised clock acquires directly");
	Expect(std::fabs(ResyncSymbolClock(43, 15, 28, true) - 15) < 1e-9,
		"a whole-symbol phase difference must not skip a symbol");
	Expect(std::fabs(ResyncSymbolClock(47, 15, 28, true) -
		ResyncSymbolClock(19, 15, 28, true)) < 1e-9,
		"locked timing correction is independent of the edge's symbol number");
	Expect(ResyncSymbolClock(26, 15, 28, true) > 15 &&
		ResyncSymbolClock(26, 15, 28, true) < 16,
		"a noisy late edge must not pull the sample outside the established eye");

	Expect(std::fabs(NormalizePcm8(0) + 1.0f) < 0.0001f, "PCM8 minimum");
	Expect(std::fabs(NormalizePcm8(128)) < 0.0001f, "PCM8 midpoint");
	Expect(NormalizePcm8(255) > 0.99f, "PCM8 maximum");
	Expect(std::fabs(NormalizePcm16(-32768) + 1.0f) < 0.0001f, "PCM16 minimum");
	Expect(NormalizePcm16(32767) > 0.999f, "PCM16 maximum");
	Expect(ClampNormalized(5.0f) == 1.0f, "positive clamp");
	Expect(ClampNormalized(-5.0f) == -1.0f, "negative clamp");
	Expect(ClampNormalized(std::numeric_limits<float>::quiet_NaN()) == 0.0f, "NaN clamps safely to zero");
	Expect(ClampNormalized(std::numeric_limits<float>::infinity()) == 1.0f, "+Inf clamps to +1");
	Expect(ClampNormalized(-std::numeric_limits<float>::infinity()) == -1.0f, "-Inf clamps to -1");
	{
		DecoderAudioAdapter adapter;
		const float nonFinite[] = {
			std::numeric_limits<float>::quiet_NaN(),
			std::numeric_limits<float>::infinity(),
			-std::numeric_limits<float>::infinity(),
			0.25f
		};
		std::vector<float> adapted;
		bool reset = false;
		Expect(adapter.Process(nonFinite, 4, 48000, true, adapted, reset), "adapter processes non-finite input");
		for (float sample : adapted)
			Expect(std::isfinite(sample) && sample >= -1.0f && sample <= 1.0f, "adapter output remains finite and bounded");
	}
	for (int sample = 0; sample <= 255; ++sample)
		Expect(LegacyPcm8Value(static_cast<std::uint8_t>(sample)) == sample - 128,
			"legacy PCM8 conversion is exhaustive and deterministic");

	AdaptiveSlicer twoLevel;
	for (int i = 0; i < 300; ++i)
	{
		const float dc = 0.18f;
		const float level = (i & 1) ? dc + 0.45f : dc - 0.45f;
		const unsigned char expected = (i & 1) ? 0 : 3;
		Expect(twoLevel.SliceTwoLevel(level) == expected,
			"two-level slicing with DC offset");
	}
	Expect(twoLevel.state().confidence > 0.5f, "signal confidence rises");

	AdaptiveSlicer fourLevel;
	// Train amplitude/DC tracking using the outer levels, then verify all four
	// equally spaced FLEX symbols. The legacy decoder's 0/3 polarity is kept.
	for (int i = 0; i < 500; ++i)
		fourLevel.Observe((i & 1) ? 0.9f : -0.7f);
	Expect(fourLevel.SliceFourLevel(0.9f) == 0, "four-level outer positive");
	Expect(fourLevel.SliceFourLevel(0.37f) == 1, "four-level inner positive");
	Expect(fourLevel.SliceFourLevel(-0.17f) == 2, "four-level inner negative");
	Expect(fourLevel.SliceFourLevel(-0.7f) == 3, "four-level outer negative");

	AdaptiveSlicer resetTest;
	Warm(resetTest, 0.8f);
	resetTest.Reset();
	Expect(resetTest.state().dcOffset == 0.0f, "reset DC offset");
	Expect(resetTest.state().confidence == 0.0f, "reset confidence");
	for (unsigned baud : { 1600u, 3200u })
		for (float offset : { -0.32f, -0.18f, -0.05f, 0.0f, 0.05f, 0.18f, 0.32f })
		{
			const unsigned errors = FourLevelSequenceErrors(baud, offset);
			if (errors) std::cerr << "Four-level clean sequence: baud=" << baud
				<< " DC=" << offset << " symbol errors=" << errors << '\n';
			Expect(errors == 0, "clean four-level data must not move its own decision thresholds across large DC offsets");
		}

	{
		// Same-sign FSK rails (matching -3 kHz live simulcast/LO carrier offset)
		// plus long flat 0x1fffff idle run and single-sample impulse spike.
		AdaptiveSlicer simulcastSlicer;
		for (int sym = 0; sym < 160; ++sym)
		{
			const float level = (sym & 1) ? -0.10f : -0.50f; // midpoint -0.30, span +/-0.20
			for (int s = 0; s < 28; ++s) simulcastSlicer.Observe(level, true);
		}
		// Inject a single-sample noise impulse during sync; outer envelope must not blow up.
		simulcastSlicer.Observe(0.95f, true);
		Expect(std::fabs(simulcastSlicer.state().dcOffset + 0.30f) < 0.04f,
			"dual-rail slicer converges to -0.30 same-sign DC offset");
		// Long solid idle run (all negative outer rail) must not collapse positive rail.
		for (int s = 0; s < 5000; ++s) simulcastSlicer.Observe(-0.50f, true);
		Expect(simulcastSlicer.SliceTwoLevel(-0.12f) == 0 &&
			simulcastSlicer.SliceTwoLevel(-0.48f) == 3,
			"flat idle run must not collapse dual-rail slicing thresholds");

		// Sub-sample zero-crossing interpolation removes hysteresis phase delay
		// both on direct 2-sample straddles and when hysteresis triggers several
		// samples after the actual 0.0 crossing.
		simulcastSlicer.UpdatePreviousCentered(-0.05f);
		const double crossing = simulcastSlicer.InterpolateZeroCrossing(
			simulcastSlicer.previousCentered(), 0.15f, 100);
		Expect(std::fabs(crossing - 99.25) < 0.001,
			"linear zero-crossing interpolation finds exact fractional sample");
		{
			AdaptiveSlicer rampSlicer;
			rampSlicer.UpdatePreviousCentered(-0.03f, 20);
			rampSlicer.UpdatePreviousCentered(0.01f, 21);  // true 0.0 crossing at 20.75
			rampSlicer.UpdatePreviousCentered(0.04f, 22);
			rampSlicer.UpdatePreviousCentered(0.08f, 23);  // hysteresis triggers 2 samples late
			const double delayedCrossing = rampSlicer.InterpolateZeroCrossing(0.04f, 0.08f, 23);
			Expect(std::fabs(delayedCrossing - 20.75) < 0.001,
				"true zero-crossing tracker recovers exact 0.0 crossing after hysteresis delay");
			rampSlicer.ShiftSampleOrigin(22.0); // buffer boundary shift -> crossing at -1.25
			const double crossBufferCrossing = rampSlicer.InterpolateZeroCrossing(0.04f, 0.08f, 1);
			Expect(std::fabs(crossBufferCrossing + 1.25) < 0.001,
				"true zero-crossing tracker preserves accuracy across audio buffer boundaries");
		}

		// 2nd-order locked symbol clock converges on -554 ppm and +800 ppm rate drift.
		for (double truePpm : { -554.0, 800.0 })
		{
			AdaptiveSlicer clockSlicer;
			const double nominal = 44100.0 / 1600.0;
			const double actual = nominal * (1.0 + truePpm * 1.0e-6);
			double centre = 0.5 * actual;
			for (int edge = 1; edge <= 400; ++edge)
			{
				const double edgePos = edge * 2.0 * actual;
				while (centre < edgePos)
					centre += clockSlicer.AdjustedSymbolPeriod(nominal);
				const double wanted = edgePos + 0.5 * clockSlicer.AdjustedSymbolPeriod(nominal);
				centre = clockSlicer.ResyncLockedClock(wanted, centre, nominal, true);
			}
			const double recoveredPpm =
				(clockSlicer.AdjustedSymbolPeriod(nominal) / nominal - 1.0) * 1.0e6;
			Expect(std::fabs(recoveredPpm - truePpm) < 40.0,
				"2nd-order symbol clock tracks large sample-rate PPM drift");
		}

		// Mid-symbol simulcast phase-click outliers (+/-0.45 symbol from eye)
		// must not wind up clockTrimPpm or cause a 1-bit mid-frame cycle slip.
		{
			AdaptiveSlicer simulcastClock;
			const double nominal = 44100.0 / 1600.0;
			double centre = 0.5 * nominal;
			for (int sym = 1; sym <= 2816; ++sym)
			{
				const double trueEdge = sym * nominal;
				while (centre < trueEdge)
					centre += simulcastClock.AdjustedSymbolPeriod(nominal);
				if ((sym % 64) >= 20 && (sym % 64) <= 26)
				{
					// Simulated 7-symbol destructive simulcast fade producing mid-bit clicks
					const double clickWanted = centre + ((sym & 1) ? 0.46 : -0.46) * nominal;
					centre = simulcastClock.ResyncLockedClock(clickWanted, centre, nominal, true);
				}
				else
				{
					const double cleanWanted = trueEdge + 0.5 * simulcastClock.AdjustedSymbolPeriod(nominal);
					centre = simulcastClock.ResyncLockedClock(cleanWanted, centre, nominal, true);
				}
				const double expectedCentre = (sym + 0.5) * nominal;
				Expect(std::fabs(centre - expectedCentre) < 0.25 * nominal,
					"simulcast phase clicks must never slip symbol timing across a 2816-symbol frame");
			}
			const double postFadePpm =
				(simulcastClock.AdjustedSymbolPeriod(nominal) / nominal - 1.0) * 1.0e6;
			Expect(std::fabs(postFadePpm) < 25.0,
				"simulcast phase clicks must not wind up symbol rate trim");
		}
	}

	{
		PagingBasebandFilter filter;
		Expect(filter.tapCount() == 41, "paging baseband filter tap count");
		Expect(filter.groupDelaySamples() == 20, "paging baseband filter group delay");
		Expect(std::fabs(filter.cutoffHz() - 4000.0f) < 0.01f, "paging baseband filter cutoff");
		std::vector<float> dc(400, 0.4f);
		filter.Process(dc.data(), dc.size());
		Expect(std::fabs(dc.back() - 0.4f) < 0.005f, "paging baseband filter preserves DC level");
		auto sineGain = [](double hz) {
			PagingBasebandFilter f;
			std::vector<float> samples(8820);
			for (std::size_t i = 0; i < samples.size(); ++i)
				samples[i] = static_cast<float>(std::sin(2.0 * 3.141592653589793 * hz * i / 44100.0));
			const auto tailEnergy = [&samples]() {
				double energy = 0.0;
				for (std::size_t index = samples.size() - 2000; index < samples.size(); ++index)
				{
					const double sample = samples[index];
					energy += sample * sample;
				}
				return energy;
			};
			const double inputEnergy = tailEnergy();
			f.Process(samples.data(), samples.size());
			return std::sqrt(tailEnergy() / inputEnergy);
		};
		Expect(sineGain(1000.0) > 0.9, "paging baseband filter passes symbol-rate energy");
		Expect(sineGain(3200.0) > 0.5, "paging baseband filter covers 3200-symbol/s content");
		Expect(sineGain(9000.0) < 0.2, "paging baseband filter rejects discriminator hiss");
		std::vector<float> charged(100, 0.8f);
		filter.Process(charged.data(), charged.size());
		filter.Reset();
		std::vector<float> zeros(100, 0.0f);
		filter.Process(zeros.data(), zeros.size());
		for (float value : zeros) Expect(value == 0.0f, "paging baseband filter reset clears history");
	}

	{
		AdaptiveSlicer slicer;
		for (int i = 0; i < 400; ++i)
			slicer.Observe((i & 1) ? 0.32f : -0.32f, true);
		Expect(slicer.QuantizeSymbolReliability(0.32f) >= 160,
			"full-rail FSK symbol receives high soft reliability");
		Expect(slicer.QuantizeSymbolReliability(0.02f) <= 20,
			"simulcast-null collapsed symbol receives low soft reliability");
	}

	{
		// Regression: after bNoMoreData / bEmpty_Frame unlocks AdaptiveSlicer,
		// up to 1.6 s of constant one-sided FLEX idle fill (+0.30 +/- 0.025 FM
		// noise) must not collapse the opposite rail or drag dcOffset onto the
		// idle carrier before the next back-to-back FLEX Sync-1 arrives.
		AdaptiveSlicer idleSlicer;
		for (int sym = 0; sym < 120; ++sym)
		{
			const float level = (sym & 1) ? 0.30f : -0.30f;
			for (int s = 0; s < 28; ++s) idleSlicer.Observe(level, true);
		}
		Expect(std::fabs(idleSlicer.state().dcOffset) < 0.02f &&
			idleSlicer.state().envelope > 0.27f,
			"baseline alternating FLEX preamble establishes +/-0.30 rails");
		std::uint32_t rng = 1234567u;
		for (int s = 0; s < 88200; ++s)
		{
			rng = rng * 1664525u + 1013904223u;
			const float noise = ((static_cast<float>((rng >> 16) & 0xFFFFu) / 32767.5f) - 1.0f) * 0.025f;
			idleSlicer.Observe(0.30f + noise, true);
		}
		Expect(std::fabs(idleSlicer.state().dcOffset) < 0.04f,
			"noisy one-sided FLEX idle fill must not drag dcOffset onto the idle rail");
		Expect(idleSlicer.state().envelope > 0.24f,
			"noisy one-sided FLEX idle fill must not collapse the opposite rail");
		Expect(idleSlicer.SliceTwoLevel(0.28f) == 0 && idleSlicer.SliceTwoLevel(-0.28f) == 3,
			"back-to-back Sync-1 immediately after noisy idle fill must slice cleanly");

		// Regression: wideband unkeyed discriminator noise (+/-0.60) inflating
		// slicer rails must contract cleanly onto +/-0.30 FSK Sync-1 symbols.
		AdaptiveSlicer noiseSlicer;
		for (int sym = 0; sym < 64; ++sym)
		{
			const float level = (sym & 1) ? 0.62f : -0.62f;
			for (int s = 0; s < 16; ++s) noiseSlicer.Observe(level, true);
		}
		for (int sym = 0; sym < 24; ++sym)
		{
			const float level = (sym & 1) ? 0.30f : -0.30f;
			for (int s = 0; s < 28; ++s) noiseSlicer.Observe(level, true);
		}
		Expect(noiseSlicer.state().envelope < 0.38f &&
			std::fabs(noiseSlicer.state().dcOffset) < 0.03f,
			"noise-inflated slicer rails must recover quickly on +/-0.30 FSK preamble");
	}

	{
		// Regression: PolyphaseFirResampler exact integer-ratio stepping must
		// match identically across arbitrary chunk boundaries and repeated rebasing.
		PolyphaseFirResampler whole;
		PolyphaseFirResampler chunked;
		whole.Configure(256000, 96000, 16000.0f);
		chunked.Configure(256000, 96000, 16000.0f);
		std::vector<ComplexSample> input(32768);
		for (std::size_t i = 0; i < input.size(); ++i)
		{
			const double angle = 2.0 * 3.141592653589793 * 1200.0 * static_cast<double>(i) / 256000.0;
			input[i].i = static_cast<float>(std::cos(angle));
			input[i].q = static_cast<float>(std::sin(angle));
		}
		std::vector<ComplexSample> wholeOut, chunkedOut, part;
		whole.Process(input.data(), input.size(), wholeOut);
		for (std::size_t offset = 0; offset < input.size(); offset += 521)
		{
			part.clear();
			const std::size_t n = std::min<std::size_t>(521, input.size() - offset);
			chunked.Process(input.data() + offset, n, part);
			chunkedOut.insert(chunkedOut.end(), part.begin(), part.end());
		}
		Expect(wholeOut.size() == chunkedOut.size() && wholeOut.size() > 12000,
			"rebased polyphase resampler preserves exact output length across chunks");
		for (std::size_t i = 0; i < wholeOut.size(); ++i)
		{
			Expect(wholeOut[i].i == chunkedOut[i].i && wholeOut[i].q == chunkedOut[i].q,
				"rebased polyphase resampler is bit-identical across chunk boundaries");
		}
	}

	std::cout << "audio signal core tests passed\n";
	return 0;
}
