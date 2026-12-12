# Windows UI acceptance

This checklist records the manual evidence required before promoting the
PDW v6.0.0 2026 Release candidate. A successful resource compile, startup
smoke, or unit suite does not prove that every legacy dialog remains readable
and operable at every Windows scale.

Do not use live pager traffic during UI acceptance. Use an empty profile,
synthetic messages, or the documented configuration-only test actions. Do not
include credentials, decoded addresses, message text, queues, or recordings in
screenshots or issue reports.

## v6 monitor and first run

In Settings, change the startup draft, then choose **Revert**. Focus must
return to the tabs. Check Tab to Search, Shift+Tab back, then Tab through
Search, startup and the first action. The normal test posts Tab for forward
steps. The optional screenshot run uses directional `WM_NEXTDLGCTL` messages
instead: a posted key on a shared desktop occasionally went backwards even
though Windows reported the right tab order. Both paths verify the forward
and reverse neighbours and the actual focused control. Neither substitutes
for a physical keyboard and screen reader check.

Run `receiver-native-paired-ending`. In **Reception details** check the
keyboard order and names of **Start check**, **Clear check**, **Refresh** and
**Close**. Clear must be disabled initially. Start a check, close the dialog,
let the mock replay finish and reopen. Expect three rows, two joins, no
incomplete rows, one matched and three repaired fragments, no failures or
audio drops. Finish, refresh and confirm the elapsed result stays fixed.
Start a new check with no traffic. Clear it and verify focus returns to the
read-only text and the session totals remain. Check button sizes, focus
visibility and wrapping at each scale, including **Finish check**.

Run `receiver-native-filtered-repeat` with the mock receiver. Expect three
messages in Monitor and two in Filtered, newest first. Find must show the
original recipient in Monitor and the first matching recipient in Filtered.
The third identical join must not replace either. In Reception details expect
one already shown and one first complete copy in a pane. Check the two panes
individually as well as together; the counters alone cannot prove placement.

`receiver-native-signature-recovery` requires one initially unreadable block,
one recovered block and **layout only: 1** within that count. The ordinary
frame recovery fixture must show **layout only: 0** even when the exact
header is repaired. The signature fixture requires three whole-message repairs,
zero conflicts and two complete joins. The two four-bit repairs are a subset
of those three in this fixture. One is a repaired final word. Check that
**Final words repaired using both checks** and `signatureEndings` both
report one, and zero on the undamaged controls. The remaining repair must appear as one
two-word repair, not two fragments. Require zero other incomplete rows.
Review the same synthetic input in both the
native summary and the health reader, not in a live operator profile.

In **Reception details** verify that `Numbered messages` separates expired
first and later parts from conflicts, resets and a full buffer. Refresh and
scroll through the read-only summary to the note about sequence changes.
`dashboard-window` reads the complete control rather than a 511-character
prefix. The split fixture requires one completed numbered set and no queue
drops. Check that the summary is still accessible under the privacy cover
and contains no synthetic body or address.

On 12 December 2026 the synthetic x64 and Win32 developer builds passed the
view switch, cover, local search, title, About, Settings and nested History
flows. Generated IQ produced two joined rows and a separate control row. The
1040 px and 480 px captures showed the control above both joins. The narrow
body wraps below the metadata without separating the bitrate digits. A blank
profile showed no selected input or frequency and a disabled **Apply**.
With two synthetic directory rules, the monitor held three logical rows and
the lower pane held just the two matching joins in newest-first order. With
no rules, the lower pane was empty. The Find snapshot confirmed both counts.
These are developer-build checks, not signed-package acceptance.

The paired-word recovery revision was also checked with synthetic Windows
profiles on Windows build 26100, one 1920 by 1200 display at 96 DPI. Both
Win32 and x64 passed Light and Dark runs. `dashboard-window` now inspects
the Windows accessibility name, role, enabled state and keyboard-focusable
state for ten controls across the workspace, Reception, Find and Settings.
The workspace and Settings actions are standard push buttons with custom
painting. A separate x64 native UI Automation check confirmed the control
types and focusability in both themes, and Invoke on the action buttons.
The managed `FromHandle` probe had returned a generic pane for Split; that
probe alone is not evidence of what a screen reader will announce.

The dark Search placeholder was difficult to read. The shortcut is now in
the measured label **Search (Ctrl+F)** and persists while typing. Checked
both dark About pages for visible version, platform, label and actions.

- [ ] On the installed candidate, verify Help, keyboard focus, F6, Tab and
  arrows, Enter, Escape, Ctrl+1/2/3 and F11 in both themes and High Contrast.
- [ ] Check that a matching lower-pane filter receives the whole block at the
  top, with no moving entry or reversed wrapped lines. Repeat with filters off.
  While reading an older row, verify arrivals preserve its viewport anchor.
- [ ] At 125%, 150%, 175% and 200% scale, check text size, clipping and focus
  when changing displays. Verify labels, state changes and errors with a
  screen reader, including while message text is covered.

## Message reader and Find

`receiver-native-paired-ending` opens the empty reader before synthetic
traffic. It checks focus on Refresh, an unchanged snapshot while messages
arrive, then the newest complete entry after Refresh. The native review
fixture also tests search with no matches, Enter from the list, navigation
limits, a pending query, returning to results, Escape and privacy. A
filtered-only replay exercises the other pane. At compact width it checks
that visible controls stay inside the window without intersecting, and
that interactive controls are at least 44 physical pixels on the test host.
It compares the read-only MSAA value with the display and checks GDI counts
over 80 font changes. These tests are not a screen-reader session.

- [ ] With a screen reader, open **Ctrl+Shift+M** with and without results.
  Verify the pane, position, name, text, unavailable actions and focus.
  Navigate using Alt+O and Alt+N. Confirm announcements after Refresh and
  verify that a new arrival alone does not interrupt reading.
- [ ] Move a long entry between displays and change text size from 100% to
  250%. Test selection, scrolling, focus visibility, High Contrast, theme
  changes, Results and closing back to the invoking control. Check that
  visual wraps do not introduce separate entries or lose the ending.

## Settings and configuration

`dashboard-window` exercises **General > Monitor logfile** in both themes
with a disposable profile. The name must survive reopening. An oversized entry
must show a validation error, a valid existing file must keep its contents,
and disabling the log must not require a new path.

In an isolated profile, set a custom log directory and verify that monitor,
filter and separate log names use that directory. Check a long valid name,
an oversized combined path and the unchanged entries of a multi-edit.
Cancelling or validating a separate destination must not change an existing
file. Use a disposable directory, never the operator's logs.

The Directory tab strip now fits the available client width after the
dialog is limited to the monitor work area. The 1024 by 768 synthetic desktop
reproduced the overflow; both native targets now pass keyboard page changes
and the focused Close button check there.

**About me > Updates and versions** is a themed native editor. The isolated
Win32 and x64 Light and Dark runs check that portable copies cannot opt in
and that the trust notice, check control and local status fit. In a registered
test installation check disabled versus enabled **Check now**, keyboard focus,
waiting during a recording or pending chain, cancellation, and persistence
across a restart. Use only a controlled candidate for an installation test.

The 12 December 2026 synthetic developer check exercised x64 and Win32 in
Light and Dark. Each run checked an owned, monitor-bounded Settings dialog,
nine native tabs, page-dependent height, keyboard navigation, startup and
theme draft reversion, no-result search, scrolling through many results,
and returning focus after a nested editor closes. The radio shortcut opens
the same dialog on the Radio tab. The main window must stay disabled while
Settings is active. The receiver continues running.

The isolated fixture opened General, Logfile, Backup, Columns, Scrollback,
Tray, Decoder, Radio, all three Directory pages, email, Apprise, transfer,
publishing, the five Data Outputs pages, Delivery Health, local dashboard and
Gateway. It did not send test messages or enter credentials. The optional
`PDW_TEST_UI_EVIDENCE` path enables synthetic captures and a pixel check for
dark radio labels in General, Publishing and Data Outputs. This check rejects
missing foreground text; it is not a contrast-ratio measurement. Keep the
path unset in noninteractive sessions that cannot paint window captures.

- [ ] Verify focus indication, selected states, names and announcements with
  assistive technology and Windows contrast themes. Include nested Cancel,
  an invalid rule and the unsaved-changes prompt.
- [ ] Repeat on mixed-DPI monitors. Tab to controls beyond the visible client
  area and verify they scroll into view without moving unrelated pages.

## Dashboard and history

`dashboard-window` uses a synthetic receiver in an isolated profile to check
the main title, About version and architecture, Settings page navigation,
light and dark setup flow, nested history window and local read API.
`tests/dashboard_browser.cjs` checks the embedded frontend with synthetic
results. Neither test establishes complete accessibility conformance.

The History fixture checks control containment, overlap and at least
44-pixel action targets at its initial size, 590 × 590 and 1040 × 748 in
the test environment. It also checks the modal owner, initial focus,
**Refresh** and **Apply** names, scrolling a 4,095-character detail, empty
and overlong paths, invalid days, a
changed purge destination, Cancel and applying a different retention period.
All profiles and visible messages in these tests are synthetic.

Chrome 159 exercised the two embedded builds at eight widths from 320 to
1366 CSS pixels per theme. The sampled text/background ratios were at least
8.11:1 in Light and 8.64:1 in Dark. The 320 by 200 forced-colours check
initially left Pause partly off screen. It now traverses eleven tab stops,
checks visible focus and 44-pixel targets, and checks the skip destination.
The covered state excludes the skip link, table and search field. This
viewport exercises reflow, not the browser's actual zoom control.

For the separate Windows Chrome zoom check, set `PDW_CHROME_ZOOM=1` when
running `tests/dashboard_browser.cjs`. The check uses a disposable browser
profile and the Chrome Appearance setting, not a CSS transform. On 12 December
2026 both native dashboard fixtures passed in Chrome 159 at 400% (320 by 200
CSS pixels, device pixel ratio 4, visual viewport scale 1). Forced colours,
keyboard focus, a 4,095-character unbroken message, filtering, Pause and
Hide/Show passed. This does not test native Windows contrast themes, a screen
reader or physical receiver activity.

- [ ] Confirm the painted Settings version and **About me** layout are legible.
- [ ] At standard and high DPI, verify the dashboard setup steps and status
  are fully visible. Verify Open dashboard remains unavailable until the
  saved listener is active. Test opening with the default browser.
- [ ] Use Alt+S, Alt+R and Alt+F in Message History. Verify the cleared form
  returns focus to Search. Confirm the status is announced on database error.
- [ ] With at least 201 synthetic records, use Alt+N and Alt+P during new
  arrivals. Verify list focus, stable page boundaries, CSV contents and
  Refresh. Move between different Windows scales with the filters wrapped.
- [ ] Use Alt+O from History. Check screen-reader names and the order of
  storage controls, validation messages, Escape and return focus. Decline
  purge at its default **No** and check that all rows remain.
- [ ] With a screen reader, navigate the desktop table and narrow cards.
  Check focus and announcements while paging, pausing and hiding the feed.
- [x] At 400% zoom and in forced colours, verify long unbroken messages,
  filters and keyboard focus in the Windows Chrome fixture.
- [ ] Confirm pausing and hiding do not affect physical capture.

## Predecessor automated and static evidence

These results were obtained before the v5.5.2 profile, About, and Capcode
routing changes. They are regression context only and must not be reported as
v5.5.2 acceptance:

- The Win32 resource compiler accepts all dialog templates.
- A static bounds pass found all non-combobox controls inside their declared
  dialog bounds.
- Every visible interactive resource button participates in keyboard tab
  order after the System Tray, Filter Options, and SMTP checkbox fixes.
- High Contrast state can refresh in both directions without replacing the
  selected System, Light, or Dark preference.
- Dialog centering uses and clamps to the owner monitor's working area.
- Delivery Health list columns scale from the active window DPI.
- A normal developer build places `PDW.pdf` beside the executable for F1 help.
- Manual and Windows `/startup` launches create the correctly titled,
  responsive main window.
- Native-window smoke automation keeps exactly one modeless Settings instance,
  moves between General, Appearance, and Signal & radio without closing it,
  routes a live-meter click to Signal & radio, and returns cleanly after a
  retained modal dialog closes.
- At 100% scale, the approved dark and light Settings layouts render at
  1000x720; dark compact/minimum relayout renders at 820x600 and 720x560 with
  all Signal & radio cards present and no stale text/button pixels.
- The main command bar remains 54 pixels high with all six icon labels visible,
  while Pane 1 begins at pixel 55, on the first settled frame, after a display
  change, and through repeated restore/maximize cycles.
- The merged General > Backup / Restore route keeps all 10 Settings
  destinations, opens an unclipped 769x440 dark dialog, disables Settings while
  modal, and restores Settings interaction when closed without changing data.

These checks reduce risk but do not mark the matrices below as passed.

## Display-scale matrix

Test each row at 100%, 125%, 150%, and 200%. Include a 1366 by 768 or smaller
effective workspace and, when available, movement between monitors with
different scale factors.

| Surface | 100% | 125% | 150% | 200% | Required result |
| --- | --- | --- | --- | --- | --- |
| Main panes, toolbar, signal indicators | [ ] | [ ] | [ ] | [ ] | No overlap, missing text, inaccessible pane, or stale layout after monitor movement. |
| Settings dialog | [ ] | [ ] | [ ] | [ ] | Every category and bottom action remains visible and keyboard reachable. |
| Radio and Signal Sources | [ ] | [ ] | [ ] | [ ] | Receiver list, source test, recording, replay, calibration, waveform and status remain usable. |
| Named local-input profile and endpoint status | [ ] | [ ] | [ ] | [ ] | The exact saved endpoint is identifiable; a missing endpoint produces a readable fail-closed prompt and never silently selects a microphone. |
| Screen Options and FLEX assembly row | [ ] | [ ] | [ ] | [ ] | The full compatibility wording and Group Mode relationship remain visible. |
| Data Outputs, all tabs | [ ] | [ ] | [ ] | [ ] | Tab pages, enable/permission controls, fields, test actions and OK/Cancel remain reachable. |
| Delivery Health | [ ] | [ ] | [ ] | [ ] | Columns, history, acknowledgement and close controls remain readable and reachable. |
| Publishing, FTP, Apprise and SMTP | [ ] | [ ] | [ ] | [ ] | Privacy text wraps; masked fields, status and all actions remain visible. |
| Filters and filter options | [ ] | [ ] | [ ] | [ ] | List, search, edit, labels, output and duplicate controls remain recognizable. |
| Capcode Directory and Message History | [ ] | [ ] | [ ] | [ ] | Search, paging, full-width rows, Export CSV, status, and close controls remain visible and reachable. |
| Local Gateway Outbox | [ ] | [ ] | [ ] | [ ] | Disabled-by-default state, path/retention/size controls, health counters, warnings, and synthetic-event actions remain visible and keyboard reachable. |
| Legacy input/custom audio and colour dialogs | [ ] | [ ] | [ ] | [ ] | Every legacy receiver, slicer and presentation option remains available. |
| About dialog and Settings About me | [ ] | [ ] | [ ] | [ ] | v6.0.0 identity, actual architecture, supported protocols, external-profile boundary, lawful-use text, credits, licence and project links remain readable and keyboard reachable. |

## Theme and contrast matrix

Repeat with at least one primary dialog left open while changing the state.

Also leave synthetic text visible in both message panes, allow the display to
turn off or lock the Windows session, then return without scrolling. Both panes
must immediately repaint the retained text. Repeat after minimize/restore and a
display-mode or DPI change.

| State | Main window | Settings | Data Outputs | Delivery Health | High Contrast off recovery |
| --- | --- | --- | --- | --- | --- |
| Follow Windows / light | [ ] | [ ] | [ ] | [ ] | [ ] |
| Follow Windows / dark | [ ] | [ ] | [ ] | [ ] | [ ] |
| Explicit Light | [ ] | [ ] | [ ] | [ ] | [ ] |
| Explicit Dark | [ ] | [ ] | [ ] | [ ] | [ ] |
| High Contrast enabled | [ ] | [ ] | [ ] | [ ] | N/A |

Required result: readable text and focus indication, no theme-stuck controls,
and turning High Contrast off restores the selected PDW theme.

## Keyboard-only matrix

Starting from the main window, complete each workflow with Tab, Shift+Tab,
arrow keys, Space, Enter, Escape, menu accelerators and F1 only:

- [ ] Open and close every Settings category without changing a value.
- [ ] Toggle and restore the System Tray checkboxes.
- [ ] Toggle and restore Enable filter file output.
- [ ] Toggle and restore SMTP and SMTP authentication.
- [ ] Traverse every Data Outputs tab without entering or transmitting data.
- [ ] Reach Publishing, FTP, Apprise and Delivery Health status/actions.
- [ ] In Message History, reach **Export CSV...** by Tab and Alt+X; cancel the
  native Save dialog and confirm focus returns to Export without creating a file.
- [ ] Open F1 help and Settings > Radio > Windows input volume; confirm current Windows routing.
- [ ] Open About from Help and Settings About me; confirm both show the same
  v6.0.0 identity and current architecture without clipping.
- [ ] With only synthetic/configuration data, verify the named profile's status
  identifies the intended CABLE Output endpoint. Treat this as identity/display
  evidence only; do not record the opaque machine endpoint ID.
- [ ] On a controlled machine with an unrelated default recording device, keep
  the saved target available through WASAPI while deliberately making its WinMM
  open fail. Verify the live source changes from **Local audio** to **Windows
  audio**, target-only synthetic samples reach the meter, and the unrelated
  default device is never captured. Record the forcing method and device setup.
- [ ] Make the saved endpoint unavailable and verify capture fails closed, with
  focus returned to an operator-selectable input action.
- [ ] Cancel each dialog and confirm settings remain unchanged.
- [ ] Save one reversible non-secret appearance setting and confirm it survives restart.

For Message History export, use synthetic non-sensitive rows. Confirm the
default `PDW-message-history-YYYYMMDD-HHMMSS.csv` name, `.csv` extension and
overwrite prompt; verify that Search, Protocol, and Filtered are honoured across
all matching pages without changing the displayed page. The resulting UTF-8
file must contain exactly these headings:

```text
Received,Protocol,Capcode,Name,Agency,Type,Message,Filter
```

Also verify commas, quotes, multiline text and non-ASCII text, a blank Message
when text was not retained, current Capcode Directory aliases, protected
formula-leading values, and an actionable failure with the previous destination
file preserved when replacement is blocked. Do not retain the exported test
file after acceptance.

## Acceptance record

10 August 2026, Windows development machine, 100% scale: the then-current
predecessor worktree passed the main-window and Settings Light/Dark image review, repeated
1000x720 -> 720x560 -> 1000x720 -> 820x600 relayout, single-instance Settings,
page switching, live-meter navigation, and modal return smoke. Content-free
captures are stored locally under `out\ui-*.png`. This record does not cover
live radio input, High Contrast, keyboard-only completion, other dialogs, or
125-200% scaling. The record was added in commit `8b017d25`; the exact tested
binary commit was not separately recorded, so it is predecessor context only.

10 August 2026 command-bar regression: initial and post-display/resize captures
show Source, Pause, Record, Filters, Clear, and Settings beneath their icons.
Geometry checks held the toolbar at 54 pixels and Pane 1 at y=55 through three
restore/maximize cycles. This closes the clipped-label/column-header overlap at
100% scale; other DPI levels remain open.
The record was added in commit `cf9c3472`; the exact tested binary commit was
not separately recorded.

10 August 2026 Live Input regression: explicit Light and Dark captures at
normal and maximized window sizes show a dedicated green quality percentage
between the waveform and peak track. Narrow-window rendering includes the
percentage in the primary meter text and suppresses waveform bars when there
is insufficient width, preventing the quality value from being obscured.
The record was added in commit `0106c5b5`; the exact tested binary commit was
not separately recorded.

10 August 2026 merged-backup regression: General > Backup / Restore rendered
at 769x440 in the Windows-following dark palette with all explanatory text and
actions visible. Native-window checks counted all 10 Settings destinations and
confirmed correct modal disable/re-enable behavior. Export and restore were not
run during this visual smoke; cryptographic round-trip and failure behavior are
covered by the configuration-backup core suite.
The record was introduced in commit `cf9c3472` and refined in `2b54a8bc`; the
exact tested binary commit was not separately recorded.

For each run record Windows version/build, display resolution, scale, monitor
arrangement, PDW commit, result, and a content-free defect description. A
failure remains open until the same matrix cell is repeated successfully on a
fixed build. Never attach operator INI files or private runtime artifacts.

## PDW v5.5.2 acceptance status

No v5.5.2 matrix cell is accepted yet. Fresh Win32 and x64 Light/Dark, compact,
keyboard, High Contrast, 125-200% DPI, About/Settings, installer profile,
stable-identity/WASAPI-fallback and missing-endpoint checks remain pending on the exact release
candidate. Use only synthetic or configuration-only evidence; the configured
Adelaide profile is not proof of live hardware or authorised FLEX reception.

This manual matrix remains a release gate. Reports may complete individual
cells only when they identify the exact release candidate, architecture and Windows environment and
contain no private traffic, recordings, endpoint IDs, credentials or settings.
