# PDW 6.0.0 for Windows

**Source candidate, not a signed public release.** PDW decodes POCSAG, FLEX,
ACARS, MOBITEX and ERMES in a native Windows application. Both x64 and Win32
are supported build targets. Keep Win32 for 32-bit receiver libraries.

Use PDW only for traffic you are authorised to receive and process. Do not
attach messages, identifiers, recordings, credentials or operating profiles to
issues. See the [operator guide and release history](Readme),
[installation guide](docs/INSTALLATION.md) and [security policy](SECURITY.md).
The bundled F1 manual describes an earlier release. Use the instructions here
for the new monitor, History and dashboard controls.

## First start and upgrades

New portable and Setup installations start idle. The shipped `PDW.INI`
contains only `[PDW]`. No station, pager frequency, personal receiver profile,
filter list or output destination is supplied. **Source** opens Radio and
Signal Sources. Choose your input, enter your authorised frequency in whole
Hz for a radio, then select **Apply**. For a local audio device, serial port
or slicer, use **Interface**. The values shown for inactive controls are not
an instruction to start capture. Logging, history and outputs require opt-in.

An upgrade keeps the existing settings, directory, history and receiver
files. A saved receiver can therefore resume on an upgrade. A missing or
invalid tuning value does not select a substitute station.

## Configure PDW

Open **File > Settings** (`Ctrl+,`). Settings is an owned dialog, not a
sidebar. It sizes itself to the selected category and the available screen.
Use the arrows on the category tabs, `Ctrl+Tab` or `Ctrl+Shift+Tab` to change
categories and `Ctrl+F` to search. Tab to an action and press Enter or Space.
Closing its editor returns focus to that action. If a page is taller than
the screen, scroll it or use Tab to bring the next control into view.

**Apply** saves startup and appearance changes. **Revert** discards those
unsaved changes. Each editor has its own save controls; closing Settings
does not undo edits already saved there. In **Filters**, rule details,
outputs and filter-wide settings share one directory table.

**Data outputs > File transfer** uploads only the files you select. It is off
by default. Prefer verified FTPS or SFTP; ordinary FTP sends credentials and
files in clear text. [File transfer, error reporting and isolated tests](docs/FTP_UPLOAD.md).

## Monitor and investigate split messages

Messages appear immediately **at the top** of each destination pane when
ready. Filter rules decide which panes receive a message; changing the view
does not change those rules. Wrapped lines and labels stay together in reading
order. Scroll down to review older traffic, then return to the top to follow
new arrivals. No scroll animation is required.

| Action | Keyboard | What changes |
| --- | --- | --- |
| Split, Monitor or Filtered | Ctrl+1, Ctrl+2, Ctrl+3 | Select both panes or give one the full window. F11 switches single panes. Returning to Split preserves the divider setting. |
| Focus workspace | F6 | Navigate the action strip with Tab or arrow keys. Enter or Space activates a button. Escape returns to the monitor. |
| Find | Ctrl+Shift+F | Search complete message blocks without recording to disk. A space can span a line break. Choose Filtered pane or Match case, and Refresh for new arrivals. |
| Read newest message | Ctrl+Shift+M | Open the newest Monitor entry, or the newest Filtered entry in Filtered-only view. Use Alt+O for Older and Alt+N for Newer. |
| History | Ctrl+H | Search the optional archive. Choose **Last hour** and **Incomplete** to inspect fragments, then **Joined** to review recovered chains. |
| Reception details | Ctrl+Shift+R | Inspect pending parts, incomplete rows, frame continuity, recovered syncs and audio drops. Refresh for a new snapshot. No archive or message text is required. |
| Hide text / Show text | Ctrl+Shift+H | Cover the panes and title in this window. Does not lock the computer, stop reception or change logs, notifications, other windows or network outputs. |

**View > Activity summary** shows the age of the last accepted row, joined and
incomplete counts, dropped audio blocks and, when space permits, queue lag and
one minute of activity. These are session counters, not a count of radio frames
that never arrived. The strip adapts to narrow windows and gives priority to
the message panes when space is short.

**Pagers in last 24h** counts complete, accepted POCSAG, FLEX and ERMES messages
once per delivery, not wrapped lines or copies in both panes. **Yesterday** is
the previous local calendar day. **vs day before** shows how many more or fewer
messages yesterday had than the preceding day, not a comparison with today.
`3 in 15 min` means counting started 15 minutes ago. `No data` means there is
not enough coverage; `~` marks an estimate from optional History. Press
`Ctrl+Shift+R` for all three totals, including the day before yesterday.
[Count storage and boundaries](docs/MESSAGE_ARCHIVE_AND_DASHBOARD.md#pager-totals).

If Monitor already has a message and a matching recipient later gets the same
joined text, the first eligible copy appears at the top of Filtered. It does
not add another Monitor line, History record or alert. **Reception details**
(`Ctrl+Shift+R`) separates these deliveries from joins already shown in every
requested pane. User-defined rejection and duplicate rules still apply.

With Group Mode off, PDW can **join already displayed pieces** automatically.
It replaces verified FLEX alpha fragments with one message in each eligible
pane. It also handles numbered pages such as `[1 of 3 parts]`, including a
page split across several radio fragments. The replacement does not send
another alert, rewrite History or edit a log. It cannot recreate missing
characters or safely join unrelated unmarked text just because it arrived close together.

To wait for FLEX parts **before routing**, open **Settings > Display > View and columns** and enable
**Join FLEX alpha/secure parts** with Group Mode off. Numbered text such as
`Part 1 of 2` or `Part: [1/2]` is handled independently. A missing part cannot be recreated from
the other recipient's copy. [Timing, limits and troubleshooting](docs/FLEX_FRAGMENTS.md).

After a frame gap, a five-part message can look like a two-part one. For a
[disputed ending](docs/FLEX_FRAGMENTS.md#when-zero-repeats-after-a-gap), PDW waits
up to 12 seconds for the missing pieces. A verified pair still appears immediately.
When a sender [reuses a message number](docs/FLEX_FRAGMENTS.md#when-the-same-number-is-used-again),
an identical start in the same frame no longer cancels a pending check. The two
halves can still join if the earlier message expires between them.
If one verified frame separated the halves of the **earlier** message, PDW
can still recognise a distinct new pair. The new halves must be consecutive.
This avoids leaving a numbered Part 2 on its own when Part 1 was received.

**View > Reception details** separates recovered adjacent frames from recovered
bursts. The next line shows how many adjacent recoveries also needed frame
information correction. **Block headers** counts damaged headers and the subset recovered
from independently checked frames. **Layout only** counts recoveries where
the address and vector boundaries are known but the full header is not. A
nonzero vector start inside the header itself cannot be a competing layout.
When only the block header is damaged, a failed first-vector checksum can
also rule out a [competing layout](docs/FLEX_FRAGMENTS.md#competing-message-pointers).
For a complete standalone message, PDW can also exclude an alternative that
would require the short address to be a [valid extra control word](docs/FLEX_FRAGMENTS.md#competing-address-positions).
That case requires both the fragment and whole-message checksums, without repair.
PDW leaves disputed bits unknown and still verifies the text. **FLEX alpha checks** shows how many
received fragments passed, including unique repairs of one or two damaged
words. **Message pointers** shows vectors recovered without guessing an address.
The **Whole-message check** can select a unique repair of two damaged text
words together, even when the second is the last word. That case appears in
both the pair and final-word counts but adds only one repaired fragment.
A conflicting correction stays incomplete
and does not count as a pass even if the fragment checksum matches. The percentage
cannot measure missing transmissions or guarantee character accuracy.
**Reused numbers** counts changed starts, candidates checked again and verified
new pairs. An earlier message number no longer hides a distinct two-frame
message when both halves and the complete message verify. **Expired** separates
missing endings, lone tails and gaps inside a chain from resets.
Under **Numbered messages**, compare first and later parts that expired with
conflicts, resets and full buffers. These are parts, not additional messages.
Missing endings, unpaired continuations and incomplete numbered messages carry
an inline warning by default. Untick **View > Show incomplete message warnings**
to hide just PDW's annotations on existing and new messages. Tick it again to
restore them. This does not hide the received text or reset the Incomplete
counter. Signal quality is not the percentage of text decoded correctly.

### Check a period of reception

Press **Ctrl+Shift+R** and choose **Start check**. Close the window and use
PDW normally. Reopen it or choose **Refresh** for the latest counts. Choose
**Finish check** to freeze the result. **New check** replaces that result;
**Clear check** removes it without resetting session totals. The check is
held in memory until you exit. It does not record messages or change reception.

Compare incomplete rows, conflicting text and audio drops separately. Four
fragments can produce fewer than four rows. For an exact decoding rate, use
a known reference and compare every expected message, including missing ones.
[Interpreting results and investigating splits](docs/FLEX_FRAGMENTS.md#investigating-a-split).

## Daily updates for the test installation

In **Settings > About me > Updates and versions**, use **Check now** to check
the repository. The optional daily setting installs verified **unsigned CI
builds** from the owner's `master` pushes, including newer commits with the
same version. It is off by default. This is not a signed release channel.
Only the registered Setup copy can opt in. Reception pauses during the
backup, installation and restart. [Trust, timing and recovery](docs/INSTALLATION.md#daily-github-checks).

## Read one message at a time

Press **Ctrl+Shift+M** to see one entry at 150% text size. To read a specific
entry instead, use **Ctrl+Shift+F**, select a result and press Enter, choose
**Read message** or double-click. **Smaller** and **Larger** change the reader
from 100% to 250% without changing the feed. Use the arrow keys or Page Down
in the text. **Results** returns to the same selection. Escape closes the window.

The position counts messages, not screen lines. If several lines stay at the
same position when you resize the window, they belong to one entry. The
reader cannot fill in missing radio data. For separate entries marked
incomplete, follow [Investigating a split](docs/FLEX_FRAGMENTS.md#investigating-a-split).

Find and the reader share a snapshot of up to 2,000 entries or 512 KiB of
text from one pane. New arrivals do not move your selection. **Refresh**
takes a new snapshot and selects the newest match. Neither feature needs
History or adds a log. Both are unavailable while message text is hidden.

```mermaid
flowchart LR
    Pane[Recent messages in one pane] -->|Find| Results[Matching entries, newest first]
    Pane -->|Read newest| Reader[One read-only entry]
    Results -->|Read selection| Reader
    Reader -->|Results| Results
    Reader -->|Older or Newer within matches| Reader
    Reader -->|Refresh| Fresh[Reapply search to current pane snapshot]
    Fresh -->|Newest match or empty state| Reader
```

## Review messages locally

1. In **View > Message History > Storage and retention**, choose the retention
   period, enable history and select **Apply**. Text storage starts off.
   In History, **Previous**, **Next** and **Export CSV** use the same set of
   arrivals. Select **Refresh** to include newer messages. This does not
   pause the receiver or the newest-first paging feed.
2. In **Outputs > Local live dashboard**, enable the local dashboard and save.
   **Open dashboard** is available only for a running listener with saved settings.
3. Use **Older** to pause browser updates and review earlier pages without
   new arrivals moving messages between them. **Resume live** returns
   to the latest matches. **Hide screen** clears the visible rows and suspends
   requests in that tab. It is not a lock or a way to stop reception.

The dashboard is a local, read-only view, not an Internet service. No Node.js,
browser extension, database server or cloud account is needed to run PDW.
[API reference and privacy limits](docs/MESSAGE_ARCHIVE_AND_DASHBOARD.md).

## Architecture

```mermaid
flowchart LR
    Input[Receiver, audio or replay] --> Audio[Source adapters and signal conditioning]
    Audio --> Worker[Bounded audio worker]
    Worker --> Decode[Native decoders]
    Legacy[Serial and legacy inputs] --> Decode
    Decode -->|Damaged FLEX-1600 block| Bounds[Exclude nonzero vectors inside control words]
    Bounds --> Layout{Remaining headers agree on both boundaries?}
    Layout -->|Yes| Block[Verify all short addresses, vectors and text checks]
    Layout -->|No| Rival{Clean remainder and only invalid in-body rivals for one address?}
    Rival -->|Yes| Block
    Rival -->|No| Extra{Clean remainder, invalid extra control and standalone text passing K and S?}
    Extra -->|Yes| Block
    Extra -->|No| Withhold[Do not interpret an uncertain layout]
    Block -->|Failed| Withhold
    Decode -->|One damaged pointer| Vector[Single short address and verified alpha body]
    Vector -->|Unique vector| Integrity
    Block -->|Verified| Integrity[Fragment checksum and bounded repair]
    Decode -->|Weak adjacent sync| Predict[Check timing, frame number and error budget]
    Predict -->|Verified FLEX alpha| Integrity
    Decode -->|Eligible FLEX alpha| Integrity
    Decode -->|Clipped FLEX body| Incomplete[Mark incomplete]
    Integrity -->|One or two tied words or isolated four-bit damage| Whole[Check complete message signature if available]
    Whole -->|Damaged final word| Ending{Unique match with valid trailing fill?}
    Ending -->|Yes| Join[Optional FLEX and numbered text assembly]
    Ending -->|No| Incomplete
    Whole -->|Unique interior correction| Join
    Whole -->|Conflicting evidence| Incomplete
    Integrity -->|Unambiguous| Join
    Join -->|Recently completed number| Recheck[Keep earlier ending checks for up to four seconds]
    Recheck --> Replay{Distinct verified pair?}
    Replay -->|Yes| Numbered[Check numbered text]
    Replay -->|No| Suppress[Keep replay suppressed]
    Numbered -->|Set ready| Route
    Integrity -->|Ambiguous or unrepaired body| Incomplete
    Incomplete --> Route[Filters and routing]
    Decode -->|Other messages| Join
    Join -->|Original, joined or incomplete| Route
    Route -->|Ordinary or first delivery| Batch[Complete message block per destination]
    Route -->|Repeated join| Seen{Complete copy already in all eligible panes?}
    Seen -->|No| Missing[Display only in missing panes]
    Missing --> Batch
    Seen -->|Yes| Suppress
    Batch --> Display[Newest-first circular pane storage]
    Display -->|Identified fragments| Verified{Complete and verified in this pane?}
    Verified -->|Yes| Replace[Replace those rows only, no new output]
    Replace --> Snapshot
    Display -->|Accepted complete pager| Totals[Minute counts and local calendar comparison]
    Replace --> Totals
    Totals --> Workspace
    Display --> Snapshot[Bounded snapshot for Find and Message reader]
    Worker --> Metrics[Content-free receiver metrics]
    Decode --> Metrics
    Integrity --> Metrics
    Join --> Metrics
    Route --> Metrics
    Metrics --> Workspace[Responsive Win32 workspace]
    Metrics --> Details[Reception details]
    Details -->|Start check| Baseline[In-memory counter snapshot]
    Baseline -->|Refresh or reopen| Delta[Elapsed time and differences]
    Delta -->|Finish check| Frozen[Fixed result until cleared or replaced]
    Delta -->|Input changed or counters reset| Interrupted[Discard invalid comparison]
    Workspace --> Settings[Owned Settings dialog]
    Settings --> Editors[Native configuration editors]
    Settings -->|Opt in| Schedule[Per-user 24-hour check]
    Schedule --> Verify[Isolated GitHub verification worker]
    Verify -->|Verified and idle| Backup[Normal exit and file backup]
    Backup --> Setup[Same-architecture Setup and hash checks]
    Setup -->|Success| Restart[Restart PDW]
    Setup -->|Failure| Restore[Restore original files or request recovery]
    Settings --> Details
    Display --> Workspace
    Route -->|Ordinary or first delivery| Outputs[Optional output workers]
    Settings -->|Selected files only| Transfer[File transfer scheduler]
    Transfer --> Copy[Exclusive fixed-length snapshot]
    Copy --> Upload[FTP, verified FTPS or pinned SFTP]
    Upload -->|Success or error| Close[Close snapshot and report file number]
    Route -->|History enabled| Queue[Bounded writer queue]
    Queue --> Store[(Windows SQLite)]
    Store --> History[Shared typed archive queries]
    History --> Review[Arrival boundary and fixed UTC cutoff]
    Review --> Native[Message History and CSV]
    Review -->|Optional review token| Local[Loopback GET API]
    History -->|Unpinned API v1| Local
    Assets[Embedded HTML, CSS and JS] --> Local
    Local --> Browser[Local browser]
```

The receiver stays in-process so existing Win32 libraries, serial timing and
offline use do not depend on a browser, service or runtime installation. The
browser is an optional read-only client of the same archive, not a second
decoder. Only accepted display rows increment the activity counters. Pane
search reads up to 2,000 committed messages within a 512 KiB snapshot. Wrapped
text, explicit line breaks and filter labels stay together. A message cut by
the history or snapshot limit is not returned as if it were whole.

## Build and test

Use [the Windows build instructions](docs/WINDOWS_ARCHITECTURES.md) and the
[release checklist](docs/PROJECT_RULES.md). From the repository root:

```powershell
.\scripts\audit-release.ps1
$generator = .\scripts\resolve-cmake-generator.ps1 -VisualStudioMajor 18
foreach ($arch in 'x64','x86') {
    $platform = if ($arch -eq 'x86') { 'Win32' } else { 'x64' }
    .\scripts\build-dependencies.ps1 -Architecture $arch -VisualStudioMajor 18
    cmake -S . -B "out/build-$arch" -G $generator -A $platform -T v145
    if ($LASTEXITCODE) { throw 'Configure failed' }
    cmake --build "out/build-$arch" --config Release --parallel
    if ($LASTEXITCODE) { throw 'Build failed' }
    cmake --build "out/build-$arch" --config Release --target PDWWinmmDeviceSmoke PDWWasapiDeviceSmoke
    if ($LASTEXITCODE) { throw 'Device smoke build failed' }
    ctest --test-dir "out/build-$arch" -C Release --output-on-failure
    if ($LASTEXITCODE) { throw 'CTest failed' }
}
```

The optional browser check uses Node.js with Playwright and Chromium on the
test machine. It starts the synthetic C++ fixture, never the operator archive.
The example environment is for this test only. Choose an installed browser or
omit the environment file to use Playwright's Chromium. With Node 24:

```powershell
node --env-file=.env.example tests/dashboard_browser.cjs out/build-x64/Release/PDWLocalDashboardCoreTests.exe
node --env-file=.env.example tests/dashboard_browser.cjs out/build-x86/Release/PDWLocalDashboardCoreTests.exe
```

See [change notes](CHANGELOG.md), [validation evidence](HANDOVER.md),
[audit scope](docs/REPOSITORY_AUDIT.md) and the [dependency review](docs/DEPENDENCY_SECURITY.md)
before deploying a build.
