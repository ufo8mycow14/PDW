# Capcode directory, message history, and local dashboard

## Pager totals

The native activity strip counts complete pager messages accepted into the
current instance's panes. It excludes incomplete observations, playback,
non-pager modes and rejected or blocked traffic. A second pane or repeated
join does not add another count. An ordinary repeat admitted by the operator's
duplicate settings is still a delivery. A display-only join counts on completion,
not at the time of its first fragment. This is not a transmitter-side total.

The rolling period includes the current minute and the 1,439 preceding UTC
minutes. Yesterday and the previous day run between local midnights, including
23- and 25-hour days. For example, 95 yesterday after 100 the day before reads
**Down 5**. PDW withholds comparisons until it has both days. No observations
before counting started is different from a recorded day with zero decodes.

PDW checkpoints four days of minute counts beside its settings in
`pdw-pager-counts.dat` (numbered suffix for a channel worker). The file holds
no message content or recipient identifiers. A dirty checkpoint is normally
saved within five seconds and on clean shutdown. A crash may lose recent
counts. **Counts not saved** in Reception details means the counter is still
working in memory but the latest checkpoint failed. A backwards minute jump
starts a new baseline rather than reusing future buckets.

Without a usable checkpoint, the main instance can seed recent counts from
**already enabled** History. It reads grouped counts only, never enables
History and marks archive-derived periods with `~`. History retention,
filtering and display-only corrections can make that estimate differ from
the live counter. `95 in 4h30m` identifies an observed portion of a period;
`No data` is not a zero. To start afresh, close PDW before removing its
count file. Enabled History can seed it again at the next start.

## Directory and history

PDW now has one local SQLite archive for operator-maintained capcode names and,
when explicitly enabled, decoded-message history. Open **Filters > Capcode
directory** to add, search, import, or export mappings. A seven-digit number
beginning with `1` is common in paging systems, but PDW deliberately accepts
other numeric lengths used by its supported protocols. The raw decoded capcode
is never replaced by its display name.

The same editor is available from **Settings > Filters**. The directory table
stays in view while you switch tabs. Use **Rule details** to set the address,
name and match criteria. **Rule outputs and files** selects destinations and
separate CSV files for that rule. **Save or update** saves both rule pages.
**Filter settings** has its own **Apply settings** action for global options.
Changing tabs does not save or send anything. Destination services must also
be enabled separately. The tab layout does not change the CSV or API schema.

Each mapping can apply to one protocol or all protocols and can include a
display name, agency or service, colour, enabled state, and notes. Protocol-
specific mappings win over an all-protocol mapping. CSV import and export use
these columns:

```text
protocol,address,display_name,agency,color,notes,enabled
```

Open **View > Message history** to search or page through stored events.
Choose **Storage and retention** (**Alt+O**) to enable the local archive,
choose whether text may be retained and set a period of 1–3650 days.
**Apply** saves these options; **Cancel** discards drafts. **Purge expired**
is a separate confirmed operation using the days shown. It does not apply
other edits and cannot be undone by Cancel. Apply a changed database path
before purging. Blank paths, paths longer than 511 bytes and paths that do
not round-trip through the Windows profile encoding are rejected.
Disabling History also disables the dashboard but does not erase old rows.
History is disabled by default and message text is
also excluded by default. The database is `pdw-history.sqlite3` beside PDW
unless another path is selected. **Export CSV...** writes every message that
matches Search, Protocol, Received, Assembly and Filtered, not only the
currently displayed 200-row page. The UTF-8 CSV has these headings:

```text
Received,Protocol,Capcode,Name,Agency,Type,Message,Filter
```

**Ctrl+H** opens History. Select a row for its read-only detail, or enlarge the
window to display more results. Received uses the archive's UTC receipt time,
not the radio time shown on a delayed fragment. The desktop window takes the
cutoff on Refresh or filter change and keeps it for paging and export.
The review also remembers the last insertion, so even a late arrival with an
older timestamp cannot move rows between pages. The CSV
column order is unchanged. **Incomplete** includes rows marked fragmented;
**Joined** requires an assembled row that is not also marked fragmented. This
precedence also applies to older rows where both flags are set. Older builds did
not consistently mark missing starts, missing ends or numbered parts. The new
filters do not rewrite historical rows.

The exported values are the complete stored values rather than the clipped
ListView display. Name and Agency use the current enabled Capcode Directory
mapping at export time; they are not historical alias snapshots. Message is
blank for events recorded while **Store message text** was disabled. Values
that could be interpreted as spreadsheet formulas are exported as protected
text. Purging history does not delete the capcode directory. Selecting a row in
**Message History** and clicking **Open in Directory...** (or double-clicking
the row) opens **Capcode Directory and Filters** directly on the matching rule—or
pre-fills a new rule's protocol and capcode with focus on **Display name**—and
refreshes Message History aliases upon return. **Copy row** (or `Ctrl+C` in the
history list) copies the selected event as tab-separated UTF-8 text. Every opened
archive requires current Windows SQLite security
controls, disables trusted schema execution, extension loading, triggers,
views, and memory-mapped I/O, enables defensive and cell-size checks, and must
pass a bounded quick integrity check as its first SQL before PDW creates tables
or writes data. Invalid or corrupt database files are refused without being
repaired or replaced. PDW also stamps its archive application ID and schema
version; a valid SQLite file containing unrelated tables is rejected unchanged
instead of being converted into a PDW archive.

## Review a live or historical page

In the native history window, **Alt+S** focuses Search, **Alt+R** refreshes
the first page and **Alt+F** clears Search, Protocol, Received, Assembly and
Filtered together. **Alt+P** and **Alt+N** move between pages and focus the
list. On narrow windows, the protocol, time and assembly selectors move to
a second row. A failed query clears the old list and paging state.

Open **Outputs > Local live dashboard** to enable a read-only browser view.
Use **Message history... > Storage and retention** to configure the archive.
**Open dashboard** uses the actual listener, not an unsaved or inactive port.
The dashboard is disabled by default, requires message history, binds only to
`127.0.0.1`, and rejects Host headers other than `localhost` or `127.0.0.1` on
its configured port. It cannot accept remote connections or change PDW. The
GET-only endpoints are `/api/v1/messages`, `/api/v1/capcodes`, and `/health`.
The messages endpoint returns the fields actually retained by local history;
live-only routing metadata that is not stored is omitted rather than reported
with invented default values. Archive writes use a bounded best-effort queue.
On shutdown, PDW completes at most the write already in progress and discards
the queued tail so a locked archive cannot hold the application open.

The browser requests 50 rows initially; choose 25, 50, 100, 250 or 500.
Search matches addresses, protocol, type, retained message text, filter labels,
names and agencies. **Clear filters** keeps the page size. **Pause live** stops
automatic updates; searches, paging and manual refresh still work. **Older**
and **Newer** pause polling and keep the arrival boundary, even across Hide
and Show. **Refresh**, changing a filter or **Resume live** starts a new
review at the newest page. Live mode waits three seconds after a request finishes before polling
again. A newer search supersedes the previous request. Hidden tabs suspend
polling. A failed request is not reported as an empty archive.

**Hide screen** removes rendered rows, hides the search controls and suspends
requests in this tab. **Show screen** fetches the page again. This is only a
display aid: it does not authenticate the user, erase the archive, hide other
tabs, stop decoding or prevent other local programs from reading the API.

## API v1

Use the saved port on `127.0.0.1` (default `8090`). Only GET is supported.
Query strings use standard URL encoding. Keep real queries out of command
history, logs and issue reports. Responses have `Cache-Control: no-store`.

| Route | Inputs | Successful JSON |
| --- | --- | --- |
| `/health` | None | `status: "ok"` and `local_only: true` describe the listener, not database health. |
| `/api/v1/messages` | `limit` 1–500 (default 200), `offset` 0–100000000 (default 0), `q`, `protocol` prefix, `filtered=1`, `assembly=incomplete` or `joined`, `hours=1`, `24` or `168`, optional `review` | `version`, total matches before paging, `offset`, optional `review` and `events` ordered by descending received UTC then descending ID. |
| `/api/v1/capcodes` | Optional `q` | `version` and `capcodes` with directory metadata, enabled state and output routing. |

For example, requesting `/api/v1/messages?protocol=FLEX&limit=25&offset=0`
against an empty archive returns:

```json
{"version":1,"total":0,"offset":0,"events":[]}
```

Events contain `id`, `timestamp`, `source`, `address`, `address_name`, `agency`,
`alias_color`, `time`, `date`, `mode`, `message_type`, `bitrate`, `message`,
`filter_label`, `filtered`, `rejected`, `blocked_duplicate`, `fragmented` and
`assembled`. Text not retained is an empty string. Aliases are resolved at
query time, using the legacy directory label if its display name is empty.
Page parameters accept decimal digits only; missing, malformed or out-of-range
values use the corresponding defaults. No write or control endpoints are available.

For example, `/api/v1/messages?protocol=FLEX&assembly=incomplete&hours=1`
returns flagged FLEX rows received in the preceding hour. Without `review`,
each request uses the current clock and the original v1 response shape.
Omit `hours` or `assembly` or leave them empty for
no restriction on that field. Unsupported non-empty review filters return 400
rather than silently expanding the result. Internal archive errors are not sent
to the browser. Review [assembly rules](FLEX_FRAGMENTS.md) before interpreting
missing or joined rows.

### Paging while messages arrive

1. Request `/api/v1/messages?review=start&hours=24&limit=50` and keep the
   response's `review` string intact. Do not parse it as a number.
2. Request the next page with the same filters, `offset=50` and that string
   in place of `start`. Keep using it for earlier and later pages.
3. To include new arrivals, request `review=start` again at offset zero.

This optional marker fixes the insertion boundary and UTC reference time,
not an immutable copy of the archive. Directory edits and retention deletions
can still change results. No database cursor stays open between requests.
If the anchor row disappears or is reused for another event, the API returns
the ordinary archive error, not a different page. Refresh to retry. A review
started on an empty archive remains empty. Bare, blank, repeated or malformed
`review` parameters return HTTP 400. Treat markers as temporary local metadata,
not credentials, authorisation or a way to preserve deleted rows.

The API counts stored events, not physical transmissions or pane displays.
When a repeated join fills a missing pane, PDW does not insert a second
History record or change the original `filtered` value. Use Find in the
appropriate pane for that copy. `joinedNewPane` and `joinedSuppressed` are
local receiver diagnostics, not additions to the API v1 event schema.

For compatibility, an archive failure may return HTTP 200 with an `error`
field and an empty array. Check for `error` before reading counts or events.
Malformed requests return 400, non-local hosts 403, unknown paths 404 and
headers exceeding 8 KiB 431. The request target is limited to 2048 bytes.
`/` and `/index.html` use `/dashboard.js` and `/dashboard.css` embedded by
CMake; no working-directory files or third-party assets are served.

## Privacy

Capcodes, names, agencies, notes, and message text may identify people or
services. Only collect and retain data that you are authorised to monitor. The
existing publishing and data-output address masking also removes names and
agencies so an alias cannot defeat the privacy setting. A message-history CSV
is an unencrypted copy outside the SQLite retention and purge controls. Store,
share, and delete each exported file according to the applicable privacy and
records-handling requirements.
