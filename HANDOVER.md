# PDW v6.0.0 2026 Release handover

## Comprehensive audit remediation & privacy guards — 23 December 2026 (local branch `fix/audit-remediation-20261223`)

- **User filters & database exclusion hardened (defense in depth):** Upgraded
  `Test-PdwForbiddenPackageArtifact` in `scripts/release-provenance.ps1` with
  unanchored mixed-case matching for filter/capcode data files
  (`sample.filters.ini`, `sample.filters.csv`, `capcode_list.json`, etc.), all
  SQLite/DB sidecars (`.sqlite-wal`, `.sqlite-shm`, `.sqlite-journal`,
  `.sqlite3-*`, `.db-*`, `.db3-*`), runtime dirs (`Logfiles/`, `backups/`,
  `Published/`, `PublishQueue/`, `DeadLetter/`, `Generated/`), and neutral
  allowlists for `.ini`, `.df`, and `.csv`/`.tsv`. Enforced across
  `stage-installer-input.ps1`, `package-release.ps1`, `build-installer.ps1`,
  `installer/PDW.iss` `Excludes`, `audit-release.ps1` (`git ls-files`), and
  synthetic positive/negative tests in `tests/release_provenance_smoke.ps1` (CI).
  Existing operator files remain preserved on upgrade.
- **Historical & draft `451234972` (`v5.5.4-beta.1`, commit `53816355`) privacy status (closed 24 December 2026):**
  - *Provenance verified locally:* Commit `53816355` contains zero `filters.ini`,
    SQLite/DB, CSV, or log files; `packaging/PDW.INI` and deleted
    `packaging/PDW-Adelaide-FLEX.INI` had empty credential/filter/path fields.
    Historical `packaging/filters.ini` (`80fd35d`, removed in `21308a2`) was an
    empty 23-byte `[Filter] FilterCount=0` stub.
  - *Draft ZIP payload inspected & deleted:* Verified on `KIERAN` via
    authenticated `gh` (`ufo8mycow14`): all 3 `SHA256SUMS.txt` hashes matched,
    both `PDW-v5.5.4-2026-Release-Win32.zip` and `...-x64.zip` (566 entries
    each) contained zero filter/capcode/DB/sidecar/CSV/log/backup files, and all
    20 `.INI` entries matched `53816355` (CRLF) byte-for-byte. Draft
    `v5.5.4-beta.1` (`451234972`) was then deleted (`0` drafts, `0` public
    releases remain) and the temp download folder removed. Caveat:
    `Setup.exe` (`303d51fabe...2196fa`) was not unpacked (no `innoextract`/
    `innounp`/`7z` on `KIERAN` or `REMOTE`).
  - *251 active CI artifacts (`3,848.4 MiB`, `2026-11-19`–`2026-12-13`):* All 36
    unique `head_sha`s exist in local git with `0` forbidden tracked files (all
    28 commits from `693ff6da`–`e0ad7497` ship only the 6-byte empty `[PDW]`
    `PDW.INI` and no Adelaide preset); the 3.85 GiB of artifact ZIPs were not
    downloaded/unpacked.
  - *Repo safety note:* `REMOTE`'s `origin` points to `ufo8mycow14/PDW.git`;
    `KIERAN`'s clone points to upstream `Discriminator/PDW.git` — push only from
    `REMOTE` (`gh` token refresh needed on `REMOTE`).
- **Security, dependency, CI, updater, freeze & decoder remediations:**
  - Pinned 4 minimal WinCNG `libssh2 1.11.1` CVE backports under
    `scripts/patches/libssh2/` (`CVE-2026-55200`, `CVE-2026-66035`,
    `CVE-2025-15661`, `CVE-2026-66032`) with SHA-256 checks in
    `scripts/build-dependencies.ps1`; rebuilt patched `libssh2` + `curl 8.24.0`
    (`out/dependencies-patched/{x64,x86}`). `OpenSSL 3.5.11` is not released
    yet (planned Jan 2027); `CVE-2026-120664` is unreachable via `utils/smtp.cpp`.
  - Pinned all `.github/workflows/build.yml` Actions to 40-char SHAs + added
    `.github/dependabot.yml`; fixed `THIRD_PARTY_NOTICES.md` (`curl-8_24_0`),
    `Driver Tools/README.md`, `Receivers/RTL-SDR/receiver.ini`,
    `docs/DEPENDENCY_SECURITY.md`, and `docs/ROADMAP.md`.
  - Implemented `S3-01`–`S3-12` (CLI injection hardening + explicit
    `lpApplicationName`, `update_install.cpp` mutable DB/log/queue exclusion,
    batched SQLite hit-update tx + 200 ms debounce + non-blocking sync +
    `!IsCapcodeDirectoryDialogActive()` timer guards, two-phase updater
    `Ready()`/`Approve()`, paginated `/actions/runs`, webhook `curl_url` /
    `FOLLOWLOCATION=0L`, SMTP mailbox check + plaintext AUTH warning, lock-free
    Telnet `Broadcast()`, spreadsheet-safe Capcode CSV export, dashboard UTF-8 /
    `%00` / 8-worker pool, `SecureZeroMemory` before `CredFree()`,
    `LOAD_LIBRARY_SEARCH_SYSTEM32` on `uxtheme.dll`, `LogPath()` traversal guard,
    `ProtocolMetadata()` escaping, `HMAC()` check, zero-wipe
    `restore_temporary_file.h`).
  - Implemented `OUT-BUG` (`ResolveMatchedFilterLabel()` on `visibility.repeat`)
    and `F-01`–`F-31` (`sound_in.cpp` atomics, `rs232.cpp` quarantine/COM10+/carryover,
    `rtl_tcp_source.cpp` cancellable DNS + non-blocking connect + `-2` mask + `0x08`
    AGC + `0..600` gain, `Flex.cpp` `MODE_SHORT_INSTRUCTION` + 2026 `FlexTIME()`
    rollover/validation + bounds, `Pocsag.cpp` `% 7` + single division, `acars`/
    `mobitex`/`ermes`/`decode`/`Ostype`, `DecodeQualityTracker` mutex,
    `PdwWindowTitleGuard` across `Misc.cpp`, `ermes.cpp`, `mobitex.cpp`, and
    `Flex.cpp` (with test-harness stubs), transient SQLite lock filtering in
    `tests/gateway_outbox_tests.cpp`, `usb_sdr_catalog` V4/V4L split,
    `receiver_catalog` PE check, `pager_totals` DST/temp).
  - **Retracted `F-20`:** Preserved the verified v6.0.0 invariant that both
    `g_assembledMessageVisibility` and `g_countedPagers` deduplicate repeated
    broadcasts across capcodes within the window (`receiver-native-filtered-repeat`).
- **Local branch decision & holds active:** Committed locally on reversible
  branch `fix/audit-remediation-20261223` (`master` untouched at `e0ad749`) so
  clean-tree installer fail-closed gates run cleanly. No pushes, tags, signing,
  packaging, installs, live-process/config/DB changes, credential changes,
  MemoryCore writes, or deletions performed.
  Verification: full `65/65` CTest passed on both `x64` and `Win32/x86` prior to
  the final title-guard/outbox-test edits; full rebuild plus `14/14` impacted
  CTest passed on both `x64` and `Win32/x86` afterward, and `audit-release.ps1`
  exited `0`. See the 23 December audit closeout report for `R-01`–`R-13`
  reconciliation, draft `451234972` blockers, and the keep/prune manifest.

## Delivered pages and pager totals — 13 December 2026

The display can correct checked FLEX alpha deliveries without enabling the
hold-before-routing option. Mixed numbered sets use the same queue regardless
of which page arrived first. Route previously held pages only once. Do not
resend a display correction, substitute an older payload for a missing piece,
or infer a match from arrival time. See [join rules](docs/FLEX_FRAGMENTS.md).

**View > Show incomplete message warnings** is initially checked. Toggling it
changes the display, not delivery classification. An earlier incomplete row
is still a session observation after its replacement. The separate
[pager totals](docs/MESSAGE_ARCHIVE_AND_DASHBOARD.md#pager-totals) count finished
messages. Keep the local count files out of portable packages and reports.
Use `receiver-delivered-pager-merge` for a synthetic restart and mixed-page
check. A live success percentage still requires an independent reference.

## An intervening frame in the earlier pair — 13 December 2026

The `ca1ec9b` Win32 and x64 packages each displayed a complete synthetic
message followed by an isolated copy of its Part 2. All 20 fragment checks
passed. Moving a control frame outside the earlier pair removed the split.
Both updated developer builds completed all five numbered sets in either
order. [Reproduction and limits](docs/REPOSITORY_AUDIT.md#interleaved-history).

The exception affects only evidence retained for the earlier completion.
Do not relax adjacency for a new pair. A changed start is not proof that a
transmission is new. Keep the expiry, reset and repeated-copy counters
separate when troubleshooting. No tuning or configuration change is needed.

## Reused number across expiry — 13 December 2026

Both `faa8972` packages passed the normal-speed late-cycle replay. A
separate [timing regression](docs/REPOSITORY_AUDIT.md#number-reuse-at-expiry)
found a lost start when the previous use of a number expired between halves.
Keep the original ending vetoes for each candidate, not the entire replay
record. Both targets now pass all 20 timing cases. This fix does not recover
an unreceived word or turn a failed checksum into a valid message. Do not
infer live accuracy from replay success or from counts of displayed rows.

## Late fragment cycle — 13 December 2026

`38f91aa` passed the GitHub build and CodeQL workflows and installed through
the daily updater. Three four-minute checks on that installation recorded
no incomplete rows or dropped capture blocks. That does **not** rule out a
shortened join. A subsequent [synthetic replay](docs/REPOSITORY_AUDIT.md#late-fragment-cycle)
reproduced one even with all fragment checks passing. Compare complete text
and order, not only counters. The fix requires no change to tuning, filters
or operator profiles. Keep the physical reference comparison separate.

## Outbox regression — 13 December 2026

The first GitHub run for `0fa4a88` failed `gateway-outbox` on x64. Do not
install from that run. The follow-up replaces timing assumptions with a
[controlled worker pause and exit check](docs/REPOSITORY_AUDIT.md#outbox-restart-under-load).
Require both builds, Setup and CodeQL on the new commit before upgrading.

## Standalone address conflicts — 13 December 2026

The preceding `7a291c3` Win32 build completed an automatic upgrade with a
clean shutdown and restart. In 240 subsequent readings there were no stalls,
sample drops or reset discards. This is capture continuity, not evidence that
all transmissions arrived. Keep operator data and tuning unchanged.

Both new developer targets passed 63/63 CTest cases and the 18 local transfer
checks. The mock receiver improved from 270 to 289 exact standalone messages
out of 300 under [severe header damage](docs/REPOSITORY_AUDIT.md#competing-address-positions).
Eleven are still withheld. The new exception cannot complete a partial chain.
Keep the [Settings keyboard check](docs/WINDOWS_UI_ACCEPTANCE.md#v6-monitor-and-first-run)
in both screen capture and ordinary test runs. No stable release is implied.

## Competing vectors and History — 13 December 2026

The clean-remainder check recovered another 516 correct layout decisions
in the 79,360-case matrix. Two 100-message synthetic stress sequences went
from 87 and 80 exact payloads to 92 and 89 per target. The remaining 8 and
11 were withheld. [Cases and limits](docs/REPOSITORY_AUDIT.md#competing-vectors).
Do not convert these into an on-air success percentage. Both developer
Release builds passed 63/63 CTest cases, 18 transfer checks and the browser
fixture including 400% zoom. Hardware and manual acceptance are separate.

In **Ctrl+H**, press **Alt+O** for storage settings. History, CSV and the
paused dashboard use the same arrival rule; **Refresh** starts again with
the newest messages. A changed or missing review anchor requires Refresh.
Existing clients need no change. [API and retention behaviour](docs/MESSAGE_ARCHIVE_AND_DASHBOARD.md#paging-while-messages-arrive).

## Overlapping control fields — 13 December 2026

The earlier Win32 build could emit the expected number of rows even when
one contained only a damaged ending. Check **exact text and order** as well
as totals. The updated `receiver-native-paired-ending` fixture combines a
damaged start and ending. The [header matrix](docs/REPOSITORY_AUDIT.md#overlapping-control-fields)
recovers 744 more layouts without filling in disputed header bits. The
separate 112-frame comparison is deliberately targeted, not a live rate.
**Layout only** remains a subset of recovered blocks. A header failure can
also occur in an empty frame. No tuning or stored profile change is needed.

## Whole-message review — 13 December 2026

Use **Ctrl+Shift+M** for the newest entry, or **Ctrl+Shift+F** and Enter
on a match. Refresh explicitly to include new arrivals. Compare the position
and **Reception details** before treating visual wraps as incomplete messages.
The reader changes no decoder thresholds, filters, retention or tuning.

Both developer Release targets passed 63/63 CTest cases, 18 transfer scenarios
and the dashboard browser checks including 400% zoom and forced colours.
The incremental v143 analysis reported no new warnings. Both passed the
[30-message native text check](docs/REPOSITORY_AUDIT.md#whole-message-reader).
Use the [acceptance matrix](docs/WINDOWS_UI_ACCEPTANCE.md#message-reader-and-find)
for remaining manual checks. Synthetic replay does not establish the total
number of messages transmitted, including entirely missed frames. Keep
physical, screen-reader, signed-release and exact-commit checks separate.

## Paired endings and timed checks — 13 December 2026

Win32 and x64 developer Release builds each passed 63/63 CTest cases,
including the [paired-ending matrix](docs/REPOSITORY_AUDIT.md#paired-endings)
and native mock replay. Each passed 18 loopback transfer scenarios and the
two-theme browser fixture at eight widths. The scoped v143 analysis reported
no warnings. The same synthetic input split on an isolated copy
of the preceding Win32 installation. Use **Ctrl+Shift+R > Start check** to
separate new counts from old session totals. A check can span a closed dialog
but not a program restart. Finish it before updating if you need the counts.
Do not add overlapping pair and ending counters or quote a checksum pass rate
as live decoding accuracy. Independent reference and hardware acceptance,
clean CI, installation verification and signing remain separate gates.

## FLEX block boundaries — 13 December 2026

The previous Win32 image returned a damaged tail in an isolated replay even
though the number of rows was correct. Check the complete text, not just
the count. `receiver-native-signature-recovery` now requires the first
fragment to survive a block-header tie in addition to checking the repaired
ending. Both Win32 and x64 passed 60/60 CTest cases and the identical desktop
replay with two joins, a control row and no incomplete rows. Both built the
optional device targets, passed 18 loopback transfers and passed the browser
checks in both themes at eight widths.

Run `flex-shared-block-layout` for the [79,360-case matrix](docs/REPOSITORY_AUDIT.md#shared-flex-block-layouts).
`layoutOnlyBlocks` is included in `recoveredBlocks`, not an additional
recovery. Reject disagreement on either boundary. Do not infer the contents
of a rejected block, or use that count to estimate a live message loss rate.

## Repeated joins in Filtered — 13 December 2026

Win32 and x64 developer Release builds each passed 59/59 CTest cases, the
18 loopback transfer checks and the dashboard fixture in two themes at eight
widths. The [repeat replay](docs/REPOSITORY_AUDIT.md#repeated-joins-after-filtering)
reproduced a missing filtered copy on an isolated copy of the old Win32
binary. Both revised targets showed the first eligible copy in each pane
without a second log or History entry. Compare `joinedNewPane` (included in
the display count) with `joinedSuppressed` (not displayed). The existing
duplicate rules and blocked Gateway event still apply.

Use clean CI inputs for installation and compare the installed image with
the correct architecture manifest. Neither this display fix nor a passing
checksum measures the share of transmitted messages decoded correctly.

## FLEX endings — 13 December 2026

Run `flex-fragment-integrity` and `receiver-native-signature-recovery` on both
targets. The [ending sweep](docs/REPOSITORY_AUDIT.md#damaged-final-words)
must restore 163,035 exact words and withhold 645 with no wrong words. The
native fixture must show one final-word repair within three whole-message
repairs. A clean control must not increase `signatureEndings`.

Both developer Release builds passed 58/58 CTest cases, including the
synthetic receiver, settings, blank profile and filtering checks. Both built
the optional audio smoke targets, passed the 18 loopback transfer checks and
passed the browser fixture at eight widths in both themes. Reanalysis of
the changed native code and fixture passed after clarifying an existing
conditional in the IQ generator. The staged inventory before this note
checked 416 Git blobs, 350 text files, 136 translation units on each target
and 62 local documentation links. Automated inventory and these samples do
not certify every function, AAA conformance or hardware acceptance. Use clean
CI artifacts for installation, never the developer working-tree images.

For field checks compare changes in accepted and incomplete rows, pending
sets, release causes, repairs, conflicts and dropped samples. Never use
synthetic percentages, a passing K check or raw signal quality as the live
success rate. An independent, authorised reference is needed to count missed
transmissions and compare complete text. Preserve receiver settings on upgrade.

## Reused FLEX numbers — 13 December 2026

Run `flex-adjacent-frame-continuation`, `flex-fragment-reassembly` and
`receiver-native-reused-number` for Win32 and x64. Expect 217 distinct pairs,
7,975 withheld controls and no wrong joins in the synthetic matrix. The mock
receiver must deliver both joins and the POCSAG control with one verified
reuse and two suppressed replays. See the [audit](docs/REPOSITORY_AUDIT.md#reused-flex-numbers-and-missing-numbered-starts).
On a live receiver, compare changes in `changedStarts`, `reuseCandidates` and
`reusedPairs` with `expiredLater` and `expiredGaps`. Do not equate checksum
passes with receipt of all parts or use one recipient to fill another's gap.

## Receiver clock and logging — 13 December 2026

Run `rtl-tcp-core`, `receiver-restart-and-crash-decoding`, `legacy-message-safety`
and `configuration-backup-core` on both targets. Check that a callback newer
than the observation does not create a stale indication. The 5 s quiet-feed,
8 s missing-IQ and 2 s retry limits have not changed. The short-duration clock
test does not replace the [physical gate](docs/DIRECT_RTL_SDR_SOAK_ACCEPTANCE.md).

Run `dashboard-window` in both themes to check a saved monitor filename,
an oversized entry, an existing file and disabling logging. Separate log
validation no longer borrows the date buffer or deletes a file by name.
Check the operator-selected folder, multi-edit preservation, a long
absolute name and an existing destination in a disposable profile. Never use
live logs for acceptance. [Audit](docs/REPOSITORY_AUDIT.md#receiver-timing-and-log-destinations).

## File transfer — 13 December 2026

`file-transfer-snapshot` must pass on both architectures. Run the separate
[loopback checks](docs/FTP_UPLOAD.md#isolated-verification) with freshly built
`PDWFileTransferTests` binaries. The native test is independent of the PDW
profile and Credential Manager. Each target passed all eighteen local transfer
cases. Do not reuse any of the test keys or certificates. The test creates
no system trust entries. Legacy PORT fallback, real hosts and service-specific quota
or retry policies still need their own acceptance.

## Message integrity and numbered parts — 13 December 2026

In `receiver-native-signature-recovery`, the first pair needs a verified
prefix and a four-bit text repair in the final fragment. The two numbered messages arrive
in reverse order and need a four-bit repair and a two-word tie resolved by
the whole-message check. Require three signature-assisted repairs in total,
two of them four-bit, one `signaturePairs`, no conflicts and one untouched
POCSAG control row. See [paired results](docs/REPOSITORY_AUDIT.md#two-damaged-text-words).
The separate two-checksum tie must stay incomplete. These are synthetic
conditions, not an estimate of the percentage of transmissions received.
The full pair matrix within `flex-fragment-integrity` should print three
`Cartesian pair` lines. Do not add the smaller signed-pair sample to this
total: it reuses a subset to check frame-level permissions and counters.

On both targets run `flex-fragment-integrity`, `multipart-message-reassembly`,
`receiver-native-frame-recovery`, `receiver-native-signature-recovery` and `receiver-native-filtered-feed` before
installation. The native four-frame fixture needs a separate block and vector
recovery, two verified alpha repairs, one completed FLEX chain and one numbered
set, with no incomplete rows. Inspect the last line in Reception details.
The synthetic sweep deliberately includes collisions: report withheld cases
as well as exact repairs. [Counts and limits](docs/REPOSITORY_AUDIT.md#four-bit-errors-and-message-pointers).

When a numbered message is incomplete, compare the change in `expiredFirst`
and `expiredLater` with `textConflicts`, `textResets` and `textCapacity`.
Do not infer a missed transmission from any of these alone. See
[FLEX troubleshooting](docs/FLEX_FRAGMENTS.md#investigating-a-split).

Run `flex-adjacent-frame-continuation`, `flex-fragment-integrity` and
`receiver-native-frame-recovery` on both targets. Only exact predicted timing
and verified extended sync allow a damaged frame information word during weak
sync recovery. `correctedAdjacent` is part of `recoveredSync`. Check clipped
alpha text is labelled incomplete and never joined. For the Windows Chrome
zoom check see [UI acceptance](docs/WINDOWS_UI_ACCEPTANCE.md#dashboard-and-history).

## Block recovery and whole-message review — 12 December 2026

Run `flex-fragment-integrity` before `receiver-native-frame-recovery`.
The receiver must recover a damaged block and both paired-word fragments,
without accepting an ambiguous layout or joining unrepaired text. Compare
`badBlocks` and its subset `recoveredBlocks` separately from `kRepaired`.
The [test limits](docs/REPOSITORY_AUDIT.md#paired-word-and-block-recovery)
are important when interpreting the new checksum percentage.

In Find, search across an explicit line break using a space. Verify the
preview preserves the break and a filter label stays with its message. Check
both panes and retry after resizing. Use a synthetic profile for UI checks.

## FLEX text integrity — 12 December 2026

The previous native decoder could return one joined row with altered text.
Run `flex-fragment-integrity` on both targets, then `receiver-native-frame-recovery`
through the application. The first test requires a delayed pair to match
exactly even when one of its headers or text words is damaged. The second
requires both sync recovery and checksum repair, not just a row count.
Compare [fragment checks](docs/FLEX_FRAGMENTS.md#checking-the-text-not-just-the-join)
separately from completed chains, display filtering and dropped audio.

## Independent bursts and daily test builds — 12 December 2026

The direct-symbol test reproduced two clipping faults at word 87. A new
separated-burst test initially lost both damaged headers. The native callback
fixture also exposed a polarity-dependent first-frame loss: a later replay
could produce the right number of rows in the wrong order. Never weaken that
check to a row count. Require exact synthetic text and order, two distinct
sync recoveries and no pending chain. Check live session aggregates separately;
neither the signal meter nor a low partial count proves character accuracy.
See [FLEX diagnostics](docs/FLEX_FRAGMENTS.md).

For the opt-in [daily check](docs/INSTALLATION.md#daily-github-checks), changes
to `.github/workflows/build.yml` beyond the versioned package name require
manual review and a verified bootstrap installation. A healthy deployment
needs a clean build marker, the same architecture in Setup and the running
process, a new attempt recorded after enabling, and a functioning receiver
after restart. Never attach a real rollback directory to test evidence.

## Configuration and adjacent-frame recovery — 12 December 2026

The previous installed candidate `af96eda` did not contain the owned Settings
dialog, three-page Directory, common editor styling or Reception details.
Keep the same upgrade and rollback boundary described below. Preserve the
operator's saved choices. In particular, do not enable message retention,
outputs or Group Mode to test a receiver.

- The nine-page Settings module uses the Windows dialog manager. Categories
  expand to fit their actions. Tab traversal reveals controls on shorter
  screens. Closing a nested editor returns to its invoking action. See the
  [keyboard guide](README.md#configure-pdw) and [UI checks](docs/WINDOWS_UI_ACCEPTANCE.md).
- A valid adjacent FLEX-1600 frame could be lost despite readable information
  and payload. The guarded recovery checks timing, BCH, parity, sequence and
  the prior block. An independent timeout split numbered FLEX parts before
  the outer chain's four-minute deadline. [Limits and diagnostics](docs/FLEX_FRAGMENTS.md)
  distinguish both cases from missing RF data and ordinary screen wrapping.
- The suite adds `flex-adjacent-frame-continuation` and
  `receiver-native-frame-recovery` to the earlier 51 cases. For live review,
  compare two snapshots from **View > Reception details**. Waiting chains are
  not incomplete rows; a frame sequence change is not proof of lost traffic.
  Never use matching timestamps alone to combine parts.

### Follow-up verification

- Both v143 Release configurations passed 53/53 CTests. A full run exposed a
  fixture race: discovering the tabs did not mean the body and startup control
  had finished initialising. The fixture now checks ownership, actual focus and
  the populated layout before clicking. Four successive x64 dialog runs passed
  after the correction. Isolated Light and Dark captures on each architecture
  confirmed the revised labels and timer layout on the tested display.
- The eight stress cases below plus adjacent-frame continuation passed 15
  times per architecture (270 invocations). The browser matrix passed on both
  builds; sampled minima were 8.11:1 in Light and 8.64:1 in Dark. This does not
  establish WCAG AAA, screen-reader behaviour or every Windows display scale.
- The follow-up MSVC analysis builds of PDW and the two affected fixture
  targets reported C6244/C6246 shadowing and C28159 tick-counter advisories.
  The unused capture-error copy buffer was removed, not the user-facing
  error messages. Check the clean CI run separately before installation.

## Native workspace and receiver correction — 12 December 2026

This candidate supersedes the dashboard-only scope at `52e689e`. It includes
the pending receiver and reassembly work, unlike that earlier commit. Local
analysis utilities, generated output and operator data are not release inputs.

- The Win32 workspace can show both panes or either pane, cover text, search
  bounded scrollback and report session activity. Pane data is published in
  whole, newest-first blocks. A buffered repaint uses one locked snapshot;
  the worker does not wait for GDI to draw it. User scrollback anchors are
  separate from the live top position.
- Group Mode stays separate from the optional FLEX header state machine.
  Clean matching fragments can span four minutes; damaged-header evidence is
  limited to twelve seconds. An explicit numbered chain is independent of
  FLEX phase. A repeat from a completed chain cannot supply a later chain's
  missing part. Do not infer absent transmissions from a partial or mix
  recipients to improve counts. See [assembly](docs/FLEX_FRAGMENTS.md).
- Fresh Setup and portable inputs are intentionally empty apart from `[PDW]`.
  Source selection and tuning are explicit. **Apply** does not impose a
  preset. Retain the installed architecture, existing INI, local archive,
  receiver libraries, filters, sounds and other operator files on upgrade.
- Native History, CSV and the loopback dashboard share received-time and
  assembly criteria. The API remains read-only and disabled by default.
  [Data flow and keyboard controls](README.md) and [installation](docs/INSTALLATION.md)
  supplement the historical F1 manual.

### Developer evidence

- Both local v143 Release targets passed all 51 tests after adding
  `receiver-native-filtered-feed` to check the real executable with an
  isolated directory, generated radio data and a control protocol. Both
  architectures passed the filtered and unfiltered native flows. The
  strongest regression checks first failed on pre-paint pixel offsets and
  a late numbered replay interleaved with a fresh chain, then passed after
  the fixes. The fixtures neither tune a real receiver nor require history.
- CodeQL on `693ff6d` reported four pre-existing high-severity arithmetic
  warnings in two audio test programs. A finite peak sample reproduced
  overflow in the RMS test helper. Widening samples before squaring keeps
  power in double precision without changing receiver code or thresholds.
- Eight tests repeated 15 times on each target: message-pane reflow, bounded
  decode worker, SMTP replies, archive, local dashboard, both reassemblers
  and legacy message safety. All 240 invocations passed. Browser tests passed
  at 320, 375, 609, 768, 897, 1024, 1185 and 1366 px in both themes on each
  target. Sampled text contrast exceeded 8:1. This is not a whole-product
  accessibility certification.
- Release audit, synthetic provenance and tamper tests passed. Clean MSVC
  analysis plus incremental rechecks cleared the viewport pointer and copy
  diagnostics. The broader analysis still reports shadowing, legacy tick
  and OS API use, ignored bounded text-copy returns, toolchain annotations
  and stack use in test programs. See the [audit](docs/REPOSITORY_AUDIT.md)
  and [dependency review](docs/DEPENDENCY_SECURITY.md) for scope and limits.

### Deployment boundary

Do not install the dashboard-only candidate or a dirty developer image.
Use Setup from the exact pushed commit after dual v145 CI, CodeQL, packaging,
tamper, install/upgrade/uninstall and Defender checks. Verify the archive and
Setup hashes. Close the existing receiver normally, make a verified private
local rollback copy, upgrade in place and compare the operator files before
relaunch. Check the PE machine, version, `PDW_BUILD_COMMIT.txt`, shortcut,
receiver watcher and live content-free counters. A passing fixture is not a
guarantee that a receiver captured every transmitted part. Do not publish
an unsigned candidate as stable.

## Earlier local history and dashboard review — 12 December 2026

The v6.0.0 source candidate keeps the native application, local-only listener,
existing archive schema, legacy receivers and both architectures. The embedded
dashboard is generated from `utils/dashboard` at CMake configure time. Message
History and CSV share alias selection. No new output is enabled by default.

### Local evidence, not publication approval

- `scripts/audit-release.ps1` and the synthetic immutable-input, manifest,
  privacy and destination checks in `tests/release_provenance_smoke.ps1` passed.
  See [audit scope](docs/REPOSITORY_AUDIT.md) and the [supplier review](docs/DEPENDENCY_SECURITY.md).
- Built the pinned OpenSSL 3.5.10, libssh2 1.11.1 and curl 8.24.0 recipes for
  x64 and x86. Both recipe and toolchain locks matched on recheck. The local
  compiler is MSVC v143, not release v145. Dependency builds emitted warnings.
- Both Release targets and the WinMM and WASAPI smoke programs compiled.
  Checked PE `8664` / `014C`, `6.0.0.0` file and manifest versions, product
  version and filenames. The synthetic light/dark fixtures verified the main
  title, About version and architecture, Settings navigation, nested history,
  listener state and empty API response. They do not assess painted text.
- The first full `ctest -C Release --output-on-failure` runs passed 49/49 on
  each architecture. Two additional regression cases first failed on a
  label-only alias and signed or space-prefixed page numbers. Both passed
  after correction, including the label search and CSV checks. The final
  reruns with fresh pinned libraries passed 49/49 on x64 (229.04 s) and
  49/49 on Win32 (268.21 s). The expanded native identity and navigation
  fixture also passed independently on both builds in both themes.
- Repeated `message-archive` and `local-dashboard-core` 20 times per target
  with `ctest --repeat until-fail:20`. All passed. Each iteration read 20
  pages of 500 synthetic rows (125–156 ms x64; 172–188 ms Win32), and eight
  clients made 256 loopback requests (16–47 ms x64; 31–62 ms Win32). These
  are local observations. The listener fixture stubs archive responses; it
  does not measure combined database and network capacity.
- `tests/dashboard_browser.cjs` passed with Chromium against both synthetic
  executables. Checked 320/375/768/1366 px in light and dark, keyboard focus,
  forced colours, table semantics, delayed and failed requests, 500-row
  paging, retention, simulated tab visibility and the privacy cover. Sampled
  text contrast was at least 8.11:1 light and 8.64:1 dark, without measured
  horizontal overflow. This is not a full WCAG conformance assessment.

### Release boundary

Local builds report `state=dirty` based on `8da6078`. They include pre-existing
decoder and signal work that is not part of this source change. Seventeen
modified files and twelve untracked analysis scripts stayed outside the
candidate. Both `scripts/package-release.ps1` and `scripts/stage-installer-input.ps1`
refused both local targets at the clean-source gate. No live installation was
changed. Neither local executable is signed or suitable for distribution.

Require clean exact-commit v145 CI, security checks, portable/source rebuilds,
Setup installation, upgrade, removal and Defender evidence before considering
promotion. Separately require trusted signatures, post-sign checks, updated
F1 material, [manual UI checks](docs/WINDOWS_UI_ACCEPTANCE.md), physical
receiver and external service acceptance. Do not infer those from synthetic
tests or the historical v5 records.

## Previous v5.5.7 handover

Updated: 5 December 2026 (v5.5.7 direct RTL-SDR USB FIFO drop elimination, simulcast Sync-1 null attenuation, exact zero-crossing slicer timing, edge reassembly fixes, dual-arch verification & 77-minute live soak)

## Direct RTL-SDR USB FIFO drops, simulcast Sync-1 recovery & exact zero-crossing timing — 5 December 2026

PDW v5.5.7 eliminates the silent hardware USB bulk FIFO drops, simulcast null
Sync-1 frame misses, hysteresis-delayed zero-crossing bias, and remaining
damaged-edge fragment/multipart splits diagnosed on live shared-xHCI VHF paging
capture:

- **Direct RTL-SDR async USB ring & digital AGC alignment (`utils/rtl_tcp_source.*`)**:
  replaces `rtlsdr_read_async(..., 0, 32768)` with `32` buffers sized by IQ rate
  (`ChooseRtlAsyncTransferBytes`: `65536` for `<= 320 kHz`, `131072` for
  `<= 640 kHz`, `262144` for `> 640 kHz`), aligns optional `rtlsdr_set_agc_mode`
  with manual/auto gain mode, and uses 64-bit `reserve()` arithmetic across
  Win32 and x64. Hardware `rtlsdr_set_testmode(1)` verification on a shared
  Intel USB 3.0 xHCI controller improved from `5` silent 4 KB RTL2832U FIFO
  drops per 10 seconds at `1,024,000 sps` (`0 × 32768`) to `0` drops across
  `60` continuous seconds at `256,000`–`288,000 sps` (`32 × 65536`) and `0`
  steady-state drops at `1,024,000 sps` (`32 × 262144`).
- **Simulcast null zero-attenuation (`utils/rtl_signal_conditioner.cpp`)**:
  replaces `heldDemod_` stale-polarity holding with quadratic deep-null
  zero-attenuation (`< 20%` RF envelope) plus the `+/-1.15 * nfmCutoffHz` FM
  click clamp so alternating `Sync-1` transitions are never latched to stale
  polarity during anti-phase simulcast nulls.
- **Exact zero-crossing slicer & edge reassembly (`utils/audio_signal_core.*`, `sound_in.cpp`, `Flex.cpp`, `utils/multipart_message_reassembly_core.cpp`)**:
  tracks exact `0.0` crossings across hysteresis with buffer-origin shifting,
  prevents premature closing of full-frame (`w2 >= 84`) damaged FLEX
  continuations without a terminator, and handles 1-byte corrupted post-`of`
  edge separators and damaged-prefix trailing `X of Y)` markers without matching
  ordinary prose.
- **Validation**: `scripts/audit-release.ps1` passes, both `x64` and `Win32`
  Release builds pass `48/48` CTests (including the new `256 kHz` simulcast-null
  Sync-1 IQ fixture), and a `77`-minute content-free live `148.8125 MHz` soak
  at `RtlSampleRate=256000` (`observe-receiver-health.ps1`, `223.7M` audio
  samples, `n = 145` decoded rows) confirmed `drops = 0`, `resetDiscard = 0`,
  `maxLagMs = 16`, heavy Mojibake reduced from `8.6%` (`80/932`) to `0.00%`
  (`0/145`), `181–240`-char message errors reduced from `46.2%` to `0.0%`
  (`0/11`), and split `fragmented=1` rows reduced from `4.2%` to `0.00%`
  (`0/145`, with `10` cleanly assembled messages).

## Simulcast RF/DSP, Chase-ML BCH & lossless reassembly — 4 December 2026

PDW v5.5.6 resolves live simulcast paging bit errors, character Mojibake, and
premature fragment/multipart splitting while preserving every legacy decoder,
audio, serial, filter, and output contract:

- **Direct RTL-SDR hardware & NFM simulcast conditioning**: dynamic
  `rtlsdr_set_tuner_bandwidth(250000)` on non-WFM direct RTL-SDR capture
  (`utils/rtl_tcp_source.cpp`), pre-resampler `+/-1.15 * nfmCutoffHz` FM click
  clamping plus quadratic RF-envelope hold across `< 30%` anti-phase simulcast
  nulls (`utils/rtl_signal_conditioner.cpp`), mid-symbol (`> 0.40 * period`)
  2-FSK crossing rejection in `AdaptiveSlicer::ResyncLockedClock`
  (`utils/audio_signal_core.cpp`), and `!bFlexActive` POCSAG preamble gating
  (`sound_in.cpp`).
- **Chase-ML soft-decision `BCH(32,21,6)` & Mojibake fixes**: thread-local
  8-bit eye-reliability staging and `TrySoftRecoverBch3221`
  (`utils/audio_signal_core.cpp`, `Misc.cpp`, `Flex.cpp`, `Pocsag.cpp`) recover
  3-bit and 4-bit simulcast-null erasures and override high-penalty 4-bit ->
  2-bit syndrome collisions while keeping BIW/address words on strict hard BCH;
  `display_show_char` (`Misc.cpp`) and `FLEX::showframe` (`Flex.cpp`) normalize
  clean CR/LF/TAB and control/DEL bytes without leaking damaged header signature
  bytes or trailing uncorrectable ETX/NUL padding.
- **Lossless FLEX fragment & `"Part X of Y"` reassembly**: buffered fragments
  and parts are held until completion and flushed losslessly on timeout,
  conflict, capacity, reset, or shutdown (`utils/flex_fragment_reassembly_core.*`,
  `utils/multipart_message_reassembly_core.*`, `Misc.cpp`, `sound_in.cpp`,
  `PDW.cpp`), with re-entrancy-safe display state and error-tolerant edge marker
  parsing.
- **Validation**: `x64` and `Win32` Release builds and all `48/48` CTests pass
  locally, `scripts/audit-release.ps1` passes, and content-free live `148.8125 MHz`
  direct RTL-SDR verification (`observe-receiver-health.ps1`, `15.7M` samples)
  confirmed `drops = 0`, `quarantined = 0`, `maxLagMs = 16`, and clean single-row
  reassembly without `'?'` Mojibake or split fragments.

## Exact public-table capcodes — 27 November 2026

Use `scripts/New-PdwFilterCandidates.ps1` as documented in `docs/CAPCODE_DIRECTORY_FILTERS.md`.
The public-table mode compares exact, zero-preserving capcodes against the local protocol/address
pairs in Message History, without querying decoded message text. It withholds ambiguous protocol
assignments and conflicting labels. The named live URL was not fetched: a robots-only check on
27 November found a wildcard disallow for all paths. The live switch stops before the table
request under that policy; the superseded live RSS switch has no network path.

A private, offline run used the existing project-root
`outputs/urgmsg-capcode-monitor/urgmsg-capcode-title-observations.csv`. The 108 rows attributable
to `/public.php` came from archived copies: 67 on the www host (December 2021) and 41 on the
bare host (August 2025). Other sources were excluded. Compared with 479 distinct protocol/address
pairs from installed Message History on UFO8MYCOW, 66 observations matched and 42 had no local
capcode. The 36 unique suggestions are **historical, not verified current names**. A read-only
check found two missing from the installed directory; the other 34 already have a different name.
No rules were applied and the receiver was not restarted.

Private review CSVs under project-root `outputs/sa-capcode-attribution/`:
`pdw-urgmsg-public-historical-missing-20261127-223940.csv` (just the two missing pairs) and
`pdw-urgmsg-public-historical-candidates-20261127-223940.csv` (all 36). The missing-only CSV
was checked against the native Add missing predicate, including existing any-protocol rules.
Review before use. Do not publish the rows or place these files in release packages.
Both PowerShell 7 and Windows PowerShell 5.1 passed the offline generator smoke and the
robots-policy smoke. No release was built for this script update.

28 November 2026 rerun (01:18 Adelaide): the same 108 archived reference observations
matched 67 times against 493 distinct local protocol/address pairs. Of 37 candidate
filters, the same two are still missing; the other 35 already have different names.
Verified the new missing-only CSV against the current read-only directory. No import.
Private files in the same output directory: `pdw-urgmsg-public-historical-missing-20261128-011810.csv`
and `pdw-urgmsg-public-historical-candidates-20261128-011810.csv`.

The site owner authorized live scans despite its robots policy. The generator now exposes the
explicit `-UrgmsgPublicTableOwnerAuthorized` option, which bypasses only that robots check and
still requests the fixed `/public.php` URL. A live run at 01:32 Adelaide on 28 November 2026
processed 350 labelled table rows against 493 local protocol/address pairs, matched 350 rows,
and produced 175 candidate filters. Private review list:
`outputs/sa-capcode-attribution/pdw-urgmsg-public-candidates-latest.csv`.
The Codex automation `refresh-pdw-urgmsg-capcode-list` is active every five minutes and
replaces that list from the live table. It does not import or change installed filters.

## Feed-assisted filter names — 27 November 2026

From the active `PDW-source` checkout, run `scripts/New-PdwFilterCandidates.ps1` as
documented in `docs/CAPCODE_DIRECTORY_FILTERS.md`. A reference label is evidence only
for a local numeric FLEX/POCSAG address whose message meets the operator's inclusive
80% edit-similarity threshold. The matcher now compares the dispatch clock, calendar
date and seconds at their shared precision and requires identical INC/D0 fields
(including leading zeroes) when present. Matching embedded clocks allow delivery times
up to 30 minutes apart; otherwise the receive-time window remains ±60 seconds.
Neither a shared incident number nor matching metadata resolves a multi-capcode tie.
The generator reads history without changing the receiver; its optional foreground
refresh accumulates evidence until stopped. It does not install a scheduled job.
The following two comparisons predate the switch to the public capcode table.
For future message-based comparisons, use authorised local CSV or saved RSS references.

The first one-shot comparison, before the embedded-detail check, processed 80 RSS references and 1,032 local rows,
yielding eight matching observations and three candidate filters. One additional
candidate group had conflicting evidence. A read-only check against the installed
directory found two missing pairs and one existing pair with a different name.
Private operational CSV: project-root
`outputs/sa-capcode-attribution/pdw-urgmsg-filter-candidates-20261127-181811.csv`.
Do not copy real rows or feed payloads into source, diagnostics or release fixtures.
No live rules were applied and the installed receiver was not restarted or replaced.

With embedded-detail matching enabled, a new read-only comparison used 80 RSS
references and 1,508 history rows. Of 17 matching observations, 16 matched an
embedded dispatch clock, 16 matched an INC number and none matched a D0 number
(the counts overlap). Two groups were withheld. Of the ten suggested filters,
two protocol/address pairs were absent from the installed directory and eight
had a different existing name. The new private output is
`outputs/sa-capcode-attribution/pdw-urgmsg-filter-candidates-20261127-222057.csv`
under the project root. Neither file was imported. D0 comparison, conflicting dates,
receipt delay in either direction and timezone-qualified body-only references have
synthetic coverage in the filter candidate smoke test.

The new **Add missing...** action inserts reviewed capcodes without replacing
existing directory rules. The existing **Import CSV...** action is unchanged and is
not the safe substitute on an older installation. The source includes synthetic
generator smoke checks in `tests/filter_candidate_generation_smoke.ps1` and
native archive/manager regression cases. The PDW application and both archive test targets
built for Win32 and x64 with the local VS 2022/v143 toolchain; the two targeted CTests
passed on each. PowerShell smoke coverage includes the inclusive 80% boundary, ambiguity,
RSS parsing, output preservation and foreground refresh. No release or packaging work was requested.

## Receiver silent after restart — 26 November 2026

At 19:21 Adelaide the direct-USB receiver started at 19:18:55 was running and
not paused. In 33 seconds the decoder processed 1,589,760 more audio samples,
with no queue drops, reset discards, accepted rows or BCH corrections. Manual
tuner gain was **20 tenths of a dB (2.0 dB)** instead of the earlier **280
(28.0 dB)**; automatic gain was off. The installed radio dialog labels this
integer field “Manual gain” without indicating its unit.

With operator approval, restored the field from 20 to 280 through the radio
dialog and verified the saved setting, without replacing or restarting the
application. Applying it reopens the source. At 19:30:23 the accepted-row count
was still zero; at 19:30:31 it was one, with zero corrected/uncorrectable BCH
words or queue drops. The gain reduction is a plausible cause of lost weak
pages. Traffic was not controlled, and the source reopened: this is a verified
recovery, not proof that a page was on air in the earlier silent interval.
At 19:34:22 the four-minute observation ended with 21 accepted rows, 13
corrected and 14 uncorrectable words, no queue drops and no reset discards.
Those are word counters, not counts of garbled messages. Gain restored
decoding but did not eliminate uncorrectable data.

## Paging discriminator and USB gap review — 26 November 2026

- ExpertMesh low-level debugging, radio performance and real-time methods:
  paired identical inputs, tested individual signal-chain stages, kept only
  counters from the receiver. Synthetic fixtures and counters-only probe
  results: `out/validation-20261126-slicer/`.
- A 41-tap low-pass filter (4 kHz at the decoder reference rate) reduces
  discriminator noise before slicing in the enhanced RTL paging path. Direct
  USB now treats an unusually long callback stall as a discontinuity, rather
  than feeding stale framing forward. It cannot detect every missing USB
  buffer. The 48-to-44.1 kHz conversion did not account for the tested errors.
- In 120 seconds of shared live input, both filter settings yielded 13 FLEX
  1600 headers and 17 alpha rows. Both marked 48 characters across the same
  three rows; the filtered path needed fewer one-bit corrections (11 vs 17).
  Timing offsets in the tested range did not remove those errors. Reception
  conditions remain one possible cause; there was no independent known text
  to establish the cause or certify the other rows as exact.
- Win32 and x64 each passed 44/44 CTest cases, including the FLEX IQ fixture
  with 120 synthetic exact-text cases; release audit passed. Installed Win32
  SHA-256: `A38E139BC5225F8B79818383B5308715E269588AEBFD5307EF4A50507DC8E102`.
  This local build includes the earlier message-pane reflow. The previous
  executable and INI remain alongside the install with suffix
  `.before-slicer20261126-20261126T052845Z.bak`. Fragment reassembly is on:
  received parts stay visible and a valid complete chain adds a joined copy.
- The old 16.38-hour run had 2,012 accepted rows, 24,565 corrected and 1,587
  uncorrectable words. Shortly after installation the new run had five rows,
  14 corrected and zero uncorrectable words. These unequal, traffic-dependent
  windows are not a soak pass. No automated URGMSG access, content capture,
  commit, push, packaging or signing. Follow
  `docs/DIRECT_RTL_SDR_SOAK_ACCEPTANCE.md` with an operator-authorised
  reference or known-text test; local-only pages are not failures merely for
  being absent from a partial reference feed.

## Message panes on resize — 26 November 2026

The monitor and filtered windows formerly retained physical rows wrapped at
arrival. They now keep bounded, styled logical lines in memory and lay them
out for each pane's current character width. Resizing does not rerun decoding,
filters or outputs. A pane scrolled up anchors its first visible text; a pane
following arrivals remains at the bottom. The installed receiver was not
restarted or upgraded for this change.

REMOTE x86 and x64 Release builds each passed 44/44 CTest cases without skips.
`message-pane-reflow` covers retained text, colors, hard breaks, long words,
scrollback bounds and off-screen GDI rendering. A separate isolated Win32 probe
linked the actual application objects and exercised main and child `WM_SIZE`
at 930 → 476 → 930 pixels with distinct synthetic text in both panes and
independent scroll positions. Reports are under `out/validation-20261126-pane-layout/`.
No physical traffic was used for layout verification; no release or push.

## Restart recovery and physical acceptance - 25 November 2026

The previously installed Win32 image (`C254AC66…`) could acquire a mock USB
device but remain running indefinitely without a usable IQ callback or any
decoded rows. The new direct-USB watchdog reopens the same device after eight
seconds with no first or subsequent nonempty IQ callback. Quiet, continuously
arriving IQ is not a stall. The fix also orders driver cancellation and clears
stale paging framing across a digital midscale gap. Intentional exits stay
closed; a same-image, no-window watcher restarts the configured main receiver
after a recognized crash with bounded backoff. It does not own a second radio.

Validation under `out/validation-20261125-receiver`:

| Target | Final full CTest (no skips) | Tested executable SHA-256 |
| --- | --- | --- |
| Win32 | 43/43, 187.09 s (`recovery-image-suite-x86.xml`) | `34324FB4AF4440CFB694A5187F52A87CDEEDF6EBA89DFB1E234FDD6567358492` |
| x64 | 43/43, 162.64 s (`recovery-image-suite-x64.xml`) | `56F6BA32E2E2506629CD27831050ADDEA5B796CD086793E06F456A8CCC627F47` |

The native fixture checks exact text for four FLEX phases and one repaired
POCSAG row after initial startup, clean reopen and simulated crash recovery.
It checks both USB stall cases, healthy quiet IQ and no surviving watcher after
intentional exit. An earlier x64 test produced all 15 rows but failed its
image-identity assertion (`MainModule.FileName` was unavailable). The test now
looks up the complete executable path via `Win32_Process` independently of
runner/target bitness; it does not relax the identity or survivor assertions.
The focused rerun and both final suites passed; `recovery-acceptance-audit.log`
records the release audit. This is not a signed or published release.

On UFO8MYCOW the owner's 22:59 Adelaide reopen still ran the older image. It
then exited through PDW's own confirmation. At **23:10:18 Adelaide** the new
Win32 receiver started from the same registered installation. Its running path
and SHA-256 were verified; the prior image was preserved as the non-runnable
`PDW v5.5.4 2026 Release.exe.before-recovery-20261125T124018Z.bak` (previous
Win32 SHA-256 in the section below). The upgrade left the INI unchanged and
the existing sign-in entry points to this installation. No reboot or deliberate
crash of the physical receiver was performed. The initial physical baseline
was direct USB, NFM 12,500 Hz, 1.024 Msps IQ / 48 kHz audio, manual 2.0 dB,
1 ppm, squelch off and audio effects off. The short hardware observation is
distinct from synthetic text fidelity and from the extended soak gate.

**2.0 dB baseline, 23:10:19-23:14:19 Adelaide:** the 240-second installed-app
observation produced 238 snapshots, 11,392,512 additional decoded-audio
samples and **zero accepted display rows**. IQ age never exceeded 16 ms at a
snapshot; the worker and capture stayed active with no quarantine, drops or
reset discards. Peak observed queue was one block, maximum decoder lag 16 ms,
and both corrected and uncorrectable BCH word counts remained zero. This
reproduced the empty display with a healthy sample path; it did **not**
reproduce the synthetic USB stall. The 59% shown by Settings was labelled
audio score, not RF power or an estimate of message completeness. The evidence
is `recovery-live-20261125T124018Z.json`.

The radio dialog confirmed manual gain 20 (tenths of a dB), NFM, squelch and
effects off, and the Apply/OK/Cancel controls. No unverified dialog edit was
saved. PDW and its watcher exited normally. At 23:21:49 Adelaide the same
installed image reopened with only `RtlGainTenthsDb` changed from 20 to 280;
the previous INI was byte-verified and retained on the receiver host. All
other profile bytes, including 12,500 Hz bandwidth and 1 ppm, were preserved.
28.0 dB was chosen from the earlier measured headroom and driver-level
decode evidence, not by maximizing the audio meter. No receiver samples,
pager content, addresses or independent feed payloads were recorded.

**28.0 dB after normal reopen:** the counters-only check began at 23:21:50
and stopped on the first accepted display row at **23:22:10 Adelaide** (20.47
seconds; limit 240). At that snapshot the installed app reported one row,
seven corrected BCH words, zero uncorrectable words, zero queue drops and
zero reset discards. There was no pause, capture outage or worker quarantine;
sample age was 0-16 ms at the observed snapshots. The accepted row counter
advances only when the decoded row is sent to a PDW display pane (`Misc.cpp`).
Evidence: `recovery-gain28-20261125T125149Z.json`. A final read at 23:23:31
confirmed the same live receiver was still running and unpaused, with one
row, 16 corrected words cumulatively, zero uncorrectable words, zero drops
and zero reset discards. The main window was left open; the second process
is the recovery watcher, not a second receiver or installation.

These were **different transmissions/time windows**, not a same-IQ gain
comparison. Keep 28.0 dB as the working setting, not a proven optimum or a
diagnosis of interference. The four-minute baseline did not establish that a
page had been transmitted. URGMSG disallows automated access; no reference
timestamp or known transmitted text was available. The short test verifies
actual USB-to-display decoding after reopen, **not** reception of every page
or character-for-character accuracy. For that distinction use an
operator-authorized, time-stamped, known-text test page on the same channel.

## 12,500 Hz: native application and paging regression

The canonical source is PRJ-008 on REMOTE. The USB receiver and existing Win32
installation are on UFO8MYCOW. The installed INI was already at 12,500 Hz,
NFM, squelch off, audio effects off, 1.024 Msps IQ / 48 kHz audio and manual
**2.0 dB** (stored as 20 tenths), not the earlier 28 dB trial. Both paging
protocols and inversion were enabled. No gain or private operator settings
were changed. Standard/Adelaide profiles, missing/invalid INI defaults and
both receiver filter implementations now default to 12,500 Hz; valid saved
bandwidths, including 12,000 Hz, retain their original behavior.

- Exact synthetic native reproduction: the same mock USB input produced 5/5
  known rows with fast callbacks, but only the POCSAG row at nominal pacing on
  both architectures. The wall-clock FLEX timeout changed a still-active
  3200-symbol/s payload back to 1600. Servicing radio paging time per 4,410
  reference audio samples preserves the frame regardless of delivery cadence;
  wall-clock housekeeping, stalled-source status, and real gap resets remain.
- Seven consecutive two-bit-correctable POCSAG message words previously
  expired lock before the final row. They now sustain lock with the exact
  expected text and exactly seven reported repairs. The former timeout path
  passed `'X'` as if it were a data bit instead of resetting the decoder.
- Fixed the idle sample clock restarting on silent callback boundaries, FLEX
  sync spanning a reset, rejected inverted headers changing polarity, and
  unused sync-table slots being accepted. Corrected two-bit FLEX frame
  information now updates the cycle/frame; an unrecoverable word marks it
  unknown (99/999) rather than reusing the previous frame.
- Diagnostics preserve the legacy quality score but separately report paging
  BCH corrected bits/words, uncorrectable words, other flagged checks and
  affected FLEX payload words per phase. No counter is a character error rate.

The deterministic fixtures cover 116 exact FLEX alphanumeric scenarios across
8,000/12,000/12,500 Hz (44 at 12,500 Hz), plus the separate jitter and BCH
checks; 18 clean POCSAG IQ-to-row cases plus the seven-word repair case run at
12,500 Hz. The native application test uses a mock DLL only, the normal audio
queue, decoder and output path: four FLEX phases followed by one repaired
POCSAG row, with fast/nominal/delayed callbacks. The live antenna was not a
source in these tests. No live pager contents, identifiers, audio or IQ were
inspected or saved. The earlier physical 8/12 kHz observations are not a
physical 12,500 Hz soak or a known-transmitter comparison.

Final acceptance evidence in `out/validation-20261125-receiver`:

| Target | Full CTest result | Candidate executable SHA-256 |
| --- | --- | --- |
| Win32 | 42/42 passed, 0 skipped, 66.22 s | `C254AC66237F72EB974013604D6657A030F3E677C2F64E323F4E357A116EE8FD` |
| x64 | 42/42 passed, 0 skipped, 58.00 s | `A30E66FAF11910EE6D3FB3DBC84D7F1685FE429425788D7862B771B61C3B8D22` |

The final reports are `bw12500-acceptance-x86.log`, `bw12500-acceptance-x86.xml`,
`bw12500-acceptance-x64.log` and `bw12500-acceptance-x64.xml`. Earlier red
runs are retained as reproductions, not final results. The release audit
passed (`bw12500-verified-audit.log`); the WinMM and WASAPI device-smoke
executables built for both targets (`bw12500-verified-device-smoke-build-x86.log`
and `bw12500-verified-device-smoke-build-x64.log`). Building these programs
does not exercise a physical input. Both application build markers identify
the same uncommitted tree based on `53816355d4f3c416e6c357e5d76e15b7af449844`.

**Installed in place on UFO8MYCOW, 25 November 2026:** PDW exited through
its normal exit confirmation. The executable in the existing registered Win32
installation was replaced atomically; its installed SHA-256 matches the Win32
row above. Both builds report version 5.5.4, so use the hash to distinguish
them. The previous executable was retained as
`PDW v5.5.4 2026 Release.exe.before-bw12500-20261125T113525Z.bak` and verified
as `180038DF430FEEDF2FA589D85216EDCC2EE35D7BD380D7883B16F6023E67126A`.
The INI (including `RtlBandwidthHz=12500`), receiver and runtime DLLs, build
marker, uninstaller, older backups and Start menu shortcut remained unchanged.
The shortcut resolves to the upgraded executable. No parallel install or
second receiver was started; PDW was left closed.

The Windows uninstall records identified one PDW installation. A filename
search of accessible local files on C: and F: found the installed program and
a separate 19 November Setup in Downloads, not another installed copy. The
old Setup matched its supplied SHA-256 manifest and was renamed in place to
`PDW-v5.5.4-2026-Release-Setup.exe.superseded.bak` to prevent an accidental
downgrade. Protected directories, caches and recovery stores were not audited.

For physical acceptance at 12,500 Hz, compare before/after deltas for queue
drops, reset discards, maximum lag, accepted rows, corrected and uncorrectable
words during confirmed activity. Exact on-air text needs an authorized known
test page; record only its match result and aggregate counters. An idle window
or printable characters alone cannot establish an error-free decode.

## Verified decoder corrections - 25 November 2026

Current source authority is REMOTE `C:\CodexWorkSpace\projects\pdw\PDW-source`
(PRJ-008), exposed as `\\remote\CodexProjects\pdw\PDW-source`. The receiver and
installed Win32 application are on UFO8MYCOW. The checkout is based on
`53816355d4f3c416e6c357e5d76e15b7af449844` with uncommitted changes. No commit,
push, public package, signing or publication was performed in this investigation.

ExpertMesh's low-level native debugging method and its IT references were
applied without delegation. The investigation isolated these software faults:

- Rejected FLEX sync headers set `flex_bc=89` before outer-word/mode validation.
  `Flex.cpp` now starts frame processing only after supported, enabled sync is
  validated. The regression rejected mismatched, unknown and disabled headers.
- Slowing adaptive DC tracking alone still corrupted biased four-level data.
  One exact-message fixture produced 858 wrong recovered data bits. The slicer
  now holds sync-trained thresholds during validated four-level payloads.
- Noisy edges immediately moved `WatchCtr`, sometimes skipping a symbol.
  `ResyncSymbolClock` applies a bounded modulo-symbol phase correction after
  FLEX lock for enhanced direct RTL-SDR/RTL-TCP only. Local input, replay,
  POCSAG, acquisition, crossover placement and the RTL compatibility path keep
  their established timing. A synthetic edge-jitter comparison at +/-35% of a
  symbol produced 675 recovered data-bit errors on the legacy timing and zero
  on the corrected path. This is synthetic evidence, not measured on-air BER.
- Earlier corrections include the FLEX 1600-to-3200 crossover, inversion latch,
  BCH information/ECC parity handling and callback-independent audio scoring.
  The fixture extractor now accepts trailing comments on closing braces.

The final application code configured and built with VS2022/v143 and pinned
OpenSSL 3.5.9, curl 8.23.0 and libssh2 1.11.1 on REMOTE. The complete suites
passed 40/40 for Win32 (43.94 s) and 40/40 for x64 (39.70 s). Both WinMM and
WASAPI device-smoke targets compiled; they were not physically exercised.
The subsequently strengthened FLEX fixture passes on both architectures:
40 IQ phase/data cases, 72 exact alphanumeric cases across all four modes at
8/12 kHz cutoffs, a +/-35% edge-jitter case and retained local/RTL-TCP paths.
Release audit and whitespace checks passed. Native UI/Apply interaction,
physical legacy devices, external services and the installer runtime matrix
are separate, unverified acceptance items. Passing CTest does not test every
possible program behaviour or establish a production release.

All evidence remains under ignored `out/validation-20261125-receiver`.
Application builds are `application-x86` and `application-x64`; full logs are
`ctest-x86.log` and `ctest-x64.log`. `jitter-comparison.log` and its stderr show
the failing legacy and passing corrected timing at 30%, 35% and 40% edge
jitter. `tests/flex_iq_fixture_tests.cpp` uses synthetic content only and
extracts actual acquisition, BCH and formatting functions at configure time.
The expanded final results are `flex-final-bandwidth-x86.log` and
`flex-final-bandwidth-x64.log` (both exit 0).

Live driver-level validation used the installed x86 RTL-SDR Blog V4/R828D DLL,
148.8125 MHz, 1.024 Msps, 48 kHz audio, manual 28.0 dB and 1 ppm. Only aggregate
counters were saved; samples were transient and discarded, with no pager text,
identifiers, IQ or audio written. ADC edge clipping was zero. Three separate
30-second windows (`live-observe-1/2/3.log`) compare identical samples:

| Window | Legacy timing, 12 kHz: uncorrectable checks | Corrected, 12/8 kHz | Corrected alpha rows / printable characters / error-marked characters |
| --- | --- | --- | --- |
| 1 | 19 | 0 / 0 | 0 / 0 / 0 |
| 2 | 37 | 0 / 0 | 1 / 69 / 0 |
| 3 | 27 | 0 / 0 | 1 / 6 / 0 |

The legacy path produced no alpha rows in those windows; the corrected
production functions recovered two printable alpha rows with no error marks.
Error correction was still used. Printable/no-error-mark counts are not an
independent transmitted-text comparison and do not guarantee perfect reception.
The 8 kHz cutoff found one additional header in window 1; both cutoffs recovered
the same alpha rows. A same-IQ 500/750/1000 Hz centre-offset sweep did not show
a consistent benefit, so no larger frequency correction is justified.

The 90-to-60 meter movement is not an RF-strength drop: this is an audio
heuristic, and idle noise can score near 60-70%. Only about 13-20% of spectral
windows contained strong channel activity in these captures. This supports
transmission/idle variation as an explanation; it does not prove the antenna,
cable, multipath or interference are fault-free. The decisive evidenced
contributor to garbling is the sample-clock behaviour above.

Computer Use was stopped by a physical Escape event and explicitly prohibited
further desktop control in that turn. Do not bypass it with shell UI automation.
The owner closed PDW normally. UI restart and observing the installed window
remain separate from the successful driver-level tests.

### Installed locally in place

The Win32 development build was installed into the existing UFO8MYCOW folder
`C:\Users\Administrator\AppData\Local\Programs\PDW`, retaining the executable
name `PDW v5.5.4 2026 Release.exe` and its existing shortcuts. This is a local
dirty development build, not a signed/public release. The marker honestly
records the base commit above and `state=dirty`.

- Installed executable SHA-256:
  `180038DF430FEEDF2FA589D85216EDCC2EE35D7BD380D7883B16F6023E67126A`.
- Previous executable SHA-256:
  `05580E1A20268D052A38E86306246AAECAB45F868DA06AA07825514B3EBC9563`.
- The installed x86 receiver DLL remains unchanged, SHA-256
  `E14010C2A0DFDE1C85C13D761484509A600FEC4DE6CD2C026C0878DE11155A02`.
- The existing newer VC runtime 14.51.36247.0 and Win32 architecture marker
  remain. Dependency inspection found no new third-party runtime imports.
- Each original executable, `PDW_BUILD_COMMIT.txt` and `PDW.INI` has a verified
  sibling backup ending `.before-decoder-fix-20261125-205458.bak`. These private
  host backups stay on UFO8MYCOW and must never enter a package or project share.
  The first atomic-swap invocation rejected a null backup pathname before
  changing any installed file; retrying with the verified explicit backup
  paths succeeded. Final installed hashes matched staged bytes.
- Receiver settings: 148812500 Hz, 1024000 IQ samples/s, 48000 audio samples/s,
  manual gain 280 (28.0 dB), correction 1 ppm, NFM cutoff 8000 Hz, enhanced IQ
  on, Earphone 1 (AudioConfiguration 5), invert on, existing FLEX/POCSAG enabled.
  Demodulation is NFM; squelch, de-emphasis, speech filter, noise reduction,
  DC removal, audio gain, audio AGC and limiter are all off. Only allowlisted
  radio keys changed; byte comparison verified other INI content was retained.
  Gain was 20 (2.0 dB), correction 0 and cutoff 12500 immediately before this
  update; the older measured-gain handover below was no longer current.

PDW remains closed. No application UI was launched or controlled during this
update. The requested processing controls, Apply, diagnostics and existing GUI
layout corrections are in the installed binary; visual acceptance remains
unverified. The Setup upgrade-path changes remain source-only and untested at
runtime; no installer was built or run. Resume permitted desktop control to
start PDW normally, inspect queue/drops/lag and accepted-row counters without
exposing traffic, and verify Apply/layout. Do not claim that this outstanding
in-app soak has already passed based on the direct receiver probe.

## Radio controls, Apply and initial investigation - 25 November 2026

Active work is in the canonical REMOTE `PDW-source` checkout at commit
`53816355d4f3c416e6c357e5d76e15b7af449844`, with uncommitted changes. The installed
Win32 application remains on UFO8MYCOW. The current task does not authorise
commit, push, packaging, signing or publication.

The owner requested demodulation, squelch, de-emphasis, speech filtering,
noise reduction and audio enhancements, defaulting to NFM and all effects off,
plus an Apply button. `utils/radio_processing.*` implements bounded streaming
processing shared by direct RTL-SDR and RTL-TCP. Modes are NFM, WFM mono and
AM; noise reduction is explicitly a soft noise gate. Detailed ranges and
defaults are in `docs/SIGNAL_SOURCES.md`. The child dialog edits a draft.
Parent Apply uses the existing validate/start/save/rollback transaction and
keeps the dialog open. OK applies and closes; Cancel discards only edits since
the most recent successful Apply. Existing local/serial/replay paths remain.

The formerly one-line diagnostics label now exposes its complete counters in
a scrollable/selectable read-only field. The meter tooltip and radio dialog
call the percentage an audio score, not RF strength or message accuracy.
Synthetic noise scored about 67.5% in the earlier probe, so the reported
90-to-60 movement alone cannot establish antenna loss or decoding quality.

A reproducible software defect was isolated independently of live RF:
the adaptive four-level slicer used a 0.001/sample DC estimate (about 23 ms at
44.1 kHz). It followed the data's short-term imbalance and corrupted the
inner/outer phase bit while preserving the legacy sign bit. With synthetic
four-level FLEX at 1600 symbols/s through the production IQ conditioner,
48-to-44.1 kHz adapter and extracted production slicer/acquisition/BCH code,
the old setting produced 165 clean / 9 one-error / 1 two-error / 1
uncorrectable word out of 176; all 11 affected words were phase B. Changing
only DC tracking to 0.0001/sample gave 176 clean words and no corrections.
The audio score stayed 91.096% in both cases, further demonstrating that the
score does not measure decoder accuracy. The production default now uses
0.0001 (about 227 ms); internal slicer DC tracking is not the optional audio
DC-removal effect and does not turn that effect on.

`tests/audio_signal_core_tests.cpp` now exercises actual symbol-duration
runs at 1600/3200 symbols/s with DC offsets -0.05, 0 and +0.05. It failed on
the old tracker (11 symbol errors in its first case) and passes with the
correction. New radio-processing tests cover defaults/bypass, filter
responses, gain/limiter/AGC/gating, squelch timing, AM/NFM/WFM recovery,
odd IQ block boundaries and reset/chunk invariance. Component checks passed
on Win32 and x64. Ignored `out/validation-20261125-receiver` holds the probes
and `flex-synthetic-{win32,x64}.log`. The FLEX probe's earlier failing
two-level fixture had an artificial all-one FIW that collided with an EOT
pattern; fixing that fixture gave 88/88 clean words before changing the
slicer. Do not report that fixture problem as a live receiver defect.

Full application builds and CTest subsequently passed as recorded above, against pinned OpenSSL
3.5.9 / curl 8.23.0 / libssh2 1.11.1, using VS2022/v143 on REMOTE. Build-only
portable Strawberry Perl 5.42.3.1 is under ignored `out/dependency-tools`;
its official archive SHA-256 is
`6a081a811781c30aca51dbc036afd93092af91e3297901f02c17043795a10690`.
The initial dependency jobs were interrupted by PowerShell 5.1 treating
OpenSSL's normal stderr DEBUG output as a terminating error. The scoped
`Invoke-VsDevCommand` repair preserves stderr, restores ErrorActionPreference
and checks the native exit code. Retry logs are `dependencies-*-retry.log`
and `dependencies-*-retry.stderr.log`. No global runtime, PATH, execution
policy, proxy, model or security settings were changed.

At the start of this investigation PDW PID 24088 held the receiver and desktop
control failed with `GetCursorPos: Access is denied`. The owner subsequently
closed PDW, releasing the receiver. The later physical Escape stop supersedes
the earlier unlock requests. Driver-level comparisons and the isolated timing
fault are recorded above; they do not establish installed-UI acceptance.

## External antenna measured gain correction - 25 November 2026

The owner subsequently confirmed that messages still contained garbled or
missing text. The initial gain reduction below did not establish a fix.
Source inspection identifies `AudioConfiguration=5` as Earphone 1 (threshold
7 at 1600 baud), not Custom. No slicer, protocol, filter, driver, or application
source change has been justified by the available evidence.

With the owner having closed PDW normally, a receive-only probe used the
installed 32-bit RTL-SDR library on UFO8MYCOW. It identified one RTL-SDR Blog V4
with an R828D tuner. The driver supports discrete gains; 13.7 dB is not a
listed step. The matching bundled driver source rounds upwards through its
gain stages and its gain getter echoes the request, so that getter alone is
not independent hardware gain verification.

Two eight-second observations at each of 14.4, 19.7, 28.0 and 38.6 dB kept
148.8125 MHz, 1.024 Msps and 1 ppm fixed. Actual unsigned IQ edge clipping was
zero in the observations through 28.0 dB; at 38.6 dB its maximum per-read
fraction was 0.47760% and 0.39406% in the two passes. The first 28.0 dB window
contained 46/58 reads above the probe's 10 dB activity threshold, with a median
channel-to-adjacent-noise-density estimate of 17.77 dB. The second contained
no qualifying activity. These are sequential observations of changing live
traffic, not matched captures, calibrated RF power, BER, or decoding acceptance.

The installed INI was backed up and hash-verified locally as
`PDW.INI.before-measured-gain-20261125`. Its sole changed setting is
`RtlGainTenthsDb=280`; all other values were preserved. 28.0 dB is a measured
candidate with ADC headroom, not a proven optimal gain or a verified decoding
fix. Desktop-tool restart failed with the same `GetCursorPos: Access is denied`
error; the owner was asked to start PDW normally. Receiver restart and decoded
message quality still need observation. A supported CUA session reset was also
attempted; its first inventory call failed with the same access-denied error.
No Windows session, permissions, model/proxy, or security control was changed.

Probe source, x86/x64 builds and aggregate measurements are in ignored
`out/validation-20261125-receiver`. Synthetic complex-tone FFT checks passed
on both architectures. The probe retained IQ only in transient memory; no
audio, decoded content or identifiers were recorded. Windows rejected unsigned
PowerShell script execution from the share; no execution-policy change was
made, and the probe was built directly with the installed .NET C# compilers.
The application executable and receiver library were not changed.

## Initial external antenna gain trial - 25 November 2026

The owner authorised reconfiguration of the existing USB receiver on UFO8MYCOW.
PDW 5.5.4 was running there; its installed `PDW_BUILD_COMMIT.txt` reports
`53816355d4f3c416e6c357e5d76e15b7af449844` and `state=clean`.
The canonical source remains this REMOTE `PDW-source` checkout.

The Radio and Signal Sources dialog accepted a manual-gain change from `197`
to `137` (configured 19.7 to 13.7 dB). Clicking OK restarted the receiver;
the UI then reported `RTL-SDR receiver running`, and the saved INI confirmed
the value. All other INI differences were window geometry/maximisation.
Frequency remains 148812500 Hz, automatic gain off and enhanced IQ filtering on.
A byte-verified original INI backup remains beside the host's installed INI as
`PDW.INI.before-antenna-gain-20261125`; its contents were not copied to REMOTE.

Post-change meter observations showed approximately 1.8-2.3% audio clipping,
versus roughly 6.3-7.0% before. These were not matched RF captures. Source review
shows that this meter measures demodulated audio and uses a heuristic quality
score; it does not measure RF strength or establish tuner overload. The earlier
assertion that clipping proved excessive RF gain was not justified. Improved
frame accuracy and optimal gain remain unverified; compare active transmissions
and decoder error/accepted-row statistics before retaining further adjustments.

Desktop control succeeded after the owner brought the radio dialog forward and
the agent targeted its screenshot, then used the keyboard. Windows input errors
subsequently recurred (`GetCursorPos: Access is denied`), so this is not a proven
permanent control repair. No driver, receiver library or application source was
changed, and no code build or tests were required for this configuration trial.

## Active v5.5.4 release task - 19 November 2026

The owner authorised repository repair, commit/push, a new release and a
controlled installation on the target server. The source directory is now an
independent Git checkout restored from the verified original history at
`fc64303cda054867843b2bb635b755f38b1ca0e1`, matching GitHub master. All 359 tracked
source-file hashes were preserved during the metadata repair. The canonical
remote is `https://github.com/ufo8mycow14/PDW.git`; the parent workspace and its
unrelated files were left intact. No provenance safeguard was weakened.

Full fresh VS2022/v143 application builds succeeded on x64 and Win32. Both
passed all 38 CTest tests, including native delayed-receiver startup recovery
(x64 89.57 s; Win32 100.36 s), using the pre-refresh OpenSSL 3.5.8/curl 8.22.0
set. This resolves the earlier missing-source-provenance blocker below.

The v5.5.4 candidate carries the four ExpertMesh improvements and prepares
OpenSSL 3.5.9, curl 8.23.0 and Inno Setup 6.7.4. Current metadata, manifest,
installer, workflow, feedback form, Readme and roadmap are aligned. The previous
CI run at `fc64303` failed only the gateway concurrency test: Win32 reported a
locked database; both architectures reported an incomplete child event set.
Local full-suite runs passed. The test now retries child startup and bounded
contention for longer, reports open/append/child-exit failures, and bounds all
children with a common deadline. Exact 384/4,200 event and unique-ID assertions
and the production one-second busy timeout remain unchanged.
The updated gateway test passes locally on both architectures (21.37 s x64,
21.56 s Win32). Initial push `cb997db` passed CodeQL. The subsequent CI compiler
acquisition correction uses the verified upstream Inno Setup 6.7.4 installer
because WinGet has not yet indexed that patch; both hash and publisher are pinned.

Validation remaining on the final commit: VS2026/v145 dual build/test, device
smoke compilation, portable/source-archive integrity, combined Setup and Defender,
installer install/upgrade/uninstall, final native UI and hardware acceptance.
This host has v143 only and lacks the Perl module required to rebuild the new
OpenSSL sources; CI supplies the release toolchain. Dependency review, including
OpenSSL advisory applicability and external-service limits, is recorded in
`docs/DEPENDENCY_SECURITY.md`. Do not describe the old dependency test results
as validation of the new pins.

Stable publication requires trusted signing. No available local code-signing
certificate was found. The documented unsigned prerelease exception requires
explicit approval of the exact candidate after automated gates pass. Server
SSH connectivity is currently unavailable; no server installation, tuner change
or live message decoding has been observed. Local connection details and the
remote deployment brief remain in ignored release evidence rather than public
release artefacts. No prior hardware acceptance is substituted for this task.

Current evidence: `out/validation-20261119-release554` contains the before-repair
source hashes, full build/test logs, the previous failed CI log, dependency
review, local operational handover and subsequent release results. Earlier
component/benchmark evidence remains under `out/validation-20261119-expertmesh`.

## Earlier assessment snapshot (before the authorised Git repair)

## ExpertMesh assessment and improvements - 19 November 2026

The requested assessment and four source improvements are complete within the
available component-validation boundary. Work stayed in this `PDW-source`
directory. ExpertMesh IT coordination and native debugging methods informed the
assessment; two read-only reviewers covered capture/decoding and output/storage,
then reviewed the selected changes. The parent agent was the only source writer.

Implemented changes:

- Capcode CSV merging uses ordered address indexes instead of repeatedly scanning
  and lowercasing the full directory. Existing order/IDs, case-insensitive matching,
  first existing duplicate, last imported duplicate, blank rows and import counts
  are preserved. A 4,000-row regression exercises these behaviours.
- FIR processing clips the leading padded taps once per output sample, then
  accumulates the same samples and coefficients in the same order. It retains
  filter coefficients, rates, buffering, discriminator and protocol behaviour.
- WAV import validates the RIFF container and padded chunks against physical file
  length before allocating. Format parsing reads only its required 16-byte prefix.
  A capped-allocation regression reproduced the old failure without allocating
  512 MiB; valid ordering, extensions, PCM8/PCM16, padding and trailing bytes are
  covered alongside malformed lengths and existing SigMF tests.
- Settings keyboard preprocessing accepts only its own window/children. With
  Settings open, another PDW window now retains Ctrl+F and Tab; Settings search
  continues to handle Ctrl+F. An isolated Win32 probe fails against the saved
  baseline and passes against the change on both architectures.

Assessment coverage and practical limits:

| Area | Evidence and result | Remaining limit |
| --- | --- | --- |
| Architecture and legacy compatibility | One native source tree; existing capture, decoder, output and configuration boundaries retained; component builds on Win32 and x64 | Complete application build/startup blocked as described below |
| Capture, radio and decoder reliability | Bounded worker, WASAPI, WinMM cleanup, RTL loopback/mock receiver, synthetic POCSAG and fragment/reassembly tests pass | No physical receiver, live-radio, hot-plug or Lounge acceptance performed |
| Performance | Indexed import and FIR loop optimisation measured against saved source baselines | Synthetic elapsed-time measurements on this host, not an end-to-end UI or live-receiver benchmark |
| Persistence and outputs | Archive, gateway, publishing recovery/delivery, SQLite, ODBC-disabled, Telnet and dashboard tests pass; import semantics retained | External SMTP/HTTPS/MQTT/FTP/ODBC services were not exercised |
| Security and privacy | WAV pre-allocation bounds repaired; inspected bounded queues, prepared SQL and opt-in output controls; encrypted-backup tests pass | Targeted source review, not a full vulnerability scan or current dependency-advisory certification |
| Interface and accessibility | Cross-window keyboard interception repaired and natively probed; existing navigation tests pass | Full visual, screen-reader, High Contrast, DPI and compact-layout acceptance remains open |
| Configuration and recovery | INI preservation, release defaults, local audio profile, archive and publishing restart-state tests pass | Operator-owned settings/data were not read or modified |
| Dependencies and release | Existing pins retained; static release audit passes | September advisory review requires refresh before release; v145, clean provenance, application startup, signing and packaging gates remain open |

Measured medians of three interleaved baseline/current runs:

| Synthetic workload | Architecture | Before | After | Result |
| --- | --- | --- | --- | --- |
| Merge 4,000 CSV rows into 4,000 existing rows (2,000 overlap) | x64 | 1,955.93 ms | 12.44 ms | 157.2x faster |
| Same merge | Win32 | 1,725.71 ms | 11.01 ms | 156.8x faster |
| Condition three seconds of 1.024 MHz IQ in 8,191-byte chunks | x64 | 162.09 ms | 138.83 ms | 14.4% less processing time |
| Same conditioning | Win32 | 311.85 ms | 134.89 ms | 56.7% less processing time |

Import output hashes and statistics matched. FIR comparison across 36 combinations
per architecture (three IQ rates, two audio rates, two bandwidths, three chunk sizes)
produced byte-for-byte identical 803,016-byte output streams, covering 200,718
samples per architecture. These checks do not establish every possible input.

Fresh component builds use MSVC 19.44.35230/v143 and Windows SDK 10.0.26100.0.
Both architectures passed the 36-test component run (x64 46.11 s; Win32 56.27 s)
and the separately added encrypted-backup check using the existing matching-bitness
OpenSSL library (x64 3.86 s; Win32 8.12 s): 37 component tests per architecture,
plus the keyboard probes and FIR comparisons. The only standard CTest case not
executed is `receiver-startup-recovery`, which needs the full PDW executable.

Full application build is blocked: this source has no `.git` entry or release
source manifest. Git resolves to parent `pdw` at `fc64303` and reports `PDW-source`
as untracked. Fresh application configure correctly refused this source at
`validate-source-archive.cmake`; historical caches still refer to `C:/PDW Update`.
The installed VS 2022/v143 is the documented local rollback toolchain; the
VS 2026/v145 release toolchain is not installed. No Git metadata was reinitialised,
provenance invented, release safeguard weakened, or old cache silently reused.
The component-only harness reads the existing CMake test definitions and produces
no PDW application, release marker or package.

Evidence and rollback: `out/validation-20261119-expertmesh` contains selected
pre-change files in `baseline`, the reviewable `expertmesh-changes.diff`,
`verification.json`, `measurements.json`, before/after probes, build/test logs and
the reproducible component harness. Reconcile against that baseline before any
rollback; do not overwrite later work. No protocol was replaced, output enabled,
dependency updated, commit made, build deployed or release published.

Next dependency: restore the verified canonical checkout/provenance through a
separately scoped repository repair, then build the complete application on both
architectures and run its startup/UI acceptance. Release additionally needs the
current dependency review, v145, physical acceptance, packaging and signing gates.

## Local network setup record

Machine-specific transfer and connection details are retained in the local
ignored release evidence under out/validation-20261119-release554. They are
not required to build or run the public source distribution.

## Active receiver-recovery task

The owner has now authorised diagnosis, repair and local rollout on Lounge,
using Chrome Remote Desktop and the Lounge task `Restore PDW pager decoding`.
The earlier read-only handoff and installation freeze do not prevent that
specifically authorised controlled recovery. This is not authority to publish
a stable release, disclose decoded traffic or change unrelated systems.

The Lounge inspection found a Win32 build based on `ba1464c`, Windows audio
(`AudioSource=0`), an SDRSharp-launching helper and duplicate PDW startup entries.
The September audit changes were not present in that installed build. The Lounge
task backed up its settings and launcher locally before authorised repair.

I reproduced a direct RTL-SDR defect against the bundled V1.4.0 source semantics:
`rtlsdr_set_freq_correction` returns `-2` when the requested PPM is already set.
PDW rejected that harmless result at the default zero PPM. The corrected source
accepts only that specific no-change result and still rejects genuine errors.
I also removed the blocking modern-source startup path by using the existing
silent retry service before the normal timer starts. A native regression proves
recovery after delayed receiver and library availability, including `/startup`.
The old executable fails that regression; v5.5.3 passes the complete 38-test suite
on Win32 (35.45 s) and x64 (36.50 s). The Lounge task independently reproduced
the real zero-PPM error -2 and confirmed a temporary one-PPM setting allows the
old driver to open. It restored zero PPM and stopped PDW for the corrected update.
It also backed up and removed the duplicate Startup shortcut, retained HKCU Run
with `/startup`, and changed the helper to launch PDW without SDRSharp. No valid
accepted rows were established in that preliminary diagnostic.

The OneDrive result created on Lounge is not yet visible on this computer;
delivery and supervision use the already-authorised Chrome Remote Desktop
session. Final clean-commit package and physical acceptance results belong to
the exact resulting candidate, not the historical runs below.

The private v5.5.3 recovery candidate was built from clean local commit
`68b544d7dbe6c0a0ca621bad507d4848a203c026`. Both final architecture suites passed
38/38 tests (Win32 45.58 s; x64 39.38 s). Both portable packages and their
extracted-source rebuilds passed, including tampered/missing/extra source and
stale-marker rejection. Both actual WASAPI and legacy WinMM device smoke tests
passed. The combined installer passed its audit and full preservation/rollback
smoke script; its fail-closed build fixture also passed. Defender scans reported
no threats in the portable packages or Setup. Setup remains unsigned and is not
a public stable release.

Candidate outputs are under `out/recovery553-packages` and
`out/recovery553-installer`; evidence is under `out/validation-20260916`.
The Win32 ZIP SHA-256 is
`9D6C2F0EE1B07C53E7D31C5AF3BDB53B3ED43C3FCB63D7601F4D266DB2F3C96A`;
its executable SHA-256 is
`0398248372EE256C639FC71295BA0D717984289C1235EB8965F4E1C2F1EA8085`.
The deployment instructions are `out/validation-20260916/LOUNGE_V553_ROLLOUT.md`.
This handover update is subsequent documentation, not part of that immutable
candidate's clean-source marker.

Chrome Remote Desktop file transfer was blocked by the browser extension's
file-URL access setting (`fileChooser.setFiles`: not allowed). The user has been
given the supported instruction to enable that setting; it has not been bypassed.
OneDrive synchronisation remains unverified. No new candidate has been deployed
to Lounge. Its PDW remains stopped after the remote task's diagnostic, with
rollback material preserved. Resume with transfer of the exact Win32 ZIP and
rollout brief, verify hashes on Lounge, then establish fresh accepted rows and
three graceful restart recoveries with zero PPM and no SDRSharp/Airspy. Actual
power-loss recovery and the long trusted-feed soak remain unverified. Production
data must stay local to Lounge.

## September development follow-up

I resumed from clean `master` commit
`ab0dbb45aada84af16e1088e8f3bf96df3107bb4`. That tree includes the audio-starvation
and audit repairs at `53740d1` and the outbox contention-test follow-up at
`ab0dbb4`. The 7 September review handoff records 37/37 tests on each architecture;
the older 35-test release records below do not describe that later source.

On 16 September I built both architectures from fresh directories. Each baseline
suite exposed the same calendar-dependent archive-manager fixture: its fixed
10 August event was now older than the configured 30-day retention policy. I
changed only the fixture timestamp to current UTC, preserving production retention.

I also prepared the verified OpenSSL 3.5.8 and curl 8.22.0 security source pins;
`docs/DEPENDENCY_SECURITY.md` records the upstream review and the remaining
Connector/ODBC binary/release-note limitation. Dependency build outputs are
isolated under `out/dependencies-20260916/{x64,x86}`; execution logs and downloaded
public review evidence are under `out/validation-20260916`. The source changes
were subsequently incorporated into the local v5.5.3 recovery candidate described
above. Public publication remains unauthorised and subject to the release gates.

The current production receiver is on the Lounge PC, not this build computer.
I prepared a read-only coordination packet at
`OneDrive\Documents\Deployment\PDW\LOUNGE_READ_ONLY_HANDOFF.md`. Creating that file
does not establish sync or start a remote task. No live installation may be
replaced, stopped or reconfigured through that packet. Physical soak, trusted-feed
correlation and independent release approval remain required.

No usable code-signing certificate was found in this computer's CurrentUser or
LocalMachine personal certificate stores. A configured approved remote/hardware
signer has not been established. Packaging and Setup require an authorised clean
source commit; dirty-state provenance must not be relabelled or bypassed.

### Validation completed on 16 September

| Check | x64 | Win32/x86 |
| --- | --- | --- |
| Fresh OpenSSL 3.5.8, libssh2 1.11.1 and curl 8.22.0 dependency build | Passed | Passed |
| Fresh application and complete Release target build | Passed | Passed |
| Complete CTest suite | 37/37; 19.53 s | 37/37; 22.99 s |
| Archive-manager and bounded decoder-worker repeat-until-fail | 20/20 each | 20/20 each |
| Gateway outbox repeat-until-fail | 5/5 | 5/5 |
| Optional WASAPI and WinMM smoke compile and execution | Both passed | Both passed |
| Native startup | Passed; responsive main window and Settings | Passed; responsive five-second hidden process |
| PE/file/product metadata | `0x8664`, `5.5.2.0`, `5.5.2 2026 Release` | `0x014C`, same versions |
| Provenance | Exact base commit, `state=dirty` | Exact base commit, `state=dirty` |

I verified the x64 dark main window, General/Appearance/About Settings navigation,
and About dialog version/architecture text. I did not complete Light/High Contrast,
DPI, compact-window, Win32 visual or graceful-exit acceptance: concurrent desktop
activity made further interactive input unsuitable. I stopped only the isolated
synthetic smoke processes; no operator application was stopped. The device smoke
tests retained counts only and did not record or publish audio. Their success on
this computer does not establish the Lounge receiver's behaviour.

The static release audit, dependency-recipe PowerShell parse check and immutable
provenance smoke passed. The latter uses its own synthetic Git fixture, not a
release package of this tree. The Setup fail-closed harness refused the modified
tree at its clean-source precondition; its deeper installer cases were not run.
No current package, installer, signature or live deployment was produced.

Build directories are `out/validation-20260916-updated-{x64,Win32}`. The earlier
`out/validation-20260916-{x64,Win32}` directories are the failing baseline run.
`out/validation-20260916/native-metadata.json` records these development hashes:

- x64: `D16137E172DE310B8BF54DF5F52344AB64B9BD0CF9BB75521966E146F09A3DD6`
- Win32: `8042A7F13611730CF2A7E39840DBE1EEA60BEC5CB33B09ABC554845F9E1E02B6`

Remaining gates are an authorised reviewed commit followed by clean rebuild,
portable/source-tamper/Setup validation, remaining native UI and graceful-exit
checks, exact-commit CI/CodeQL, independent review, physical receiver/remote-session
acceptance, and approved trusted signing. Commit, push, release and Lounge
installation authority remain separate; this working-tree follow-up does not
authorise any of them.

## Current release identity

- Repository: `C:\CodexWorkspace\projects\pdw\PDW-source`
- Active branch: fork `master`
- Candidate tag identity: `v5.5.3` (no tag or public release created)
- Product/display name: **PDW v5.5.3 2026 Release**
- Executable: `PDW v5.5.3 2026 Release.exe`
- Product version: `5.5.3 2026 Release`
- File/manifest version: `5.5.3.0`
- Installer: `PDW-v5.5.3-2026-Release-Setup.exe`
- Portable packages: `PDW-v5.5.3-2026-Release-Win32` and
  `PDW-v5.5.3-2026-Release-x64`

PDW remains one native C++ product with mandatory Win32 and x64 targets. The
guided installer and portable packages are two delivery forms of that same
application; they do not define separate editions or decoder behavior.
The maintained release toolchain is Visual Studio 2026/MSVC v145 on the
`windows-2025-vs2026` hosted image. Visual Studio 2022/v143 remains an explicit
local rollback option, not the v5.5.2 release target. Dependency locks record the
exact compiler, generator, toolset, CMake version and resolver recipe.

`Headers/version.h` is the authoritative current identity. CMake reads the
display name for the executable output, while resources, the manifest,
workflow artifact names, packaging, Setup, the main title, About, and current
documentation must agree with it before release.

## Historical v5.5.2 scope and release procedure

The release retains the complete Public Beta 2 Capcode Directory and explicit
clean-install **SDR# + VB-Audio Cable (Adelaide FLEX)** behavior. It adds
rejected-message hard discard, normal joined-message presentation, idle-return
pane repainting, Capcode CSV upsert/deduplication, and the disabled-by-default
one-way Local Gateway Outbox. Its compatibility boundary remains narrow:

- SDR# and VB-CABLE are external, operator-installed products. PDW does not
  download, bundle, license, tune, or configure them.
- The profile sets only local audio and decoder configuration. It does not
  create, replace, import, or modify Capcode Directory entries or
  `filters.ini`.
- Existing `PDW.INI` always takes precedence during upgrade and reinstall.
- The initial friendly-name match establishes an exact Windows endpoint. PDW
  persists that opaque ID before opening it and then uses endpoint-specific
  WASAPI from the start rather than converting it to a mutable WinMM ordinal.
- If the saved endpoint is missing or has changed, capture fails closed and the
  operator is asked to choose an input. PDW does not silently capture the
  default microphone.
- The clean-install Adelaide file differs from Standard only where the named
  preset needs different packaged defaults. The explicit in-app Apply action is
  intentionally a broader, previewed and reversible reset of the complete
  known-good local-input, decoder and Custom-slicer state; it probes first and
  creates a verified byte-exact PDW.INI backup. It is never automatic.
- No startup prompt, silent migration, or generic-profile conversion is run;
  existing users must choose the explicit default-No Apply action themselves.
- Dormant legacy directory rows remain dormant through migration, backup,
  restore, and hit-counter reset. Existing global routing remains until an
  operator deliberately saves explicit destinations on the rule.
- Selected outputs never enable themselves; every Email, Apprise, Publishing,
  MQTT, SQLite, MySQL/ODBC, Telnet, or Windows destination remains gated by its
  corresponding Settings enable/acknowledgement and configuration.
- The Local Gateway Outbox writes decoder-finalized events to an append-only
  SQLite WAL database on an isolated bounded worker. It contains no cloud or
  network client, does not use per-capcode destination routing, and cannot stop
  decoding if its queue, database, retention, or disk operation fails.

The profile does not enable a network, notification, publishing, database, or
other data-output destination.

## Installer and package boundary

The maintained Setup definition is `installer/PDW.iss`. The v5.5.2 release:

- offer x64 or Win32 on 64-bit Windows and use Win32 on 32-bit Windows;
- keep the application and mutable operator data in one selected PDW folder;
- preserve existing settings, Capcode Directory data, legacy `filters.ini`
  recovery files, receivers, sounds, logs, queues, recordings, and databases;
- offer the named profile only during a genuinely clean installation;
- never install a new `filters.ini` or overwrite an existing `PDW.INI`;
- remove only exact renamed predecessor executables, including v5.5; and
- support trusted signing of the application, Setup, and uninstaller.

Win32 may retain reviewed x86-only receiver assets. x64 must exclude those
binaries and use architecture-matched libraries or the architecture-neutral
`rtl_tcp` path. Portable packaging remains supported and must carry the same
clean-install profiles and documentation without private runtime data.

## Historical 12 August dependency review

The 12 August 2026 review retains the pinned OpenSSL 3.5.7 LTS, curl 8.21.0,
libssh2 1.11.1, Windows `winsqlite3`, and operator-managed MySQL ODBC boundary.
Connector/ODBC 9.7.0 is the current reviewed GA release. PDW does not bundle or
install it; operators use Oracle's architecture-matched driver and a secured
Windows DSN. Inno Setup 7.0.2 is available, but v5.5.2 deliberately retains
pinned 6.7.3 because changing installer-compiler major version during the
profile and upgrade change would broaden release risk; migration to 7 remains
a separate dual-architecture installer project.

The reviewed external-profile references are SDR# production revision 1921 and
VB-CABLE Package 45. Neither is packaged. Operators obtain, secure, support,
and license them independently; VB-CABLE professional use is subject to the
vendor's licensing terms.

## Current verification state

The v5.5.2 automated release gate requires clean Visual Studio 2026/MSVC v145
x64 and Win32 builds, the complete current CTest suite (37 tests), both optional
device-smoke programs, deterministic portable/source-tamper checks, Setup
metadata/architecture and Defender validation, and the complete
standard/profile/install/upgrade/uninstall preservation matrix. The immutable
v5.5.2 tag may be created only after Build/Setup, CodeQL, signing and post-sign
validation pass for the exact clean merged `master` commit used by every published asset.

The following evidence remains open and must not be implied by those automated
results:

- complete native Light/Dark, compact-size, keyboard, High Contrast and DPI
  acceptance on representative x64 and Win32 systems;
- physical SDR, SDR#/VB-CABLE, receiver, slicer, serial, hot-plug and
  device-loss acceptance; and
- trusted Authenticode signing/timestamp plus post-signing validation.

Normal GitHub release publication remains blocked until the application, Setup
and uninstaller have trusted Authenticode signatures and timestamps, the signed
artifacts pass Defender and post-sign validation, and the required acceptance
evidence is complete.

## Rebuild and audit

```powershell
.\scripts\audit-release.ps1

$generator = .\scripts\resolve-cmake-generator.ps1 -VisualStudioMajor 18
.\scripts\build-dependencies.ps1 -Architecture x86 -VisualStudioMajor 18
cmake -S . -B out\v5.5-build-win32 -G "$generator" -A Win32 -T v145
cmake --build out\v5.5-build-win32 --config Release --parallel
ctest --test-dir out\v5.5-build-win32 -C Release --output-on-failure

.\scripts\build-dependencies.ps1 -Architecture x64 -VisualStudioMajor 18
cmake -S . -B out\v5.5-build-x64 -G "$generator" -A x64 -T v145 `
  -DPDW_DEPENDENCY_ROOT="$PWD\out\dependencies\x64"
cmake --build out\v5.5-build-x64 --config Release --parallel
ctest --test-dir out\v5.5-build-x64 -C Release --output-on-failure

.\scripts\stage-installer-input.ps1 -Architecture Win32 `
  -BuildDirectory out\v5.5-build-win32\Release `
  -Destination out\v5.5-installer-input\Win32
.\scripts\stage-installer-input.ps1 -Architecture x64 `
  -BuildDirectory out\v5.5-build-x64\Release `
  -Destination out\v5.5-installer-input\x64
.\scripts\build-installer.ps1 `
  -Win32ApplicationDirectory out\v5.5-installer-input\Win32 `
  -X64ApplicationDirectory out\v5.5-installer-input\x64 `
  -OutputDirectory out\v5.5-installer
.\scripts\audit-installer.ps1 `
  -Setup 'out\v5.5-installer\PDW-v5.5.2-2026-Release-Setup-package\PDW-v5.5.2-2026-Release-Setup.exe'
.\tests\installer_smoke.ps1 `
  -Setup 'out\v5.5-installer\PDW-v5.5.2-2026-Release-Setup-package\PDW-v5.5.2-2026-Release-Setup.exe' `
  -TestRoot out\v5.5-installer-smoke
```

Public builds require the approved signing command and `-RequireSignature`
during installer audit, plus Defender and every other installer audit and smoke
check.

## Compatibility and privacy boundaries

- Preserve POCSAG, FLEX, ACARS, MOBITEX, and ERMES behavior.
- Keep WinMM, WASAPI fallback, serial slicers, `.rec` playback, legacy local
  audio, direct radio, filters, logs, alerts, and every established output.
- Keep network/data outputs disabled by default and independent from capture
  and decoding.
- Never commit or package pager traffic, operator logs, credentials, queues,
  recordings, databases, endpoint IDs from a real machine, or personal INI
  files.
- Use synthetic, redacted, or licensed data for tests and acceptance records.
- Treat source, local builds, packages, Setup, pushed branch, PR, CI, merge,
  tag, signature, and public release as separate states.

## Publication workflow

1. Resolve and review the complete v5.5.2 diff without disturbing unrelated work.
2. Pass the release audit, dual-architecture, package, installer, security and
   privacy and signing gates required for the release channel.
3. Commit and push the release state to fork `master`; wait for exact-head
   Build/Setup and CodeQL results.
4. Download only the exact-head Setup artifact and verify its published
   checksum before creating immutable tag `v5.5.2`.
5. Publish the signed Setup plus its checksum as a normal GitHub release after
   post-sign and Defender verification. GitHub's
   automatic source-code ZIP/TAR archives are not additional PDW installers.
6. Do not publish until application, Setup and uninstaller signatures,
   timestamps, Defender scan, clean-machine smoke and required physical
   acceptance all pass.
7. Retain historical branches and artifacts as rollback evidence.
