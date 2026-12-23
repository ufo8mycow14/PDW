#include "signal_diagnostics.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <thread>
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
}

int main()
{
	using namespace pdw::signal;
	std::vector<float> clean(48000);
	for (std::size_t index = 0; index < clean.size(); ++index)
		clean[index] = ((index / 15) & 1) ? 0.62f : -0.54f;

	SignalDiagnostics diagnostics;
	diagnostics.Observe(&clean[0], clean.size());
	diagnostics.RecordDecodeResult(1, true, 0, 4, 20, 98.0f);
	diagnostics.RecordDecodeResult(2, true, -1, 4, 20, -1.0f);
	diagnostics.RecordDecodeResult(3, true, 3, 4, 21, 94.0f);
	diagnostics.RecordDecodeResult(1, false, 0, 4, 21, -1.0f);
	diagnostics.RecordDecodeResult(10, false, 3, 4, 21, -1.0f);
	diagnostics.RecordDecodeResult(0, false, 2, 4, 21, -1.0f);
	std::vector<float> waveform, history, spectrum, waterfall;
	const SignalMetrics metrics = diagnostics.Snapshot(&waveform, &history, &spectrum, &waterfall);
	Expect(metrics.rmsLevel > 0.5f, "RMS level measured");
	Expect(metrics.clippingPercent == 0.0f, "clean signal is not clipped");
	Expect(metrics.correctedBchBits == 3 && metrics.correctedBchWords == 2, "two repaired words, three corrected bits");
	Expect(metrics.uncorrectableBchWords == 1 && metrics.otherFlaggedChecks == 2,
		"protocol penalties must not masquerade as BCH results");
	Expect(metrics.phaseFlaggedWords[0] == 1 && metrics.phaseFlaggedWords[3] == 1,
		"count affected phase words, not penalty weights");
	Expect(!waveform.empty() && waveform.size() <= 512, "waveform history bounded");
	Expect(history.size() == 2, "quality history recorded");
	Expect(spectrum.size() == 64, "spectrum has bounded frequency bins");
	Expect(!waterfall.empty() && waterfall.size() % 64 == 0 && waterfall.size() <= 64 * 32,
		"waterfall has bounded rows");
	Expect(metrics.sampleCount == clean.size(), "all observed samples counted, including partial window");
	for (std::size_t chunk : {std::size_t(1), std::size_t(23), std::size_t(997),
		std::size_t(4096), std::size_t(32768)})
	{
		SignalDiagnostics split;
		for (std::size_t start = 0; start < clean.size(); start += chunk)
			split.Observe(clean.data() + start, (std::min)(chunk, clean.size() - start));
		std::vector<float> splitWave, splitSpectrum, splitWaterfall;
		const SignalMetrics splitMetrics = split.Snapshot(&splitWave, NULL, &splitSpectrum, &splitWaterfall);
		Expect(splitMetrics.sampleCount == metrics.sampleCount, "chunk-independent sample count");
		Expect(splitMetrics.signalQuality == metrics.signalQuality &&
			splitMetrics.rmsLevel == metrics.rmsLevel && splitMetrics.noiseLevel == metrics.noiseLevel &&
			splitMetrics.eyeOpening == metrics.eyeOpening && splitMetrics.dcOffset == metrics.dcOffset,
			"identical samples must produce identical audio metrics at every callback size");
		Expect(splitWave == waveform && splitSpectrum == spectrum && splitWaterfall == waterfall,
			"waveform and spectrum must not depend on callback size");
		split.Reset();
		Expect(split.Snapshot().sampleCount == 0 && split.Snapshot().signalQuality == 0,
			"reset discards measured and pending windows");
		split.Observe(clean.data(), clean.size());
		Expect(split.Snapshot().signalQuality == metrics.signalQuality, "reset replay reproduces score");
	}

	const CalibrationResult result = CalibrateLegacySlicer(clean);
	Expect(result.thresholdIndex >= 0 && result.thresholdIndex <= 9,
		"calibration threshold range");
	Expect(result.centeringIndex >= 0 && result.centeringIndex <= 9,
		"calibration centering range");
	Expect(result.resyncIndex >= 0 && result.resyncIndex <= 9,
		"calibration resync range");
	Expect(result.score > 50.0f, "clean recording produces useful calibration score");
	Expect(std::fabs(result.measuredDcOffset - 0.04f) < 0.02f,
		"calibration measures DC offset");

	{
		// Regression: DecodeQualityTracker must not monotonically sink from ~92%
		// to ~72% under healthy BCH-repaired simulcast traffic, must flag real
		// uncorrectable word loss below 96%, recover smoothly, and reset cleanly.
		DecodeQualityTracker tracker(500.0);
		for (int i = 0; i < 500; ++i) tracker.Observe(0, true);
		Expect(tracker.quality() > 99.9, "pristine BCH traffic reads 100% RX-Q");

		// Simulate hours of simulcast reception: 20% 1-bit BCH repairs, 2% 2-bit
		// BCH repairs, 0 uncorrectable words (never hitting 51 consecutive zeros).
		for (int i = 0; i < 10000; ++i)
		{
			int errs = 0;
			if (i % 50 == 0) errs = 2;
			else if (i % 5 == 0) errs = 1;
			tracker.Observe(errs, true);
		}
		Expect(tracker.quality() > 96.5 && tracker.quality() < 99.5,
			"healthy BCH-repaired traffic stays high and never sinks to ~72%");

		// Inject a burst of genuine uncorrectable BCH words: RX-Q must drop red (<96%).
		for (int i = 0; i < 120; ++i)
			tracker.Observe((i % 5 == 0) ? 3 : 0, true);
		Expect(tracker.quality() < 92.0,
			"real uncorrectable word loss drops RX-Q below the 96% warning threshold");

		// Recover with healthy traffic (still including routine 1-bit BCH repairs).
		for (int i = 0; i < 2000; ++i)
			tracker.Observe((i % 6 == 0) ? 1 : 0, true);
		Expect(tracker.quality() > 97.5,
			"RX-Q recovers smoothly after a temporary fade without needing 51 zero-error words");

		// Non-BCH protocol penalties retain full impact.
		DecodeQualityTracker protocolTracker(500.0);
		for (int i = 0; i < 100; ++i) protocolTracker.Observe(0, false);
		protocolTracker.Observe(10, false);
		Expect(protocolTracker.quality() < 92.0,
			"non-BCH protocol penalties retain full RX-Q impact");

		tracker.Reset();
		Expect(tracker.quality() == 0.0, "decode quality tracker resets cleanly to 0");

		DecodeQualityTracker concurrent(500.0);
		std::vector<std::thread> workers;
		for (int t = 0; t < 4; ++t)
		{
			workers.emplace_back([&concurrent, t]() {
				for (int i = 0; i < 500; ++i)
				{
					concurrent.Observe((i + t) % 4, (i % 2) == 0);
					const double q = concurrent.quality();
					Expect(q >= 0.0 && q <= 100.0, "concurrent RX-Q remains bounded");
					if (i == 250 && t == 0) concurrent.Reset();
				}
			});
		}
		for (auto& w : workers) w.join();
	}

	std::cout << "Signal diagnostics tests passed\n";
	return 0;
}
