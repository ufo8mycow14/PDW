# Capcode Directory filters

The Capcode Directory is PDW's single persistent source for address descriptions and message
filter rules. The database is stored at the Message History path configured in Settings; history
capture may remain disabled while the directory and filters continue to work.

## Matching, display, and routing

- **Filter** sends a matching rule to PDW's lower Filtered panel. It is independent from output
  delivery: a rule can filter locally, deliver to selected outputs, or do both.
- A capcode rule with an empty **Filter by keywords** field matches the capcode alone.
- Enter one word to require that keyword. Put `+` between two to ten keywords to require every
  keyword, in any order. For example, `PR:1+Traffic` matches only messages containing both
  `PR:1` and `Traffic`. Matching ignores case.
- **Enable exact message match** changes the keyword test into a case-insensitive comparison of the
  complete pager message. Do not enable it for a `+` keyword expression.
- When several rules can match the same capcode, **Reject** rules are evaluated first. Among rules
  with the same reject state, PDW evaluates the most specific message condition first (exact, then
  multi-keyword, then single-keyword, then capcode-only).
- Existing legacy `&` expressions remain supported for compatibility.
- **Reject** is a hard discard. A matched message is not shown in either panel or repeated in the
  title/status area, and is not logged, archived, notified, or sent to an enabled output. When the
  existing rejected/blocked status option is enabled, PDW shows only a generic discard confirmation.
- **Monitor Only** keeps a match in the upper monitor instead of the filtered pane.
- **Filter** and **Monitor Only** are mutually exclusive because they select different panes.
- **Display name** is the one friendly label used by the live filter, history, outputs, and command
  arguments. There is no separate editable Filter label. **Agency in display** can hide the agency,
  place it before the display name, or place it after the display name.
- **Show display name**, **In monitor window & monitor logfile**, and **On a new line** control where
  the friendly display name is rendered.

## Per-rule outputs

**Send to enabled outputs** exposes Email, Apprise, Publishing, MQTT, SQLite, MySQL/ODBC, Telnet,
and Windows notification choices. Selecting a destination on a directory rule never enables it.
The corresponding destination and any required output-group/privacy acknowledgement must also be
enabled and configured in Settings. This two-step gate allows different capcodes to feed different
combinations of destinations without preventing the same rule from appearing in the lower Filtered
panel.

The optional separate CSV setting accepts up to three file paths. All three fields are functional:
each selected file receives the same matched row using the shared column selection. The shared
command-file switch applies the configured command to matching rules; the former duplicate
per-directory command checkbox has been removed.

The runtime still uses PDW's established protocol-specific matcher and display/logging paths. A
directory row is converted into an in-memory legacy filter; no decoder or slicer algorithm is
replaced. Changes are reloaded immediately after save, delete, import or explicit reload.

## CSV transfer

Import and Export use UTF-8 CSV. The first seven columns remain compatible with the original
Capcode Directory format: `protocol,address,display_name,agency,color,notes,enabled`. Additional
columns carry filter type, required keywords, legacy compatibility fields, `filter_enabled`, whether
explicit output routing is configured, the selected output bit mask, agency-label placement,
reject/exact/monitor settings, separate files, sound/colour selection, hit count and last-hit time.
The legacy `filter_label` column is still accepted and exported for older tools but is normalized to
`display_name`; when an older row has only a Filter Label, it becomes the Display name. Invalid rows
are rejected and reported. A previously disabled legacy row stays internally dormant until it is
deliberately edited and saved with the new controls.

When a search query is active in **Capcode Directory and Filters**, clicking
**Export CSV...** prompts whether to export the **entire** Capcode Directory
(recommended for backups) or only the currently listed search subset, and
reports the exact number of exported rows. Use **Copy capcode** (or `Ctrl+C` in
the directory list) to copy the selected capcode or keyword rule to the Windows
Clipboard.

Filtered and separate message CSV files use the operator-selected subset of:
`Capcode, Time, Date, Mode, Type, Bitrate, Message`.

## Exact URGMSG capcode matches

`scripts/New-PdwFilterCandidates.ps1` can match the [URGMSG public table](http://www.urgmsg.net/public.php)
against capcodes your receiver has actually seen. It copies the table's **filter name**, not its
message body. Capcodes must match digit for digit, including leading zeroes. If a table row
doesn't specify a protocol, the address must have been seen on exactly one of FLEX or POCSAG.
Conflicting names or agencies for a protocol/address pair are withheld. This mode doesn't
need message text, timestamps, or INC/D0 numbers.

Run this on the computer holding PDW's **Message History**, using an authorised saved HTML
table or CSV. For a CSV use `Capcode,Name`, optionally `Protocol,Agency`. In a mixed export
with a `source_url` column, only the public.php page on the www or bare URGMSG host is used.

```powershell
.\scripts\New-PdwFilterCandidates.ps1 -UrgmsgPublicTablePath .\public-table.csv `
    -HistoryDbPath "$env:LOCALAPPDATA\Programs\PDW\pdw-history.sqlite3" `
    -OutputPath "$env:USERPROFILE\Documents\pdw-filter-candidates.csv"
```

Use the database path configured in PDW if yours differs. The database is opened read-only
and only distinct protocols and capcodes are read. Alternatively supply `-MessagesCsvPath`
with a `Protocol,Capcode` history export instead of `-HistoryDbPath`. Review the resulting
CSV with **Capcode Directory and Filters → Add missing...**; generation never edits live rules.
Names in a historical snapshot may no longer be current.

With only the website, `-UrgmsgPublicTable` in place of `-UrgmsgPublicTablePath .\public-table.csv`
checks [the site's robots policy](http://www.urgmsg.net/robots.txt) before requesting the
fixed table. If you own the site and explicitly authorize the scan, add
`-UrgmsgPublicTableOwnerAuthorized` to bypass that policy check. This requests only the fixed
`/public.php` page; it does not switch to another URL or RSS feed. The table option is one-shot,
and no receiver information is sent. The site's HTTP transport means a live source is not
authenticated.

## Match messages when a reference has no capcode

`scripts/New-PdwFilterCandidates.ps1` compares your PDW Message History with named reference
messages. The **capcode and protocol come from your receiver**, not from numbers in a website's
text. The **filter name comes from the feed**. A match requires consistent dispatch details
and at least **80% text similarity**. Case and repeated whitespace
are ignored; similarity is 1 minus character edits divided by the longer message length. One
substitution, insertion or deletion counts as one edit. An 80% match is evidence, not proof that
a name is correct.

**What must agree:**

- If the message contains an **INC number** or **D0 case number**, the other copy must have the
  same value in the same field. Leading zeroes and letter prefixes count. Multiple different
  numbers of the same kind make a message ambiguous. A one-digit disagreement is not excused
  by an otherwise high text score.
- The generator recognises a **day-first date followed by a clock** (`27/11/26 14:05`) or a
  **labelled dispatch clock** (`Disp: 14:05`) inside the message. When both copies have one,
  the hour and minute must agree; seconds and dates must also agree when supplied by both.
  A matching dispatch clock allows up to **30 minutes** between feed and receiver timestamps,
  inclusive in either direction. Thus a delayed feed can still name a page. Change that bound
  with `-MaxFeedDelayMinutes` (0–120; zero disables the extension).
- Without two comparable embedded clocks, the original **±60-second** receive-time check
  applies (`-MatchWindowSeconds`). A shared INC/D0 alone never overrides a conflicting clock,
  a weak text match or multiple plausible receiver addresses. The CSV contains no dispatch
  times or incident numbers extracted by the matcher; the console reports aggregate counts only.

Use provider-authorised reference files; multiple CSVs and saved RSS files can be combined.
The former live RSS switch is disabled. To recheck updated local message-reference files,
add `-RefreshMinutes 10` and leave PowerShell open; stop it with Ctrl+C. It accumulates
evidence for that session only and installs no scheduled task.

```powershell
.\scripts\New-PdwFilterCandidates.ps1 -MessagesCsvPath .\history.csv `
    -ReferenceCsvPath .\named-feed.csv -ReferenceRssPath .\saved-feed.rss `
    -OutputPath .\review.csv
```

- Local history CSV: `Received,Protocol,Capcode,Message`; reference CSV: `Received,Name,Message`,
  optionally `Agency`. The reference does not need a capcode. Use text for leading-zero addresses.
  `Mode/Address/Text`, `Display_Name/Filter_Name/Title`, `Service` and `timestamp/pubDate` are also
  recognised. Reference CSVs may also call the name column `Filter` or `Label`.
  RSS 2.0 uses `pubDate/title/description` for time/name/message respectively.
- Use an explicit timestamp offset or UTC (for example, `2026-11-27T09:30:00+10:30`).
  A zone-less PDW history timestamp is UTC. For a reference CSV in Adelaide local time, specify
  `-ReferenceTimeZone 'Cen. Australia Standard Time'`; ambiguous or nonexistent local times are
  skipped. With that explicit timezone, a reference CSV can omit `Received` if its message
  contains a full dispatch date and clock. That reference must match a local embedded clock;
  a time of day alone cannot supply the missing date. No timezone or capcode is inferred
  from the message. For local CSVs missing the protocol,
  `-DefaultProtocol FLEX` or `POCSAG` is appropriate **only if independently known**.
- A reference that fits two local addresses or protocols is not assigned, even if one is closer.
  Conflicting names or agencies for the same candidate are withheld. Multiple feeds repeating
  one local message do not constitute additional evidence. Use `-MinimumObservations 2` to
  require two distinct local texts, `-MinimumMatchPercent 90` to raise the threshold, or
  `-MatchWindowSeconds` to adjust for a known clock difference. Exact numeric POCSAG (7-digit)
  and FLEX (7- or 9-digit) capcodes are supported.
- An already *labelled* local message CSV may also be used without any reference; this needs
  two distinct messages per name/address by default. That mode does **not** claim an independent
  feed match. Unnamed capcodes are not guessed from free text.
- [IncidentWatch](https://www.incidentwatch.com.au/terms) and
  [CFSScan](https://www.cfsscan.com/usage-and-privacy-2) restrict automated access. Their HTML
  live pages are not machine feeds for this tool. Use only exports those operators authorise
  for this purpose, not a saved scrape or an undocumented API.

The result is a private, UTF-8 Capcode Directory CSV, **not** a change to the live database.
It contains names and identifiers but not message bodies. Keep it out of public artefacts and
spreadsheet auto-formatting. Run again with a new output path for the next window;
`-ReplaceOutput` explicitly replaces an earlier result rather than accumulating it.
When Windows temporarily blocks replacement, the generator waits up to four
times (500 ms total) and checks the destination's candidate header again on
each attempt. A persistent lock or changed header stops the update. It never
deletes the previous CSV to force a replacement. Close the program holding
the file or choose another output path.

Review the names and use **Capcode Directory and Filters → Add missing...** in a build with
that button. It inserts new rules only and leaves existing names, dormant rules and counters
alone. Re-importing the same candidates does not duplicate the rules. **Import CSV...** is
a different operation: it can replace existing rows by address. On an older build, add reviewed
new entries manually rather than using that button as a substitute. Candidate filters select the
local Filtered panel and no per-rule output routes. Existing global actions, including the
operator's shared command-file setting, remain in force.

## Legacy migration

Fresh packages do not include `filters.ini`. At startup, if an older `filters.ini` exists, PDW merges
all readable legacy rules into the Capcode Directory. Equivalent rules are updated rather than
duplicated, while existing directory names, agencies, colours, notes and disabled state are retained.
A known generator pattern where the label was copied into the required message-text field is repaired
for capcode rules. After success, the original file is renamed to a unique `.migrated` backup; it is
never silently deleted. If import fails, the file remains unchanged and the directory is not
partially replaced. PDW records the successful migration, so an obsolete scheduled generator cannot
re-import a newly recreated `filters.ini` on later starts. Retire that scheduled task and use the
directory's CSV Import/Export controls for future bulk maintenance.

Encrypted configuration backups now contain the complete Capcode Directory CSV. Backups from the
older `filters.ini` format are recognized and migrated during restore.
