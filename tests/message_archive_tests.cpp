#include "message_archive.h"

#include <windows.h>
#include <winsqlite/winsqlite3.h>

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

namespace
{
	_Post_satisfies_(condition)
	void Expect(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAILED: " << message << '\n';
			std::exit(1);
		}
	}

	const pdw::archive::CapcodeEntry* FindCapcode(
		const std::vector<pdw::archive::CapcodeEntry>& entries,
		const std::string& address)
	{
		for (std::vector<pdw::archive::CapcodeEntry>::const_iterator entry =
			entries.begin(); entry != entries.end(); ++entry)
			if (entry->address == address) return &*entry;
		return NULL;
	}

	void CheckReview(pdw::archive::MessageArchive& archive, const std::string& path)
	{
		using namespace pdw::archive;
		std::string error;
		MessageArchive writer;
		Expect(writer.Open(path, error), "independent synthetic arrival connection opens");
		HistoryQuery query;
		query.limit = 2;
		HistoryReview empty;
		std::vector<HistoryRow> rows;
		int total = 0;
		Expect(archive.QueryHistory(query, rows, total, error, &empty) && empty.through == 0 && !total,
			"a new empty review does not include future arrivals");
		const auto insert = [&](const char* id, const char* when) {
			pdw::publishing::PublishEvent event;
			event.id = id;
			event.message = std::string("Synthetic ") + id;
			event.timestamp = when;
			event.mode = "FLEX-A";
			event.filtered = event.assembled = true;
			Expect(writer.StoreEvent(event, true, error), "arrival between page requests commits");
		};
		const char* stamp = "2000-02-01T12:00:00.000Z";
		for (const char* id : {"old-b", "old-d", "old-c", "old-a"}) insert(id, stamp);
		HistoryReview review;
		Expect(archive.QueryHistory(query, rows, total, error, &review) && total == 4 && rows.size() == 2 &&
			rows[0].event.id == "old-d" && rows[1].event.id == "old-c", "first two ties sort by event ID, not insertion");
		const auto token = review.Token();
		Expect(review.through == 4 && review.revision == 101232736939504704ULL,
			"the anchor uses the latest inserted event and the same revision on either architecture");
		HistoryReview resumed;
		Expect(resumed.Parse(token) && resumed.Token() == token, "a review can be resumed with an exact clock");
		insert("newest", "2000-02-02T12:00:00.000Z");
		insert("old-cc", stamp);
		insert("delayed", "2000-01-31T12:00:00.000Z");
		Expect(archive.QueryHistory(query, rows, total, error, &empty) && !total && rows.empty(),
			"an initially empty review stays empty after inserts");
		query.offset = 2;
		Expect(archive.QueryHistory(query, rows, total, error, &resumed) && total == 4 && rows.size() == 2 &&
			rows[0].event.id == "old-b" && rows[1].event.id == "old-a" && resumed.Token() == token,
			"new, tied and backdated arrivals cannot shift the second page or total");
		query.protocol = "FLEX";
		query.assembly = AssemblyFilter::Joined;
		query.filteredOnly = true;
		query.search = "Synthetic";
		query.sinceUtc = "2000-01-01T12:00:00.000Z";
		Expect(archive.QueryHistory(query, rows, total, error, &review) && total == 4 && rows.size() == 2 &&
			rows[0].event.id == "old-b", "all filters share the same review fence");
		std::ostringstream csv;
		int count = 0;
		Expect(ExportHistoryCsv(path, query, csv, count, error, &review) && count == 4 &&
			csv.str().find("Synthetic old-d") != std::string::npos && csv.str().find("Synthetic old-a") != std::string::npos &&
			csv.str().find("Synthetic newest") == std::string::npos && csv.str().find("Synthetic old-cc") == std::string::npos &&
			csv.str().find("Synthetic delayed") == std::string::npos, "CSV includes every original match, not later arrivals");
		query.offset = 0;
		Expect(archive.QueryHistory(query, rows, total, error) && total == 7 && rows.front().event.id == "newest",
			"unanchored callers still see new arrivals");
		Expect(writer.PurgeHistory(1, count, error) && count == 7, "retention does not wait for the reader between pages");
		Expect(!archive.QueryHistory(query, rows, total, error, &review) && rows.empty() && !total && !error.empty(),
			"a purged review cannot present stale rows");
		for (const char* id : {"next-a", "next-b", "next-c", "next-d"}) insert(id, stamp);
		std::ostringstream stale;
		Expect(!archive.QueryHistory(query, rows, total, error, &review) && rows.empty() &&
			!ExportHistoryCsv(path, query, stale, count, error, &review) && !count && stale.str().empty(),
			"reused row numbers cannot silently redirect an old review or CSV export");
		review = {};
		Expect(archive.QueryHistory(query, rows, total, error, &review) && total == 4 && rows.front().event.id == "next-d",
			"refresh starts a new review after retention");
	}

	class FailingStreamBuffer : public std::streambuf
	{
	protected:
		virtual std::streamsize xsputn(const char*, std::streamsize) { return 0; }
		virtual int_type overflow(int_type = traits_type::eof()) { return traits_type::eof(); }
	};
}

static void CheckHistory(pdw::archive::MessageArchive& archive, const char* databasePath, std::string& error);

int main(int argc, char** argv)
{
	if (argc == 3 && std::string(argv[1]) == "--verify-repeat-history")
	{
		sqlite3* database = nullptr;
		Expect(sqlite3_open_v2(argv[2], &database, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK,
			"the isolated repeat history must exist");
		sqlite3_stmt* statement = nullptr;
		Expect(sqlite3_prepare_v2(database,
			"SELECT COUNT(*),SUM(assembled),SUM(filtered),SUM(fragmented),SUM(length(message)) FROM message_history",
			-1, &statement, nullptr) == SQLITE_OK, "read synthetic event totals");
		Expect(sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_int(statement, 0) == 3 &&
			sqlite3_column_int(statement, 1) == 2 && sqlite3_column_int(statement, 2) == 1 &&
			sqlite3_column_int(statement, 3) == 0 && sqlite3_column_int(statement, 4) == 0,
			"a display-only repeat must not create another history event or retain text");
		sqlite3_finalize(statement);
		sqlite3_close(database);
		return 0;
	}
	if (argc == 3 && std::string(argv[1]) == "--create-filter-fixture")
	{
		const HANDLE created = CreateFileA(argv[2], GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		Expect(created != INVALID_HANDLE_VALUE, "a routing fixture must not replace an existing database");
		CloseHandle(created);
		pdw::archive::MessageArchive directory;
		std::string failure;
		Expect(directory.Open(argv[2], failure), "synthetic routing directory opens");
		for (const char* address : {"0123456", "0123457"})
		{
			pdw::archive::CapcodeEntry route;
			route.protocol = "FLEX";
			route.address = address;
			route.filterType = pdw::archive::CAPCODE_FILTER_TYPE_FLEX;
			route.filterEnabled = true;
			route.showFilterLabel = false;
			Expect(directory.UpsertCapcode(route, failure), "synthetic lower-pane filter is saved");
		}
		directory.Close();
		return 0;
	}
	Expect(argc == 1, "unknown archive fixture command");
    // Live filter CSV and history export share this spreadsheet-facing boundary.
    for (const std::string& value : {std::string("=1+1"), std::string("+1"),
        std::string("-1"), std::string("@SUM(A1)"), std::string("  =1"),
        std::string("\tvalue"), std::string("\r\n=1")})
    {
        std::vector<std::string> cells;
        Expect(pdw::archive::ParseCsvLine(pdw::archive::SpreadsheetCsvEscape(value), cells) &&
            cells.size() == 1 && cells[0] == "'" + value,
            "spreadsheet-facing fields neutralise formulas and leading controls");
    }
    Expect(pdw::archive::SpreadsheetCsvEscape("plain text") == "plain text" &&
        pdw::archive::SpreadsheetCsvEscape("a,\"b\"") == "\"a,\"\"b\"\"\"",
        "ordinary message fields retain standard CSV formatting");
    Expect(pdw::archive::CsvEscape("=1+1") == "=1+1",
        "directory CSV retains raw values for configuration round trips");
	char temporaryFolder[MAX_PATH] = {};
	char databasePath[MAX_PATH] = {};
	Expect(GetTempPathA(_countof(temporaryFolder), temporaryFolder) != 0,
		"temporary folder available");
	Expect(GetTempFileNameA(temporaryFolder, "pda", 0, databasePath) != 0,
		"temporary archive path available");
	DeleteFileA(databasePath);

	// A valid but unrelated SQLite database is operator-owned data. Opening it
	// as an archive must fail without adding PDW tables or changing its content.
	sqlite3* unrelated = NULL;
	Expect(sqlite3_open(databasePath, &unrelated) == SQLITE_OK,
		"unrelated SQLite fixture opens");
	Expect(sqlite3_exec(unrelated,
		"CREATE TABLE sqliteData(value TEXT);INSERT INTO sqliteData VALUES('preserve me');",
		NULL, NULL, NULL) == SQLITE_OK, "unrelated SQLite fixture is populated");
	sqlite3_close(unrelated);
	pdw::archive::MessageArchive ownershipCheck;
	std::string ownershipError;
	Expect(!ownershipCheck.Open(databasePath, ownershipError),
		"unrelated SQLite database is rejected");
	pdw::archive::HistoryQuery unrelatedQuery;
	std::ostringstream unrelatedOutput;
	int unrelatedExported = -1;
	Expect(!pdw::archive::ExportHistoryCsv(databasePath, unrelatedQuery,
		unrelatedOutput, unrelatedExported, ownershipError) && unrelatedExported == 0,
		"CSV export rejects an unrelated SQLite database without claiming it");
	Expect(sqlite3_open(databasePath, &unrelated) == SQLITE_OK,
		"rejected SQLite fixture reopens");
	sqlite3_stmt* preserved = NULL;
	Expect(sqlite3_prepare_v2(unrelated,
		"SELECT value FROM sqliteData;", -1, &preserved, NULL) == SQLITE_OK &&
		sqlite3_step(preserved) == SQLITE_ROW &&
		std::string(reinterpret_cast<const char*>(sqlite3_column_text(preserved, 0))) == "preserve me",
		"unrelated SQLite content remains intact");
	sqlite3_finalize(preserved);
	sqlite3_close(unrelated);
	DeleteFileA(databasePath);

	sqlite3* versionOne = NULL;
	Expect(sqlite3_open(databasePath, &versionOne) == SQLITE_OK,
		"version-one Capcode Directory fixture opens");
	Expect(sqlite3_exec(versionOne,
		"PRAGMA application_id=1346656049;PRAGMA user_version=1;"
		"CREATE TABLE capcode_directory(protocol TEXT NOT NULL,address TEXT NOT NULL,display_name TEXT NOT NULL,"
		"agency TEXT NOT NULL,color INTEGER NOT NULL,notes TEXT NOT NULL,enabled INTEGER NOT NULL,updated_utc TEXT NOT NULL);"
		"INSERT INTO capcode_directory VALUES('POCSAG','1110001','Synthetic Legacy Unit','Synthetic Agency',13369344,'legacy mapping',1,'2026-08-11');"
		"INSERT INTO capcode_directory VALUES('POCSAG','1110002','Dormant Legacy Unit','Synthetic Agency',13369344,'disabled legacy mapping',0,'2026-08-11');",
		NULL, NULL, NULL) == SQLITE_OK, "version-one directory fixture is populated");
	sqlite3_close(versionOne);
	pdw::archive::MessageArchive migratedArchive;
	std::string migrationError;
	Expect(migratedArchive.Open(databasePath, migrationError, true), "restore opens legacy schema inside outer transaction");
	bool rollbackSafe = false;
	Expect(!migratedArchive.ReplaceCapcodesAtomically({}, [](std::string& failure) { failure = "synthetic credential failure"; return false; },
		migrationError, &rollbackSafe) && rollbackSafe, "credential failure also rolls back both legacy migrations");
	migratedArchive.Close();
	Expect(sqlite3_open(databasePath, &versionOne) == SQLITE_OK, "original schema reopens after failed restore");
	sqlite3_stmt* legacyCheck = NULL;
	Expect(sqlite3_prepare_v2(versionOne, "PRAGMA user_version;", -1, &legacyCheck, NULL) == SQLITE_OK &&
		sqlite3_step(legacyCheck) == SQLITE_ROW && sqlite3_column_int(legacyCheck, 0) == 1,
		"failed restore retains original schema version");
	sqlite3_finalize(legacyCheck);
	Expect(sqlite3_prepare_v2(versionOne, "SELECT COUNT(*) FROM capcode_directory WHERE notes LIKE '%legacy mapping';", -1, &legacyCheck, NULL) == SQLITE_OK &&
		sqlite3_step(legacyCheck) == SQLITE_ROW && sqlite3_column_int(legacyCheck, 0) == 2,
		"failed legacy restore retains original rows and fields");
	sqlite3_finalize(legacyCheck); sqlite3_close(versionOne);
	Expect(migratedArchive.Open(databasePath, migrationError),
		"version-one Capcode Directory migrates in place");
	std::vector<pdw::archive::CapcodeEntry> migratedRows;
	Expect(migratedArchive.ListCapcodes(std::string(), migratedRows, migrationError) &&
		migratedRows.size() == 2, "both active and dormant legacy rows migrate");
	const pdw::archive::CapcodeEntry* migratedActive = NULL;
	const pdw::archive::CapcodeEntry* migratedDormant = NULL;
	for (std::vector<pdw::archive::CapcodeEntry>::const_iterator row = migratedRows.begin();
		row != migratedRows.end(); ++row)
	{
		if (row->address == "1110001") migratedActive = &*row;
		if (row->address == "1110002") migratedDormant = &*row;
	}
	Expect(migratedActive && migratedActive->displayName == "Synthetic Legacy Unit" &&
		migratedActive->filterLabel == "Synthetic Legacy Unit" && migratedActive->matchText.empty() &&
		migratedActive->filterEnabled && !migratedActive->outputRoutingConfigured &&
		migratedActive->outputRoutes == 0,
		"existing directory mappings become capcode-only filter rules without a false text requirement");
	Expect(migratedDormant && !migratedDormant->enabled && !migratedDormant->filterEnabled &&
		!migratedDormant->outputRoutingConfigured && migratedDormant->outputRoutes == 0,
		"a disabled legacy directory row stays dormant after migration");
	migratedArchive.Close();
	DeleteFileA(databasePath);

	pdw::archive::MessageArchive archive;
	std::string error;
	const bool archiveOpened = archive.Open(databasePath, error);
	if (!archiveOpened) std::cerr << "archive open error: " << error << '\n';
	Expect(archiveOpened, "archive opens");
	Expect(pdw::archive::IsValidCapcode("1234567"), "seven digit capcode accepted");
	Expect(!pdw::archive::IsValidCapcode("12A4567"), "non-numeric capcode rejected");

	pdw::archive::CapcodeEntry capcode;
	capcode.protocol = "POCSAG";
	capcode.address = "1234567";
	capcode.displayName = "Station Alpha";
	capcode.agency = "Test Agency";
	capcode.notes = "Local test only";
	capcode.filterType = 2;
	capcode.matchText = "PR1+Traffic";
	capcode.filterLabel = "Legacy label that is replaced by Display name";
	capcode.reject = true;
	capcode.matchExactMessage = false;
	capcode.showFilterLabel = true;
	capcode.commandEnabled = true;
	capcode.monitorOnly = false;
	capcode.emailEnabled = true;
	capcode.filterEnabled = true;
	capcode.outputRoutes = PDW_OUTPUT_ROUTE_EMAIL | PDW_OUTPUT_ROUTE_MQTT |
		PDW_OUTPUT_ROUTE_WINDOWS;
	capcode.agencyLabelPosition = PDW_AGENCY_LABEL_AFTER;
	capcode.separateFileEnabled = true;
	capcode.separateFile1 = "alpha.csv";
	capcode.separateFile2 = "backup.csv";
	capcode.waveNumber = 4;
	capcode.labelColor = 7;
	capcode.hitCounter = 12;
	capcode.lastHitDate = "10-08-26";
	capcode.lastHitTime = "12:34:56";
	capcode.enabled = true;
	Expect(archive.UpsertCapcode(capcode, error), "capcode directory upsert succeeds");
	pdw::archive::CapcodeEntry invalidColor(capcode);
	invalidColor.color = 0x01000000UL;
	Expect(!archive.UpsertCapcode(invalidColor, error), "out-of-range capcode colour rejected");
	pdw::archive::CapcodeEntry emptyTextRule;
	emptyTextRule.filterType = 3;
	Expect(!archive.UpsertCapcode(emptyTextRule, error),
		"blank Text filter cannot accidentally match every decoded message");
	pdw::archive::CapcodeEntry conflictingKeywordMode(capcode);
	conflictingKeywordMode.id = 0;
	conflictingKeywordMode.matchExactMessage = true;
	Expect(!archive.UpsertCapcode(conflictingKeywordMode, error),
		"exact whole-message mode cannot silently reinterpret an all-keyword expression");
	pdw::archive::CapcodeEntry invalidKeywordMode(capcode);
	invalidKeywordMode.id = 0;
	invalidKeywordMode.matchText = "PR1++Traffic";
	Expect(!archive.UpsertCapcode(invalidKeywordMode, error),
		"an empty required-keyword term is rejected before the rule is saved");
	pdw::archive::CapcodeEntry conflictingPaneMode(capcode);
	conflictingPaneMode.id = 0;
	conflictingPaneMode.matchText = "Monitor";
	conflictingPaneMode.monitorOnly = true;
	conflictingPaneMode.filterEnabled = true;
	Expect(!archive.UpsertCapcode(conflictingPaneMode, error),
		"Filter and Monitor only cannot be persisted together");
	pdw::archive::CapcodeEntry found;
	Expect(archive.LookupCapcode("POCSAG-1200", "1234567", found, error),
		"protocol-specific alias matches decoded mode");
	Expect(found.displayName == "Station Alpha" && found.filterType == 2 &&
		found.matchText == "PR1+Traffic" && found.filterLabel == "Station Alpha" &&
		found.reject && !found.matchExactMessage && found.commandEnabled && !found.monitorOnly &&
		found.emailEnabled && found.separateFileEnabled && found.separateFile1 == "alpha.csv" &&
		found.separateFile2 == "backup.csv" && found.waveNumber == 4 && found.labelColor == 7 &&
		found.hitCounter == 12 && found.lastHitDate == "10-08-26" && found.lastHitTime == "12:34:56" &&
		found.filterEnabled && found.outputRoutingConfigured &&
		found.outputRoutes == capcode.outputRoutes && found.agencyLabelPosition == PDW_AGENCY_LABEL_AFTER,
		"directory matching, display, and output-routing fields round trip");
	Expect(archive.UpdateCapcodeRuntimeState(found.id, 13, "11-08-26", "01:02:03", error),
		"directory hit-counter state updates");
	std::vector<pdw::archive::MessageArchive::CapcodeRuntimeStateUpdate> batchUpdates;
	batchUpdates.push_back(pdw::archive::MessageArchive::CapcodeRuntimeStateUpdate(found.id, 17, "12-08-26", "04:05:06"));
	batchUpdates.push_back(pdw::archive::MessageArchive::CapcodeRuntimeStateUpdate(9999999, 1, "12-08-26", "04:05:07"));
	Expect(archive.UpdateCapcodeRuntimeStates(batchUpdates, error),
		"batched runtime state update commits in one transaction");
	Expect(archive.LookupCapcode("POCSAG-1200", "1234567", found, error) &&
		found.hitCounter == 17 && found.lastHitDate == "12-08-26" && found.lastHitTime == "04:05:06",
		"batched runtime state update persists updated hit state");

	pdw::archive::CapcodeEntry secondRule(capcode);
	secondRule.id = 0;
	secondRule.matchText = "Medical";
	secondRule.filterLabel = "Ignored legacy label";
	secondRule.reject = false;
	secondRule.matchExactMessage = true;
	Expect(archive.UpsertCapcode(secondRule, error),
		"multiple text rules can share one protocol and capcode");
	std::vector<pdw::archive::CapcodeEntry> directoryRows;
	Expect(archive.ListCapcodes("Station Alpha", directoryRows, error) && directoryRows.size() == 2,
		"directory lists both same-capcode rules without collapsing them");
	std::ostringstream directoryCsv;
	Expect(pdw::archive::WriteCapcodeDirectoryCsv(directoryRows, directoryCsv, error),
		"expanded directory exports as CSV");
	std::vector<pdw::archive::CapcodeEntry> parsedDirectory;
	int rejectedDirectoryRows = 0;
	std::istringstream directoryInput(directoryCsv.str());
	Expect(pdw::archive::ReadCapcodeDirectoryCsv(directoryInput, parsedDirectory,
		rejectedDirectoryRows, error) && rejectedDirectoryRows == 0 && parsedDirectory.size() == 2 &&
		parsedDirectory[0].filterType == 2 && !parsedDirectory[0].filterLabel.empty() &&
		parsedDirectory[0].outputRoutingConfigured,
		"expanded directory CSV round trips all rule columns");
	{
		pdw::archive::CapcodeEntry formulaEntry;
		formulaEntry.protocol = "POCSAG";
		formulaEntry.address = "5555555";
		formulaEntry.displayName = "=cmd|'/c calc'!A0";
		formulaEntry.agency = "+agency";
		formulaEntry.notes = "\t@note\rline";
		formulaEntry.matchText = "-term";
		std::ostringstream safeCsv, rawCsv;
		Expect(pdw::archive::WriteCapcodeDirectoryCsv({formulaEntry}, safeCsv, error) &&
			pdw::archive::WriteCapcodeDirectoryCsv({formulaEntry}, rawCsv, error, false),
			"directory CSV writes in both spreadsheet-safe and raw backup modes");
		std::vector<pdw::archive::CapcodeEntry> parsedSafe, parsedRaw;
		int rejSafe = 0, rejRaw = 0;
		std::istringstream safeIn(safeCsv.str()), rawIn(rawCsv.str());
		Expect(pdw::archive::ReadCapcodeDirectoryCsv(safeIn, parsedSafe, rejSafe, error) &&
			rejSafe == 0 && parsedSafe.size() == 1 &&
			parsedSafe[0].displayName == "'=cmd|'/c calc'!A0" &&
			parsedSafe[0].agency == "'+agency" &&
			parsedSafe[0].notes == "'\t@note\rline" &&
			parsedSafe[0].matchText == "'-term",
			"default directory CSV export neutralizes spreadsheet formulas (CWE-1236)");
		Expect(pdw::archive::ReadCapcodeDirectoryCsv(rawIn, parsedRaw, rejRaw, error) &&
			rejRaw == 0 && parsedRaw.size() == 1 &&
			parsedRaw[0].displayName == formulaEntry.displayName &&
			parsedRaw[0].agency == formulaEntry.agency &&
			parsedRaw[0].notes == formulaEntry.notes &&
			parsedRaw[0].matchText == formulaEntry.matchText,
			"explicit raw directory CSV mode preserves exact backup round trips");
	}
	std::vector<pdw::archive::CapcodeEntry> importExisting(directoryRows);
	pdw::archive::CapcodeEntry unrelatedCapcode;
	unrelatedCapcode.id = 30;
	unrelatedCapcode.protocol = "FLEX";
	unrelatedCapcode.address = "8888888";
	unrelatedCapcode.displayName = "Unchanged";
	importExisting.push_back(unrelatedCapcode);
	std::vector<pdw::archive::CapcodeEntry> importRows;
	pdw::archive::CapcodeEntry update(capcode);
	update.id = 0;
	update.protocol = "FLEX";
	update.displayName = "First CSV value";
	importRows.push_back(update);
	update.displayName = "Final CSV value";
	importRows.push_back(update);
	pdw::archive::CapcodeEntry added(update);
	added.address = "9999999";
	added.displayName = "New first value";
	importRows.push_back(added);
	added.displayName = "New final value";
	importRows.push_back(added);
	std::vector<pdw::archive::CapcodeEntry> mergedImport;
	pdw::archive::CapcodeImportStats importStats;
	pdw::archive::MergeCapcodeDirectoryImport(importExisting, importRows,
		mergedImport, importStats);
	const pdw::archive::CapcodeEntry* updatedImport =
		FindCapcode(mergedImport, "1234567");
	const pdw::archive::CapcodeEntry* addedImport =
		FindCapcode(mergedImport, "9999999");
	Expect(mergedImport.size() == 3 && importStats.added == 1 &&
		importStats.updated == 1 && importStats.duplicatesDiscarded == 3,
		"CSV import collapses existing and in-file duplicate capcodes");
	Expect(updatedImport && updatedImport->displayName == "Final CSV value" &&
		updatedImport->protocol == "FLEX" && addedImport &&
		addedImport->displayName == "New final value" &&
		FindCapcode(mergedImport, "8888888") != NULL,
		"CSV import updates matching capcodes, keeps the final CSV row, and preserves unrelated entries");
	Expect(updatedImport->id == importExisting[0].id,
		"CSV replacement retains the first existing database identity");
	{
		pdw::archive::CapcodeEntry pocsag;
		pocsag.protocol = "POCSAG";
		pocsag.address = "1234567";
		pocsag.displayName = "Updated must be ignored";
		pocsag.filterType = 0;
		pocsag.outputRoutes = PDW_OUTPUT_ROUTE_EMAIL;
		pdw::archive::CapcodeEntry flex(pocsag);
		flex.protocol = "FLEX";
		flex.filterType = pdw::archive::CAPCODE_FILTER_TYPE_FLEX;
		pdw::archive::CapcodeEntry longFlex(flex);
		longFlex.address = "123456789";
		pdw::archive::CapcodeEntry invalid(flex);
		invalid.address = "12345?7";
		pdw::archive::CapcodeEntry unsupported(flex);
		unsupported.protocol = "ERMES";
		unsupported.filterType = pdw::archive::CAPCODE_FILTER_TYPE_ERMES;
		pdw::archive::CapcodeEntry disabled(flex);
		disabled.address = "7654321";
		disabled.enabled = false;
		pdw::archive::CapcodeEntry rejected(flex);
		rejected.address = "7654322";
		rejected.reject = true;
		pdw::archive::CapcodeEntry monitorOnly(flex);
		monitorOnly.address = "7654323";
		monitorOnly.monitorOnly = true;
		pdw::archive::CapcodeEntry filterDisabled(flex);
		filterDisabled.address = "7654324";
		filterDisabled.filterEnabled = false;
		std::vector<pdw::archive::CapcodeEntry> source;
		source.push_back(pocsag);
		source.push_back(pocsag);
		source.push_back(flex);
		source.push_back(longFlex);
		source.push_back(invalid);
		source.push_back(unsupported);
		source.push_back(disabled);
		source.push_back(rejected);
		source.push_back(monitorOnly);
		source.push_back(filterDisabled);
		std::vector<pdw::archive::CapcodeEntry> candidates;
		pdw::archive::CapcodeAddMissingStats stats;
		pdw::archive::PrepareMissingCapcodeImport(source, candidates, stats);
		Expect(candidates.size() == 3 && stats.skippedExisting == 1 &&
			stats.skippedUnsupported == 6,
			"missing-only preparation accepts numeric POCSAG and both FLEX display lengths");
		Expect(candidates[0].protocol == "POCSAG" &&
			candidates[0].filterType == pdw::archive::CAPCODE_FILTER_TYPE_POCSAG &&
			candidates[1].protocol == "FLEX" &&
			candidates[2].address == "123456789",
			"missing-only candidates retain protocol identity, including same-address POCSAG and FLEX");
		for (std::vector<pdw::archive::CapcodeEntry>::const_iterator item = candidates.begin();
			item != candidates.end(); ++item)
			Expect(item->filterEnabled && item->outputRoutingConfigured && item->outputRoutes == 0 &&
				!item->reject && !item->monitorOnly && !item->commandEnabled &&
				!item->separateFileEnabled && item->separateFile1.empty() &&
				item->hitCounter == 0 && item->lastHitDate.empty() && item->lastHitTime.empty(),
				"missing-only preparation forces output-free capcode filters with no runtime state");
		pdw::archive::CapcodeEntry generatedEntry;
		generatedEntry.protocol = "POCSAG";
		generatedEntry.address = "7654325";
		generatedEntry.displayName = "Generated candidate";
		generatedEntry.filterType = 0;
		std::ostringstream generatedFeed;
		Expect(pdw::archive::WriteCapcodeDirectoryCsv(
			std::vector<pdw::archive::CapcodeEntry>(1, generatedEntry),
			generatedFeed, error), "generator-shaped CSV writes");
		const std::string generatedText = generatedFeed.str();
		const std::size_t headerEnd = generatedText.find('\n');
		std::vector<std::string> generatedHeader;
		Expect(headerEnd != std::string::npos &&
			pdw::archive::ParseCsvLine(generatedText.substr(0, headerEnd), generatedHeader) &&
			generatedHeader.size() == 29,
			"generator-shaped CSV uses the native 29-column header");
		std::istringstream generatedInput(generatedText);
		std::vector<pdw::archive::CapcodeEntry> parsedGenerated;
		int malformedGenerated = 0;
		Expect(pdw::archive::ReadCapcodeDirectoryCsv(generatedInput, parsedGenerated,
			malformedGenerated, error) && malformedGenerated == 0 &&
			parsedGenerated.size() == 1 && parsedGenerated[0].filterType == 0,
			"modern 29-column generator CSV parses with Auto type and explicit POCSAG protocol");
		std::vector<pdw::archive::CapcodeEntry> generatedCandidates;
		pdw::archive::CapcodeAddMissingStats generatedStats;
		pdw::archive::PrepareMissingCapcodeImport(parsedGenerated, generatedCandidates, generatedStats);
		Expect(generatedCandidates.size() == 1 &&
			generatedCandidates[0].filterType == pdw::archive::CAPCODE_FILTER_TYPE_POCSAG,
			"generator Auto type normalizes to its protocol-specific runtime filter");
	}
	{
		std::vector<pdw::archive::CapcodeEntry> existing, incoming, result;
		for (int index = 0; index < 4000; ++index)
		{
			pdw::archive::CapcodeEntry row;
			row.id = index + 1;
			row.address = "Cap-" + std::to_string(index);
			row.displayName = "Existing";
			existing.push_back(row);
			row.id = 0;
			row.address = "cap-" + std::to_string(index + 2000);
			row.displayName = "Imported";
			incoming.push_back(row);
		}
		pdw::archive::CapcodeEntry blank;
		blank.id = 7000;
		existing.insert(existing.begin() + 1, blank);
		existing.push_back(existing[0]);
		incoming.push_back(incoming[0]);
		incoming.back().displayName = "Final value";
		incoming.push_back(blank);
		pdw::archive::CapcodeImportStats stats;
		pdw::archive::MergeCapcodeDirectoryImport(existing, incoming, result, stats);
		Expect(result.size() == 6002 && stats.added == 2001 && stats.updated == 2000 &&
			stats.duplicatesDiscarded == 2, "large import counts duplicates, updates and blank rows");
		Expect(result[0].address == "Cap-0" && result[1].address.empty() &&
			result[2001].address == "cap-2000" && result[2001].id == 2001 &&
			result[2001].displayName == "Final value" &&
			result[4001].address == "cap-4000" && result[4001].id == 0 &&
			result.back().address.empty(),
			"large import keeps stable order, case-insensitive matching, IDs and blank rows");
	}
	std::istringstream legacyDisabledDirectory(
		"protocol,address,display_name,agency,color,notes,enabled,filter_type,match_text,filter_label,"
		"reject,match_exact,show_label,command_enabled,monitor_only,email_enabled,separate_file_enabled,"
		"separate_file_1,separate_file_2,separate_file_3,wave_number,label_color,hit_counter,last_hit_date,last_hit_time\r\n"
		"POCSAG,7654321,,Dormant Agency,13369344,legacy disabled,0,2,,Dormant Label,1,0,1,0,1,1,1,dormant.csv,,,0,0,0,,\r\n");
	Expect(pdw::archive::ReadCapcodeDirectoryCsv(legacyDisabledDirectory, parsedDirectory,
		rejectedDirectoryRows, error) && rejectedDirectoryRows == 0 && parsedDirectory.size() == 1 &&
		!parsedDirectory[0].enabled && !parsedDirectory[0].filterEnabled &&
		!parsedDirectory[0].outputRoutingConfigured && parsedDirectory[0].emailEnabled &&
		parsedDirectory[0].outputRoutes == PDW_OUTPUT_ROUTE_EMAIL && parsedDirectory[0].reject &&
		parsedDirectory[0].monitorOnly && parsedDirectory[0].separateFileEnabled &&
		parsedDirectory[0].displayName == "Dormant Label",
		"legacy CSV keeps disabled actions dormant, preserves Email semantics, and rescues a blank Display name");
	std::istringstream invalidDirectory(
		"protocol,address,display_name,agency,color,notes,enabled,filter_type\r\nPOCSAG,123,Name,,999999999999999999999,,1,2\r\n");
	Expect(pdw::archive::ReadCapcodeDirectoryCsv(invalidDirectory, parsedDirectory,
		rejectedDirectoryRows, error) && rejectedDirectoryRows == 1 && parsedDirectory.empty(),
		"overflowing directory numeric fields are rejected safely");

	CheckHistory(archive, databasePath, error);
	std::cout << "Message archive tests passed\n";
	return 0;
}

static void CheckHistory(pdw::archive::MessageArchive& archive, const char* databasePath, std::string& error)
{
	pdw::publishing::PublishEvent event;
	event.id = "archive-test-event";
	event.timestamp = "2026-08-10T01:02:03.004Z";
	event.source = "PDW archive test";
	event.address = "1234567";
	event.mode = "POCSAG-1200";
	event.messageType = "ALPHA";
	event.message = "Local searchable message";
	event.filtered = true;
	Expect(archive.StoreEvent(event, true, error), "history event stores");
	Expect(archive.StoreEvent(event, true, error), "duplicate event insert is idempotent");

	pdw::archive::HistoryQuery query;
	query.search = "Station Alpha";
	query.filteredOnly = true;
	std::vector<pdw::archive::HistoryRow> rows;
	int total = 0;
	Expect(archive.QueryHistory(query, rows, total, error), "history query succeeds");
	Expect(total == 1 && rows.size() == 1, "history returns one idempotent event");
	Expect(rows[0].displayName == "Station Alpha" && rows[0].event.message == event.message,
		"history joins current directory alias and retained message");

	pdw::publishing::PublishEvent underscoreEvent(event);
	underscoreEvent.id = "archive-underscore-1";
	underscoreEvent.message = "UNIT SWNG_SW11 RESPOND";
	Expect(archive.StoreEvent(underscoreEvent, true, error), "underscore event stores");
	pdw::publishing::PublishEvent nonMatchingWildcard(event);
	nonMatchingWildcard.id = "archive-underscore-2";
	nonMatchingWildcard.message = "UNIT SWNGXSW11 RESPOND";
	Expect(archive.StoreEvent(nonMatchingWildcard, true, error), "wildcard decoy event stores");
	pdw::archive::HistoryQuery literalWildcardQuery;
	literalWildcardQuery.search = "SWNG_SW11";
	std::vector<pdw::archive::HistoryRow> wildcardRows;
	int wildcardTotal = 0;
	Expect(archive.QueryHistory(literalWildcardQuery, wildcardRows, wildcardTotal, error) &&
		wildcardTotal == 1 && wildcardRows.size() == 1 && wildcardRows[0].event.id == "archive-underscore-1",
		"underscore in history search matches literally rather than as single-char SQL wildcard");

	std::vector<std::string> fields;
	Expect(pdw::archive::ParseCsvLine("POCSAG,1234567,\"Station, Alpha\"", fields) &&
		fields.size() == 3 && fields[2] == "Station, Alpha", "CSV quoted value parses");
	std::istringstream multilineCsv(
		"protocol,address,display_name,agency,color,notes,enabled\r\n"
		"POCSAG,1234567,Station Alpha,Test,13369344,\"first line\r\nsecond line\",1\r\n");
	std::string csvRecord;
	Expect(pdw::archive::ReadCsvRecord(multilineCsv, csvRecord) ==
		pdw::archive::CSV_RECORD_COMPLETE, "CSV header logical record reads");
	Expect(pdw::archive::ReadCsvRecord(multilineCsv, csvRecord) ==
		pdw::archive::CSV_RECORD_COMPLETE &&
		pdw::archive::ParseCsvLine(csvRecord, fields) && fields.size() == 7 &&
		fields[5] == "first line\r\nsecond line",
		"exported multiline notes import as one logical CSV record");

	pdw::archive::CapcodeEntry exportAlias;
	exportAlias.address = "1110002";
	exportAlias.displayName = "Generic directory entry";
	Expect(archive.UpsertCapcode(exportAlias, error), "generic alias predates protocol-specific alias");
	exportAlias.protocol = "FLEX";
	exportAlias.color = RGB(17, 51, 85);
	exportAlias.displayName = " \t=Formula Name";
	exportAlias.agency = std::string("Agency, \"West\" ") + "\xE2\x82\xAC";
	Expect(archive.UpsertCapcode(exportAlias, error),
		"CSV export alias upsert succeeds");

	for (int index = 0; index < 501; ++index)
	{
		char id[64] = {};
		char message[64] = {};
		std::snprintf(id, sizeof(id), "export-bulk-%04d", index);
		std::snprintf(message, sizeof(message), "bulk export row %04d", index);
		pdw::publishing::PublishEvent bulk;
		bulk.id = id;
		bulk.timestamp = "2026-08-09T00:00:00.000Z";
		bulk.source = "PDW archive export test";
		bulk.address = "1110002";
		bulk.time = "09:00:00";
		bulk.date = "2026-08-09";
		bulk.mode = "FLEX-A";
		bulk.messageType = "ALPHA";
		bulk.bitrate = "1600";
		bulk.message = message;
		bulk.filterLabel = "export filter";
		bulk.filtered = true;
		Expect(archive.StoreEvent(bulk, true, error),
			"bulk CSV export event stores");
	}

	pdw::publishing::PublishEvent edge;
	edge.id = "export-edge";
	edge.timestamp = "2026-08-10T00:00:00.000Z";
	edge.source = "PDW archive export test";
	edge.address = "1110002";
	edge.mode = "FLEX-A";
	edge.messageType = " +ALPHA";
	edge.message = " \t=\"bulk export, quoted\"\r\nsecond line";
	edge.filterLabel = "\t@filter";
	edge.filtered = true;
	Expect(archive.StoreEvent(edge, true, error), "edge CSV export event stores");

	pdw::publishing::PublishEvent orderA(edge);
	orderA.id = "export-order-a";
	orderA.timestamp = "2026-08-11T00:00:00.000Z";
	orderA.messageType = "ALPHA";
	orderA.message = "bulk export order A";
	orderA.fragmented = true;
	orderA.filterLabel = "\tplain filter";
	Expect(archive.StoreEvent(orderA, true, error), "first tied CSV export event stores");
	pdw::publishing::PublishEvent orderB(orderA);
	orderB.id = "export-order-b";
	orderB.message = "bulk export order B";
	orderB.fragmented = false;
	orderB.assembled = true;
	Expect(archive.StoreEvent(orderB, true, error), "second tied CSV export event stores");
	pdw::archive::HistoryQuery tiedOrderQuery;
	tiedOrderQuery.search = "bulk export order";
	tiedOrderQuery.protocol = "FLEX";
	tiedOrderQuery.filteredOnly = true;
	std::vector<pdw::archive::HistoryRow> tiedOrderRows;
	int tiedOrderTotal = 0;
	Expect(archive.QueryHistory(tiedOrderQuery, tiedOrderRows, tiedOrderTotal, error) &&
		tiedOrderTotal == 2 && tiedOrderRows.size() == 2 &&
		tiedOrderRows[0].event.id == "export-order-b" &&
		tiedOrderRows[1].event.id == "export-order-a",
		"interactive history and CSV export use the same stable tie ordering");
	for (const bool partial : {true, false})
	{
		pdw::archive::HistoryQuery review;
		review.assembly = partial ? pdw::archive::AssemblyFilter::Incomplete : pdw::archive::AssemblyFilter::Joined;
		review.sinceUtc = orderA.timestamp;
		const auto& expected = partial ? orderA : orderB;
		Expect(archive.QueryHistory(review, rows, total, error) && total == 1 && rows.size() == 1 &&
			rows.front().event.id == expected.id, "inclusive UTC threshold and assembly filter select one row");
		std::ostringstream selection;
		int selectedCount = 0;
		Expect(pdw::archive::ExportHistoryCsv(databasePath, review, selection, selectedCount, error) &&
			selectedCount == 1 && selection.str().find(expected.message) != std::string::npos,
			"assembly and time filters apply to CSV and interactive history equally");
		review.sinceUtc = "2026-08-11T00:00:00.001Z";
		Expect(archive.QueryHistory(review, rows, total, error) && total == 0 && rows.empty(),
			"history excludes rows before the requested start");
	}
	pdw::archive::HistoryQuery pageQuery;
	pageQuery.search = "bulk export";
	pageQuery.protocol = "FLEX";
	pageQuery.filteredOnly = true;
	pageQuery.limit = 501;
	const ULONGLONG pageStart = GetTickCount64();
	for (int repeat = 0; repeat < 20; ++repeat)
	{
		Expect(archive.QueryHistory(pageQuery, rows, total, error) && total == 504 && rows.size() == 500,
			"history limits each full page and counts all matching records");
		for (const auto& row : rows)
			Expect(row.displayName == exportAlias.displayName && row.agency == exportAlias.agency &&
				row.color == exportAlias.color, "history uses most specific enabled name, agency and colour");
	}
	std::cout << "20 x 500 history rows: " << (GetTickCount64() - pageStart) << " ms\n";
	pageQuery.offset = 500;
	Expect(archive.QueryHistory(pageQuery, rows, total, error) && total == 504 && rows.size() == 4 &&
		rows.back().event.id == "export-bulk-0000", "history last page contains the remaining rows");
	pageQuery.offset = 504;
	Expect(archive.QueryHistory(pageQuery, rows, total, error) && total == 504 && rows.empty(),
		"history offsets past the last row retain the total");

	pdw::publishing::PublishEvent excluded(edge);
	excluded.id = "export-excluded-protocol";
	excluded.mode = "POCSAG-1200";
	excluded.message = "bulk export wrong protocol";
	Expect(archive.StoreEvent(excluded, true, error), "protocol-excluded CSV event stores");
	pdw::archive::HistoryQuery fallback;
	fallback.search = "bulk export wrong protocol";
	Expect(archive.QueryHistory(fallback, rows, total, error) && total == 1 && rows.size() == 1 &&
		rows.front().displayName == "Generic directory entry" && rows.front().agency.empty(),
		"history falls back to the generic mapping outside the specific protocol");
	excluded.id = "export-excluded-filtered";
	excluded.mode = "FLEX-A";
	excluded.filtered = false;
	excluded.message = "bulk export unfiltered";
	Expect(archive.StoreEvent(excluded, true, error), "filtered-excluded CSV event stores");
	excluded.id = "export-excluded-search";
	excluded.filtered = true;
	excluded.message = "unrelated message";
	Expect(archive.StoreEvent(excluded, true, error), "search-excluded CSV event stores");
	pdw::archive::HistoryQuery allRows;
	allRows.limit = 1;
	Expect(archive.QueryHistory(allRows, rows, total, error) && total == 510 && rows.size() == 1,
		"unfiltered count includes all stored events without applying the page limit");

	pdw::archive::HistoryQuery exportQuery;
	exportQuery.search = "bulk export";
	exportQuery.protocol = "FLEX";
	exportQuery.filteredOnly = true;
	// Paging belongs only to the interactive history list. Export must ignore it.
	exportQuery.limit = 1;
	exportQuery.offset = 500;
	std::ostringstream exportOutput;
	int exported = -1;
	Expect(pdw::archive::ExportHistoryCsv(databasePath, exportQuery,
		exportOutput, exported, error), "filtered CSV history export succeeds");
	Expect(exported == 504, "CSV history export includes every matching row beyond one page");

	std::istringstream exportedCsv(exportOutput.str());
	Expect(pdw::archive::ReadCsvRecord(exportedCsv, csvRecord) ==
		pdw::archive::CSV_RECORD_COMPLETE, "CSV history header reads");
	Expect(csvRecord.size() >= 3 &&
		static_cast<unsigned char>(csvRecord[0]) == 0xEF &&
		static_cast<unsigned char>(csvRecord[1]) == 0xBB &&
		static_cast<unsigned char>(csvRecord[2]) == 0xBF,
		"CSV history export includes a UTF-8 BOM");
	csvRecord.erase(0, 3);
	Expect(pdw::archive::ParseCsvLine(csvRecord, fields) && fields.size() == 8 &&
		fields[0] == "Received" && fields[1] == "Protocol" &&
		fields[2] == "Capcode" && fields[3] == "Name" &&
		fields[4] == "Agency" && fields[5] == "Type" &&
		fields[6] == "Message" && fields[7] == "Filter",
		"CSV history export has the eight visible headings in display order");

	int parsedRows = 0;
	bool foundEdge = false;
	while (pdw::archive::ReadCsvRecord(exportedCsv, csvRecord) ==
		pdw::archive::CSV_RECORD_COMPLETE)
	{
		Expect(pdw::archive::ParseCsvLine(csvRecord, fields) && fields.size() == 8,
			"CSV history data row parses with eight complete values");
		if (parsedRows == 0)
			Expect(fields[6] == "bulk export order B" && fields[7] == "'\tplain filter",
				"CSV history uses a stable tie-breaker and protects leading controls");
		else if (parsedRows == 1)
			Expect(fields[6] == "bulk export order A" && fields[7] == "'\tplain filter",
				"CSV history stable tie order is deterministic");
		Expect(fields[3] == "' \t=Formula Name",
			"CSV history neutralizes formulas after leading whitespace in alias names");
		Expect(fields[4] == exportAlias.agency,
			"CSV history preserves quoted UTF-8 alias values");
		if (fields[6].find("bulk export, quoted") != std::string::npos)
		{
			foundEdge = true;
			Expect(fields[5] == "' +ALPHA" &&
				fields[6] == "' \t=\"bulk export, quoted\"\r\nsecond line" &&
				fields[7] == "'\t@filter",
				"CSV history quotes multiline values and neutralizes untrusted formulas");
		}
		++parsedRows;
	}
	Expect(parsedRows == exported && foundEdge,
		"CSV history row count and multiline edge row round trip completely");

	pdw::archive::CapcodeEntry labelOnly;
	labelOnly.address = "1110003";
	labelOnly.filterLabel = "Synthetic label only";
	Expect(archive.UpsertCapcode(labelOnly, error), "label-only alias stores");
	pdw::publishing::PublishEvent legacyLabelEvent(orderA);
	legacyLabelEvent.id = "legacy-label";
	legacyLabelEvent.address = labelOnly.address;
	legacyLabelEvent.message = "legacy name check";
	Expect(archive.StoreEvent(legacyLabelEvent, true, error), "event with a label-only alias stores");
	pdw::archive::HistoryQuery byLabel;
	byLabel.search = legacyLabelEvent.message;
	Expect(archive.QueryHistory(byLabel, rows, total, error) && total == 1 && rows.size() == 1 &&
		rows.front().displayName == labelOnly.filterLabel, "history retains the directory's legacy label fallback");
	byLabel.search = labelOnly.filterLabel;
	Expect(archive.QueryHistory(byLabel, rows, total, error) && total == 1 && rows.size() == 1 &&
		rows.front().event.id == legacyLabelEvent.id, "legacy label is searchable by its displayed name");
	std::ostringstream legacyOutput;
	Expect(pdw::archive::ExportHistoryCsv(databasePath, byLabel, legacyOutput, exported, error) && exported == 1 &&
		legacyOutput.str().find(labelOnly.filterLabel) != std::string::npos, "CSV and history agree on legacy labels");

	pdw::publishing::PublishEvent embeddedNul(edge);
	embeddedNul.id = "export-embedded-nul";
	embeddedNul.message = "ordinary";
	embeddedNul.message.push_back('\0');
	embeddedNul.message += "hidden";
	embeddedNul.filterLabel = "embedded NUL export sentinel";
	Expect(archive.StoreEvent(embeddedNul, true, error),
		"embedded-NUL CSV safety fixture stores");
	pdw::archive::HistoryQuery embeddedNulQuery;
	embeddedNulQuery.search = "embedded NUL export sentinel";
	std::ostringstream embeddedNulOutput;
	exported = -1;
	Expect(!pdw::archive::ExportHistoryCsv(databasePath, embeddedNulQuery,
		embeddedNulOutput, exported, error) && exported == 0 &&
		error.find("embedded NUL") != std::string::npos,
		"CSV history export rejects embedded NUL bytes instead of writing ambiguous data");

	FailingStreamBuffer failingBuffer;
	std::ostream failingOutput(&failingBuffer);
	exported = -1;
	Expect(!pdw::archive::ExportHistoryCsv(databasePath, exportQuery,
		failingOutput, exported, error) && exported == 0 && !error.empty(),
		"CSV history export fails as a whole when its output stream fails");

	std::vector<pdw::archive::CapcodeEntry> beforeRollback, afterRollback;
	Expect(archive.ListCapcodes(std::string(), beforeRollback, error) && !beforeRollback.empty(), "rollback fixture retains directory rows");
	const std::string secondPath = std::string(databasePath) + ".restore-target";
	pdw::archive::MessageArchive target;
	Expect(target.Open(secondPath, error) && target.ReplaceCapcodes(beforeRollback, error), "independent restore target opens");
	std::vector<pdw::archive::CapcodeEntry> originalTarget;
	Expect(target.ListCapcodes(std::string(), originalTarget, error), "capture exact target IDs");
	bool callbackReached = false;
	Expect(!target.ReplaceCapcodesAtomically({}, [&](std::string& failure) {
		callbackReached = true; failure = "synthetic configuration write failure"; return false;
	}, error) && callbackReached && error == "synthetic configuration write failure", "failure after directory mutation rolls back");
	Expect(target.ListCapcodes(std::string(), afterRollback, error) && afterRollback.size() == originalTarget.size(), "target rows restored after callback failure");
	std::ostringstream originalCsv, restoredCsv;
	Expect(pdw::archive::WriteCapcodeDirectoryCsv(originalTarget, originalCsv, error) &&
		pdw::archive::WriteCapcodeDirectoryCsv(afterRollback, restoredCsv, error) && originalCsv.str() == restoredCsv.str(), "all target directory fields survive rollback");
	for (std::size_t i = 0; i < originalTarget.size(); ++i)
		Expect(originalTarget[i].id == afterRollback[i].id, "rollback preserves exact directory row IDs");
	Expect(archive.ListCapcodes(std::string(), afterRollback, error) && afterRollback.size() == beforeRollback.size(), "active database A remains untouched");
	for (std::size_t i = 0; i < beforeRollback.size(); ++i)
		Expect(beforeRollback[i].id == afterRollback[i].id, "active database IDs remain unchanged");
	Expect(target.ReplaceCapcodesAtomically({}, [](std::string&) { return true; }, error) &&
		target.ListCapcodes(std::string(), afterRollback, error) && afterRollback.empty(), "successful empty restore commits");
	CheckReview(target, secondPath);
	{
		pdw::publishing::PublishEvent sample;
		sample.timestamp = "2026-08-10T01:02:59.999Z";
		sample.messageType = "ALPHA";
		for (int index = 0; index < 9; ++index)
		{
			sample.id = "count-" + std::to_string(index);
			sample.source = index == 5 ? "Channel" : "PDW";
			sample.mode = index == 1 ? "ERMES-1" : index == 2 ? "POCSAG-3" : index == 6 ? "ACARS" : "FLEX-A";
			sample.assembled = index == 0;
			sample.fragmented = index == 3;
			sample.rejected = index == 4;
			sample.blockedDuplicate = index == 7;
			if (index == 8) sample.messageType = " INSTR ";
			Expect(target.StoreEvent(sample, false, error), "count-only fixture");
		}
		pdw::pagers::Counts counts;
		Expect(target.PagerCounts(29772062, 29772062, counts) && counts == pdw::pagers::Counts{{29772062, 3}},
			"history seed excludes incomplete, blocked, rejected, control, worker and non-paging traffic");
	}
	target.Close();
	DeleteFileA(secondPath.c_str()); DeleteFileA((secondPath + "-wal").c_str()); DeleteFileA((secondPath + "-shm").c_str());
	archive.Close();
	DeleteFileA(databasePath);
	DeleteFileA((std::string(databasePath) + "-wal").c_str());
	DeleteFileA((std::string(databasePath) + "-shm").c_str());

	HANDLE corrupt = CreateFileA(databasePath, GENERIC_WRITE, 0, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	Expect(corrupt != INVALID_HANDLE_VALUE, "corrupt archive fixture opens");
	const char invalidDatabase[] = "synthetic non-SQLite archive";
	DWORD written = 0;
	Expect(WriteFile(corrupt, invalidDatabase, sizeof(invalidDatabase) - 1,
		&written, NULL) != FALSE && written == sizeof(invalidDatabase) - 1,
		"corrupt archive fixture writes");
	CloseHandle(corrupt);
	Expect(!archive.Open(databasePath, error), "non-SQLite archive is rejected");
	Expect(!archive.IsOpen(), "rejected archive remains closed");
	DeleteFileA(databasePath);
}
