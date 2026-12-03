# Decoder regression fixtures

This directory is reserved for redistributable decoder evidence. A fixture may
be synthetic, redacted, or accompanied by an explicit redistribution licence.
Do not commit recordings of private pager traffic.

Each fixture set will contain:

- the source WAV, SigMF recording, legacy `.rec` file, or raw symbol stream;
- a small metadata file describing sample rate, modulation, baud/symbol rate,
  polarity, signal impairments, and the generator or licence;
- expected legacy output, enhanced output, corrected-bit counts, and candidate
  confidence;
- expected filter matches and published redaction output where applicable.

Minimum coverage before enabling enhanced live decoding:

- POCSAG 512, 1200, and 2400 with numeric, alpha, and tone-only messages;
- FLEX 1600 two-level, 3200 two-level, and 3200/6400 four-level with phases
  A-D represented;
- normal and inverted polarity, DC offset, low amplitude, clipping, timing
  drift, adjacent noise, and buffer-boundary splits;
- serial two-level, serial four-level, WinMM audio, and recording playback;
- filtering, duplicate consolidation, and valid conflict retention.

The first synthetic coverage lives in `audio_signal_core_tests.cpp`,
`signal_recording_core_tests.cpp`, and `rtl_tcp_source_tests.cpp`. It tests
normalization, exhaustive legacy PCM8 equivalence, DC-offset tolerance,
two-level polarity, four-level symbol mapping, preservation of the legacy
FLEX A/C decision, confidence, reset behaviour, POCSAG-like and FLEX-like
signal generation, WAV/SigMF round trips, and FM discriminator/resampling
without using captured traffic.

The `pocsag/synthetic-*-1200.*` sets are the first exact legacy-decoder
fixtures. The whole-application restart test also covers a truncated synthetic
batch followed by digital midscale fill, with no additional phantom pages.
The normal native fixture pads the final batch to 16 codewords using idle words.

The compact fixtures contain deterministic clean POCSAG words generated for this
repository and expected output for alpha, numeric, and tone-only pages.
`pocsag_fixture_tests.cpp` checks the real POCSAG decoder, production BCH,
and emitted address, mode, type, bitrate and text. `pocsag_audio_fixture.cpp`
also feeds these cases through synthetic IQ, the 12,500 Hz filter, audio-rate
conversion and the production paging slicer at 512/1200/2400 baud, in both
polarities. Seven consecutive double-bit repairs must preserve the exact page.

`flex_iq_fixture_tests.cpp` checks generated four-mode FLEX text including
12,500 Hz and interrupted/invalid headers. `receiver-native-exact-text`
checks five known rows from the native PDW executable with a test-only USB
receiver DLL at fast, nominal and delayed callback cadences. Its only log and
generated IQ belong to an isolated synthetic test directory. This is not an
over-the-air reception, physical USB, or exhaustive legacy hardware test.
