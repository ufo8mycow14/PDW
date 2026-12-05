# Radio, recording, and replay

Open **Settings > Signal & radio > Signal source, receiver and replay** (or **Monitor > Radio and replay...**). These inputs are
additional choices inside the same `PDW v5.5.7 2026 Release.exe`; no separate radio edition or service is required.

For direct RTL-SDR operation, I select the USB receiver source inside PDW; SDRSharp
and Airspy applications are not required. In v5.5.3 I accept the RTL-SDR driver's
unchanged-correction result at zero PPM and keep startup retry active when the
configured modern receiver is unavailable. Late device availability no longer
waits for dismissal of a startup error dialog. This does not bypass a real tuner
error or unsafe shutdown/quarantine, and a running source still requires accepted
decode rows to establish receiver health.

### Restarting a configured radio

A normal **File > Exit** releases the receiver and stays closed. Reopening PDW
uses the saved source and settings without opening the radio dialog. **Start PDW
with Windows** writes a per-user Startup shortcut passing `/startup`, which
waits five seconds for USB and audio endpoints to enumerate and suppresses
blocking audio-device error dialogs when no recording endpoint is present; PDW is
not a service running before sign-in, and internal companion flags
(`/receiver-watch`, `/channel-worker`) are managed automatically by PDW.

For a configured main RTL-SDR or RTL-TCP session a second copy of the same image
waits without opening a receiver or a window. It exits on intentional shutdown.
After a recognized process crash it waits for exit, then relaunches the same
installed executable. A manual relaunch wins the existing single-instance guard.
To avoid repeatedly launching a broken program, at most three consecutive short
crash recoveries are attempted, with 1, 2 and 4 second delays. A run lasting a
minute resets that count. Forced termination by an operator is not a crash test.
Isolated multi-channel workers are not relaunched by this mechanism.

Direct USB capture distinguishes missing IQ transfers from a quiet channel.
Eight seconds without a nonempty callback, including immediately after opening,
triggers a safe stop and re-open using the same settings. It never retunes on
the absence of pager rows. An unreleased device remains quarantined, not opened
twice. Digitally filled midscale IQ blocks break stale decoder synchronization;
this is not an RF squelch or a minimum reception level.

For a **content-free** live check on the receiver PC, run
`scripts\observe-receiver-health.ps1 -ProcessId <main-PDW-PID> -Seconds 240`.
Use the process with the main PDW window, not the watcher. The observer holds a
temporary session-local memory mapping: PDW returns numeric receiver, worker,
queue, accepted-row and BCH counters, without message data, identifiers, audio,
IQ recordings, network output or a persistent log. Sampling stops after at most
four minutes. A fresh IQ callback plus increasing samples proves input flow,
not reception of any particular page. Correlate changes in accepted rows with
an authorized, known same-channel transmission to establish a hit or miss.

## Local audio and serial compatibility

The existing Input Setup dialog remains the authority for legacy serial and
local audio configuration. An identityless legacy input tries the original mono
unsigned 8-bit WinMM path first and uses event-driven WASAPI only if Windows
rejects that format. A saved stable endpoint is opened by its exact Windows ID
through WASAPI from the start; PDW never converts that identity back to a
mutable WinMM ordinal. Both paths normalize supported PCM/float formats before
feeding the existing protocol routines. Device loss triggers a bounded retry.
If Windows does not confirm that a WASAPI thread stopped, PDW retains its
handles and sink, suppresses stale samples, and blocks replay or any alternate
source until the thread exit is confirmed or PDW is restarted.

Serial two-level and four-level slicers, inversion settings, sample-rate/audio
configuration presets, `.rec` playback, and WAV alerts are unchanged.

Optional hardware smoke executables verify the current default WinMM and
WASAPI capture endpoints without saving any samples. They are excluded from
the normal CI suite because audio devices vary between computers. Build and
run instructions plus the maintained device matrix are in
`docs/LIVE_INPUT_ACCEPTANCE.md`.

## RTL-TCP

Select **RTL-TCP compatible network receiver**, enter host, port, frequency
(`Hz`), IQ rate, audio rate, 5,000-25,000 `Hz` NFM bandwidth, manual gain in
`0.1 dB` steps (for example `280` displays `= +28.0 dB` live beside the field)
or **Automatic gain**, and PPM correction, then use **Test selected source**. PDW
validates the `RTL0` header, configures the tuner, FM-demodulates and resamples
IQ in process, and reconnects after a dropped connection. No decoded text is
sent to the RTL-TCP server.

**Enhanced IQ filtering and resampling** is an optional RTL-only signal
conditioner. It applies a 60 dB windowed-sinc polyphase channel filter before
the FM discriminator, then applies a second anti-alias filter while converting
the discriminator stream to the configured audio rate. This can reduce
out-of-channel energy and resampling aliases without changing POCSAG or FLEX
protocol logic. It is disabled by default; with the box clear and NFM selected, PDW executes
the original one-pole low-pass and averaging path sample-for-sample.

The NFM bandwidth defaults to **12,500 Hz** and retains its established
interpretation as the one-sided filter cutoff. Valid saved values are preserved.
Filtering cannot restore samples lost to tuner overload, clipping,
USB loss, or insufficient RF signal. Compare the same legal diagnostic
recording with the option off and on before retaining it for a receiver.

The displayed percentage is an **audio score**, not antenna strength, SNR or
the percentage of correct message characters. Noise alone can produce a
nonzero score, and a transmission starting or ending can move it substantially.
Use validated frame/error counts and accepted readable rows to assess decoding.
The measurement window is fixed in samples so changing USB callback sizes does
not change the score for the same audio.

For RTL-SDR and RTL-TCP paging, protocol time advances as decoder audio is
consumed. Late callbacks no longer switch a valid FLEX frame back to 1600
symbols/s early. The worker still services housekeeping on wall time, and a
receiver that stops delivering audio can show idle. A reported sample gap
resets framing; an incomplete header cannot carry across it. On the direct
USB route a callback stall far beyond one bulk buffer is also reported as a
gap, because the driver drops whole buffers silently when its ring overruns;
containing the loss at the gap prevents one missing buffer from misaligning
the rest of the frame.

With the enhanced conditioner enabled for paging, PDW also band-limits the
44.1 kHz discriminator stream to data bandwidth (41-tap linear-phase FIR,
4 kHz cutoff) immediately before slicing. Discriminator noise rises with
frequency, so this removes most out-of-band hiss without changing symbol
timing placement, slicer thresholds or protocol logic. It applies only to
enhanced RTL-SDR/RTL-TCP paging; local audio, replay, serial slicers,
ACARS/MOBITEX and the RTL compatibility demodulator keep their established
sample paths.

For four-level FLEX, the decoder learns its inner/outer thresholds from the
two-level sync and holds them through a validated frame. This prevents payload
imbalance from shifting the thresholds. It is internal decoder operation and
does not enable the optional audio DC-removal effect or other audio processing.

## RTL-SDR USB

### Demodulation, squelch and audio processing

In **Radio and Signal Sources**, select **Demodulation and audio...**.
New settings and the **Defaults: NFM / all off** button select NFM with
squelch, de-emphasis, speech filtering, noise reduction and every audio
enhancement disabled. Existing saved receiver and enhanced-IQ settings
remain independent. The dialog edits a draft: its OK returns to the radio
dialog. **Apply** restarts the source and saves while leaving the dialog open;
**OK** applies and closes it. **Cancel** discards changes made since the most
recent successful Apply. Source-start or save failures retain the existing
rollback and receiver-quarantine protections.

| Control | Settings |
| --- | --- |
| Demodulation | NFM, WFM mono, AM. NFM retains the existing receiver BW cutoff (5–25 kHz). WFM cutoff: 50–100 kHz; AM cutoff: 2–15 kHz. These are one-sided cutoffs. WFM requires at least 32 kHz audio. |
| RF squelch | Off by default; threshold −100 to 0 dBFS, hysteresis 0–20 dB, hang 0–2,000 ms. Defaults when enabled: −50 dBFS, 3 dB, 150 ms. |
| De-emphasis | Off, 50 microseconds, 75 microseconds. |
| Speech filter | Off; adjustable high-pass 50–2,000 Hz and low-pass 1,000–10,000 Hz. Default band: 300–3,000 Hz. The upper cutoff must exceed the lower cutoff and remain below half the audio sample rate. |
| Noise reduction | Off; a soft noise gate, with threshold −100 to 0 dBFS, attenuation 1–60 dB, attack 1–200 ms and release 10–2,000 ms. Defaults: −45 dBFS, 12 dB, 5 ms, 100 ms. It attenuates quiet passages; it does not remove noise mixed with a strong signal. |
| Audio DC removal | Off; when enabled, removes the audio DC component with a 20 Hz high-pass. |
| Audio gain | Off; manual gain −24 to +24 dB, initially 0 dB. |
| Audio AGC | Off; target −30 to −3 dBFS, maximum gain 0–40 dB, attack 1–200 ms, release 10–2,000 ms. Defaults: −12 dBFS, 20 dB, 10 ms, 250 ms. This is separate from tuner automatic gain. |
| Audio limiter | Off; ceiling −12 to 0 dBFS, initially −1 dBFS. |

These options process the RTL-TCP and direct RTL-SDR audio that enters the
decoder; they are not a separate speaker-monitor path. Local/virtual audio,
serial slicers and recording replay retain their established behaviour.
AM and WFM require channel filtering; NFM keeps the existing optional
enhanced-IQ switch and its compatibility path. WFM does not decode broadcast
stereo or RDS.

Leave voice processing and squelch off for pager decoding: voice filters alter
data transitions, AGC can alter four-level spacing, and squelch can cut off
frame acquisition. Closed squelch emits silence without shortening the stream.
RF squelch measures digital IQ power, not calibrated antenna power; the enhanced
path measures channel-filtered IQ, while the compatibility path measures input
IQ and can open on adjacent signals.

The live **audio score** is a heuristic based on demodulated level, differences
between samples and clipping. It is not RF strength, SNR, BER or message
accuracy. The diagnostics box is scrollable and selectable, including decoder
queue, drops, reset-discard and lag. Paging BCH reports corrected bits,
corrected words and uncorrectable words separately. Other flagged checks include
protocol checksum, address and missed-group checks, not additional BCH failures.
The FLEX A–D counts are affected payload words, not bad characters or error rates.

The four-level slicer's internal DC estimate tracks slow drift over about
227 ms at the 44.1 kHz decoder reference rate. The previous approximately
23 ms response could follow the data's short-term imbalance and confuse
inner and outer levels, producing phase-B errors even on clean synthetic
four-level FLEX. The corrected response preserves the legacy sign decision.
This internal decoder estimate is distinct from the optional audio
DC-removal effect, which remains off by default. Synthetic acceptance does
not establish perfect live reception.

During a validated FLEX frame, enhanced direct RTL-SDR and RTL-TCP input now
track crossing phase gradually instead of jumping the sample clock to each
edge. This prevents edge jitter from skipping short symbols. Acquisition,
POCSAG, local audio, replay and the RTL compatibility path retain their prior
clock placement; the 1600-to-3200 crossover still places its first sample
directly. Four-level thresholds are held after sync so biased payload data
cannot shift their own decision levels. These decoder corrections do not
enable any optional audio effect.

Select **Direct RTL-SDR USB receiver**. The Win32 distribution includes a
standard 32-bit receiver package for common RTL2832U devices and RTL-SDR Blog
V3, V4 and V4L models under `Receivers\RTL-SDR`; the x64 package requires a
trusted matching x64 library or RTL-TCP. PDW lists connected devices by name
and index. The device test opens the selected receiver and applies tuner
settings without changing the saved source until **Apply** or **OK** is selected.

Use **Add receiver...** to import a matching-architecture `rtlsdr.dll` or
`librtlsdr.dll`. PDW checks the PE architecture and required receive API, then
copies the primary library and neighbouring DLL dependencies into a portable
`Receivers\Custom` package. Existing compatible DLLs beside
`PDW v5.5.7 2026 Release.exe` remain selectable as a legacy fallback. Arbitrary vendor
APIs are not loaded as if they were librtlsdr; those receivers can feed PDW
through local/virtual audio or an RTL-TCP-compatible bridge.

The optional Zadig utility and matching source are under `Receivers\Driver
Tools`. It can install WinUSB for RTL-SDR hardware, but it requires
administrator approval and selecting the exact receiver interface. PDW never
launches it or changes a Windows driver automatically; from **Monitor > USB SDR
devices and drivers...** (or **Scan USB devices...** in **Radio and Signal
Sources**), an operator can scan connected USB SDR interfaces, auto-detect
compatible hardware, browse worldwide HF/VHF/UHF USB SDR models, generate a
Windows 10/11 Inbox WinUSB `.inf` specification under `Receivers\Driver
Tools\Generated` (kept local and excluded from Git and release packages), and
explicitly launch Zadig, import a matching `rtlsdr.dll` package, or click
**Configure in Radio...** to open **Radio and Signal Sources** pre-populated
with the detected receiver package and USB device index.

Direct/modern capture feeds a fixed-capacity, preallocated decoder worker. The
capture callback does not wait for the Windows message loop, and decoded pane
refreshes are coalesced back onto the UI thread. Signal diagnostics expose
queue depth/high-water/drops, lag, accepted-row freshness, worker lifecycle,
process resources, and meter resources. Hardware acceptance must use the
trusted-feed correlation gate in
[`DIRECT_RTL_SDR_SOAK_ACCEPTANCE.md`](DIRECT_RTL_SDR_SOAK_ACCEPTANCE.md); fresh
IQ callbacks or a moving signal meter are not sufficient evidence of health.

## SDR# and VB-Audio Virtual Cable

For a new `PDW.INI`, Setup offers an explicit **SDR# + VB-Audio Cable
(Adelaide FLEX)** local-input profile. SDR# and VB-Audio Cable remain separate,
operator-installed products. Before named-profile capture, PDW must resolve one
unique active `CABLE Output (VB-Audio Virtual Cable)` recording endpoint and
persist its exact Windows identity. `AudioDevice=0` remains only as a legacy
compatibility value; a missing, ambiguous, invalid, or changed saved identity
fails closed instead of selecting another input. Existing and portable users
can preview and explicitly apply the same preset from this dialog; the action
creates a verified settings backup and does not touch filters, the Capcode
Directory, message history, receivers, or WAV files. See
[`SDRSHARP_VBCABLE_PROFILE.md`](SDRSHARP_VBCABLE_PROFILE.md) for the exact SDR#
and decoder settings.

## Diagnostic WAV and SigMF

Recording observes normalized samples without changing the decoder input. WAV
is written as 16-bit mono. SigMF is written as `rf32_le` plus sample-rate
metadata. The in-memory diagnostic safety limit is 25 million samples; PDW
reports when that limit truncates a recording.

Replay accepts mono/stereo PCM8, PCM16, or float32 WAV and real float32 SigMF.
It accepts sample rates from 8,000 to 192,000 Hz. Modern capture and replay
convert audio to the decoder's 44,100 Hz reference rate; samples already at
that rate pass through unchanged. Discontinuities, pause/resume and rate
changes discard partial protocol state before reacquisition. Finite replay
flushes the resampler tail without extending the recording duration.
Replay runs through the normal PDW decoder functions in real time, then restores the exact prior live
audio/radio/serial source. Stop a diagnostic recording before starting replay.

The same dialog shows a rolling discriminator waveform, audio spectrum,
waterfall, receive-quality history, level, noise, clipping, eye opening, audio score,
and the decoder counters described above. **Calibrate replay...**
tests all 1,000 custom threshold/centering/resync combinations against the
selected recording and offers the best signal-based result. Applying it uses
PDW's existing Custom configuration; every legacy receiver preset remains
available. This is an operator-approved suggestion, not a replacement for
protocol-level frame/error comparison on representative recordings.

Only use synthetic, redacted, or explicitly licensed recordings in bug
reports or public repositories. Pager traffic can contain private information.
