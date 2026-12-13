# FLEX fragment assembly and delivered pages

PDW can hold related FLEX alpha or secure parts and route a single joined
message instead of displaying a start, a continuation and a third combined
copy. The optional FLEX header setting starts off. Explicitly numbered text is
handled separately, including when the header setting is off.

In **Settings > Display > View and columns**, turn off FLEX Group Mode and select
**Join FLEX alpha/secure parts (show incomplete text on timeout)**. This
changes *when* filters, logging and any enabled outputs receive held text.

## Joining messages after delivery

With that setting off and Group Mode off, short-address FLEX alpha fragments
can be delivered immediately and corrected in scrollback. PDW needs a matching
recipient, message number and type, clean fragment checks, a nonzero start
signature, all positions and a matching whole-message sum. It tracks up to 64
active chains for four minutes of inactivity and accepts 2–32 pieces without
truncation. Exact repeated pieces of an active chain share a display identity;
an ambiguous repeat or a different signature does not authorise removal.

Numbered text accepts markers such as `[1 of 3 parts]`, `Part 2 of 3 parts:`
and `(3 of 3 pages)`. A verified radio chain can supply one page of a longer
set in either arrival order. A complete set removes the recognised markers
and preserves the body. A timed-out numbered part can be retired if a freshly
completed set independently reproduces the same recipient, protocol family,
type, part number, total and text within the bounded retention window. PDW
does not paste stale text into a new set just because the numbers fit.

A correction requires all constituent deliveries still in the same pane and
a permitted final filter match. No notification, log, History record or filter
hit is repeated for the correction. Incomplete session counts remain intact.
To hide PDW's own labels in the panes, uncheck **View > Show incomplete message
warnings** (`HideIncompleteWarnings=1`). The default is checked. Refresh a
previously opened reader snapshot to see changes. This is not a text search
and replace: a received word such as “missing” remains part of the message.

## What happens to a message

Unnumbered standalone text follows the normal path immediately. A buffered
chain is not shown or routed until complete, expired, displaced by conflicting
input or flushed on a normal reset or shutdown. A completed chain can itself
be a numbered text part. A known partial bypasses the second hold so it cannot
be mistaken for a complete numbered part. A contiguous prefix without its
final fragment is still incomplete. Unknown addresses cannot form a shared key.

```mermaid
flowchart TD
    Input[Decoded observation] --> Header{Eligible FLEX chain?}
    Header -->|No| Text{Explicit text marker?}
    Header -->|Yes| Buffer[Bounded FLEX buffer]
    Buffer -->|Undisputed completion| Text
    Buffer -->|Disputed final zero| Cycle[Wait up to 12 seconds for a late cycle]
    Cycle -->|All five pieces verified| Text
    Cycle -->|Timeout, reset or conflict| Incomplete
    Buffer -->|Gap on flush| Incomplete[Incomplete text]
    Text -->|Yes| Parts[Numbered parts by recipient and protocol]
    Text -->|No| Normal[Ordinary or joined text]
    Parts -->|Complete| Normal
    Parts -->|Missing on flush| Incomplete
    Incomplete --> Route[Existing filters and duplicate rules]
    Normal --> Route
    Route -->|First delivery or ordinary copy| Output[Eligible panes and enabled outputs]
    Output -->|Delivered checked pieces| Check{All parts verified and retained in this pane?}
    Check -->|Yes| Replace[Replace only these rows without routing again]
    Check -->|No| Keep[Leave the original text and warning state intact]
    Route -->|Same joined text and type| Repeat[Display only where a complete copy is missing]
```

Fragments are paired by capcode, the protocol's six-bit message number, and
message type. Reordered fragments are buffered until the sequence is complete;
duplicates are ignored. In-sequence fragment numbers may wrap through `0`,
`1`, and `2` more than once, including when a later cycle repeats the same
payload. An identical future-cycle fragment received before its position is
ambiguous with a retransmission, so it is handled fail-closed and must be seen
again in sequence. Conflicting or incomplete chains never produce a guessed
message. After a chain completes, its capcode/message-number/message-type
identity is quarantined for the retention window. A trailing fragment, a
change in rendering colors or a changed payload alone cannot reopen it. The
identity becomes freely reusable after the window expires.

## When zero repeats after a gap

A start followed by a final `0` can be a complete pair. It can also be the
outside pieces of `start, 0, 1, 2, final 0`. The old decoder could join just
the outside pieces and suppress later retransmissions as duplicates. A
fragment checksum alone cannot tell these situations apart.

PDW checks this specific case for verified short-address FLEX-1600 alpha
messages. Both pieces need matching fragment checks and an intact layout.
The start must carry a nonzero whole-message checksum. A pair that passes
that check still completes immediately. The extra hold requires **both** a
frame-number discontinuity and a failed short-pair sum. The first final zero
must be four to six frame positions after the start, within 12 seconds, with
no earlier accepted continuation. This limits the search to one possible
turn of the three repeating positions. Other pairs retain their usual path.

The ending stays separate for at most 12 seconds from its first arrival.
Repeated copies do not extend that deadline. PDW needs one checked continuation
in each position, for the same recipient, type and message number. The five
frame positions must be distinct. Late pieces must arrive within the next
four positions without another discontinuity. Only a complete, untruncated
message passing the whole-message check can be joined. A disputed prefix
cannot help repair another word or supply a missing header. A timeout,
conflict or reset releases the held pieces as incomplete. No text is invented.

The sums can collide. This rule does not diagnose why a frame was absent,
recover a never-repeated transmission or cover every possible reorder. See
the [synthetic comparison](REPOSITORY_AUDIT.md#late-fragment-cycle).

## When the same number is used again

The six-bit number is not globally unique. A second message can use the same
number while PDW still remembers the first. The old replay check discarded
both pieces. When that message contained `Part 1 of 2`, a correctly received
`Part 2 of 2` could expire on its own. This is a reproduced failure mode, not
evidence that every missing part was transmitted.

PDW rechecks a new pair only in **two consecutive FLEX-1600 frames**.
Both the earlier and the new message must each be a verified alpha start and
final F0 for the same short address, message number and type. Each pair needs:

- valid uncorrected frame information, no restored layout and at most four
  seconds between observations;
- two matched fragment checks (K), no two-bit correction in the relevant
  control or message words, printable text and a nonzero signature (S) that
  matches the complete text;
- different start and end checks from previous pairs for this identity, a
  different S and different character sums for **each** half. A replay of the
  old ending cannot verify against the new start.

The **earlier** pair can be consecutive or have one intervening frame. For
the latter PDW must have received all three frame numbers in order, including
rollover, with verified frame information and valid two-level block headers
throughout. A missing, repeated or restored middle frame cannot qualify.
The frame in between contributes no message text or identity. This retains
the earlier pair's checks for rejecting replays. It does not allow a gap in
the new pair or extend the deadline. See the [interleaved test](REPOSITORY_AUDIT.md#interleaved-history).

Up to 128 candidate starts can wait separately from normal assembly. Each
keeps the set of prohibited ending checks from the time the start arrived.
The earlier pair still expires after 240 seconds. If expiry falls between
the new halves, the new pair can finish its own four-second check without
accepting an old ending. An identical start in the same verified frame does
not cancel or restart that clock. See the [timing tests](REPOSITORY_AUDIT.md#number-reuse-at-expiry).

A competing start, wrong ending, reset, expired candidate or checksum conflict
leaves the replay suppressed. PDW never uses this buffer to repair a damaged
word or to emit a speculative partial. A verified pair follows the ordinary
numbered-text, filtering and display path. Checksums can collide; they are
not cryptographic signatures. Other message types retain the existing rule.

## Recovering a damaged frame header

The fast path needs a unique enabled sync with at most two bit errors. For
two-level FLEX-1600 only, three to six errors in the 64-bit sync start a
48-symbol verification window. The frame information must pass BCH, parity,
the four-bit checksum and the cycle range check. Either polarity
is supported. A failed check does not switch polarity or start a frame.

- **Adjacent:** after a checked block, a candidate **3,000 ± 2 symbols** later
  must identify the exact next cycle and frame, including rollover. Normally
  the frame information must be error-free. At **exactly 3,000 symbols**,
  PDW can also accept one or two correctable bits if the previous frame
  information was clean, all 16 remaining sync bits match and the combined
  damage across sync and frame information is at most six bits. The decoder
  still processes the original bits and counts the corrections. A corrected
  frame cannot authorise another such correction or block-header recovery.
- **Separate burst:** without that prediction, PDW also checks the remaining
  16 sync bits. At most two can differ, and the total across all 80 bits must
  still be six or less. The frame information must be error-free. This can
  recover a start as well as a continuation.

End of transmission and reset clear the prediction. Neither recovery path
invents missing data, changes the recipient key or uses a different address's
copy. Long-address vectors count the header held in the second vector word
before limiting the payload to word 87. Short numeric messages can also use
word 87, including when it is their only word. Alpha and secure vectors
pointing into control words or lacking a body are invalid. If a declared body
extends beyond word 87, any readable text stays incomplete and cannot enter
either assembly queue. These invalid extents count towards `badVectors`.

## Recovering a damaged block header

An uncorrectable first block information word normally hides every vector in
that phase. For two-level FLEX-1600 outside Group Mode, PDW waits for all 88
words. It requires clean, checksum-valid frame information and considers
every three-bit BCH candidate that passes the control checksum. If only one
passes, PDW can restore the header. If several pass, PDW uses only the start
of the address list and the start of the vector list. The information field
precedes both fields ([TI SPRA193 §2.1](https://www.ti.com/lit/ml/spra193/spra193.pdf#page=20)).
A **nonzero** vector start before the first address would occupy one of the
control words. PDW excludes that layout, but **still counts the checksum
match** so it cannot restore the disputed header bits.

Normally all remaining candidates must agree on both boundaries. Zero and
empty layouts can still veto recovery. The two exceptions below test required
control checksums, never whether the message looks like plausible text.

The restored layout must contain at least one regular short address, only
alpha vectors, valid extra control words and valid lengths. Every vector
must pass its own checksum and every body must pass K without a K repair.
PDW does not repair an address or vector in the same pass, or use this path to set the clock.
The recovered layout cannot establish frame identity for a recently reused
message number. `layoutOnlyBlocks` is included in `recoveredBlocks`, which in
turn is included in `badBlocks`. These are not additional lost frames.

### Competing message pointers

Sometimes one possible header describes a single address and another puts
the first message pointer inside that message. Dropping the whole block can
lose the start or end of a chain. After the ordinary agreement check fails,
PDW can still use the single-address layout if **all** these conditions hold:

- All 87 words after the damaged header needed **no** BCH correction. Even
  one corrected bit elsewhere disallows this additional check.
- All remaining layouts start their address list at the same word. One
  actually specifies a single address. The first address must be an ordinary
  short address, not a group, reserved or long address.
- Every competing layout is non-empty, fits in the phase and puts its first
  vector inside the single message's declared extent, including its header.
  Each such word must fail the required four-bit control checksum. An all-zero
  or all-one word, a valid checksum or an out-of-body rival stops recovery.
- The single vector and any extra control words pass their checks. The alpha
  fragment fits and passes K without any repair.

Only the layout is used. PDW cannot use the ambiguous header to set the
clock or to authorise reuse of a recent number. This does not reconstruct
absent transmissions. [Test limits](REPOSITORY_AUDIT.md#competing-vectors).

### Competing address positions

One possible header can put an address where another requires an additional
block information word. Those words have a check character
([TI SPRA193 §3.4.1, table 3-28](https://www.ti.com/lit/ml/spra193/spra193.pdf#page=75)).
If that check fails, the later address position contradicts the clean words
in the phase. This does not, by itself, prove that the earlier address is right.

PDW uses the earlier position only when **all** of these conditions hold:

- The 87 remaining words needed no correction. All earlier control words
  pass. The first word that fails the control check is a regular short address.
- A candidate explicitly specifies that address and one vector. Every other
  distinct, non-overlapping layout starts later and would require that failed
  check to pass. A later empty layout also needs those control words. A zero
  vector, an oversized layout or a second vector position at the same start
  blocks this path. The competing-pointer and address exceptions are not combined.
- The vector passes its own check and points to one complete, non-empty alpha
  message. It must be a standalone fragment with printable text, a nonzero S
  and both K and S matching **without repairs**. No partial message or pending
  chain can supply the missing evidence.

Only the two boundaries are used. These checksums are not authentication;
an undetected error is still possible. [Results and limits](REPOSITORY_AUDIT.md#competing-address-positions).

## Recovering a message pointer

An unreadable vector can hide intact text. In a verified two-level FLEX-1600
frame outside Group Mode, PDW waits for the whole phase and requires a valid
block layout with exactly one ordinary short address. There must be just one
three-bit candidate that passes the vector checksum, **before** considering
the message type or text. It must then point to an in-bounds alpha body with
a matching K checksum and no further repair. Multiple recipients, long
addresses, damaged block headers and competing pointer candidates are excluded.
`recoveredVectors` is part of `badVectors`. The address is never reconstructed.

## Checking the text, not just the join

**View > Reception details > Alpha fragment checks** counts individual FLEX
alphanumeric vectors, before duplicate suppression and filtering. A message
can span several fragments, and several recipients can reference the same
words. **FLEX alpha checks** uses `(matched + repaired - signatureConflicts) /
(matched + repaired + failed)`, rounded down to a tenth of a percent. A K match
with a competing whole-message correction stays in the denominator, not the
numerator. With no observations it shows a waiting
message. It is not the proportion of all transmitted messages received.

- **Matched** (`kMatched`): after normal error correction, the ten-bit K
  checksum matches the control word and the entire declared body, including
  signature, terminators and padding.
- **Repaired** (`kRepaired`): usually one or two header or text words failed ordinary
  correction. PDW requires a unique combination of three-bit changes satisfying
  extended BCH, parity, K and, for eligible ties, S. The changes are
  used together, only for that vector. This counts one fragment even for two
  repairs. This count also includes the four-bit cases below. The original
  BCH observations remain in the signal counters.
  No address, length or vector is inferred from text.
- **Failed** (`kFailed`): the checksum disagreed or there was no unique repair.
  When multiple corrections fit or a body word is still bad, PDW passes the observed text through as
  incomplete and does not put it in either assembly queue. A checksum mismatch
  alone does not discard readable text or rewrite otherwise decodable words.

PDW skips these checks for Group Mode, untrusted addresses, invalid extents,
empty payloads and non-alpha vectors. The calculation follows
[TI SPRA193 §2.4.1](https://www.ti.com/lit/ml/spra193/spra193.pdf#page=27).
K is not cryptographic. Errors in multiple words, unsupported senders and
checksum collisions can defeat it. A successful check cannot reveal a totally
missed frame, validate a recipient or guarantee every character in a join.

### Three- and four-bit damage and the whole-message check

For verified two-level FLEX-1600 frames, an isolated uncorrectable **body**
word with even parity can have a unique four-bit correction. PDW uses the
syndrome to determine the fourth bit for each ordered triple. It accepts a
unique solution satisfying K, not the first readable candidate. It does not
use this search to invent a fragment header. Other two-bit corrections in
the fragment disable this single-erasure path.

Four damaged bits can also look like an ordinary two-bit BCH correction.
If K disagrees after a two-bit correction, the observed text stays incomplete
unless the additional check below resolves it. `kSuspect` counts those
withheld disagreements. K-only legacy mismatches with no such damage keep
the established compatibility behaviour.

The S field is a seven-bit additive checksum over the whole message, not a
digital signature ([TI SPRA193, §2.4, pp. 2-10 and 2-11](https://www.ti.com/lit/pdf/spra193#page=28)).
For this extra recovery path PDW requires a nonzero S, printable ASCII,
an intact signature word and a standalone message or an expected final
fragment. A buffered prefix contributes only a seven-bit sum from matching,
verified fragments, never the text of another message. A stale, truncated,
tentative, out-of-order pending or differently keyed prefix cannot authorise
the correction. PDW requires exactly one replacement that satisfies both
checks. For one unreadable odd-parity word it can resolve a tie between
three-bit corrections; for one even-parity word it checks the four-bit candidates.

When only the **last word** is damaged, the same rule applies to all three
character positions. K includes the actual fill bytes. S excludes trailing
ETX or NUL. ETX is the documented fill; NUL is accepted for compatibility.
A candidate with text after a terminator, padding in an interior
word or a non-printable text character cannot resolve a tie. A word containing
the signature itself cannot use this recovery. PDW never fabricates the
ending of a transmission that did not arrive. See the [ending tests](REPOSITORY_AUDIT.md#damaged-final-words).

If **two** unreadable text words each have three-bit candidates and K cannot
choose between pairs, PDW compares the combined seven-bit sum of the two
words with the remaining whole-message checksum. It considers at most 100
pairs, requires a verified frame with no other two-bit corrections, and
accepts both words together or neither. The second word can be the last
word. Only that final word may contain trailing fill. The pair need not be
adjacent. This rule never replaces an address, header or signature.
If two candidates still agree with both checks, the text stays incomplete.
An already K-matched word with a competing K and S alternative
is marked incomplete, not replaced. A clean K match is not rejected merely
because a sender uses a different signature or padding convention.

`signaturePairs` counts two-word repairs using both checks. Each repaired
pair contributes **one** to `signatureRepairs` and `kRepaired`, not two.
`signatureEndings` counts last-word repairs using both checks. A repaired
pair including the last word increments both subsets. Do not sum them.
`signatureRepairs` and `kFourBit` are overlapping subsets of `kRepaired`;
do not add them to each other or to the total.
`signatureConflicts` counts K matches withheld from assembly. Even these checks
can collide. See the [synthetic matrix](REPOSITORY_AUDIT.md#four-bit-errors-and-message-pointers)
for the meanings and limits of the measured counts.

`flex-fragment-integrity` checks every pair of three-bit error masks at two
fixed word positions in each of three synthetic messages. The matcher restored
73,702,866 of 73,804,800 pairs exactly on each target, withholding the remaining
101,934 without a wrong replacement. This is a checksum test, **not a live
reception percentage**. The separate IQ tests cover acquisition, decoding and
delivery. [Detailed results](REPOSITORY_AUDIT.md#two-damaged-text-words).
The [paired-ending matrix](REPOSITORY_AUDIT.md#paired-endings) separately
checks four combinations of interior text and endings with or without fill.

## Sequence and limits

The implementation uses the standard FLEX K/F/C header fields:

- fragment number `3` with continuation clear is a standalone K message;
- fragment number `3` with continuation set starts or restarts a chain;
- following fragment numbers must progress `0`, `1`, `2`, then wrap as needed;
- a non-`3` fragment with continuation clear completes the chain only when it
  is the expected next fragment.

At most 128 message chains and 8,192 completed identities are retained. Duplicate
tracking uses one fixed start record plus the last accepted and pending record
for each `0`, `1`, and `2` position; it does not grow with the number of wrapped
fragments. A matching, clean continuation can arrive up to **four minutes**
after the previous part (one FLEX cycle). The v5.5.7 cutoff of 25 seconds could
split valid late traffic. Completed identities expire after 240 seconds.
The next service tick performs the flush. This is an inactivity limit, not a
delay for complete messages. A truly missing part now takes longer to report.
See [TI SPRA193, §§2.4–2.6](https://www.ti.com/lit/ml/spra193/spra193.pdf#page=27).
Tables 2-5, 2-6 and 2-8 distinguish the alphanumeric signature from secure
payload. PDW skips the signature only for alpha starts. Section 2.6 describes
both provider intervals (32 or 128 frames) and the decoder tolerance.
If capacity is exhausted, PDW falls back to incomplete delivery. Truncation at
the normal message-size limit is not classified as a successful join.

An uncorrectable header can be held as a tentative start for up to 12 seconds.
A clean first continuation for the same address and type can adopt it if no
exact chain exists. Otherwise the candidate is released as standalone text.
For a damaged continuation the decoder considers the next expected position
only if one active start matches the address and type and its last part was
observed within 12 seconds. This is recovery from
partial evidence, not proof that damaged words match the original transmission.
An abrupt loss of power or process crash can lose in-memory parts.

## Text marked Part X of Y

PDW also recognises explicit message text such as **Part 1 of 2** (case
insensitive, with optional `#`, `:` and brackets), compact `Part2of2`,
`Part (1/2)`, `Page: [2 of 2]` or an edge marker such as `[2/3]`.
Spaced trailing counts no longer require the entire marker to fit the final
12 characters. A minus sign immediately before a digit stays with the number.
An empty part cannot fill a gap. It buffers 2–32 parts for the
same capcode, protocol, message type, and advertised total, accepts reordered
parts, removes the markers, and emits one ordinary message when every part is
present. FLEX phases A–D share a protocol key; a different recipient or a
different protocol does not. The first part supplies display metadata. A raw
numbered part that times out retains its marker. The complete body has no
synthetic prefix. A partial is identified separately in the display and by
`fragmented=true` in structured events.
Numbered text is recognised independently of the FLEX header option because
the sender has explicitly advertised the part sequence.

The text marker does not contain a unique message identifier. PDW therefore
allows only one active chain for the same visible identity. Identical repeats
are ignored, a changed Part 1 starts a new chain, and conflicting later parts
are not combined. Up to 128 active chains wait for a matching part. For FLEX,
the inactivity window includes the full 240-second boundary, so a numbered
part can wait while another FLEX chain finishes. Other protocols retain the
180-second cutoff. A complete set is delivered immediately.
Up to 512 recent completions retain part identities for 240 seconds so an
isolated retransmission does not reappear later as a split half. The same
check protects a newer active chain from a late replay of an older first or
last part. An identical reused part during that period is ambiguous and will
not be guessed into the new chain. PDW does not infer missing text from a
different recipient or nearby timestamp. Mismatched brackets are not markers.

## When the same join reaches another pane

After the configured rejection and duplicate rules, PDW remembers up to 64
recent deliveries for two minutes. For reconstructed repeats it compares the
exact text and message type, even across recipients. It skips only panes that
already received a complete copy. An incomplete row is not a complete copy.
Ordinary repeats retain the existing behaviour. A repeat does not renew the
original time limit. These comparisons never combine different recipients'
fragments.

For example, a complete message appears in Monitor. Another recipient matches
a filter and gets the same joined text. Only Filtered gets a new row, using
that recipient's metadata. A third identical join eligible for both panes
adds no rows. The repeat keeps the existing blocked-duplicate Gateway event;
filling a pane does not trigger another alert, command, log entry, History
record or normal outbound delivery. Find can therefore show a pane copy that
does not have a separate History entry.

## Investigating a split

For a new observation window, open **Reception details** (`Ctrl+Shift+R`)
and choose **Start check**. Close the dialog if desired. **Refresh**, reopening
the dialog or **Finish check** samples the counters again. Elapsed time uses
system uptime, not the wall clock or a count of active receiving seconds.
The result includes events counted during the interval, so a chain that
started earlier can finish in the window. Keep the input unchanged. If PDW
observes a source or replay change, decoder restart or decreasing counter,
it discards the comparison. A transient change between snapshots may not be
visible. A finished check is fixed; session totals still refresh independently.

If no rows appear, check capture and queue health before judging the decoder.
A zero drop count does not rule out a weak signal. Compare a known set of
permitted test transmissions against exact whole messages in the intended
pane. Count missing, incorrect, duplicate and unexpected rows separately.
Never use the percentage of passing fragment checks as that success rate.

1. Use **View > Activity summary**. **Joined** and **Incomplete** count accepted
   display rows for this process. **Drops** counts discarded audio blocks,
   not missing messages. No queue drops does not prove perfect RF reception.
2. With History enabled, use **Ctrl+H**, choose a time range, then **Incomplete**.
   Compare with **Joined** for the same interval. Earlier versions did not flag
   every expired start or numbered half. Do not compare raw percentages across
   versions or infer that a line wrapped to the next screen row is a fragment.
3. With History off, press **Ctrl+Shift+M** for the newest Monitor entry
   (Filtered if that is the only visible pane). For an older entry use
   **Ctrl+Shift+F**, select the pane, search and press Enter on the result.
   A space in the query can span a line break. Resize the reader or change
   text size: one position with several lines is one display entry. **Older**
   and **Newer** move between entries, not lines. **Refresh** after the
   timeout. Separate entries need not be related; compare incomplete markers
   and the counters below rather than joining nearby text by eye. Do not
   share operator text.
4. Open **View > Reception details** (`Ctrl+Shift+R`) or **Settings > Health >
   Reception details**. Refresh to compare the number still waiting with
   partials already released. A change of frame sequence can also be a pause
   in transmission; it is not a count of lost messages. A recovered sync is
   one accepted frame header, not necessarily a completed chain.
   **Missing end** means a prefix has no confirmed ending; **Continuation F0/F1/F2** is an
   unpaired continuation, not an absolute sequence number. **Missing parts**
   denotes incomplete numbered text. These annotations share the message
   line without changing its content or radio bitrate. Old records with a
   fragment digit in the bitrate are not rewritten.
5. For content-free troubleshooting, `scripts/observe-receiver-health.ps1`
   reports `joinedRows`, `incompleteRows`, `flexPrefixes`,
   `unmatchedContinuations` and `numberedParts`. The last three are subsets
   of incomplete rows, not additional rows. **Other incomplete rows** is the
   remainder, including truncation, direct fallback or legacy delivery.
   `joinedSuppressed` counts repeated joins already shown in the requested
   panes. `joinedNewPane` counts repeats that supplied a first complete copy
   to at least one pane. The latter is included in `joinedRows`. One display
   event can populate two panes. Neither counter measures missing messages
   or the number of distinct transmissions.
   Look at lag, sample progress,
   uncorrectable words and resets alongside these counters.
   `weakSync` counts candidates. `recoveredSync` and `recoveredBurst` count
   accepted adjacent and independently verified candidates respectively.
   `correctedAdjacent` is the subset of `recoveredSync` that needed frame
   information correction, not another set of recovered messages.
   `flexFrames`, `frameGaps`, `badFrameInfo`, `badBlocks`, `recoveredBlocks`, `layoutOnlyBlocks`,
   `badVectors`, `badAddresses` and `badHeaders` describe decoder observations.
   `flexStarts`, `flexTails`, `flexCompleted`, `flexConflicts` (including
   capacity rejections) and `flexDuplicates` describe assembly. `flexPending`
   and `textPending` are current queue counts. `flexPending` includes short
   rechecks. `changedStarts` counts starts with a different matched K from all
   retained starts for the same key. `reuseCandidates` is how many entered the
   recheck buffer; `reusedPairs` counts those verified and included in
   `flexCompleted`. These are overlapping stages, not extra messages.
   `expiredPrefixes` counts contiguous prefixes without an ending;
   `expiredTails` counts unpaired continuations without a start. `expiredGaps`
   counts chains with a prefix and at least one received part beyond a gap,
   once per chain. `resetParts` counts fragments released on reset or shutdown.
   These are measured before filtering and duplicate suppression.
6. For numbered text, compare accepted `textStarts` and `textTails` with
   `textCompleted` sets and `textDuplicates` ignored repeats. `expiredFirst`
   and `expiredLater` count individual parts released after a timeout. A first
   part expiring does not establish whether the sender sent the rest. Compare
   `textConflicts` (parts displaced or rejected by conflicting content),
   `textCapacity` (no free slot) and `textResets` (reset or shutdown).
   These observations precede display filtering. These process-local counters
   contain neither identifiers nor payloads and are not dashboard API fields.

## FLEX Group Mode

FLEX Group Mode is intentionally excluded from the added reassembler. Its
assignment, missed-call, conversion, logging, and duplicate state are tightly
coupled in the legacy decoder. Changing that path without representative replay
fixtures could lose a behavior relied on by existing operators, so current PDW
keeps it exactly on the established path.

## Automated evidence

`flex-fragment-reassembly` tests standalone messages, normal chains, reordered
and start-last delivery, duplicates, wrapped and repeated fragment positions,
long-running wrap cycles, ambiguous cross-cycle ordering, completed-identity
quarantine, changed-color and changed-content replay, late-final poisoning,
identity reuse, conflicts, message-number and type isolation, restarts,
timeouts, bounded active/completion capacity, color alignment, truncation,
independent active/completion capacities, addresses, and reset behavior.
`multipart-message-reassembly` covers explicit marker parsing, ordered and
reordered parts, duplicates, identity isolation, conflicts, expiry, capacity,
truncation, invalid counts, and reset. `receiver-native-split-messages` feeds
synthetic IQ through the receiver DLL and real executable. A header pair and
two reversed numbered parts must produce just two complete FLEX rows, with an
independent POCSAG control row, matching health counters and searchable text.
`receiver-native-filtered-feed` repeats the same input with two synthetic
directory rules. The monitor must start with the control row and the lower
pane with the newer join; the older join must occur only once. Without rules
the lower pane must be empty.
`paging-stream-boundaries` also checks neighbouring address corruption and
last-word numeric and long-address payloads. `flex-adjacent-frame-continuation`
includes positive and negative tests with and without prediction, inverted
polarity, invalid frame information, disabled decoding and reset.
It also runs 1,024 seeded two-frame trials at the symbol boundary and 1,024
invalid-header controls. A valid case must yield the exact fixture once with
no pending parts. A negative case must not produce a header or alter polarity.
Across cycle rollover, another 1,056 trials exercise both polarities and
all one- and two-bit errors in the 32-bit information word with four sync
errors. Fourteen controls check prediction, timing, checksum and damage limits.
`flex-fragment-integrity` exhausts the 4,960 three-bit patterns in each of a
synthetic block header, fragment header and text word. It also checks 4,096
seeded paired errors, delayed joins, the last
padded word, non-contiguous long-address vectors, invalid extents, multiple
bad words, even parity and the handling of ambiguous results by the decoder.
`flex-shared-block-layout` covers both halves of a message, candidate order,
overlapping control words, competing boundaries, Group Mode, extra damage
and 79,360 three-bit damage cases across 16 layouts with each of two bodies.
The second body has a whole-message checksum and tests the additional
[address controls](REPOSITORY_AUDIT.md#competing-address-positions).
`receiver-native-paired-ending` combines an overlapping alternative in the
first frame with a damaged pair of words including the end of the second.
`receiver-native-frame-recovery` feeds four modulated frames through the
application, with a three-bit error in the initial sync, a four-bit error in
the adjacent sync, two errors in its frame information, two damaged words
in each of the first two fragments and
a damaged block header in a third frame and a damaged vector in the fourth.
It requires both sync recoveries, one block and one pointer recovery,
two exact K repairs, two matched checks, two exact joined
rows in order, one POCSAG control row and no pending or incomplete parts.
`receiver-native-signature-recovery` uses the same expected rows. The first
frame requires a layout-only recovery. The fixture also inserts four-bit
errors in the last word of the final FLEX fragment and an interior
word of a separate numbered message,
plus three bits of damage in each of two words of the remaining numbered
message. All three affected fragments need
the whole-message check. The native UI and the diagnostic reader must each
report three signature repairs and no conflicts. The four-bit count is two;
the last-word and two-word counts are one each.
Live-network acceptance still
requires licensed, synthetic, or redacted recordings; private pager traffic
must not be committed.
