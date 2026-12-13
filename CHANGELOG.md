# Changelog

## PDW v6.0.0 2026 Release

**13 December 2026 — source candidate, not a signed release**

- `fix(updates)`: recognise an additional successful scheduled CodeQL run without substituting it for the required owner scan. Continue blocking incomplete, failed and unrecognised checks.
- `fix(monitor)`: keep the four-day count buffers off the Windows thread stack. A checkpoint allocation failure leaves counting active in memory.
- `feat(monitor)`: show the rolling 24-hour pager count, yesterday's total and its change from the previous local day. Keep minute counts across restarts and flag partial or estimated periods.
- `feat(paging)`: replace verified delivered fragments with complete text, including mixed FLEX and numbered pages. Retain incomplete warnings by default and add **View > Show incomplete message warnings** for the panes and reader.
- `test(paging)`: exercise reordered and repeated pieces, cut-off and mismatched sets, synthetic receiver restart, raw log preservation, warning reflow, calendar changes and a 20,000-step count model.
- `fix(flex)`: retain the checks for a completed pair separated by one verified intervening frame. A later consecutive pair reusing its number can now supply a missing numbered part without borrowing another recipient's text.
- `test(flex)`: check sequence rollover, restored or invalid layouts, missing and repeated frames, expiry, replayed endings and the stricter rule for the new pair.
- `fix(flex)`: preserve a verified pair when a previous use of its number expires between halves. An exact same-frame repeat no longer cancels the pair or extends its deadline. Keep rejecting old endings.
- `test(flex)`: exercise both sides of the four-minute replay boundary with duplicate starts, service ticks and frame rollover, plus conflicting, expired and unrelated endings.
- `fix(flex)`: prevent a repeated zero ending from closing a shortened message after a frame gap. Rejoin a late three-part cycle only when all five pieces and the whole-message check agree.
- `test(flex)`: cover every late-cycle arrival order, counter rollover, partial release, timeout, conflicting copies and ordinary two-part traffic.
- `test(outbox)`: synchronise the stalled writer and wait for its actual exit before restart. Verify committed sequences, 16 queued events and 85 overflows rather than relying on delays. Production timeouts are unchanged.
- `fix(flex)`: recover standalone text when a rival address layout requires a failed control checksum. Require an undamaged remainder, valid vector and matching K and S. Never infer a missing fragment.
- `test(flex)`: add a second 79,360-case layout matrix, including controls where the competing address remains plausible.
- `test(settings)`: verify focus after Revert and both directions of tab order. Use explicit direction for screenshot runs and preserve Tab key checks in the normal suite.
- `fix(flex)`: preserve verified starts and endings when competing pointers fail the first-vector check inside a single message. Require all other words to be clean. Never restore disputed header bits.
- `feat(history)`: keep incoming messages from repeating or hiding earlier rows while paging or exporting. Add optional API v1 review markers without changing unpinned requests.
- `feat(desktop)`: give History a responsive review layout and a separate native Storage and retention dialog. Validate path encoding, length and target before saving or purging.
- `test(reception)`: check competing vectors across 79,360 header patterns, including ambiguous, damaged and empty alternatives. Exercise inserts between pages, stale reviews, keyboard focus and storage drafts.
- `fix(filters)`: retry transient Windows candidate CSV replacement errors, revalidate the destination on each attempt and preserve the previous output on persistent contention.
- `fix(flex)`: keep verified message starts and endings when the only competing layout points inside its own control words. Leave disputed header bits unknown.
- `test(flex)`: cover both candidate orders, conflicting alternatives, 79,360 damaged headers and the native path from a damaged start to a paired ending.
- `feat(reader)`: open the newest message with Ctrl+Shift+M or read a selected Find result. Navigate whole entries at 100–250% without enabling History or losing the selection when traffic arrives.
- `fix(find)`: fit a narrower window, enlarge actions and apply a pending search before reading. Reuse normalised search text until the snapshot changes.
- `test(reader)`: check exact accessible text, keyboard navigation, reflow, zoom limits, filter selection, live arrivals, privacy and GDI resources with synthetic receivers.
- `fix(flex)`: recover two damaged words together when the second is the ending and the fragment and whole-message checks identify just one pair. Keep ties incomplete.
- `perf(flex)`: find the third damaged bit by syndrome lookup and reject invalid parity tables.
- `feat(reception)`: start and finish a timed, counts-only comparison in Reception details without changing capture or resetting session totals.
- `test(receiver)`: cover 98,406,400 paired endings, collisions, interrupted checks and exact native delivery. Allow the health observer to return a single snapshot without a false timeout.
- `fix(flex)`: retain a verified message prefix or tail when all valid damaged block headers agree on both boundaries. Reject conflicting layouts and leave unknown header bits unset.
- `feat(reception)`: show layout-only recoveries within the recovered block total. No new traffic or address data is recorded.
- `test(flex)`: verify 79,360 damaged headers, negative controls and a native two-frame replay with both a damaged prefix header and a damaged ending. Keep mock callbacks active until the UI closes.
- `fix(feed)`: show a repeated join in an eligible pane that lacks a complete copy. Keep ordinary repeats and explicit duplicate rules intact without repeating alerts, logs or History.
- `feat(reception)`: distinguish joins already shown from repeats that filled a missing pane in Reception details and content-free receiver health.
- `test(feed)`: check 46,656 pane sequences and replay three matching FLEX pairs, reversed numbered text and a POCSAG control through the native receiver, filters, scrollback, log and History.
- `fix(flex)`: check damaged final words against both fragment and whole-message checksums. Keep conflicting endings incomplete rather than joining the wrong text. Report final-word repairs in Reception details.
- `test(receiver)`: cover 163,680 last-word damage cases, a false completion, ten impaired IQ pairs and exact native delivery with a damaged ending.
- `fix(flex)`: recover a distinct two-frame message under a recently completed number only when both fragment checks and the full message signature verify. Keep replays and ambiguous combinations suppressed.
- `feat(reception)`: distinguish changed starts, rechecked pairs, missing endings, lone tails, middle gaps and reset releases without collecting message content.
- `test(receiver)`: check 8,192 same-number combinations and a seven-frame native replay including reversed numbered parts. Wait for both Settings draft controls before testing Revert.
- `fix(receiver)`: sample the clock after the row and IQ timestamps. Use 64-bit uptime for callback gaps, retries and health so fresh events cannot underflow into the stale range.
- `fix(logging)`: preserve the monitor filename when reopening or disabling logging. Validate log paths without clipping, keep dates local to each caller and check new separate files with exclusive creation and delete-on-close.
- `test(flex)`: check the pair matcher against all 73,804,800 combinations of two three-bit masks at three synthetic word pairs. Both architectures withheld 101,934 ambiguous results with no wrong matches in this matrix.
- `fix(outputs)`: use a 64-bit failure interval for SMTP health and stop copying responses to debug output. Retain the existing optional output controls.
- `refactor(windows)`: distinguish local filter, colour, printer and receiver variables from shared state, guard unselected colour entries and reject oversized temporary backup paths.
- `fix(flex)`: resolve two damaged text words together only when one pair satisfies both checks. Exclude conflicting checksum matches from the pass rate. Show two-word repairs and other incomplete rows in Reception details.
- `test(transfer)`: exercise active FTP and both FTPS modes for exact uploads and refused writes on loopback.
- `fix(flex)`: use an eligible whole-message checksum to resolve three-bit text repairs that tie on the fragment checksum. Keep a tie on both checks incomplete. Verify the result through the native receiver, logs, panes and counters.
- `fix(transfer)`: keep one exclusive delete-on-close snapshot for each selected file. Check copy and upload lengths, including read-only and growing sources. Log file positions and error categories rather than hostnames, paths or server replies.
- `fix(flex)`: recover a uniquely verified single-address message pointer and selected four-bit text errors. Cross-check eligible corrections against the whole-message signature. Hold suspect corrections out of both join queues.
- `fix(paging)`: accept bracketed counts after a keyword and spaced trailing counts. Preserve signed numbers and prevent empty parts from completing a set.
- `feat(diagnostics)`: distinguish numbered-part expiry, conflicting parts, resets and capacity pressure. Show pointer and whole-message recoveries in Reception details without storing traffic.
- `fix(flex)`: recover a correctable frame information word alongside weak sync at exact predicted timing. Count these recoveries separately. Keep clipped bodies out of both join queues and reject payloads overlapping control words.
- `test(dashboard)`: exercise 400% browser zoom, long text, forced colours, keyboard focus, filters and privacy in a temporary Chrome profile.
- `fix(flex)`: recover a uniquely verified damaged FLEX-1600 block header and jointly check up to two damaged words per alpha fragment. Keep ambiguous or unrepaired text out of assembly. Show checksum coverage and block recoveries in Reception details.
- `fix(review)`: search a whole message across explicit line breaks and labels. Keep the original multiline preview and omit cut-off results.
- `fix(accessibility)`: retain native button roles for monitor and Settings actions, show the Search shortcut in its label, keep compact dashboard keyboard focus visible and hide the skip link when the screen is covered.
- `fix(flex)`: recover damaged isolated and inverted FLEX-1600 headers with extended validation. Preserve the last word of long-address and numeric messages. Track continuation position separately from bitrate, and keep missing-part notices inline.
- `feat(updates)`: add opt-in daily checks for verified owner pushes, protected same-architecture installation, file backup, restart and failure recovery. The CI channel is unsigned and off by default.

- `feat(settings)`: replace the separate sidebar with an owned, searchable nine-tab dialog. Fit each page to the work area, reveal focused controls on small screens and keep the selected rule visible across the three directory tabs.
- `fix(ui)`: use shared fonts, tabs, list headers, field borders and focus treatment. Correct unreadable radio labels in dark mode, the duplicate timer overlap, logfile path navigation and excess Data Outputs height.
- `fix(flex)`: recover predicted adjacent FLEX-1600 sync damage only with a verified next frame. Match the numbered-text wait to the four-minute FLEX window without delaying completed rows or changing other protocols.
- `feat(diagnostics)`: add Reception details (`Ctrl+Shift+R`) with content-free counters for pending and incomplete messages, frame sequence, rejected words, recovery and queue pressure.

- `fix(setup)`: ship only an empty `[PDW]` section, remove the regional wizard choice and require explicit input and radio tuning. **Apply** uses the operator's selection; upgrades retain existing settings.
- `fix(feed)`: publish complete blocks at the top of both destination panes. Keep wrapped lines, labels and colors in order, preserve scrollback anchors and use character-cell offsets even before first paint.
- `fix(assembly)`: allow four minutes between matching FLEX fragments, keep damaged-header recovery narrow, preserve secure payload bytes and prevent a late numbered replay from completing a different message.
- `fix(flex)`: keep a valid short address independent of its neighbour, recover a uniquely matched sync with up to two damaged bits, and prevent duplicate delivery of a conflicting partial. Preserve group operation and never join across recipients.
- `fix(messages)`: accept reordered compact numbered parts across FLEX phases, reject ambiguous recipients and prose, and distinguish missing or truncated text from complete joins before filtering and routing.
- `feat(monitor)`: switch panes without losing the split ratio, search logical scrollback lines without retention, hide the panes and title, and see accepted-row age, join counts, queue lag, drops and a one-minute trend.
- `feat(history)`: add resizable review and detail, shared time and assembly filters for native queries, CSV and local API, plus incomplete and joined badges in the browser.
- `refactor(receiver)`: serialize worker start and stop, publish quality snapshots atomically, retain exact sample ratios across blocks and bound duplicate tracking and statistics work.
- `fix(safety)`: validate serial settings, bound device strings, recording paths and MOBITEX lookup, validate incremental SMTP replies and keep transport diagnostics free of authentication payloads.
- `test(receiver)`: exercise joined text through generated IQ, the mock receiver, the actual Win32 application, logs, diagnostics and search. Extend keyboard, light/dark, compact layout, configuration and concurrency regressions.
- `feat(dashboard)`: review older pages, choose 25–500 rows, pause or resume live updates, reset filters and hide the screen without changing reception or retention.
- `feat(windows)`: open Message History from dashboard setup, use keyboard shortcuts to clear filters and open only a running PDW listener.
- `fix(history)`: keep legacy directory labels searchable and consistent in history and CSV. Clear stale results on failure and recover when retention removes a page.
- `fix(http)`: enforce the 8 KiB request header ceiling, accept only decimal page parameters and ports, and bound the final socket drain.
- `perf(archive)`: use the same indexed alias selection as CSV export and skip filter scans for unfiltered totals.
- `refactor(ui)`: embed separately maintained local HTML, CSS and JavaScript in both executables, with no inline scripts or third-party assets.
- `build(deps)`: pin the curl 8.24.0 source digest. Keep the existing native TLS, SSH and Windows SQLite boundaries.
- `test(qa)`: cover the loopback API, archive paging, listener lifecycle and browser journeys with synthetic fixtures.
- `build(setup)`: recognise the exact v5.5.7 executable on upgrade. Existing settings and the legacy Win32 receiver path remain supported.

## PDW v5.5.7 2026 Release

**5 December 2026 - direct RTL-SDR USB bulk FIFO drop elimination, simulcast Sync-1 null recovery, exact zero-crossing slicer timing, and edge reassembly fixes**

### Fixed

- **Silent RTL2832U USB bulk FIFO drops causing mid-frame FLEX symbol shifts, tail Mojibake, and `br=1601` split fragments**:
  - Replaced hardcoded `rtlsdr_read_async(..., 0, 32768)` with `32` async USB buffers sized by IQ sample rate (`ChooseRtlAsyncTransferBytes`: `65536` bytes for `<= 320 kHz`, `131072` bytes for `<= 640 kHz`, `262144` bytes for `> 640 kHz`) in `utils/rtl_tcp_source.h` and `utils/rtl_tcp_source.cpp`, eliminating hardware 4 KB RTL2832U FIFO overflows on shared USB 3.0 xHCI host controllers.
  - Dynamically resolved optional `rtlsdr_set_agc_mode` on the existing verified receiver `HMODULE` and aligned RTL2832U digital AGC with manual vs. automatic gain mode so keyed paging bursts do not pump digital gain when manual gain is active.
  - Hardened `std::vector::reserve()` sizing in `utils/rtl_tcp_source.cpp` and `utils/rtl_signal_conditioner.cpp` with 64-bit arithmetic so larger Win32 async transfer buffers cannot overflow 32-bit `size_t`.
- **Simulcast null Sync-1 frame misses (`utils/rtl_signal_conditioner.cpp`)**:
  - Replaced `heldDemod_` stale-polarity holding during `< 30%` RF-envelope simulcast nulls with quadratic deep-null zero-attenuation (`< 20%` local carrier envelope) while retaining the `+/-1.15 * nfmCutoffHz` pre-resampler FM click clamp, preventing alternating `Sync-1` transitions from being locked to stale polarity across deep simulcast fades.
- **Hysteresis-delayed slicer timing bias (`utils/audio_signal_core.h`, `utils/audio_signal_core.cpp`, `sound_in.cpp`)**:
  - Tracked exact linear `0.0` sign-change zero crossings in `AdaptiveSlicer::UpdatePreviousCentered` (`ShiftSampleOrigin(LenAudioBuffer)` across buffer boundaries in `Audio_To_Bits` and `ERMES_To_Bits`) while keeping the 1-argument `UpdatePreviousCentered(float)` overload backwards-compatible, eliminating systematic positive phase bias introduced by hysteresis delay.
- **Full-frame FLEX continuation & bit-error-damaged multipart edge markers (`Flex.cpp`, `utils/multipart_message_reassembly_core.cpp`)**:
  - Kept BCH-damaged FLEX continuation headers open when the frame reaches full length (`w2 >= 84`) without a message terminator, preventing premature closing of 3-fragment chains.
  - Recognized single-byte bit-error-corrupted separators after `of` inside edge brackets (e.g. `(Part 1 o.a2)`) and damaged-prefix trailing `... X of Y)` markers strictly at message end when preceded by a damaged token, without matching ordinary prose.

### Added and Improved

- **Expanded USB transfer, zero-crossing, simulcast-null, and damaged-marker regression tests**:
  - Added unit and synthetic IQ regression coverage in `tests/rtl_tcp_source_tests.cpp` (`ChooseRtlAsyncTransferBytes`), `tests/audio_signal_core_tests.cpp` (exact zero-crossing recovery after hysteresis delay and buffer-origin shifts), `tests/multipart_message_reassembly_core_tests.cpp` (corrupted post-`of` separator, damaged-prefix trailing marker, and negative prose check), and `tests/flex_iq_fixture_tests.cpp` (`256 kHz` two-tower 6 Hz `0.96`-ratio simulcast interference across `Sync-1` and payload).

### Security and Dependencies

- Re-verified pinned **OpenSSL `3.5.10`**, **curl `8.23.0`** (Schannel), **libssh2 `1.11.1`** (WinCNG), **Inno Setup `6.7.4`**, **RTL-SDR Blog `V1.4.0`**, and **libwdi `1.5.1`** on 5 December 2026 (`docs/DEPENDENCY_SECURITY.md`); added `PDW v5.5.6 2026 Release.exe` predecessor cleanup in `installer/PDW.iss` and `tests/installer_smoke.ps1`.

## PDW v5.5.6 2026 Release

**4 December 2026 - simulcast RF/DSP conditioning, Chase-ML soft-decision BCH recovery, Mojibake fixes and lossless fragment/multipart reassembly**

### Fixed

- **Simulcast anti-phase FM phase clicks and mid-frame 2-FSK symbol slips**:
  - Clamped NFM post-discriminator spikes (`+/-1.15 * nfmCutoffHz`) prior to audio resampling and added quadratic RF-envelope soft-holding across deep (`< 30%` local carrier envelope) anti-phase simulcast nulls in `RtlSignalConditioner::ProcessUnsignedIq` (`utils/rtl_signal_conditioner.cpp`), preventing `+/-48 kHz` FM clicks from smearing across adjacent symbols.
  - Gated out mid-symbol (`> 0.40 * effectivePeriod`) 2-FSK zero crossings in `AdaptiveSlicer::ResyncLockedClock` (`utils/audio_signal_core.cpp`) while preserving full asymmetric crossing range for 4-FSK, eliminating 2nd-order clock-trim windup during simulcast fades.
  - Prevented POCSAG preamble detection from preempting an already-synced FLEX frame (`!bFlexActive` in `sound_in.cpp`).
- **Character Mojibake and silent 4-bit `BCH(32,21,6)` syndrome collisions**:
  - Added thread-local 8-bit FSK eye-reliability staging and gated Chase-ML `BCH(32,21,6)` recovery (`TrySoftRecoverBch3221` / `TrySoftRecoverStagedBch3221`) across `utils/audio_signal_core.cpp`, `Misc.cpp`, `Flex.cpp`, and `Pocsag.cpp`, recovering 3-bit and 4-bit simulcast-null erasures while overriding high-penalty 4-bit -> 2-bit syndrome collisions (`4 + 2 = 6`, even parity) without relaxing BIW/address hard-BCH gates or accepting `555555AA` idle / AWGN noise words.
  - Fixed `display_show_char` (`Misc.cpp`) signed-`char` `> 127` dead-code bug, normalized clean `\t` to space and `\r` / `\r\n` to single `'»'` linebreaks instead of `'?»'`, mapped `0x7F` DEL and unexpected non-ACARS/Mobitex control bytes to `'?'`, and prevented `COLOR_BITERRORS` corrupted `0x0A` bytes from injecting spurious `'»'` linebreaks.
  - Stopped `FLEX::showframe` (`Flex.cpp`) from leaking 7-bit fragment signature bytes as character 0 when `fragmentHeader` fails BCH with no open chain, stopped reading past `0x03`/`0x00` terminators in uncorrectable tail words when no clean non-idle words follow, added 1-bit outer-word tolerance on inverted FLEX sync detection, and skipped unused post-BIW battery-save idle blocks on empty `FLEX-1600` frames.
- **Premature split fragment emission and damaged `"Part X of Y"` markers**:
  - Held buffered FLEX fragments (`FRAGMENT_BUFFERED_START`, `FRAGMENT_BUFFERED_CONTINUATION`, `FRAGMENT_BUFFERED_OUT_OF_ORDER`) and buffered multipart parts (`MULTIPART_BUFFERED`, `MULTIPART_DUPLICATE`, `MULTIPART_ASSEMBLED`) until completion, with lossless `DrainExpired` / `DrainAll` / conflict eviction flushing wired into `OnDecodeServiceTick`, `SECOND_TIMER`, `WM_DESTROY`, and decoder resets (`utils/flex_fragment_reassembly_core.cpp`, `utils/multipart_message_reassembly_core.cpp`, `Misc.cpp`, `sound_in.cpp`, `PDW.cpp`).
  - Added re-entrancy-safe `SavedMessageDisplayState` around flushed/assembled message emission (`Misc.cpp`), single-active-chain recovery for BCH-damaged FLEX fragment headers (`FindSingleActiveChainForAddress` / `ObserveDamagedHeaderCandidate`), and edge-anchored `"Page"`/`"Pg."`/`"Msg"`/`"Pkt"`, `[1/2]`/`(1/2)`, and 1-char bit-error-damaged `(P)rt 1 of 2)` / `(Part?1 of 2)` marker parsing.

### Added and Improved

- **Hardware R820T/R828D IF bandwidth narrowing (`utils/rtl_tcp_source.cpp`)**:
  dynamically resolves optional `rtlsdr_set_tuner_bandwidth` and applies a `250 kHz` hardware IF filter on narrowband NFM/AM direct RTL-SDR capture (gracefully ignored on older DLLs or WFM), attenuating strong adjacent VHF blockers before the 8-bit ADC.
- **Expanded synthetic DSP, FEC, and reassembly regression tests**: added synthetic coverage for 2-FSK simulcast click rejection, Chase-ML 3-bit and 4-bit erasure recovery, `555555AA` idle rejection, lossless fragment/multipart hold-and-drain timers, and damaged multipart markers across `tests/audio_signal_core_tests.cpp`, `tests/flex_iq_fixture_tests.cpp`, `tests/flex_fragment_reassembly_core_tests.cpp`, and `tests/multipart_message_reassembly_core_tests.cpp`.

### Security and Dependencies

- Re-verified pinned **OpenSSL `3.5.10`**, **curl `8.23.0`** (Schannel), **libssh2 `1.11.1`** (WinCNG), **Inno Setup `6.7.4`**, **RTL-SDR Blog `V1.4.0`**, and **libwdi `1.5.1`** on 4 December 2026 (`docs/DEPENDENCY_SECURITY.md`); added `PDW v5.5.5 2026 Release.exe` predecessor cleanup in `installer/PDW.iss` and `tests/installer_smoke.ps1`.

## PDW v5.5.5 2026 Release

**3 December 2026 - performance, usability, protocol coverage and security maintenance release**

### Fixed

- **Standalone USB SDR catalog handoff (`Monitor > USB SDR devices and drivers...`)**:
  selecting **Configure in Radio...** now opens **Radio and Signal Sources** and
  applies the chosen receiver package, enumerated USB device index (by item data
  rather than combo ordinal), and status summary instead of silently discarding
  the selection.
- **Unattended and audio-less PC startup**: fresh portable/installed launches on
  SDR-only PCs with zero Windows recording endpoints (`waveInGetNumDevs() == 0`)
  and `/startup` auto-starts no longer block the UI behind a modal
  `ERROR: Audio device ID error!` prompt before the operator can select Direct
  RTL-SDR or RTL-TCP.
- **Radio and Signal Sources layout and units**: widened the Receiver groupbox so
  the NFM bandwidth input no longer overflows past its right border, added
  explicit `Hz` and `Gain (0.1 dB)` unit labels, and added a live human-readable
  dB readout (`= +28.0 dB` / `Auto (AGC)`) beside manual gain to prevent tenths-of-dB
  entry mistakes.
- **Local Live Dashboard `HTTP 431` delivery**: added graceful `shutdown(SD_SEND)`
  plus bounded residual socket drain before `closesocket` so oversized request
  headers receive a complete `HTTP/1.1 431 Request Header Fields Too Large`
  response instead of a Winsock `TCP RST`.
- **Hourly and daily statistics character totals (`Misc.cpp`)**: included
  `ACARS` and `MOBITEX` numeric and alphanumeric character counts in
  `WriteStatFileHourly` and `WriteStatFileDaily` `Totals` rows (previously
  included in message totals and per-mode rows, but omitted from character totals).
- **USB SDR vendor/model display & DPI column sizing**: eliminated duplicated
  vendor prefixes such as `RTL-SDR Blog RTL-SDR Blog V4`, widened and DPI-scaled
  ListView columns across USB SDR, Capcode Directory, Message History, and
  Multi-Channel dialogs so status text (`Connected - Needs DLL`) is not clipped.
- **Settings persistence & source hygiene**: added atomic `TryWriteSettings()`
  rollback to Local Dashboard and Delivery Health dialogs, replaced remaining
  CP1252 source byte in `Flex.cpp` with strict UTF-8, bounded legacy `sprintf` /
  `wsprintf` / `wvsprintf` formatters and `PlayWaveFile` wildcard/handle checks,
  and excluded `Receivers/Driver Tools/Generated/` from Git and release staging.

### Added and Improved

- **Complete Settings Center coverage & keyboard shortcuts**: added direct cards
  for **Monitor logfile**, **Message history**, **Guarded multi-channel receivers**,
  **Local live dashboard**, and **Keyboard shortcuts**, added `Ctrl+,` (`File >
  Settings...`) and visible `F11` (`View > Switch focused pane`), added search
  cue banners, and added MSAA `NotifyWinEvent` announcements for status updates.
- **One-click Message History to Capcode Directory workflow**: added **Open in
  Directory...** (and double-click) in Message History to load an existing rule
  or pre-fill a new Capcode Directory rule (`Protocol` + `Capcode`) with focus on
  **Display name**, plus **Copy row** / **Copy capcode** (`Ctrl+C`) clipboard
  actions and a filtered-vs-full **Export CSV...** confirmation when a search
  filter is active.
- **Measured DSP & UI performance optimizations**:
  - Mirrored `2 * taps` ring buffer and 4-way SIMD float accumulation in
    `PagingBasebandFilter`, plus 4-way float polyphase FIR accumulation,
    real-only audio resampling when squelch is off, 256-entry IQ byte lookup
    table, and amortized buffer compaction in `RtlSignalConditioner`: **2.89x
    faster on x64** (`697.81 ms -> 241.16 ms` for 10 s of `1.024 MS/s` IQ, `2.41%`
    real-time CPU) and **1.63x faster on Win32** (`702.07 ms -> 431.93 ms`).
  - Batched `WM_SETREDRAW` + `LVM_SETITEMCOUNT` + ASCII fast-path in Capcode
    Directory and Message History ListViews: **16.34x faster on x64**
    (`1,484.04 ms -> 90.80 ms` for 3,000 rows) and **12.52x faster on Win32**
    (`1,964.13 ms -> 156.94 ms`).
  - Zero-copy `UsbSdrCatalogEntryMatchesFilter` search predicate: **54.6x-55.5x
    faster** connected-device filtering, plus state-diff-guarded double-buffered
    status bar rendering.
- **Expanded automated regression suite (48 CTests per architecture)**: added
  `legacy-protocols-fixture-regression` exercising production `ACARS`, `MOBITEX`
  Hamming `(12,8)` FEC, and `ERMES` `SYNC32` framing on synthetic vectors, wired
  PowerShell candidate/policy smoke suites into CTest, and added regression cases
  for HTTP `431` delivery, USB SDR catalog helpers, and Settings Center cards.

### Security and Dependencies

- Updated pinned **OpenSSL** from `3.5.9` to **`3.5.10`** (1 December 2026 LTS
  release; SHA-256 `809C73022DFBDA5DC7C6C6908CB838D59CBBACE61C02F4E6B5CBF0B3C456CA03`),
  retaining `curl 8.23.0` (Schannel), `libssh2 1.11.1` (WinCNG), and `Inno Setup
  6.7.4`.
- Hardened `WindowsToast::Initialize` (`utils/windows_toast.cpp`) to load
  `runtimeobject.dll` with `LOAD_LIBRARY_SEARCH_SYSTEM32` (`CWE-427`).

## PDW v5.5.4 2026 Release

### Unreleased receiver controls and decoding correction

**26 November 2026 - discriminator baseband and USB gap correction**

- Band-limit enhanced RTL paging discriminator audio to data bandwidth
  (41-tap linear-phase FIR, 4 kHz at the 44.1 kHz decoder reference rate)
  immediately before slicing. In the synthetic discriminator-noise fixture
  the previous feed produced raw symbol errors in four-level phases; the
  filtered feed recovers the exact text with no BCH corrections. Local
  audio, replay, serial, ACARS/MOBITEX and RTL compatibility paths are
  unchanged.
- Report a direct-USB callback stall far beyond one bulk buffer as a
  sample gap, reusing the established demodulator/decoder reset. A silently
  dropped 16 ms USB buffer otherwise misaligns every later symbol in the
  frame.

**25 November 2026 - local development changes**

- Recover a direct USB stream that opens but supplies no IQ, or stalls later,
  without treating an idle channel as a fault. Retry a cancellation issued
  before the driver enters its asynchronous read; retain the safe join barrier.
- After a recognized main radio process crash, reopen the saved receiver with
  bounded retries; normal Exit stays closed. Add a transient counters-only
  observer and a native stall / explicit exit / crash / exact decode regression.

- Standardised the NFM bandwidth default at **12,500 Hz** without overwriting
  valid saved receiver settings. Radio paging now times frames from decoded
  audio so delayed callbacks do not truncate fast FLEX messages.
- Fixed POCSAG lock expiry on consecutive two-bit repairs, rejected FLEX
  headers spanning a gap or changing polarity without a supported mode, and
  corrected stale FLEX cycle/frame reporting. The diagnostics distinguish
  repaired bits, repaired words, unrecoverable words and other protocol checks.
- Added a full native mock-receiver test that compares four FLEX phase rows
  and a repaired POCSAG row with the known text at three callback cadences.
- Added NFM, WFM mono and AM demodulation, adjustable squelch, de-emphasis,
  speech filtering, a soft noise gate, audio DC removal, gain, AGC and limiter
  controls. Defaults are NFM, squelch off and every audio effect off.
- Added Apply to Radio and Signal Sources so settings can be saved and the
  receiver restarted without closing the dialog. Cancel retains earlier
  successful Apply changes and discards subsequent edits.
- Made decoder diagnostics scrollable and selectable, and described the
  audio score accurately: it is not RF strength or message accuracy.
- Slowed the four-level slicer's DC tracking so clean data patterns do not
  move their own inner/outer decision thresholds. Synthetic 1600-symbol/s
  four-level FLEX changed from 165/176 clean words (one uncorrectable) to
  176/176 clean words. Live reception acceptance remains separate.
- Hold sync-trained four-level thresholds during a valid frame. Slowing DC
  tracking alone did not protect strongly biased payloads: the exact-text
  fixture reproduced 858 wrong recovered data bits before this correction.
- Reject partial, unknown and disabled FLEX sync headers before starting
  frame holdoff. Rejected headers no longer create FIWs, messages or error
  counts. Corrected the 1600-to-3200 symbol crossover and BCH parity handling
  for information-bit plus ECC-bit errors.
- Stabilised the symbol clock inside validated FLEX frames on enhanced RTL
  inputs. Instantaneous edge resets skipped symbols under jitter; the retained
  legacy timing fails the new noisy-edge fixture, while the corrected path
  recovers the exact text. Acquisition and local/legacy timing remain available.
- Added production-function FLEX regression coverage: exhaustive single- and
  double-bit correction and triple-bit rejection for five codewords, 40 IQ
  cases with expected phase/data, and 72 exact alphanumeric message cases at
  8 kHz and 12 kHz NFM cutoff settings, plus edge-jitter and legacy-path checks.
  Fixed the fixture extractor to recognise trailing comments on closing braces.
- Made audio-score measurements independent of callback block size. The score
  remains an audio heuristic, not a calibrated RF or decoding percentage.
- Fixed captured native-stderr handling in the dependency build script on
  Windows PowerShell 5.1; the native exit code still determines failure.

### Maintenance candidate

**19 November 2026 - maintenance candidate; publication pending release gates**

- I replaced repeated Capcode Directory import scans with indexed lookups,
  preserving row order, database IDs and the existing duplicate-handling rules.
  A synthetic 4,000-row import measured about 157 times faster on both architectures.
- I reduced repeated bounds checking in FIR processing while preserving the
  accumulation order. Synthetic conditioning time fell by 14% on x64 and 57% on
  Win32, with byte-identical output across 36 comparison cases per architecture.
- I made WAV import reject truncated RIFF/chunk lengths before allocating from
  them and read only the required format fields, preventing a tiny malformed file
  from requesting a 512 MiB buffer.
- I scoped Settings keyboard handling to its own window so opening Settings no
  longer intercepts Ctrl+F intended for another PDW window.
- I passed all 38 full-application tests per architecture with the local v143
  toolchain and the prior dependency set before the dependency refresh.
  Restoring the verified Git history removed the full application source
  provenance blocker without weakening the build safeguard.
- I updated the source pins to OpenSSL 3.5.9 and curl 8.23.0, and the CI installer
  compiler to Inno Setup 6.7.4, subject to the final dual-architecture gates.
- I made gateway contention tests tolerate bounded writer starvation on shared
  CI disks and report child startup/write failures, retaining exact committed
  event counts and identities and the application's existing busy timeout.

## PDW v5.5.3 2026 Release

**16 September 2026 — local recovery candidate; not publicly released**

- I fixed direct RTL-SDR startup at zero PPM: the driver's unchanged-correction
  result (`-2`) is accepted while genuine tuner-setting errors remain failures.
- I routed automatic modern-receiver startup through the existing silent retry
  service, so a late USB receiver or receiver library cannot block recovery with
  a modal error before the service timer starts.
- I added native delayed-device and delayed-library startup regressions and
  retained the earlier audio-worker, decoder-rate and persistence audit repairs.
- I retained direct RTL-SDR operation without an SDRSharp/Airspy dependency;
  existing optional legacy and Windows-audio integrations remain supported.

### Unreleased development changes

**Earlier development changes**

- I updated the source pins to OpenSSL 3.5.8 and curl 8.22.0 following the
  September dependency-security review, retaining Schannel, WinCNG and both
  Windows architectures. Release adoption remains gated by validation.
- I made the archive-manager regression use the current UTC event timestamp
  so the 30-day retention policy cannot expire its fixture as the test ages.
- The earlier committed audio-starvation and audit repairs remain included;
  their physical receiver and remote-session acceptance gate is still open.

## PDW v5.5.2 2026 Release

**12 August 2026**

A focused message-handling, local-handoff, and display-recovery update. This release retains
the complete Public Beta 2 Capcode Directory, routing, profile, decoder, and
legacy-hardware compatibility boundary.

### Changed

- Joined multipart messages now appear as one normal message without an
  extra synthetic joined-message banner.
- A Capcode Directory reject rule now discards the matching message from both
  message panes and every downstream log, history, notification, and output.
- Message panes are explicitly repainted after application reactivation,
  display changes, DPI changes, or Windows power resume so retained text does
  not remain black until the operator scrolls.
- Capcode Directory CSV imports now upsert by capcode: matching records are
  updated, new records are added, and duplicate rows are collapsed with the
  last CSV row taking precedence.

### Added

- An optional Local Gateway Outbox provides a one-way, append-only SQLite WAL
  handoff of decoder-finalized events to a separate local gateway. It is
  disabled by default, contains no cloud or network client, uses a bounded
  isolated writer, exposes sequence/write/retention health, and cannot stop
  decoding when unavailable.
- A synthetic gateway-event control writes only fixed invented POCSAG or FLEX
  data to the local outbox without passing through the decoder or contacting a
  network.

### Compatibility and security

- Reject evaluation remains specific-first and produces only a generic local
  status; rejected pager content is not copied into diagnostics.
- Multipart joining and pane repainting change presentation only and do not
  alter protocol decoding, signal sources, legacy inputs, or output enablement.
- Stable publication requires trusted Authenticode signing and the complete
  release acceptance matrix.
- The gateway feed is independent of per-capcode destination routing; filter,
  reject, duplicate, group, fragment, and reconstruction states are metadata.

## PDW v5.5.1 2026 Release

**Public Beta 2 - 11 August 2026**

An additive Capcode filtering and output-routing release. Public Beta 2 retains
the complete Public Beta 1 local-audio profile and compatibility boundary while
giving each directory rule explicit, independently gated behavior.

### Changed

- Consolidate duplicate Settings cards: Filters and Signal & radio now expose
  one card per underlying editor, and Email plus push/Windows notifications are
  grouped under Data outputs.
- When optional FLEX fragment reassembly is enabled, valid fragments are held
  until one ordinary assembled event can be displayed, filtered, logged and
  routed without a synthetic joined-message label.
- Automatically join bounded pager text marked `Part X of Y` for the same
  capcode/protocol/type, including reordered parts, while rejecting ambiguous
  or conflicting chains instead of guessing. Reconstructed repeats of an
  already visible identical message are discarded across capcodes.
- Capcode Directory CSV import now checks capcode numbers before writing:
  matching capcodes update the existing record, new capcodes are added, and
  duplicate existing or in-file rows are collapsed with the last CSV row used.

### Added

- Independent **Filter** behavior for the lower Filtered pane and **Send to
  enabled outputs** routing for Email, Apprise, Publishing, MQTT, SQLite,
  MySQL/ODBC, Telnet, and Windows notifications.
- Per-rule multi-output selection without bypassing the corresponding global
  Settings enable and configuration gate.
- Agency/service placement before, after, or outside the unified Display name,
  with routed metadata retained even when the visual label is hidden.
- Required-keyword expressions using `+`, validation and helper text, while
  preserving legacy exact, prefix, `&`, POCSAG FNU, and wildcard behavior.

### Compatibility and security

- Dormant legacy rows remain dormant through database migration, CSV backup,
  restore, and hit-counter reset; legacy global output behavior remains until
  an operator deliberately saves explicit routes.
- Specific and exact rules are evaluated before broad capcode-only rules so a
  general directory row cannot shadow a routed keyword or POCSAG FNU match.
- Reject rules take priority over display and output rules, making a match a
  hard discard before either panel, logging, history, notifications or outputs.
- Restore both message panes from their retained buffers after screen/session
  return, display changes and power resume instead of waiting for a scroll.
- Output workers recheck current global enable/acknowledgement state before
  delivery, including work that was already queued.
- Native x64 and Win32 builds, 31 tests per architecture, CodeQL,
  package/source-tamper checks, Defender-scanned Setup, and the complete
  install/upgrade/uninstall matrix gate the exact Public Beta 2 commit.
- The release remains intentionally unsigned and hardware-unverified. Trusted
  Authenticode signing, physical radio/output acceptance, and the broader
  Windows UI/device matrix remain required before stable promotion.

## PDW v5.5 2026 Release

**Public Beta 1 - 11 August 2026**

An additive local-audio profile release. Existing protocol decoders, signal
sources, Capcode Directory rules, filter behavior, message history, display,
logging, notifications, and optional outputs remain available with their
established semantics.

### Added

- An explicit clean-install **SDR# + VB-Audio Cable (Adelaide FLEX)** choice
  beside the standard PDW settings. The profile records the intended decoder
  and local-audio settings without installing or configuring either external
  product.
- Stable Windows audio-endpoint identity for named local-input profiles. PDW
  resolves the configured friendly name only to establish an exact endpoint,
  persists the opaque Windows endpoint ID before capture, and opens that same
  exact ID through WASAPI from the start rather than converting it to a mutable
  WinMM ordinal or selecting the default recording device.
- An explicit, default-No in-app Adelaide FLEX apply action for existing and
  portable installs. It previews the complete known-good local-input, decoder,
  and Custom-slicer reset, probes the exact endpoint before changing settings,
  and creates a verified same-folder byte-exact backup. There is no automatic
  startup prompt or generic-profile migration.
- Explicit Visual Studio 2026/MSVC v145 release builds for both x64 and Win32,
  with the selected compiler version recorded in each dependency lock marker
  and both optional device-smoke programs compile-checked in CI.

### Compatibility and security

- Existing `PDW.INI` files always take precedence during upgrade. The profile
  does not create, replace, import, or modify Capcode Directory entries or
  `filters.ini`.
- A missing or changed saved endpoint fails closed and asks the operator to
  choose an input; PDW does not silently capture the default microphone.
- SDR# and VB-CABLE remain external, operator-installed products. PDW does not
  download, bundle, license, tune, or configure them, and no network or data
  output is enabled by the profile.
- Exact-head Visual Studio 2026 x64 and Win32 builds, all automated tests,
  device-smoke compilation, portable-package/source-tamper audits, combined
  Setup/profile/upgrade/uninstall smoke, Defender scanning, and CI/CodeQL pass.
- The maintainer has explicitly approved an unsigned public prerelease so users
  can perform the remaining physical SDR, SDR#, VB-CABLE and broader Windows UI
  testing. Those paths are beta and hardware-unverified; trusted Authenticode
  signing and post-signing validation remain mandatory before a stable release.
- Testers should report content-free results through GitHub Issues without
  attaching pager traffic, recordings, credentials, endpoint IDs or settings.

## PDW v5.4 2026 Release

An additive FLEX fragment and display-layout release. Existing protocol
decoders, original fragment content and routing, signal sources, filters, and
external outputs remain available with their established semantics.

### Added

- Optional joining of complete standard FLEX alpha and secure fragment chains,
  while every original fragment continues through the established display,
  filter, duplicate, logging, notification, and output path first.
- Bounded, timeout-controlled fragment state keyed by capcode, message number,
  and message type, with normal, reordered, wrapped, replayed, conflicting,
  and truncated cases covered by synthetic regression tests.
- Message display wrapping that uses the available monitor width and aligns
  continuation text beneath the message column without truncating routed text.

### Compatibility and security

- Joining is disabled by default, excluded from FLEX Group Mode, reset with
  decoder/input changes, and never suppresses or delays an original fragment.
- Expected `0`, `1`, `2` positions may wrap repeatedly. Ambiguous cross-cycle
  out-of-order data fails closed, and exact completed-chain replays inside the
  bounded retention window do not emit an extra assembled copy.
- Reassembly remains memory-bounded and emits no private traffic in diagnostics
  or fixtures; live-radio validation requires authorised synthetic, redacted,
  or licensed traffic.

## PDW v5.3 2026 Release

An additive Capcode Directory filtering release. Existing decoders, protocols,
signal sources, archive retention, and output behaviour remain unchanged.

### Added

- Capcode Directory now owns live filtering as well as address descriptions. It exposes legacy
  reject, exact-text, label, monitor-only, command, separate-file and hit-counter behavior in one
  screen, together with the existing global filter options.
- Message text can require multiple case-insensitive words using `+`, for example
  `PR1+Traffic`; every term must occur, in any order. Existing `&` rules remain supported.
- Expanded Capcode Directory CSV import/export carries all filter-rule fields and hit state.

### Compatibility and security

- Fresh packages retire `filters.ini`. Existing files are merged once without duplicating equivalent
  directory mappings, the known duplicated label/message-text generator error is repaired, and the
  source is retained as a `.migrated` backup. Old encrypted configuration backups remain restorable.
- Directory saves, deletes, imports and reloads rebuild the proven legacy runtime matcher
  immediately, so scheduled file regeneration and manual filter reloads are no longer needed.

## PDW v5.2 2026 Release

An additive Message History export release. Existing decoders, protocols,
filters, signal sources, archive retention, and output behaviour remain
unchanged.

### Added

- **Export CSV...** in Message History writes every row matching the current
  Search, Protocol, and Filtered controls, rather than only the visible page.
- UTF-8 spreadsheet-compatible output with the Received, Protocol, Capcode,
  Name, Agency, Type, Message, and Filter headings, including current capcode
  aliases and complete multiline values.

### Compatibility and security

- Export uses an independently hardened read-only SQLite snapshot so active
  history capture can continue while all matching rows are streamed.
- Spreadsheet formulas and leading control characters are emitted as protected
  text; embedded NUL data is rejected instead of producing an ambiguous file.
- Files are written through a same-folder temporary file and atomically
  replaced only after success. The archive database and its SQLite sidecars
  cannot be selected as export destinations.
- Exported CSV files are unencrypted copies outside PDW retention and purge
  controls and must be handled according to operator privacy requirements.

## PDW v5.1 2026 Release

An additive local-operations release for capcode identification, searchable
history, browser-based monitoring, signal diagnostics, and isolated receiver
workers. Existing decoders, protocols, filters, sources, and output behavior
remain available and unchanged by default.

### Added

- A searchable local Capcode Directory that preserves the raw decoded address
  while attaching protocol-specific display names, agencies, colours, notes,
  enabled state, and CSV import/export metadata.
- Optional bounded SQLite message history and a GET-only live dashboard/API
  restricted to `127.0.0.1`; both are disabled by default and message text is
  excluded from history by default.
- Live audio-spectrum and rolling-waterfall diagnostics derived from the same
  captured samples as the existing waveform without changing decoder input.
- An optional RTL polyphase signal conditioner with an exact legacy bypass;
  it is disabled by default and covered by bypass and processing tests.
- Guarded multi-channel receivers using up to four isolated PDW worker
  processes and distinct rtl_tcp endpoints or direct RTL-SDR devices.

### Compatibility and security

- Multi-channel workers preserve decoder isolation, cannot reuse a receiver,
  cannot overwrite the main settings, and disable network/publishing outputs.
  Endpoint matching canonicalizes local and case-equivalent hosts without DNS;
  workers start suspended inside kill-on-close jobs and use a bounded forced
  shutdown fallback. This release does not split one wideband IQ stream into
  several channels.
- Publishing/data-output address masking also removes capcode aliases and
  agency metadata so local names cannot defeat the privacy control.
- Operator-selected archive files must pass checked SQLite connection defenses
  and a first-on-open bounded integrity check before any schema or message SQL.
- The guided upgrade removes only the exact renamed v5 predecessor executable;
  settings, filters, receiver additions, sounds, logs, and databases remain
  preserved.
- The directory, archive, dashboard, multi-channel manager, and signal
  conditioner are opt-in local features. Offline decoder-comparison tooling is
  intentionally not included.

## PDW v5 2026 Release

The first non-beta release of the modernized PDW line. It retains the complete
legacy decoder, receiver, slicer, filter, audio, serial, display and output
surface while introducing a guided Windows installation and upgrade path.

### Added

- One Windows Setup program containing architecture-matched Win32 and x64 PDW
  application choices, with Win32 retained for legacy receiver libraries.
- Guided installation, existing portable-folder detection, configuration and
  filter migration, Start Menu and optional Desktop shortcuts, and safe
  upgrade/uninstall behavior.
- Release automation for dual-architecture installer inputs, installer audit,
  Microsoft Defender scanning, Authenticode verification, and signing gates.

### Compatibility and security

- Portable use remains supported and uses the same executable and beside-the-
  application configuration behavior as previous PDW versions.
- Setup is per-user and does not require administrator rights. It does not move
  credentials out of Windows Credential Manager or enable any network output.
- Public release remains blocked until the application and Setup signatures
  validate against a trusted publisher and the extracted installation passes
  the current Microsoft Defender scan.

## 4.6.1 Beta

Maintenance release establishing enforceable repository and release rules for
the dual-architecture PDW product. Decoder, protocol, slicer, serial, audio,
receiver, driver, filter, and established output behavior are unchanged.

### Added

- Binding engineering and security policies requiring every release to retain
  Win32/x86 beside x64 and preserve legacy scanner, slicer, driver, receiver,
  and protocol paths.
- A repository release audit that aligns canonical version, executable,
  manifest, workflow artifacts, Readme, changelog, dependency notices, both CI
  targets, prepared-statement SQL safeguards, and the audited file boundary.
- A point-in-time dependency and advisory review for pinned OpenSSL 3.5.7,
  curl 8.21.0, libssh2 1.11.1, Windows SQLite, and operator-managed MySQL ODBC.

### Changed

- Removed obsolete VC6/VS2017 project state, generated resource caches, a
  duplicate v3.1 runtime archive, unused source variants, and unreferenced
  bitmaps. CMake is now the only maintained project definition for x64 and
  Win32.
- Advanced all current product, About, resource, manifest, workflow, package,
  branch, fork, and documentation identity to PDW v4.6.1 Beta.
- Packaging and CI now run the release audit before producing an artifact.
- Stabilized the main command bar's icon-and-label layout using the supported
  Windows mixed-button toolbar styles so labels no longer clip into the message
  column header during startup, resize, restore, or maximize.
- Added a dedicated visible signal-quality percentage beside the Live Input
  waveform, including compact-width presentation, instead of leaving the
  quality value hidden behind the meter.

### Compatibility and security

- No Visual Basic source is present. Any future Visual Basic or runtime
  introduction requires explicit supported-version, licensing, security, and
  dual-architecture review.
- SQLite and MySQL decoded-event fields remain bound parameters; table names
  remain restricted identifiers. Optional outputs remain disabled by default.
- No legacy decoder, protocol, slicer, driver, receiver, WinMM, serial, filter,
  configuration, or delivery path was removed.

## 4.6.0 Beta

Dual-architecture follow-up to the merged 4.5 Beta release. The same decoder,
settings, and output behavior is now built and tested for both x64 and Win32,
while Win32 remains available for older receiver drivers and serial hardware.

### Added

- Native x64 Release builds, tests, CI artifacts, and portable packages beside
  the existing Win32 equivalents.
- Architecture checks for optional receiver DLLs, with clear diagnostics when
  a 32-bit DLL is selected in x64 PDW or a 64-bit DLL is selected in Win32 PDW.
- A maintained Windows architecture guide covering package choice, receiver
  compatibility, and the architecture-neutral `rtl_tcp` path.

### Changed

- Removed pointer-width assumptions in shared UI, message, and signal-source
  paths so the same source compiles cleanly for x64 and Win32.
- Made CI and release packaging architecture-aware without removing any legacy
  decoder, WinMM, serial, slicer, filter, or output path.
- Centralized current executable naming and aligned product, resource,
  manifest, workflow artifact, branch, and package identity to PDW v4.6.0 Beta.
### Compatibility

- Win32 remains the recommended build for legacy x86-only receiver DLLs and
  hardware drivers. The x64 package intentionally excludes x86-only receiver
  binaries and DOS-era VxD support assets.
- `rtl_tcp` remains architecture-neutral because PDW communicates with it over
  TCP rather than loading its receiver driver into the PDW process.
- No decoder algorithm, protocol default, filter boundary, or optional-output
  default changed for this release.

## 4.5.0 Beta

Compatibility-first integration release. The v4.1 layout and legacy decoder,
input, filtering, display, logging, SMTP, Apprise, FTP, publishing, and
hardware paths remain available in one executable.

### Added

- One post-filter decoded-message router used by additive destinations without
  replacing the established display/filter/deduplication boundary.
- Disabled-by-default MQTT, SQLite, MySQL through Windows ODBC, loopback-first
  read-only Telnet JSON, and native Windows notification outputs.
- Content-free Delivery Health counters, bounded history, and non-intrusive
  taskbar/sound alerts. Health records never retain pager addresses or decoded
  message text and cannot alter a destination's result.
- Optional standard FLEX K/F/C alpha-fragment reassembly. Original fragments
  are always processed first; a strict, bounded shadow observer can add one
  marked assembled copy after a complete chain. FLEX Group Mode remains on its
  legacy path.
- Warning-clean unit coverage for optional data outputs, delivery health, INI
  preservation, and FLEX fragment sequence, timeout, capacity, restart, and
  truncation behavior.
- Redistribution-safe raw-symbol POCSAG alpha, numeric, and tone-only fixtures
  that compile the unchanged legacy decoder and check exact address, mode,
  type, bitrate, payload, and clean-codeword error results without captured
  pager traffic.
- Optional, non-CI WinMM and WASAPI device smoke executables plus a maintained
  live-input acceptance matrix.
- CI tests for versioned publishing-job persistence, deterministic delivery
  transitions, restart-unique event IDs, and disabled-by-default release
  configuration. The Release suite now contains 24 tests.
- An image-approved native Windows command bar, clickable live-input meter,
  quiet status bar, and single-instance modeless Settings Center with search,
  draft Apply/Revert behavior, persistent navigation, and an **About me** page.
- Password-encrypted portable backup and restore for every saved INI setting,
  filter, receiver frequency, username, and supported Credential Manager
  secret. Backup / Restore stays under General; file transfer and web
  publishing now share **Data outputs**, removing the duplicate navigation page.

### Changed

- Hardened corrupt-frame bounds, long-address handling, COM/serial cleanup,
  audio device recovery, worker shutdown, SMTP queue/TLS behavior, and filter
  parsing without replacing valid legacy output.
- PDW settings saves now merge generated known values into the existing INI.
  Comments, unknown keys, unknown sections, line endings, and BOMs survive;
  stale managed FTP entries and reset-only known values are still removed.
- GitHub CI now builds every configured Release target before running CTest,
  so newly added suites cannot be silently omitted.
- Product, executable, package, artifact, and release-branch naming is aligned
  to PDW v4.5.0 Beta.
- Publishing now durably records the original event ID, frozen static output
  folder, selected/completed/failed destinations, and independent retry counts
  before enqueue. Pause and restart retain work; completed destinations are not
  repeated; a failed destination cannot consume another destination's retries;
  monotonic crash-state is recovered; duplicate pending IDs are suppressed;
  and legacy version-1 or payload-only jobs remain loadable.
- Static publishing restores its bounded rolling history after restart, repairs
  torn JSONL tails, flushes history and rolling files before recording delivery
  completion, and keeps queued events bound to the folder selected at intake.
- Decoded-event IDs now include a Windows-generated GUID while retaining the
  readable UTC prefix and filename-safe format.
- Added keyboard tab access to five legacy checkboxes, corrected High Contrast
  on-to-off palette refresh, retained the old volume mixer behind a current
  Windows fallback, centered dialogs on their owner monitor, and DPI-scaled
  Delivery Health columns.
- Normal developer builds now copy `PDW.pdf` beside the executable so F1 help
  works outside the portable package. Package review scans every staged INI
  for non-empty secret fields, including indented entries.
- Reorganized the main menu into File, Monitor, Filters, Outputs, View, and
  Help while preserving command IDs and accelerators. Menus, command controls,
  signal surfaces, and retained dialogs now use the approved Windows light/dark
  palette. Settings typography and full-child resize repainting prevent clipped
  headings, duplicated pixels, and fragmented button labels at compact sizes.
- Made the command bar's 54-pixel icon-and-label geometry authoritative from
  first paint through resize, maximize/restore, DPI, and display changes. The
  common-control content pass is retained for correct text placement, then its
  legacy outer height is overridden before monitor panes are positioned.

### Compatibility

- Every new delivery adapter and FLEX reassembly remain disabled by default.
- WinMM, WASAPI fallback, serial slicers, `.rec` playback, filters, logs, WAV
  alerts, legacy protocols, SMTP, Apprise, FTP/FTPS/SFTP, static publishing,
  and webhooks remain in the same program.
- Failed, incomplete, out-of-order, timed-out, or capacity-limited FLEX
  assemblies never suppress the fragment output that older PDW versions show.
- Existing INI extensions remain intact when settings are saved.

## 4.1.0 Beta

Beta release.

### Added

- Optional `WindowTitle` setting for naming separate PDW installations. The
  name appears in the main window and system-tray tooltip.
- Current Windows and Visual Studio 2022 build instructions.
- A modernization roadmap with explicit decoder-compatibility safeguards.
- Continuous multi-file uploads over FTP, explicit FTPS, implicit FTPS, or
  password-authenticated SFTP, with configurable server, remote folder, mode,
  and interval.
- Windows-trusted certificate verification for FTPS and mandatory SHA-256 SSH
  host-key verification for SFTP.
- Background file snapshots and upload status logging in `FileTransfer.log`.
- Windows Credential Manager storage for the hosting password.
- A checksum-verified dependency build for OpenSSL, curl, and libssh2.
- An **Options > Apprise** modal with an exact **Enable Apprise** control,
  authenticated HTTPS API settings, masked Credential Manager persistence,
  sanitized delivery status, and a background test-notification action.
- Provider-neutral notification events and filtered-only Apprise routing while
  retaining SMTP/email as an independently configurable channel.
- Notification routing, privacy-body, payload, severity, and retry unit tests.
- A task-oriented six-menu layout, text toolbar, grouped Settings hub, and
  System/Light/Dark appearance modes.
- Current Windows Common Controls styling and per-monitor DPI awareness.
- Updated About metadata crediting Kieran O'Rourke for the v4.1.0 beta work.
- A **Start PDW with Windows** setting. Automatic sign-in launches wait five
  seconds so Windows can finish loading audio devices and other services;
  manual launches remain immediate.
- Event-driven WASAPI capture as an automatic fallback when the retained WinMM
  input cannot open the selected legacy format.
- Reconnecting `rtl_tcp` input and optional in-process RTL-SDR USB input via a
  dynamically loaded vendor DLL; neither is required for PDW to start.
- Operator WAV/SigMF signal recording and replay with automatic restoration of
  the previous audio, radio, or serial source.
- Adaptive DC/envelope tracking and hybrid four-level FLEX slicing. Existing
  A/C phase decisions stay on the legacy sign path while enhanced inner/outer
  decisions add B/D phase capability.
- Opt-in web publishing with a jurisdiction acknowledgement, JSON, JSONL, RSS,
  Atom, responsive HTML, generic HTTPS webhooks, bearer/HMAC authentication,
  published-copy privacy transforms, asynchronous retry, persistent queueing,
  pause/rate controls, and DeadLetter retention.
- Synthetic signal, recording, radio-demodulation, candidate-consolidation,
  capture-conversion, and publishing-format tests.
- A portable receiver catalogue with a bundled 32-bit RTL-SDR standard pack,
  connected-device names, legacy side-by-side DLL fallback, safe custom
  librtlsdr package import, and an optional WinUSB setup tool kept in the same
  `Receivers` directory.
- Adjustable 5-25 kHz NFM low-pass bandwidth for direct and RTL-TCP inputs.
- Live waveform, level/noise/clipping/eye metrics, quality history, FLEX phase
  error totals, and recording-based comparison of all 1,000 custom legacy
  threshold/centering/resync combinations.

### Changed

- Centralized application, resource, and build version metadata.
- Updated product metadata from the Windows XP-era description.
- Modernized the CMake target layout while retaining a Win32 build.
- Updated GitHub Actions to Node.js 24-compatible action versions.
- Replaced the checked-in OpenSSL 3.5.5 bundle with a reproducible OpenSSL
  3.5.7 Win32 build. Added curl 8.21.0 and libssh2 1.11.1 for the secure file
  transfer protocols.
- Normalized touched legacy source files from Windows-1252 to UTF-8.
- Preserved Windows-1252 runtime marker bytes through explicit MSVC source
  and execution character-set settings.
- Routed decoded-message email and push delivery through the notification
  manager without changing the existing SMTP selection modes.
- Reworked dialog sizing and typography to prevent clipped text and keep the
  filter manager inside the current monitor's working area.
- Replaced the fixed-background signal bitmap with scalable, theme-aware
  signal bars and explicit reception-quality states.

### Compatibility

- POCSAG, FLEX, ACARS, MOBITEX, and ERMES decoder algorithms are unchanged.
- Existing `pdw.ini` files remain compatible; `WindowTitle` defaults to empty.
- File transfer is disabled by default. Existing FTP settings remain valid and
  default to the classic FTP protocol. Passwords saved by the preliminary FTP
  implementation remain recognized.
- Apprise is disabled by default. Existing `pdw.ini`, filters, and SMTP/email
  settings remain compatible; Apprise secrets are not stored in the INI file.
- The executable remains 32-bit for legacy hardware compatibility.
- WinMM, serial slicers, `.rec` playback, INI files, filters, logs, WAV alerts,
  and all legacy protocol parsers remain available in the same executable.
- Publishing and radio inputs are disabled or unselected by default. Publishing
  cannot be enabled without the operator's jurisdiction acknowledgement.
- Receiver packages remain dynamically loaded only after selection. The
  default source remains the legacy local input, and every legacy input preset
  remains available after optional recording calibration.

## 3.2b01

- Added SSL support to the SMTP client.
- Last application beta before the 3.3 modernization work.

## 3.12

- Stable open-source release published in July 2013.
