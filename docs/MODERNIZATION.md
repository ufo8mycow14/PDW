# PDW modernization roadmap

PDW has reliable, field-tested decoder logic coupled to a legacy Win32
interface and hardware model. Modernization is therefore incremental: preserve
known decoding behaviour, establish repeatable evidence, and change one
boundary at a time.

## v6 design decisions

The common operator tasks are following the newest message, deciding whether
a split is a line wrap or a missing part, and reviewing events without
publishing them. These led to three changes:

| Need | Implementation | Trade-off |
| --- | --- | --- |
| Follow two feeds without a falling or partially painted row | Batch each routed block, prepend to a bounded circular view, copy a coherent viewport for painting. Preserve message boundaries across source lines and wrap only for display. | Oldest rows age out. A reader stays anchored until the row is evicted. Find excludes blocks whose last line has aged out. |
| Separate reception issues from software buffering | Keep FLEX headers and explicit numbering in separate bounded state machines. Carry original, joined and incomplete state through one routing path. Show queue and assembly counters without retaining message text. | Only matching parts complete immediately. A missing part remains pending until timeout, conflict, reset or shutdown. |
| Review incidents without a service or another database | Share typed time and assembly predicates and an arrival boundary between native History, export and the opt-in loopback API. Embed the browser assets in the native executable. | Find works without storage; long-term review requires explicit retention. The browser never controls capture. |

History and Find use a shared dialog-unit grid. The review surface keeps
search, detail and navigation together. Storage changes and deletion live
in a separate modal with validation and explicit Apply. A short-lived
SQLite read statement holds the anchor stable during each page request,
not between requests. The marker lets a paused reader retain a fixed
UTC cutoff and ignore later inserts without copying the archive, pinning
the write-ahead log for the life of a window or changing schema. Deletions
and aliases are deliberately not frozen. Existing API clients can opt out
by continuing to omit `review`.

An additional decoder runtime, network service or Electron host would increase
deployment and data exposure without addressing observed reception, ordering
or search problems. Keep the x86 driver boundary, measure the bounded work
queues, and use the [data flow](../README.md#architecture) for changes.

## Non-negotiable compatibility boundaries

- Ship one product as `PDW v6.0.0 2026 Release.exe`, with architecture-matched x64
  and Win32 applications inside one guided installer, one settings experience,
  and one consolidated message stream. Retain portable packages; do not create
  separate legacy/enhanced editions or helper services.
- Do not alter protocol algorithms without representative signal recordings
  and before/after decoder-output comparisons.
- Keep the Win32 build available while the serial slicer and its x86
  dependencies remain supported.
- Retain WinMM audio, serial input, two- and four-level slicers, `.rec`
  playback, INI settings, filters, logs, WAV alerts, and all existing protocol
  parsers. Enhanced capture and decoding run alongside them, never instead of
  them.
- Preserve existing `pdw.ini`, filter-rule, log, recording, and WAV-file
  behaviour unless a migration is documented and tested. The documented Capcode Directory
  migration replaces only `filters.ini` persistence; the proven legacy matcher remains in use.
- When legacy and enhanced decoder candidates agree, show one message. When
  only one succeeds, retain it. When valid candidates conflict, retain the
  ambiguity for operator review rather than silently discarding either result.
- Never use live pager traffic as public test data. Test fixtures must be
  synthetic, redacted, or explicitly licensed for redistribution.

## Phase 1: dependable current build

- Centralize version metadata.
- Keep Visual Studio 2026 x64 and Win32 CI green and publish both artifacts.
- Document a reproducible local Win32 build.
- Build third-party dependencies from checksum-verified, pinned source
  releases rather than committing opaque binary bundles.
- Remove obsolete Windows XP product metadata.
- Add small operator improvements that do not touch decoder algorithms.

## Phase 2: regression evidence

- Add licensed or synthetic WAV/recording fixtures for every supported mode.
- Capture expected decoded messages, bit-error counts, and filtering results.
- Extract pure protocol components from global UI state where practical.
- Run decoder regression tests in CI before accepting algorithm changes.

Current foundation:

- `audio_signal_core` provides tested PCM normalization, adaptive DC/amplitude
  tracking, and two-/four-level symbol slicing behind a pure internal boundary.
- `decoder_candidate_core` provides tested agreement, single-result retention,
  and conflict preservation using capture-assigned transmission identities.
- Normalized samples are connected to the live input boundary. For four-level
  audio FLEX, the hybrid symbol mapping preserves the original two-level sign
  decision used by phases A/C and adds only the enhanced inner/outer decision
  used by phases B/D. Low-confidence input falls back to the unchanged legacy
  0/3 symbol path.
- The candidate consolidator remains the required boundary for a future second
  full protocol parser (for example soft-decision BCH). It is tested but is not
  used to imply that two independent parsers exist today.
- Custom audio arrays are bounds-safe and malformed legacy INI values are
  clamped to the same values exposed by the existing UI.

## Phase 3: Windows experience

- Add event-driven WASAPI capture beside WinMM, with automatic fallback to the
  unchanged WinMM path and clear device-loss recovery.
- Use a float/16-bit 48 kHz internal representation for enhanced inputs while
  retaining the existing unsigned 8-bit sample path.
- Audit Windows 10/11 audio-device selection and hot-plug behaviour.
- Add DPI-aware layout work only after dialog and main-window visual tests
  exist.
- Replace obsolete WinHelp integration with maintained documentation.
- Improve configuration discoverability while retaining INI compatibility.

Implemented in 4.1.0 Beta: event-driven WASAPI fallback and recovery, a shared
normalized sample sink for modern inputs, actual-device smoke coverage, and a
visually verified Radio and Signal Sources dialog. WinMM remains first choice.

PDW 6 no longer ships a named configuration. For an existing SDR# + VB-Audio
Cable profile, a friendly name is used only to establish the intended
Windows endpoint; PDW persists its opaque ID before capture and opens that
identity through endpoint-specific WASAPI from the start instead of selecting
the default device or converting it to a mutable WinMM ordinal. A
missing saved endpoint fails closed rather than falling back to a microphone.
SDR# and VB-CABLE remain external and
operator-installed, existing `PDW.INI` remains authoritative, and the profile
does not create or change Capcode Directory entries or `filters.ini`. Fresh
dual-architecture and native-device acceptance is still required.

## Phase 4: safety and maintainability

- Replace high-risk unbounded string operations in externally influenced paths.
- Separate capture, decoding, message formatting, and presentation boundaries.
- Add structured diagnostic logging that excludes decoded message content by
  default.
- Maintain tested x64 and Win32 builds. Keep Win32 available for legacy
  serial/hardware dependencies and reject mismatched in-process receiver DLLs.

## Phase 5: enhanced decoding beside legacy

- Feed normalized samples into adaptive filtering, clock recovery, and both
  two- and four-level slicers without changing the legacy `Audio_To_Bits` path.
- Add true four-level audio FLEX candidate decoding for phases B and D while
  retaining the serial four-level slicer.
- Add candidate identity, confidence, deduplication, and conflict retention at
  the message boundary.
- Add soft-decision BCH/FEC experiments only behind comparison gates; the
  current hard-decision parser remains authoritative until fixtures prove an
  improvement without regressions.

Implemented safe portion: adaptive DC/envelope tracking runs beside the legacy
slicer. Four-level audio FLEX preserves legacy A/C phase bits and supplies
enhanced B/D phase bits. The hard-decision protocol parser and every serial
path remain authoritative. A second full decoder and soft FEC remain gated on
representative licensed/redacted fixtures rather than being enabled on faith.

## Phase 6: direct radio inputs

- Add `rtl_tcp` input first, then optional in-process `librtlsdr` support.
- Consider SoapySDR only after the narrower RTL path is stable.
- Isolate optional driver failures so PDW still starts and all legacy inputs
  remain available.
- Add WAV and SigMF capture/replay for reproducible diagnostics and testing.

Implemented in 4.1.0 Beta: reconnecting `rtl_tcp`, a dynamically loaded
receiver catalogue, bundled standard RTL2832U/V3/V4/V4L support, connected
device enumeration, validated custom 32-bit librtlsdr package import,
normalized WAV/SigMF recording and replay, adjustable NFM bandwidth, live
waveform/quality/error diagnostics, and recording-based calibration across
all 1,000 legacy custom slicer combinations. Prior input is restored
automatically; v6 starts without selecting an input on a fresh installation. All inputs enter
the same in-process decoder boundary; no helper service or separate PDW edition
is created.

## Phase 7: publishing and web integration

- Keep publishing disabled by default and require a first-enable acknowledgement
  that the user is responsible for permissions in their jurisdiction.
- Add generic HTTPS webhooks and static JSON/RSS/Atom/HTML output inside PDW.
- Reuse secure FTP/FTPS/SFTP uploads and Apprise notifications, and consider
  optional MQTT/JSONL profiles.
- Keep decoded source text immutable. Apply aliases, field mapping, templates,
  deduplication, and optional masking only to the published representation.
- Use an asynchronous persistent queue with retry/backoff, event IDs, delivery
  status, pause controls, and a dead-letter view. Publishing failures must never
  block capture or decoding.
- Store credentials in Windows Credential Manager; support HTTPS validation,
  bearer/API tokens, HMAC signing, batching, and rate limiting.

Implemented in the v4.5 Beta integration: opt-in filtered/all-message profiles, jurisdiction
acknowledgement, published-copy aliasing/address masking/message omission,
responsive HTML plus JSON/JSONL/RSS/Atom, generic HTTPS JSON webhook delivery,
Windows Credential Manager bearer/HMAC secrets, certificate verification,
idempotency event IDs, rate limiting, pause, bounded retry/backoff, persistent
queue files, and DeadLetter retention. Optional isolated data-output adapters
now add MQTT, SQLite, MySQL through Windows ODBC, a loopback-first read-only
Telnet JSON stream, and native Windows notifications. MQTT remains QoS 0 with
no retained publish. Optional FLEX K/F/C reassembly is bounded and disabled by
default: a valid complete non-group alpha chain enters the established path as
one normal message without synthetic helper text. Missing, conflicting,
timed-out, or capacity-rejected chains do not create a guessed joined message.
FLEX Group Mode stays on its legacy path; fragment assembly is not required to
publish a website or webhook. The separately gated Local Gateway Outbox is a
one-way local SQLite WAL handoff with no network client and cannot block
decoding.

## Release gate for PDW v6.0.0 2026 Release

A PDW v6.0.0 2026 Release build requires all of the following; none is implied
complete merely by preparing the source identity:

1. Successful clean Visual Studio 2026/MSVC v145 x64 and Win32 Release builds.
2. Startup and shutdown tests on current Windows.
3. WinMM, ordinary WASAPI, named-profile endpoint-specific WASAPI, missing-endpoint, and
   device-loss capture smoke testing on both architectures.
4. Empty-profile install, idle startup, invalid-frequency rejection, generic
   Apply and existing-INI preservation tests without creating or changing
   filters. No startup migration prompt is permitted.
5. Representative POCSAG and FLEX regression recordings at minimum.
6. Confirmation that existing configuration and filter files round-trip.
7. Review of every release artifact for bundled private logs or traffic data.
8. FTP, FTPS, and SFTP upload smoke tests against disposable test accounts,
   including deliberate certificate and SSH host-key mismatch failures.
9. Dual-architecture install, co-located-settings, upgrade-preservation,
   uninstall, and portable-operation smoke testing.
10. Exact-head PR Build/Setup and CodeQL results.
11. Trusted Authenticode signatures on the public installer and installed
   executables, followed by Microsoft Defender scanning.
