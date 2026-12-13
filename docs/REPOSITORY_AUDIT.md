# Repository file audit

## v6.0.0 native candidate — 13 December 2026

The scope is the maintained source index, not build outputs, unrelated local
analysis scripts, recordings, installed profiles or historical release trees.
The first review below predates the native monitor and receiver changes.

### Scheduled scan on an already checked revision

The preceding update worker rejected the additional GitHub scheduled scan
with result 4 before downloading anything. Reproduced with the public build
verification command and a synthetic `github-updates` test. The fixture now
requires an owner scan, a distinct owner build and successful completion of
the extra check. Negative cases include a different actor or trigger, failed
or pending scan, mismatched repository, branch or commit and renamed run.

### Completed pager counts and delivered-page correction

The original marker test failed on `1 of 3 parts`. The regression now mixes
three marker forms out of order and rejects prose, dates and mismatched
brackets. `receiver-delivered-pager-merge` first checks two raw FLEX deliveries,
one numbered set and a POCSAG control. Five accepted observations must give
three complete pagers and three scrollback entries. After a normal restart,
a split first page and a standalone last page form one message. An orphan
stays incomplete. Toggle its warning off, on and off without losing body text.
The cumulative count must be five, with no rewritten or duplicate raw log rows.
`pager-totals` compares 20,000 deterministic actions with an independent event
list and checks clock rollback, daylight saving, half-hour offsets, corruption
and restart. These are synthetic regressions, not a live reception reference.

### Earlier candidate coverage

For the paired-ending candidate, recomputed all 418 indexed blob IDs. All
137 C++ unit names were present in CMake and both generated project sets.
The index includes 105 headers. Scanned 352 text files for private key and
token patterns, parsed the PowerShell, Python, JavaScript, JSON and manifest
inputs and checked 68 local Markdown targets. Decoded 47 images and 12 audio
files, checked 230 archive members and Word XML, parsed the 32-page PDF and
checked the two PE and legacy Help headers. This is automated coverage, not
manual review of every line or a guarantee that no secrets exist.

The transfer and signed-text candidate has 416 indexed blobs. The automated
pass recomputed all object IDs, matched all 136 C++ translation unit names
to CMake and both generated project sets, and scanned 350 text files for key
patterns. The 104 headers and 136 translation units include test code.
Parsed 24 PowerShell files, three Python files, both JavaScript files, the
JSON document and application manifest. All 54 local Markdown links checked
resolved. Decoded 47 images and 12 WAV payloads, checked 230 archive members
by CRC and path, parsed the Word XML and 32-page PDF, and checked the two PE
and legacy Help headers. These checks do not establish that every function
has been manually reviewed, every binary is trusted or every radio supported
in the field.

The pre-updater index contained 400 blobs, including 128 C++ translation units and
97 headers. Recomputed Git object hashes, matched all 128 translation units
to both generated project sets and the root and utility CMake lists, scanned
the text lines for key material and inventoried SQL, I/O and
concurrency calls. Parsed 24 PowerShell files, the Python and JavaScript
sources, JSON and application manifest. Relative Markdown targets resolved.
Checked the 230 ZIP/DOCX members for CRC and path containment, 47 image and
12 audio headers, two PE headers, the legacy Help signature and the 32-page
PDF structure. All 42 dialog resources use the shared Segoe UI size. These checks do not
establish binary trust, manual inspection of every line or hardware coverage.

The follow-up review covers `utils/flex_frame_tracking.h`, the two independent
assembly timeouts, content-free health publication and the native Settings
lifecycle. `flex-adjacent-frame-continuation` rejects a wrong frame, invalid
parity, wrong timing, excess damage, disabled mode, invalid block or reset.
`dashboard-window` checks ownership and waits for the nested page to be ready
before using dynamic control handles. Neither change adds an endpoint or
requires a new service. The release package still requires a clean checkout.

### Interleaved history

An isolated mock receiver sent the same eight synthetic frames to both
`ca1ec9b` packages. A previous message used two frames. A later numbered
Part 2 arrived for five recipients before Part 1. Part 1 itself spanned two
frames and one recipient reused the previous message number. Its pair was
then repeated. All 20 fragment checks passed with no frame gaps or audio drops.

| Placement of the unrelated control | Earlier sets completed | Updated developer builds | Incomplete rows before → after |
| --- | ---: | ---: | ---: |
| After the previous pair | 5/5 | 5/5 | 0 → 0 |
| Between its halves | 4/5 | 5/5 | 1 → 0 |

The earlier code displayed the original pair but did not retain its ending
check and sums unless the two frames were adjacent. Both observations of the
changed start were then suppressed. A complete copy for another recipient
was already visible when the unmatched Part 2 was released. Check both the
exact output bytes and the per-recipient completion counts. In the short
mock run the end of input caused a reset, not an ordinary timeout.

The new history check requires a continuous verified run of three frames
within four seconds. The new pair still needs consecutive frames and all
the [existing checks](FLEX_FRAGMENTS.md#when-the-same-number-is-used-again).
On each architecture `flex-adjacent-frame-continuation` went from zero to
four correct second messages across ordinary and rollover positions. All
48 negative controls stayed withheld. The older 8,192-case matrix and all
20 expiry cases were unchanged. An additional state model exercised all
1,920 starting positions at 3,750 and 4,000 ms. All 3,840 eligible pairs
completed and all 76,800 invalid cases stayed withheld per architecture.
These are synthetic decisions, not an estimate of radio accuracy. Counts
alone cannot identify the cause of a particular live split.

### Number reuse at expiry

With the decoder from `faa8972`, `flex-adjacent-frame-continuation` delivered
both complete synthetic messages in only 6 of 20 timing cases on each target.
Twelve of the 14 misses also left an unmatched ending. The first start was
at 1,000 ms and the first ending at 2,875 ms. The next start reused the number
240,000 ms after the first start, plus 0, 1, 1,000, 1,875 or 1,876 ms. Each
offset ran with and without an identical start and a service tick. The new
pair crossed frame 1,919 to 0. These are selected simulated-clock cases, not
an on-air sample.

Expiring the old completion discarded the pending start on the next lookup.
A second observation of the same start also cancelled the check. Keeping the
previous ending checks with the candidate and ignoring an exact same-frame
repeat restored both messages in all 20 cases on Win32 and x64. The existing
8,192-case matrix remained at 217 exact and 7,975 withheld. Separate core
tests check the four-second limit, replayed checks 0 and 1,023, invalid
evidence, reset, different addresses and multiple previous completions.

An isolated Windows replay used the actual clock and two bursts of synthetic
IQ. The second burst began 239 seconds after the first began. It carried
Part 2, then Part 1 split across two frames reusing the earlier number.
Both old packages received five valid fragments but displayed one complete
message, a detached ending and an isolated Part 2. The harness expected the
two partials to be pending. They had already appeared, so check the actual
bytes as well as the pending counts. Both corrected developer builds emitted
the two exact complete messages in order, with no extras or drops.

### Late fragment cycle

An isolated mock-receiver replay gave the Win32 and x64 packages at `38f91aa`
39 checksum-matched fragments, six frame-number discontinuities and no queue
drops. Only four of eight messages were exact. Two starts were flushed with
their endings while the other pieces appeared separately. Two more shortened
pairs were counted as complete, suppressing later copies. Counting accepted
rows or passing fragment checks would have missed this error.

The four controls used a normal five-part message, an intact two-part message
across a gap, an intact five-part message across a gap and a reordered middle.
The four disputed cases used part indices `0,2,3,4,1`, `0,3,2,4,1`,
`0,4,1,2,3` and `0,4,0,1,2,3,4`, where index zero is the start. Each final
piece first appeared four frame positions after its start. Both developer
targets then returned all eight exact messages in order, with no extras,
incomplete rows, checksum failures or drops. This is an intentionally selected
regression, not a field success rate.

`flex-fragment-reassembly` failed before the change on the false short join.
It covers all six permutations of the missing cycle, two pre-buffered orders,
frame rollover, identity isolation, byte and colour order, duplicate suppression,
timeout, reset, size limits and conflicting evidence. The [hold rules](FLEX_FRAGMENTS.md#when-zero-repeats-after-a-gap)
are independent of inter-message replay suppression.

### Outbox restart under load

GitHub's x64 test for `0fa4a88` failed at the assertion that a completed
gateway writer could be reaped and restarted. Five local reruns passed
unchanged. The test assumed that sleeping for 1.8 seconds meant a delayed
worker had finished. An empty queue also did not prove its last write had
committed. The runner log does not establish how long the worker took.

The test now pauses the writer after dequeue, checks that shutdown stays
bounded and reconfiguration cannot take over, releases the writer and waits
for the thread handle to signal before restarting. The saturation test holds
one event in flight, verifies exactly 16 queued and 85 rejected, then checks
all 17 accepted writes and the next commit after restart. The pause and
exit observation compile only into the test. Both targets passed this
focused regression without changing production timeouts or SQLite handling.

### Competing address positions

Before the change, `flex-shared-block-layout` reproduced a missing standalone
message with the first block word damaged at bits 0, 1 and 4. A second
candidate required the short address to be an extra control word, but the
address failed that check. This is not a reason to guess a recipient.
The bounded [eligibility checks](FLEX_FRAGMENTS.md#competing-address-positions)
also require an intact vector, K and the nonzero whole-message S.

On both targets an additional 79,360-case matrix with a signed synthetic body
recovered 545 more correct layouts (294, 108, 143 and 0 at address positions
1–4). Replacing the address with one passing the control checksum blocked
those results. The original unsigned-body matrix was unchanged. Tests include
a wrong or missing S with a recomputed K, a wrong K, partial messages, vector
and address damage, Group Mode and a single parity error in the last word.
Neither matrix moved a recipient or restored a disputed header.

A separate polynomial-remainder model checked 91,136 control words against
all 4,960 three-bit masks on both architectures. Of 452,034,560 combinations,
261,592 met the new **layout** condition, not necessarily the body checks.
The same number of checksum-valid address controls vetoed those decisions.
There were no disagreements with the structural model. These are not message counts.

The mock receiver then replayed three 100-message sequences, each with three
random bit errors in every initial block word. The third sequence was generated
after the rule was implemented (seeds 174410–174412, varied synthetic addresses,
offsets and clock error). Count full byte-for-byte messages in order per build:

| Input | `7a291c3` | New developer build | Withheld | Wrong text |
| --- | ---: | ---: | ---: | ---: |
| Original sequence | 92 | 95 | 5 | 0 |
| Second sequence | 89 | 95 | 5 | 0 |
| New sequence | 89 | 99 | 1 | 0 |

Win32 and x64 agreed. All 270 earlier correct messages remained exact. Eleven
of 300 were still missing. Counting them as misses gives 289/300, not a live
accuracy estimate. The receiver cannot measure transmissions it never saw.

Of the eleven omissions, four headers also allowed a zero vector, two an
empty layout, and one a pointer outside the declared text. Two addresses
also passed the control check, one body word passed the rival vector check,
and one header allowed multiple rivals. None was counted as a recovery.

A separate 120-frame mock input interleaved 12 messages of seven to nine
parts, 16 duplicate fragments and eight standalone controls with conflicting
address positions. It included out-of-order starts, repeated fragment numbers
and a repeated body in the next cycle. Both developer builds preserved all
12 original joins and delivered the eight new controls in order. These are
separate fixture results, not another 120 independent messages.

### Competing vectors

`ea36bc7` withheld both three-bit examples at header bit positions
`10,5,19` and `25,1,23` in the two-fragment fixture. Both left the first
address at word 1. The possible vectors started at 2 and either 3 or 6.
The later word was inside the body including the fragment header and
failed the checksum required for the first vector. With only the header
damaged, `ResolveSingleAlphaLayout` can exclude those competing positions.
The normal layout verification still checks the address, every additional
control, pointer type, extent and K. [Recovery rules](FLEX_FRAGMENTS.md#competing-message-pointers).

Both native targets passed `flex-shared-block-layout`. The matrix flips
each of 4,960 triples on each of 16 layouts. The unchanged control uses
only header agreement. With a clean remainder the same inputs produced:

| 79,360 cases per run | Exact header | Layout only | Withheld | Wrong boundaries |
| --- | ---: | ---: | ---: | ---: |
| Header agreement | 64,168 | 2,305 | 12,887 | 0 |
| Additional first-vector check | 64,168 | 2,821 | 12,371 | 0 |

The 516 additional results match an independent polynomial-remainder model:
146, 108, 167 and 95 at first address positions 1–4 respectively. No extra
multi-recipient layout was selected. Direct symbol tests damage the start or
end of a pair, with counterexamples for an error elsewhere, including the
last parity bit. A checksum-valid alternative, different address start,
zero, empty, outside extent and oversized candidate list cannot authorise
this recovery. These are bounded synthetic comparisons, not a claim that a
checksum detects every corruption.

Two separate synthetic mock-receiver runs each carried 100 standalone alpha
messages. Each had three randomly placed errors in the initial block header
of every frame. An isolated `ea36bc7` build and both developer targets saw
the same inputs. Results per architecture, counting whole exact payloads:

| Input | Previous exact | New exact | Withheld now | Unexpected now |
| --- | ---: | ---: | ---: | ---: |
| Existing stress sequence | 87 | 92 | 8 | 0 |
| Fresh content, masks, noise and offsets | 80 | 89 | 11 | 0 |

The established sequence informed the investigation. The second used new
seeds 291318–291320 without selecting favourable masks. The remaining rows
were **not** decoded; they must not be counted as successes. A separate
0–2 bit control yielded 100/100 exact. These inputs are not an estimate of
missed live transmissions, signal conditions or other protocols.

### Arrivals during review

The old Win32 History and API returned five records on page two of a
202-message review after three new insertions. Going back showed the new
first record rather than the original one. On each developer target a
second connection committed three inserts; native Next and Previous
returned the original second and first pages. The two API pages matched
all 202 expected messages in order, with two on page two. Refresh and the
unmarked API showed 205. The browser case independently checked all 56
original entries, then 58 on Refresh, and refused a substituted marker.

Archive tests include tied timestamps, delayed insertion, empty and purged
reviews, row number reuse, filtered export, and database access by a second
connection between page requests. The paused view is not a backup: alias
edits and deletions remain visible. Native tests check pre-apply validation,
Cancel, persistence and control geometry on synthetic profiles only.

### Whole-message reader

With the same Windows display settings, the preceding Win32 Find window
stopped at 748 px when resized to 510 px. Refresh was 36 px high. The
new layout accepted 510 px and displayed a 47 px Refresh button. Search
keeps a bounded copy of one pane under the existing pane guard. Folding
for case-insensitive matching is deferred until the first non-empty query,
then reused for that snapshot. Result indices select the original text, not
the single-line summary. Search does not hold the pane guard while waiting
for user input. The dialog releases its zoom font on replacement or close.

Separate dark-mode synthetic Win32 and x64 developer runs passed a known-text
check through mock receiver, assembly, log, pane and reader. Each replay
contained 30 FLEX messages over 105 frames, with 25 multi-part chains. The
test deliberately selected damaged pairs with a unique whole-message answer.
All 30 payloads matched in log order and newest-first in the reader. At
510 px width and 250% text size, 30 forward and 29 return observations per
target matched the expected body and the entire displayed value through
MSAA and native UI Automation. The managed UI Automation handle probe
reported a generic pane; the native COM check required a named read-only Edit.
Neither observation is evidence of speech output or an on-air accuracy rate.

### Paired endings

An isolated Win32 copy of `7f2715d` produced four non-empty synthetic log
rows instead of three: the damaged tail and prefix appeared separately.
The two-word path rejected the final position before comparing the complete
message. `receiver-native-paired-ending` now requires three exact rows, two
joins and no incomplete rows. Its timed window starts before the mock sends
data and covers four FLEX fragments (one match and three repairs), reversed
numbered text and a separate POCSAG control. Both developer targets passed.

`flex-paired-endings` enumerates all 4,960 three-bit masks on each of two
32-bit words. A separate model grouped masks by polynomial remainder and
intersected byte and character sum differences using bit sets. Each row
below represents 24,601,600 combinations, not radio transmissions.

| Interior / last word | Unique with K alone | Additional exact with S | Withheld | Wrong |
| --- | ---: | ---: | ---: | ---: |
| `PLE` / `TE` + ETX | 21,951,605 | 2,641,224 | 8,771 | 0 |
| `XT ` / `A` + two ETX | 22,177,839 | 2,421,765 | 1,996 | 0 |
| `XT ` / `A` + two NUL | 22,665,752 | 1,933,852 | 1,996 | 0 |
| `ICE` / `END` | 21,261,920 | 3,322,519 | 17,161 | 0 |
| Total | 88,057,116 | 10,319,360 | 29,924 | 0 |

This is 98,376,476 exact pairs per target under the specified damage model.
It does not test every text, an incorrect signature, missing transmissions
or every error pattern. A separate integration check withholds ties, an
unavailable prefix, uncertain headers, unverified input and additional
two-bit corrections. Only the last word can contain fill. The three-bit
search now indexes the last bit by syndrome after each ordered pair rather
than scanning every possible third bit. Invalid index masks fail closed.

`reception-check` tests start, refresh, finish, replacement, long intervals
and 14 interruption cases. The health observer records a valid sample before
yielding it so an early consumer exit no longer reports a missing response.

### Overlapping control fields

A Win32 developer replay of `ad668a0` produced three log rows as expected,
but the first row was a damaged tail rather than the complete message. Three
flips at bits 2, 9 and 28 of the initial block header left two checksum
matches. One put the first address at word 1 and the vectors at word 2. The
other put the first address at word 3 but the vectors at word 2, inside its
own information field. Rejecting the entire block lost the start needed for
the ending check. The native paired-ending test now reproduces this case.

`ResolveAlphaLayout` counts **all** checksum matches, excludes only nonzero
vector starts inside control words from the agreement test and never chooses
between two remaining layouts. With multiple matches it supplies no header
value. `RecoverAlphaBlock` checks the bounds, addresses, vectors and body
checksums separately. Controls cover candidate order, an empty or oversized
list, no viable candidate, zero, empty and late alternatives, another valid
layout, unverified frame information, additional damage and Group Mode.

| Three-bit masks | Exact header | Layout only | Withheld | Wrong boundaries |
| --- | ---: | ---: | ---: | ---: |
| One recipient, 4,960 masks | 4,008 | 194 | 758 | 0 |
| 16 layouts including that case, 79,360 masks | 64,168 | 2,305 | 12,887 | 0 |

Both targets matched an independent polynomial-remainder enumeration. Relative
to the preceding matrix below this recovers 744 more layouts, without
restoring any more full headers. The first row is a subset of the second.

A separate mock-receiver experiment selected **all 72** newly recoverable
patterns in the first row. Over 112 frames, 36 messages were standalone,
18 lost the start and 18 lost the end without recovery. Four further frames
were negative controls. Before the fix, Win32 delivered 36 incomplete rows
and no exact payloads. With the fix both developer targets delivered all
72 original payloads in order, 36 joins, zero incomplete rows and no output
for any negative control. The replay was selected for this failure mode;
it does not estimate its frequency or diagnose any specific live block.

### Shared FLEX block layouts

The Win32 image at `697d212` returned a damaged tail instead of the expected
complete FLEX message in the updated native signature fixture. The row count
was still three: only the exact-text comparison exposed the error. The same
test failed in both decoder fixtures before the change. The first frame's
three flipped bits left two checksum-valid control words. Both put the
address and vector at exactly the same offsets. Rejecting the whole block
lost the prefix needed to verify the damaged ending in the next frame.

The preceding implementation compared both offsets across **all** passing candidates before
any layout or payload checks. It uses only those offsets when they agree,
retains the unreadable header marker and excludes the frame from number
reuse verification. An independent enumeration grouped three-bit masks by
parity syndrome and compared the boundary fields of every candidate with
a valid four-bit control checksum. Win32 and x64 matched these results:

| Synthetic header sweep | Exact header | Layout only | Withheld | Wrong boundaries |
| --- | ---: | ---: | ---: | ---: |
| Original one-recipient case, 4,960 masks | 4,008 | 122 | 830 | 0 |
| 16 layouts × 4,960 masks | 64,168 | 1,561 | 13,631 | 0 |

The second sweep includes the first; do not sum them. It uses each address
start from 1 through 4 and 1, 2, 8 or 37 short recipients per layout. The
fixture checks damaged starts and tails, rejection on disagreement about
either boundary, corrected frame information, a second unreadable address,
vector or text word, and Group Mode. The native replay validates both joins,
one layout-only recovery, three signature repairs, and the independent
POCSAG control. Silent mock callbacks keep the receiver active while the UI
is inspected; the test closes it normally before checking History.

These are exact fixture counts, not field success rates. A rejected block
can be empty. The counters do not identify the contents of an unreadable
block or show which errors occurred in a particular live transmission.

### Repeated joins after filtering

An isolated replay against the previous Win32 binary (`8703532`) completed
three FLEX chains and one reversed numbered set but showed only two joins.
The shared text/type cache suppressed a later filtered copy because Monitor
already had it. The same replay on the revised route requires three display
joins, four accepted display events including the POCSAG control, no partials,
one repeat filling a missing pane and one fully suppressed repeat. This is a
display correction, not another recovered radio transmission.

`receiver-native-filtered-repeat` verifies the first eligible recipient in
each pane, three monitor log entries and three metadata-only History events
in a disposable profile. The SQLite check opens the fixture read-only and
checks aggregate counts, including zero retained message characters. The
unit test compares 46,656 six-arrival sequences with an independent pane mask
and separately covers incomplete copies, expiry, reset and bounded eviction.
The replay does not identify the cause of any specific live omission.

### Damaged final words

`0b4b630` excluded the final text word from the whole-message check. A
four-bit error can look like a two-bit BCH correction and still pass K.
The x64 baseline returned 450 wrong words as complete in the controlled
sweep. Checking the full three-character word with the same padding rules as
the undamaged text now withholds those conflicts rather than overwriting a
word that passes K.

`flex-fragment-integrity` covers every three-bit and four-bit mask on the
last word of each of four fixed synthetic messages. Each case compares the
result against the original 21 bits, including padding. The first two
messages have the same last word but different contexts. These are not
independent samples of live traffic.

| Ending | Masks | Baseline exact | Exact with S | Withheld | Wrong with S |
| --- | ---: | ---: | ---: | ---: | ---: |
| Expected final fragment, ETX | 40,920 | 22,298 | 40,800 | 120 | 0 |
| Numbered second part, ETX | 40,920 | 22,298 | 40,800 | 120 | 0 |
| Numbered first part, no fill | 40,920 | 19,945 | 40,605 | 315 | 0 |
| Expected final fragment, NUL fill | 40,920 | 23,461 | 40,830 | 90 | 0 |
| Total | 163,680 | 88,002 | 163,035 | 645 | 0 |

The 645 withheld words include all 450 competing K matches. The test also
checks 496 two-bit patterns per case with an already correct BCH result,
padding bounds, missing prefix, uncertain header and unverified frame.
A direct-symbol collision must not complete a join. The ten modulated IQ
pairs exercise noise, frequency offsets, inversion and input chunk boundaries.
`receiver-native-signature-recovery` requires the exact two joined rows and
control, one ending repair and no incomplete rows in its positive fixture.
No new endpoint, receiver setting or retained traffic is required. These
tests cannot count missed transmissions, prove unrelated payloads correct
or measure the on-air success rate.

### Reused FLEX numbers and missing numbered starts

Before the change, `flex-adjacent-frame-continuation` lost the second of two
distinct synthetic messages with the same address, number and type. The
decoder passed both fragment checks but the replay cache treated the key as
proof of duplication. The [recheck](FLEX_FRAGMENTS.md#when-the-same-number-is-used-again)
does not relax the normal four-minute retention period or use other recipients.

Both architectures tested eight prefix variants, 32 intended endings and 32
received endings for each start. Of 8,192 combinations, 217 changed both
halves and supplied the exact expected ending. All 217 produced the exact
second message. The other 7,975 stayed suppressed: either the ending did not
match or one half was reused. No incorrect combination was delivered in this
matrix. The separate controls cover rollover, both old and new replays,
unchecked frame information, delay, intervening starts and two-bit damage.

`receiver-native-reused-number` drives the native receiver with seven generated
frames and a POCSAG control. A numbered second part arrives before the first,
which itself needs two FLEX frames under the earlier message number. Finally,
the old pair repeats. Both targets delivered two exact joins and the control
once each, seven matching fragment checks, two rejected replays, one verified
reuse and no pending or incomplete rows. The seven-frame mock callback took
about 29 seconds on one machine; the longer fixture has a 45-second test
deadline, separate from the receiver's four-second recheck limit. These are
synthetic outcomes, not a percentage of transmissions received.

### Receiver timing and log destinations

The live snapshot used to read the clock before reading two worker timestamps.
Replaying the arithmetic with a worker event 16 ms later reported an age of
4,294,967,280 ms. That was enough to look idle even when the row was new.
This reproduces the arithmetic, not a measured on-air loss. Timestamps are
now atomic 64-bit uptime values; the snapshot samples the clock last. The
existing age fields clamp at the 32-bit maximum. Both `rtl-tcp-core` targets
check missing and newer observations, the exact quiet threshold, USB cadence
across the 32-bit boundary and a long stall across a complete wrap.

A synthetic separate-log path required 30 bytes including its terminator. The
old dialog reused the 16-byte shared date buffer. Dialogs and the output path
now share a checked resolver. A bare name uses the configured log folder;
a relative subdirectory uses the application folder. An absolute or UNC
path is not prefixed. `legacy-message-safety` checks those cases, a 259-byte
path, overflow, empty names and missing buffers on both architectures. Failed
resolution cannot leave a partial path open for output. The validation probe
can only remove the new file it created, not a replacement at the same path.
No synthetic test establishes access to an operator's chosen directory.

`dashboard-window` reproduced a second failure: the monitor editor reset
the saved filename to empty at the end of initialisation. It now restores the
name and validates only an enabled, fixed log. In both themes the test rejects
a 257-character entry, accepts a valid one, reopens it, disables logging and
checks that the existing file is unchanged. Filter log settings are committed
under the decoder lock only after validation. Date formatting no longer
writes shared storage or runs on every message when a fixed log is open.

### Windows static checks

The 13 December MSVC v143 `/analyze` pass used fresh x64 and Win32 build
directories with tests and both optional device smoke targets. The builds
overlapped fixes and are not immutable release builds. Reanalysis of the
changed compilation units produced no diagnostics after initialising the date
buffers, removing shadowed names, changing the SMTP health clock, reducing
fixture stack use, carrying the declared allocation contracts into the test
allocator and checking the embedded update resource before each operation.
The first full builds also reported C28159 on the existing `GetVersionEx`
call in `utils/Ostype.cpp`. This deprecation advisory remains. The legacy
classification affects serial slicer configuration. Replacing it needs a
separate compatibility test, not a suppressed warning. This analysis is
not a substitute for the clean release builds, CodeQL or hardware testing.

### Receiver and updater follow-up

The 410-blob staged index includes 134 C++ translation units and 101 headers.
Verified object IDs, both generated project sets, all 24 PowerShell parses,
JSON, Python and manifest parses, 230 archive member paths and CRCs, local
Markdown links and text key patterns. This automated inventory is not a
manual line-by-line certification. The new outbound paths are the pinned
GitHub repository REST API, the numeric artifact relay and the restricted
HTTPS Actions blob path. There is no additional incoming endpoint. `github-updates`
checks scheduling, actor and repository substitution, workflow changes,
downgrade and redirect rejection, digest and archive failures, operator data
preservation, rollback and restart failure. A successful HTTP response is not
permission to install. [Update trust and limitations](INSTALLATION.md#daily-github-checks).

The separate-burst test and both word-87 tests failed on the prior code.
The corrected direct-symbol stress matrix delivered exactly 1,024/1,024
synthetic message pairs and accepted 0/1,024 deliberately invalid headers
on each architecture. Positions of three to six sync errors, polarity, cycle,
frame and inter-frame spacing vary; the text is known, not real traffic.
The native modulated-IQ test separately verifies the original and inverted
acquisition path through a mock device, decoder, event log and pane search.
These measurements do not establish an on-air character error rate.

### Fragment integrity follow-up

The synthetic damaged-text case failed on `9d2afe4` despite the chain joining.
The additional header `utils/flex_fragment_integrity.h` compares a bounded
set of three-bit corrections against the complete vector checksum. It adds
no dependency, output or persisted content. `flex-fragment-integrity` covers
all three-bit combinations for two specified synthetic words. The header
has 4,900 unique exact repairs and 60 ties; the text word has 4,821 exact
repairs and 139 ties. All 199 ties must produce incomplete delivery with
no active join. These are fixed test vectors, not a network error model.

### Paired word and block recovery

The old single-word path failed the first paired-damage trial. The new
candidate lists are fixed size. Extended BCH codewords have distance at least
six, so two distinct three-bit corrections cannot share a bit. At most ten
disjoint triples fit in a 32-bit word. The two-word check therefore compares
at most 100 pairs and returns neither replacement on a tie. In 4,096 seeded
cases on the x64 development build, 3,694 were exact and 402 were ambiguous.
The original block-header sweep produced 4,008 exact recoveries and 952
withheld results before layout-only recovery. Neither sweep produced a wrong repair. These
tests deliberately inject three errors per affected word; they do not bound
the chance of a checksum collision on arbitrary interference.

Block-header recovery is independent of body repair. Tests reject a corrected
frame information word, an unreadable address or vector, a bad extent, a
wrong body checksum, a body requiring another repair and Group Mode. No new
dependency, destination, record field or incoming endpoint was introduced.
The diagnostic reader and idle-IQ regression request 2 KiB to accommodate
growing counters. The publisher retains the 1 KiB fallback for older readers
when the complete response fits.

Both earlier incremental MSVC `/analyze` builds reported 15 C6244, five C6246
and 11 C28159 diagnostics each. The 13 December receiver, logging, printing
and backup changes cleared those shadowing and clock advisories on the
recompiled units. That is not a full-project warning count.

### Adjacent frame information and clipped bodies

On `5949220`, a weak sync and a single correctable bit in the following
frame information lost an otherwise exact continuation. The verifier now
previews the existing BCH correction table without mutating the input or
polarity. The normal decoder counts the actual corrections. On both targets,
1,056/1,056 synthetic rollover cases delivered one exact message and 14/14
invalid controls were withheld. The independent 1,024-pair and 1,024-negative
matrix also passed. These are deterministic fixtures, not a reception rate.

The decoder also previously accepted a clipped vector as a complete message.
Short and long addresses now have tests for a standalone and a continued
message ending past word 87. The readable prefix is incomplete; a pointer
into the control area emits no text. The native IQ replay requires exactly
one adjacent correction as well as both existing text repairs and a separate
block recovery. These changes add no new persistent data or network path.

### Four-bit errors and message pointers

Against `1b7cdc4`, corrupting one vector lost both synthetic start/end pairs.
Four flipped bits in a body word could also look like a correctable pair of
errors. Both test joins returned changed text despite failing the K checksum.
On the new path both vector joins are exact and both unsupported corrections
stay incomplete. The old numbered-text parser also split a keyword followed
by a bracketed count. The regression requires the exact text, including a minus
sign, and records why a partial was released.

`flex-fragment-integrity` uses production BCH and delivery checks. For two
fixed alpha vectors, the exhaustive three-bit sweeps return 4,062 and 3,985
correct pointers respectively, withholding the other 1,873 of 9,920 cases.
For a specified interior text word in each of two messages the four-bit
sweeps cover every choice of four distinct bit positions, including parity:

| Synthetic context | Patterns | K-only exact repairs | K collisions | Exact with S available | Withheld with S |
| --- | ---: | ---: | ---: | ---: | ---: |
| Standalone | 35,960 | 15,826 | 150 | 35,750 | 210 |
| Expected final fragment | 35,960 | 16,951 | 105 | 35,725 | 235 |

All 255 K collisions in these cases were detected with the additional S
evidence and **withheld**, not silently rewritten. No incorrect repair was
accepted in these two S-enabled sweeps. The counts are for candidate word
decisions, not independent radio transmissions. Missing signatures, other
payloads, higher error weights, damaged identifiers, multiple simultaneous
errors and entirely missed frames are outside that result. K and S are short
checksums, not independent ground truth. No new libraries or endpoints.

### Three-bit ties and whole-message evidence

With only K available to resolve three-bit body errors, `f239e41` withheld
140, 160 and 219 of the 4,960 patterns respectively in three specified
words. These are the expected final fragment and two separately numbered
messages in the synthetic IQ fixture. The regression failed before the
change: the available S check resolved none of these 519 ties.

On Win32 and x64, each sweep now returns 4,960 exact words with no incorrect
repairs, **14,880 of 14,880** across the three fixed words. A different
synthetic word has two plausible solutions sharing K and S. That deliberate
collision remains incomplete. Unverified frames and a missing or invalid
prefix cannot resolve the original ties. `receiver-native-signature-recovery`
also exercises one of the ties through modulated IQ, reversed numbered parts
and the real application. These tests do not measure on-air reliability,
missed messages or signatures generated under other conventions.

### Two damaged text words

On `ae75a0d` the fragment checksum alone left 1,836 pairs ambiguous despite
available whole-message evidence. The focused test failed before the change.
On both architectures the test now uses all 4,960 three-bit masks on the first
word, rotating each mask left by 11 bits for the second. This is a paired
sample, **not** the Cartesian product of all possible errors.

| Synthetic case | K alone exact | Exact with S | Withheld | Incorrect replacements |
| --- | ---: | ---: | ---: | ---: |
| Expected final fragment | 4,342 | 4,947 | 13 | 0 |
| Numbered part 2 | 4,343 | 4,957 | 3 | 0 |
| Numbered part 1 | 4,359 | 4,957 | 3 | 0 |

In these cases 14,861 of 14,880 pairs were exact, 1,817 more than before.
The separate collision sharing both checks remains incomplete. Controls
cover missing prefix evidence, invalid offsets, unverified frames and an extra
two-bit correction. Both native targets replay the two damaged words through
modulated IQ and require the original numbered message exactly once. One
repaired pair counts as one fragment. A K match withheld on conflict does
not count as a pass. These measurements do not cover absent transmissions,
arbitrary error distributions or on-air character accuracy.

The additional matcher test precomputes all 4,960 candidate lists per word
and tests their full Cartesian product. The synthetic originals are known.
An independent count grouped the masks by BCH syndrome (992 sets of five),
then matched their changes in octet sum and printable character sum. The
native x64 and Win32 `MatchTriples` results agreed with those counts:

| Word pair | K alone exact | Exact after S tie-break | Withheld | Wrong |
| --- | ---: | ---: | ---: | ---: |
| Expected final fragment | 21,511,207 | 24,582,429 | 19,171 | 0 |
| Numbered part 2 | 21,649,995 | 24,564,715 | 36,885 | 0 |
| Numbered part 1 | 21,457,190 | 24,555,722 | 45,878 | 0 |
| Total per architecture | 64,618,392 | 73,702,866 | 101,934 | 0 |

That is 9,084,474 additional exact pairs out of 73,804,800 combinations,
for these positions, payloads and error weights only. The smaller rotated
sample above also exercises `InspectAlpha`, including its trust and timing
requirements. The two tests overlap and are not independent transmissions.

### File-transfer snapshots and transport

On `f239e41` a synthetic read-only file and rejected destination left a
temporary copy and disclosed its name in `FileTransfer.log`. The native
regression failed both assertions. The new shared transfer core owns the
snapshot and curl handles for a single iteration and reports a position in
the submitted list. Credential buffers are cleared on release, including
worker startup failure. Windows deletes the temporary file on handle close.

Both targets passed `file-transfer-snapshot`, including zero bytes, both
sides of the 64 KiB boundary, multiple chunks, appends after copying,
exclusive access, cancellation before copying, missing source and the original
failure. The same test checks a deadline crossing 32-bit rollover, a busy
worker, stale completion after settings change and interval limits. After
moving the bounded copy buffer off the stack and updating the clock and
variable names, incremental MSVC analysis reported no warnings in the
recompiled units. This is not a whole-tree warning count.
The optional [protocol fixture](FTP_UPLOAD.md#isolated-verification)
also passed these eighteen cases per target, including six added active-mode cases:

| Local service | Exact success | Rejections |
| --- | --- | --- |
| Passive FTP | 131,329 bytes | Server refuses the upload |
| Passive explicit FTPS | Same bytes over TLS | Unknown CA, revoked certificate, wrong host |
| Passive implicit FTPS | Same bytes over TLS | Unknown CA, revoked certificate, wrong host |
| Active FTP, explicit and implicit FTPS | Same bytes in each mode, TLS on both FTPS channels | Server refuses the upload in each mode |
| SFTP | Same bytes with the expected SHA-256 key | Wrong host key before password authentication |

Each case checks for a leftover snapshot and for identifying text in the log.
These tests do not contact an operator service. No production listener,
trust-store update or new output default was added.

### Defensive review by OWASP Top 10:2025 category

The [OWASP categories](https://owasp.org/Top10/2025/) organise the review;
they are not a claim of certification or a test of external services.

| Category | Control, regression or remaining boundary |
| --- | --- |
| A01 Broken access control | `local-dashboard-core`: loopback bind, Host, fixed GET paths, no write operations. Other local processes are not excluded; leave disabled on shared systems. |
| A02 Security misconfiguration | `release-defaults`, `ini-preservation`: fresh profile only, no capture on invalid tuning, optional outputs off and masking on. Preserve explicit existing choices. |
| A03 Software supply chain failures | [Vendor review](DEPENDENCY_SECURITY.md), pinned source digests, target-matched binaries, immutable archive and installer manifests. Recheck the exact build and signing separately. |
| A04 Cryptographic failures | `configuration-backup-core`: authenticated backup and tamper checks. Retain TLS and SFTP verification. Plain FTP and legacy operator SMTP password storage remain exceptions, not secure defaults. |
| A05 Injection | `message-archive`, `sqlite-output`, `data-output-core`, `smtp-message-core`: prepared values, restricted identifiers, formula-safe export and bounded header handling. Browser renders messages as text. |
| A06 Insecure design | Bound decoder work, wait times, retention, snapshots and replay caches. `message-pane-reflow` stresses 20,000 arrivals. `bounded-audio-decode-worker` checks shutdown and backpressure. |
| A07 Authentication failures | Output credential isolation and no echo of authentication data. The dashboard has no authentication; never forward its port. Do not infer remote account security from local tests. |
| A08 Software or data integrity failures | `release_provenance_smoke.ps1`, `gateway-outbox`, `message-archive`: reject mutated inputs, concurrent sequence collisions and unrelated databases. Never repair an unrecognised file in place. |
| A09 Security logging and alerting failures | `output-health-core`, `signal-diagnostics-core`, `receiver-native-split-messages`: content-free health and assembly counters. Operator-enabled message logs and exports remain sensitive. |
| A10 Mishandling of exceptional conditions | `receiver-restart-and-crash-decoding`, `receiver-startup-recovery`, `smtp-message-core`, both reassemblers: device loss, bounded malformed replies, expiry, replay, conflict and capacity paths. |

### Earlier dashboard candidate

The candidate index contained 391 tracked files. Git object verification
covered all 391; this checks integrity, not the behaviour of each file.
All 126 tracked C++ translation unit filenames appeared in the CMake inputs.
The C++ and header files, Windows resources, PowerShell, JavaScript, Python
and CMake sources comprised 92,957 lines. The 24 PowerShell files, two Python
scripts, dashboard JavaScript, browser test, application manifest and JSON
parsed successfully. The relative Markdown links in the changed documentation
resolved in the index. The release audit checked tracked-file hygiene, release
identity, dependency notices, SQL safeguards and legacy compatibility rules.

Manual review concentrated on archive queries and exports, dashboard request
limits and privacy, native setup and history flows, dependency pins and
release inputs. The risk checks paired each change with a synthetic fixture:

| Boundary | Expected result | Check |
| --- | --- | --- |
| Local listener | Accept 8,192 header bytes, refuse 8,193, enforce local Host and fixed routes, finish concurrent requests | `local-dashboard-core` |
| Archive | Stable page order, matching CSV names, legacy labels, generic fallback, correct counts after paging | `message-archive` |
| Settings | Advertise only the bound port, validate title and About, return from nested history in both themes | `message-archive-manager`, `dashboard-window` |
| Browser | No stale results after cancellation, pause and privacy stop polling, retention recovery, keyboard access and narrow layouts | `tests/dashboard_browser.cjs` |
| Output integrity | Reject mutated or unexpected synthetic release inputs; refuse dirty packaging | `tests/release_provenance_smoke.ps1`, `scripts/package-release.ps1` |

This was not a manual review of every line, a penetration test, an exhaustive
OWASP assessment or accessibility certification. See [handover](../HANDOVER.md)
for build provenance, observed results and outstanding acceptance gates.

## File inventory — 11 August 2026

This audit defines the files intentionally maintained for PDW v5 2026 Release and later.
PDW is one native C++ source tree with two CMake build targets: x64 and Win32.
CMake is the only maintained project definition.

## Visual Basic and Visual Studio finding

The repository contains no Visual Basic projects or source files. No `.vb`,
`.vbp`, `.bas`, `.frm`, or `.cls` file is tracked. The older files that looked
similar were Visual C++ 6 and Visual Studio 2017 project metadata.

Those project files were removed because they were not used by CMake, GitHub
Actions, tests, or release packaging, and they no longer described the current
x64/Win32 source, pinned dependencies, test targets, or executable name.

## Removed files

### Obsolete Visual C++ and Visual Studio definitions

- `PDW.dsp`, `PDW.dsw`, and `PDW.mak` - Visual C++ 6 project/workspace/NMAKE
  output.
- `PDW.dep`, `PDW.opt`, and `PDW.plg` - generated VC6 dependency, user-state,
  and build-log files.
- `pdw_vs2017.sln`, `pdw_vs2017.vcxproj`,
  `pdw_vs2017.vcxproj.filters`, and `pdw_vs2017.vcxproj.user` - superseded
  Visual Studio 2017 project state.
- `Rsrc.aps` and `Rsrc.clw` - generated resource-editor/ClassWizard caches.

### Redundant historical and unused files

- `pdw3.1-full.zip` - a duplicate historical runtime archive. Git history and
  upstream releases preserve it; current packaging never consumed it.
- `Headers/html.h` - declarations for a removed 2003 HTML logger with no
  implementation or active include. Current publishing uses tested
  `utils/publishing_core.*` code.
- `utils/globals.h` - an unreferenced legacy serial/debug header.
- `utils/OSTYPE.C` - an unused older duplicate of the maintained
  `utils/Ostype.cpp` implementation.
- `GFX/close.bmp` and `GFX/pdwlogo3.bmp` - unreferenced bitmap assets not
  embedded by `Rsrc.rc`.
- `resrc1.h` - VC6 resource-editor defaults, now maintained at the end of
  `Headers/Resource.h`.
- `COMPRT.VXD`, `Comprt2.vxd`, and `xp_driver.zip` - obsolete, untracked
  Windows 9x/XP-era slicer-driver artifacts that an older packaging script copied
  opportunistically from outside the repository. They are no longer release
  inputs. PDW's maintained Win32 COM/RS232 and serial-slicer code remains, and
  Setup preserves pre-existing operator files.

## Intentionally retained files

- `pdw-manual.pdf` is copied beside developer builds and into portable
  packages for F1 help.
- `Receivers/RTL-SDR/rtlsdr.dll` is the documented x86 receiver used by the
  Win32 package. The x64 package explicitly removes it.
- `Receivers/RTL-SDR/rtl-sdr-blog-V1.4.0-source.zip` and its GPL notice retain
  the corresponding receiver source and redistribution evidence.
- `Receivers/Driver Tools/zadig-2.9.exe`, the libwdi source ZIP, and GPL notice
  are the documented optional driver-installation set.
- `packaging/PDW.INI` contains only `[PDW]`. It is not operator data.
  Filter persistence is owned by the Capcode Directory in `pdw-history.sqlite3`;
  fresh packages intentionally do not ship `filters.ini`.
- No alternate tuned profile is packaged. The installer checks a fresh
  profile separately from upgrade preservation of existing settings.
- `docs/SDRSHARP_VBCABLE_PROFILE.md` documents the external/operator-installed
  signal path, stable-identity fail-closed boundary, endpoint-specific WASAPI
  capture, and lawful-use acceptance.
- `packaging/Wavfiles` and `packaging/Legacy` contain reviewed, non-private
  installer/package inputs required for reproducible clean-clone staging.
- `installer/PDW.iss` is the maintained guided Windows Setup definition; Inno
  Setup project output is generated and is not tracked.
- Every retained C/C++ translation unit is referenced by a CMake application,
  test, or hardware-smoke target. Every retained GFX bitmap/icon is embedded by
  `Rsrc.rc` and listed in `GFX/CMakeLists.txt`.

## Architecture boundary

| File group | Win32 | x64 | Reason |
| --- | --- | --- | --- |
| Application source, resources, tests, docs | Included | Included | Shared behavior and UI |
| Pinned OpenSSL/curl/libssh2 dependencies | x86 build | x64 build | Native code must match the process |
| Bundled `rtlsdr.dll` | Included | Excluded | Distributed DLL is x86 |
| Obsolete external Windows 9x/XP-era slicer-driver artifacts | Excluded | Excluded | Untracked ambient files are not deterministic release inputs; maintained serial code remains |
| RTL-TCP support | Included | Included | TCP boundary is architecture-neutral |

## Required validation after file cleanup

1. Configure clean CMake projects for Win32 and x64.
2. Build the application and every configured Release target for both.
3. Pass all CTest tests for both architectures.
4. Verify PE machine type, file/product version, and embedded manifest.
5. Run native startup and Settings visual smoke for both architectures.
6. Generate and independently audit both portable packages.
7. Build the guided installer, run isolated x64 and Win32
   install/co-location/upgrade/uninstall smoke, scan it, and verify its signature
   before public release.
8. Confirm the Git tree and every attached worktree are clean before
   publication.

## Predecessor validation evidence

The results below belong to the merged v5.4 baseline and earlier releases.
They remain useful regression evidence but do not prove the v5.5.2 candidate:

- Fresh Visual Studio 2026 Build Tools 18.8.2, MSVC 19.51.36252/v145, and
  CMake Release builds completed from new build directories for Win32 and x64.
- Win32 and x64 each pass 29 of 29 CTest tests.
- Optional WinMM and WASAPI hardware-smoke targets compile for both
  architectures.
- PE machine values are Win32 `0x014C` and x64 `0x8664`; both executables
  report file version `5.4.0.0` and product version `5.4.0 2026 Release`.
- Both native executables passed a five-second hidden startup smoke on
  11 August 2026; receiver-specific live-hardware acceptance remains open.
- Both embedded manifests report `5.4.0.0`, architecture-neutral assembly
  metadata, and Per-Monitor V2 DPI awareness.
- Native UI review remains predecessor-v5 evidence. The v5.4 resources and
  executable metadata use the shared **PDW v5.4 2026 Release** identity, while
  current Light/Dark, compact-size, new-dialog, About, and Settings visual
  confirmation remains open.
- The preceding v4.6.0 repository-audit packages contain 318 Win32 and 310 x64
  manifest entries. Independent verification found zero missing,
  changed, unlisted, private-runtime, non-empty-secret, or obsolete-source
  files. The packaged audit document matches the committed Git blob.
- The v4.6.1 candidate packages contain 327 Win32 and 319 x64 manifest entries;
  the additional maintained policy and audit files account for the increase.
  Independent validation again found zero hash mismatch, missing, unlisted,
  private-runtime, non-empty-secret, or obsolete-source files.
- Win32 retains the intentional x86 RTL-SDR DLL and four mirrored legacy VxD
  copies; x64 contains neither.
- The v5.4 guided installer passes isolated x64 and Win32 installation,
  co-located settings, upgrade-preservation, exact renamed-v5/v5.1/v5.2/v5.3 executable
  cleanup, and uninstall-preservation smoke. Microsoft Defender reports no
  threat in the unsigned local candidate.
- `scripts/audit-release.ps1` derives and enforces the current identity, both CI architectures,
  portable-package generation, installer build/smoke coverage, recursive
  fresh-`filters.ini` exclusion, architecture-marker and receiver-backup
  coverage, Visual Basic review, obsolete/ambient-file exclusion,
  dependency-notice alignment, and prepared-statement SQL safeguards.
- Operator-selected message archives fail closed unless current Windows SQLite
  connection defenses and a first-on-open bounded quick integrity check pass.
- Trusted Authenticode signing remains mandatory before the installer is
  promoted as the public stable release.

## PDW v5.5.2 validation state

The v5.5.2 source identity is **PDW v5.5.2 2026 Release**, product version
`5.5.2 2026 Release`, file/manifest version `5.5.2.0`, and maintained branch
`master`. The v5.5.2 release retains the Public Beta 2 Adelaide FLEX and Capcode
Directory behavior while hard-discarding rejected messages, removing the
synthetic joined-message banner, and repainting retained panes after idle
return, display or DPI changes, and power resume. Capcode CSV import upserts by
address and collapses duplicates. The optional Local Gateway Outbox is a
disabled-by-default, one-way SQLite WAL handoff with no cloud/network client
and an independently failing bounded writer.
The maintained v5.5.2 release build uses Visual Studio 2026/MSVC v145 on the
explicit `windows-2025-vs2026` runner for both x64 and Win32. Dependency locks
bind the exact compiler, CMake generator/version, toolset and resolver recipe;
Visual Studio 2022 remains a local rollback path only.
Release builds copy only the explicit architecture-matched Microsoft VC145
runtime allowlist beside PDW; package and installer staging PE/version-validate
that set, reject the UCRT and installers, and bind each output to the exact
clean source commit recorded in `PDW_BUILD_COMMIT.txt` at link time. Tracked
release inputs come from one immutable archive of that commit, mutable build
files are hash-checked across copying, and each architecture's exact staged file
set is bound by `PDW_INSTALLER_INPUT_SHA256SUMS.txt` through Setup compilation.
SDR# and VB-CABLE are external/operator-installed and are not repository or
package dependencies. The profile does not create, import, replace, or modify
Capcode Directory entries or `filters.ini`.

The exact-head v5.5.2 automated release gate requires clean Win32 and x64 builds,
the complete tests per architecture, optional device-smoke compilation,
stable-identity/endpoint-specific-WASAPI and explicit-apply regression tests,
independent portable/source-tamper audits, guided
installer/profile/upgrade/uninstall smoke, Defender, CI/CodeQL and clean-tree
review. Normal GitHub release publication requires trusted Authenticode
signing, post-sign validation and the required acceptance evidence.
