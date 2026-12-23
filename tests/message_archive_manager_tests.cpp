#ifndef STRICT
#define STRICT 1
#endif

#include <windows.h>

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <thread>
#include "headers/sound_in.h"

#include "headers\message_archive_manager.h"
#include "headers\pdw.h"

#ifndef PDW_MESSAGE_ARCHIVE_MANAGER_TEST_HOOKS
#error PDWMessageArchiveManagerTests must enable the archive-manager test hooks
#endif

PROFILE Profile = {};
TCHAR szPath[MAX_PATH] = {};

namespace pdw
{
namespace events
{
	std::string PdwTextToUtf8(const char* value)
	{
		return value ? value : std::string();
	}
}
}

namespace
{
	struct ListThreadContext
	{
		bool changePath;
		const char* configuredPath;
		bool success;
		std::string error;
		std::vector<pdw::archive::CapcodeEntry> entries;
		HANDLE done;

		ListThreadContext() : changePath(false), configuredPath(NULL), success(false), done(NULL) {}
	};

	struct ArchiveOperationHookContext
	{
		std::string firstPath;
		std::string secondPath;
		HANDLE firstOpened;
		HANDLE releaseFirst;
		HANDLE secondWaiting;
		volatile LONG waitTimedOut;

		ArchiveOperationHookContext() : firstOpened(NULL), releaseFirst(NULL),
			secondWaiting(NULL), waitTimedOut(0) {}
	};

	_Post_satisfies_(condition)
	void Expect(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << "FAILED: " << message << '\n';
		std::exit(1);
	}
	void PublicationHook(MessageArchiveManagerTestHookStage stage, const char*, void* event)
	{
		if (stage == MESSAGE_ARCHIVE_TEST_BEFORE_FILTER_PUBLICATION) SetEvent(static_cast<HANDLE>(event));
	}

	std::string TemporaryFolder()
	{
		char root[MAX_PATH] = {};
		char placeholder[MAX_PATH] = {};
		if (!GetTempPathA(sizeof(root), root) ||
			!GetTempFileNameA(root, "PAM", 0, placeholder)) return std::string();
		DeleteFileA(placeholder);
		if (!CreateDirectoryA(placeholder, NULL)) return std::string();
		return placeholder;
	}

	bool ContainsDisplayName(const std::vector<pdw::archive::CapcodeEntry>& entries,
		const std::string& displayName)
	{
		for (std::vector<pdw::archive::CapcodeEntry>::const_iterator entry = entries.begin();
			entry != entries.end(); ++entry)
		{
			if (entry->displayName == displayName) return true;
		}
		return false;
	}

	void ArchiveOperationHook(MessageArchiveManagerTestHookStage stage,
		const char* resolvedPath, void* rawContext)
	{
		ArchiveOperationHookContext* context =
			static_cast<ArchiveOperationHookContext*>(rawContext);
		const std::string path = resolvedPath ? resolvedPath : std::string();
		if (stage == MESSAGE_ARCHIVE_TEST_BEFORE_OPERATION_LOCK &&
			path == context->secondPath)
		{
			SetEvent(context->secondWaiting);
		}
		else if (stage == MESSAGE_ARCHIVE_TEST_AFTER_ARCHIVE_OPEN &&
			path == context->firstPath)
		{
			SetEvent(context->firstOpened);
			if (WaitForSingleObject(context->releaseFirst, 5000) != WAIT_OBJECT_0)
				InterlockedExchange(&context->waitTimedOut, 1);
		}
	}

	DWORD WINAPI ListCapcodesThread(LPVOID rawContext)
	{
		ListThreadContext* context = static_cast<ListThreadContext*>(rawContext);
		if (context->changePath)
		{
			std::strcpy(Profile.messageArchivePath, context->configuredPath);
			MessageArchiveSettingsChanged();
		}
		context->success = MessageArchiveListCapcodes(std::string(),
			context->entries, context->error);
		SetEvent(context->done);
		return 0;
	}
}

int main()
{
	const std::string folder = TemporaryFolder();
	Expect(!folder.empty(), "temporary archive-manager folder created");
	std::strncpy(szPath, folder.c_str(), sizeof(szPath) - 1);
	Profile.messageHistoryEnabled = 1;
	Profile.messageHistoryIncludeMessage = 0;
	Profile.messageHistoryRetentionDays = 30;
	std::strcpy(Profile.messageArchivePath, "manager-test.sqlite3");
	Profile.liveDashboardEnabled = 0;
	Profile.liveDashboardPort = 8090;

	MessageArchiveManagerInitialize();
	Expect(MessageArchiveDashboardPort() == 0, "disabled dashboard does not advertise a configured port");
	Profile.liveDashboardEnabled = 1;
	for (int port = 49210; port < 49230 && !MessageArchiveDashboardPort(); ++port)
	{
		Profile.liveDashboardPort = port;
		MessageArchiveSettingsChanged();
	}
	Expect(MessageArchiveDashboardPort() == Profile.liveDashboardPort, "dashboard advertises only its bound port");
	Profile.liveDashboardEnabled = 0;
	MessageArchiveSettingsChanged();
	Expect(MessageArchiveDashboardPort() == 0, "stopping the dashboard clears the browser destination");
	std::string error;
	pdw::archive::CapcodeEntry alias;
	alias.protocol = "POCSAG";
	alias.address = "1234567";
	alias.displayName = "Local Station";
	alias.agency = "Local Test";
	alias.filterEnabled = false;
	alias.outputRoutes = PDW_OUTPUT_ROUTE_MQTT | PDW_OUTPUT_ROUTE_WINDOWS;
	alias.agencyLabelPosition = PDW_AGENCY_LABEL_BEFORE;
	const bool aliasInserted = MessageArchiveUpsertCapcode(alias, error);
	if (!aliasInserted) std::cerr << "archive manager error: " << error << '\n';
	Expect(aliasInserted, "capcode cache source inserted");
	Expect(MessageArchiveReloadRuntimeFilters(error) && Profile.filters.size() == 1 &&
		Profile.filters[0].filter_to_pane == 0 &&
		Profile.filters[0].output_routing_configured == 1 &&
		Profile.filters[0].output_routes == alias.outputRoutes &&
		std::string(Profile.filters[0].label) == "Local Test - Local Station",
		"directory rule keeps lower-pane filtering separate from selected enabled outputs");
	pdw::archive::CapcodeEntry monitorAlias;
	monitorAlias.protocol = "POCSAG";
	monitorAlias.address = "7654321";
	monitorAlias.displayName = "Monitor Command Rule";
	monitorAlias.filterEnabled = false;
	monitorAlias.outputRoutes = 0;
	monitorAlias.monitorOnly = true;
	Expect(MessageArchiveUpsertCapcode(monitorAlias, error) &&
		MessageArchiveReloadRuntimeFilters(error) && Profile.filters.size() == 2,
		"an active rule without Filter or outputs still reaches monitor and shared command handling");
	bool monitorRuleLoaded = false;
	for (FILTERLIST::const_iterator filter = Profile.filters.begin();
		filter != Profile.filters.end(); ++filter)
	{
		if (std::string(filter->capcode) == "7654321")
			monitorRuleLoaded = filter->monitor_only != 0 && filter->filter_to_pane == 0;
	}
	Expect(monitorRuleLoaded, "Monitor only remains active without lower-pane or output routing");
	pdw::archive::CapcodeEntry specificAlias(alias);
	specificAlias.displayName = "Zulu Traffic Rule";
	specificAlias.filterType = POCSAG_FILTER;
	specificAlias.matchText = "Traffic";
	specificAlias.filterEnabled = false;
	specificAlias.outputRoutes = PDW_OUTPUT_ROUTE_EMAIL;
	Expect(MessageArchiveUpsertCapcode(specificAlias, error) &&
		MessageArchiveReloadRuntimeFilters(error) && Profile.filters.size() == 3,
		"a keyword-specific rule can coexist with a broad rule for the same capcode");
	int broadRuleIndex = -1;
	int specificRuleIndex = -1;
	for (std::size_t index = 0; index < Profile.filters.size(); ++index)
	{
		if (std::string(Profile.filters[index].capcode) != "1234567") continue;
		if (std::string(Profile.filters[index].text) == "Traffic")
			specificRuleIndex = static_cast<int>(index);
		else if (Profile.filters[index].text[0] == '\0')
			broadRuleIndex = static_cast<int>(index);
	}
	Expect(specificRuleIndex >= 0 && broadRuleIndex >= 0 && specificRuleIndex < broadRuleIndex,
		"keyword-specific output routing is evaluated before a broad capcode-only rule");
	pdw::archive::CapcodeEntry emptyExactAlias(alias);
	emptyExactAlias.address = "2345678";
	emptyExactAlias.displayName = "A Empty Exact Rule";
	emptyExactAlias.matchText.clear();
	emptyExactAlias.matchExactMessage = true;
	pdw::archive::CapcodeEntry emptyExactSpecific(emptyExactAlias);
	emptyExactSpecific.displayName = "Zulu Empty Exact Keyword Rule";
	emptyExactSpecific.matchText = "Traffic";
	emptyExactSpecific.matchExactMessage = false;
	Expect(MessageArchiveUpsertCapcode(emptyExactAlias, error) &&
		MessageArchiveUpsertCapcode(emptyExactSpecific, error) &&
		MessageArchiveReloadRuntimeFilters(error),
		"a legacy empty exact-match flag remains loadable without gaining text specificity");
	int emptyExactRuleIndex = -1;
	specificRuleIndex = -1;
	for (std::size_t index = 0; index < Profile.filters.size(); ++index)
	{
		if (std::string(Profile.filters[index].capcode) != "2345678") continue;
		if (std::string(Profile.filters[index].text) == "Traffic")
			specificRuleIndex = static_cast<int>(index);
		else if (Profile.filters[index].match_exact_msg != 0)
			emptyExactRuleIndex = static_cast<int>(index);
	}
	Expect(specificRuleIndex >= 0 && emptyExactRuleIndex >= 0 &&
		specificRuleIndex < emptyExactRuleIndex,
		"an empty exact-match flag cannot shadow a keyword-specific rule");
	pdw::archive::CapcodeEntry fnuAlias(alias);
	fnuAlias.protocol.clear();
	fnuAlias.address = "1234567-1";
	fnuAlias.displayName = "Any Protocol FNU Rule";
	fnuAlias.outputRoutes = PDW_OUTPUT_ROUTE_EMAIL;
	Expect(MessageArchiveUpsertCapcode(fnuAlias, error) &&
		MessageArchiveReloadRuntimeFilters(error),
		"an Any-protocol POCSAG function-number rule expands into runtime filters");
	int fnuRuleIndex = -1;
	broadRuleIndex = -1;
	for (std::size_t index = 0; index < Profile.filters.size(); ++index)
	{
		if (Profile.filters[index].type != POCSAG_FILTER) continue;
		const std::string address = Profile.filters[index].capcode;
		if (address == "1234567-1") fnuRuleIndex = static_cast<int>(index);
		else if (address == "1234567" && Profile.filters[index].text[0] == '\0')
			broadRuleIndex = static_cast<int>(index);
	}
	Expect(fnuRuleIndex >= 0 && broadRuleIndex >= 0 && fnuRuleIndex < broadRuleIndex,
		"a POCSAG function-number rule is evaluated before the broad capcode rule");
	pdw::archive::CapcodeEntry discardAlias(alias);
	discardAlias.address = "3456789";
	discardAlias.displayName = "Hard Discard Rule";
	discardAlias.matchText.clear();
	discardAlias.reject = true;
	pdw::archive::CapcodeEntry routedDiscardAlias(discardAlias);
	routedDiscardAlias.displayName = "Specific Routed Rule";
	routedDiscardAlias.matchText = "Traffic";
	routedDiscardAlias.reject = false;
	Expect(MessageArchiveUpsertCapcode(discardAlias, error) &&
		MessageArchiveUpsertCapcode(routedDiscardAlias, error) &&
		MessageArchiveReloadRuntimeFilters(error),
		"a reject rule can coexist with a more-specific routed rule");
	int discardRuleIndex = -1;
	specificRuleIndex = -1;
	for (std::size_t index = 0; index < Profile.filters.size(); ++index)
	{
		if (std::string(Profile.filters[index].capcode) != "3456789") continue;
		if (Profile.filters[index].reject != 0)
			discardRuleIndex = static_cast<int>(index);
		else if (std::string(Profile.filters[index].text) == "Traffic")
			specificRuleIndex = static_cast<int>(index);
	}
	Expect(discardRuleIndex >= 0 && specificRuleIndex >= 0 &&
		discardRuleIndex < specificRuleIndex,
		"Reject is evaluated first so a matching message is discarded before display or routing");
	pdw::archive::CapcodeEntry dormantAlias;
	dormantAlias.protocol = "POCSAG";
	dormantAlias.address = "9990001";
	dormantAlias.displayName = "Dormant Reset Rule";
	dormantAlias.enabled = false;
	dormantAlias.filterEnabled = false;
	dormantAlias.reject = true;
	dormantAlias.hitCounter = 8;
	Expect(MessageArchiveUpsertCapcode(dormantAlias, error),
		"dormant reset fixture is stored without entering the runtime matcher");
	std::vector<pdw::archive::CapcodeEntry> dormantRows;
	Expect(MessageArchiveListCapcodes("Dormant Reset Rule", dormantRows, error) &&
		dormantRows.size() == 1 &&
		MessageArchiveResetCapcodeHitCounter(dormantRows[0].id, error),
		"hit counter reset uses the runtime-state-only path");
	dormantRows.clear();
	Expect(MessageArchiveListCapcodes("Dormant Reset Rule", dormantRows, error) &&
		dormantRows.size() == 1 && !dormantRows[0].enabled && dormantRows[0].reject &&
		dormantRows[0].hitCounter == 0,
		"resetting a dormant row cannot reactivate or rewrite its preserved actions");
	const std::string capcodesJson = MessageArchiveBuildCapcodesJson(std::string());
	Expect(capcodesJson.find("\"filter_enabled\":false") != std::string::npos &&
		capcodesJson.find("\"output_routing_configured\":true") != std::string::npos &&
		capcodesJson.find("\"output_routes\":") != std::string::npos &&
		capcodesJson.find("\"id\":0") == std::string::npos,
		"capcode API exposes committed non-zero IDs and output-routing state");
	{
		pdw::archive::CapcodeEntry badUtf8;
		badUtf8.protocol = "POCSAG";
		badUtf8.address = "8881112";
		badUtf8.displayName = std::string("Cafe\xFF\xC0\xAF\xC3\xA9");
		Expect(MessageArchiveUpsertCapcode(badUtf8, error), "invalid UTF-8 fixture stored");
		const std::string escapedJson = MessageArchiveBuildCapcodesJson("8881112");
		Expect(escapedJson.find("\\uFFFD\\uFFFD\\uFFFD\xC3\xA9") != std::string::npos,
			"JsonEscape replaces invalid UTF-8 bytes with \\uFFFD while preserving valid UTF-8");
		Expect(MessageArchiveDeleteCapcode("POCSAG", "8881112", error), "remove invalid UTF-8 fixture");
	}

	pdw::publishing::PublishEvent event;
	event.id = "queued-event-1";
	SYSTEMTIME now = {};
	GetSystemTime(&now);
	char timestamp[32] = {};
	std::snprintf(timestamp, sizeof(timestamp), "%04u-%02u-%02uT%02u:%02u:%02u.000Z",
		static_cast<unsigned int>(now.wYear), static_cast<unsigned int>(now.wMonth),
		static_cast<unsigned int>(now.wDay), static_cast<unsigned int>(now.wHour),
		static_cast<unsigned int>(now.wMinute), static_cast<unsigned int>(now.wSecond));
	event.timestamp = timestamp;
	event.source = "PDW test";
	event.address = "1234567";
	event.mode = "POCSAG-1200";
	event.messageType = "ALPHA";
	event.message = "must remain out of default history";
	Expect(MessageArchiveAnnotateEvent(event) && event.addressName == "Local Station",
		"decoded-thread alias lookup uses the refreshed in-memory cache");
	MessageArchivePublishEvent(event);

	pdw::archive::HistoryQuery query;
	query.limit = 10;
	std::vector<pdw::archive::HistoryRow> rows;
	int total = 0;
	const ULONGLONG deadline = GetTickCount64() + 3000;
	do
	{
		rows.clear();
		total = 0;
		Expect(MessageArchiveQueryHistory(query, rows, total, error),
			"history remains queryable while the background writer runs");
		if (!rows.empty()) break;
		Sleep(10);
	} while (GetTickCount64() < deadline);
	Expect(rows.size() == 1 && total == 1, "bounded background queue stored the event");
	Expect(rows[0].event.message.empty(), "message text remains excluded by default");
	const std::string historyJson = MessageArchiveBuildMessagesJson(query);
	pdw::archive::HistoryReview review;
	const auto fixedHistory = MessageArchiveBuildMessagesJson(query, &review);
	Expect(review.through > 0 && historyJson.find("\"review\":") == std::string::npos &&
		fixedHistory.find("\"review\":\"" + review.Token() + "\"") != std::string::npos &&
		fixedHistory.find("must remain out of default history") == std::string::npos,
		"only an opt-in API review adds a marker and it cannot restore unretained text");
	++review.revision;
	const auto staleReview = MessageArchiveBuildMessagesJson(query, &review);
	Expect(staleReview.find("\"error\":\"Archive unavailable\"") != std::string::npos &&
		staleReview.find(event.id) == std::string::npos, "a stale review does not silently substitute events");
	query.assembly = pdw::archive::AssemblyFilter::Incomplete;
	Expect(MessageArchiveBuildMessagesJson(query).find("\"total\":0") != std::string::npos,
		"browser assembly filter excludes standalone messages");
	query.assembly = pdw::archive::AssemblyFilter::All;
	Expect(historyJson.find("\"address_name\":\"Local Station\"") != std::string::npos,
		"history JSON includes local alias metadata");
	Expect(historyJson.find("\"filter_matched\"") == std::string::npos &&
		historyJson.find("\"monitor_only\"") == std::string::npos &&
		historyJson.find("\"group_call\"") == std::string::npos,
		"history JSON does not invent live-only event metadata");

	std::strcpy(Profile.messageArchivePath, "manager-other.sqlite3");
	MessageArchiveSettingsChanged();
	alias.displayName = "Other Station";
	Expect(MessageArchiveUpsertCapcode(alias, error),
		"second archive capcode source inserted");
	std::strcpy(Profile.messageArchivePath, "manager-test.sqlite3");
	MessageArchiveSettingsChanged();

	ArchiveOperationHookContext hook;
	hook.firstPath = folder + "\\manager-test.sqlite3";
	hook.secondPath = folder + "\\manager-other.sqlite3";
	hook.firstOpened = CreateEvent(NULL, TRUE, FALSE, NULL);
	hook.releaseFirst = CreateEvent(NULL, TRUE, FALSE, NULL);
	hook.secondWaiting = CreateEvent(NULL, TRUE, FALSE, NULL);
	Expect(hook.firstOpened && hook.releaseFirst && hook.secondWaiting,
		"archive-operation synchronization events created");
	MessageArchiveManagerSetTestHook(ArchiveOperationHook, &hook);

	ListThreadContext firstList;
	firstList.done = CreateEvent(NULL, TRUE, FALSE, NULL);
	Expect(firstList.done != NULL, "first archive-operation completion event created");
	HANDLE firstThread = CreateThread(NULL, 0, ListCapcodesThread, &firstList, 0, NULL);
	Expect(firstThread != NULL, "first archive-operation thread started");
	Expect(WaitForSingleObject(hook.firstOpened, 3000) == WAIT_OBJECT_0,
		"first operation paused after opening its configured archive");

	ListThreadContext secondList;
	secondList.changePath = true;
	secondList.configuredPath = "manager-other.sqlite3";
	secondList.done = CreateEvent(NULL, TRUE, FALSE, NULL);
	Expect(secondList.done != NULL, "second archive-operation completion event created");
	HANDLE secondThread = CreateThread(NULL, 0, ListCapcodesThread, &secondList, 0, NULL);
	Expect(secondThread != NULL, "second archive-operation thread started");
	Expect(WaitForSingleObject(hook.secondWaiting, 3000) == WAIT_OBJECT_0,
		"path-change operation reached the archive-operation lock");
	Expect(WaitForSingleObject(secondList.done, 100) == WAIT_TIMEOUT,
		"path-change operation cannot cross an in-flight archive operation");

	SetEvent(hook.releaseFirst);
	Expect(WaitForSingleObject(firstList.done, 3000) == WAIT_OBJECT_0 &&
		WaitForSingleObject(secondList.done, 3000) == WAIT_OBJECT_0,
		"serialized archive operations complete after the first is released");
	WaitForSingleObject(firstThread, INFINITE);
	WaitForSingleObject(secondThread, INFINITE);
	MessageArchiveManagerSetTestHook(NULL, NULL);
	Expect(InterlockedCompareExchange(&hook.waitTimedOut, 0, 0) == 0,
		"test hook release did not time out");
	Expect(firstList.success && ContainsDisplayName(firstList.entries, "Local Station") &&
		!ContainsDisplayName(firstList.entries, "Other Station"),
		"first operation remains bound to its configured archive");
	Expect(secondList.success && ContainsDisplayName(secondList.entries, "Other Station") &&
		!ContainsDisplayName(secondList.entries, "Local Station"),
		"path-change operation remains bound to the second archive");
	pdw::publishing::PublishEvent secondAliasEvent;
	secondAliasEvent.address = "1234567";
	secondAliasEvent.mode = "POCSAG-1200";
	Expect(MessageArchiveAnnotateEvent(secondAliasEvent) &&
		secondAliasEvent.addressName == "Other Station",
		"late first-path cache refresh cannot replace the current path cache");

	CloseHandle(firstThread);
	CloseHandle(secondThread);
	CloseHandle(firstList.done);
	CloseHandle(secondList.done);
	CloseHandle(hook.firstOpened);
	CloseHandle(hook.releaseFirst);
	CloseHandle(hook.secondWaiting);

	FILTER generated = {};
	generated.type = POCSAG_FILTER;
	std::strcpy(generated.capcode, "1110001");
	std::strcpy(generated.label, "Synthetic Legacy Unit");
	std::strcpy(generated.text, "Synthetic Legacy Unit");
	generated.label_enabled = 1;
	generated.monitor_only = 1;
	generated.smtp = 1;
	FILTERLIST legacyFilters;
	legacyFilters.push_back(generated);
	pdw::archive::CapcodeEntry healthyDirectory;
	healthyDirectory.protocol = "POCSAG";
	healthyDirectory.address = "1110001";
	healthyDirectory.displayName = "Healthy Directory Name";
	healthyDirectory.agency = "Synthetic Agency";
	healthyDirectory.filterType = POCSAG_FILTER;
	Expect(MessageArchiveUpsertCapcode(healthyDirectory, error) &&
		MessageArchiveMergeLegacyFilters(legacyFilters, error),
		"legacy migration merges with an existing healthy directory");
	std::vector<pdw::archive::CapcodeEntry> mergedRows;
	Expect(MessageArchiveListCapcodes("1110001", mergedRows, error) && mergedRows.size() == 1 &&
		mergedRows[0].displayName == "Healthy Directory Name" &&
		mergedRows[0].agency == "Synthetic Agency" &&
		mergedRows[0].matchText.empty() && mergedRows[0].filterLabel == "Healthy Directory Name",
		"merge removes duplicate rules while preserving directory metadata and legacy filter behavior");
	Expect(MessageArchiveReplaceLegacyFilters(legacyFilters, error),
		"legacy filters migrate transactionally into the directory");
	Expect(Profile.filters.size() == 1 && Profile.filters[0].directory_id > 0 &&
		Profile.filters[0].type == POCSAG_FILTER &&
		std::string(Profile.filters[0].capcode) == "1110001" &&
		std::string(Profile.filters[0].label) == "Synthetic Legacy Unit" &&
		std::string(Profile.filters[0].text).empty() &&
		Profile.filters[0].filter_to_pane == 0 &&
		Profile.filters[0].output_routing_configured == 0 &&
		Profile.filters[0].smtp == 1,
		"generator label duplication is repaired without losing the capcode label");
	Profile.filters[0].hitcounter = 9;
	std::strcpy(Profile.filters[0].lasthit_date, "11-08-26");
	std::strcpy(Profile.filters[0].lasthit_time, "20:30:00");
	Expect(MessageArchivePersistRuntimeFilterState(error),
		"runtime hit state persists to the directory database");
	std::string directoryCsv;
	Expect(MessageArchiveExportCapcodesCsv(directoryCsv, error) &&
		directoryCsv.find("Synthetic Legacy Unit") != std::string::npos,
		"configuration backup can export the expanded directory CSV");
	int rejected = -1;
	Expect(MessageArchiveReplaceCapcodesCsv(directoryCsv, rejected, error) && rejected == 0 &&
		Profile.filters.size() == 1 && Profile.filters[0].hitcounter == 9 &&
		Profile.filters[0].output_routing_configured == 0 && Profile.filters[0].smtp == 1,
		"configuration restore preserves legacy routing while reloading directory rules immediately");
	{
		std::vector<pdw::archive::CapcodeEntry> beforeMissing;
		Expect(MessageArchiveListCapcodes(std::string(), beforeMissing, error) &&
			beforeMissing.size() == 1 && beforeMissing[0].protocol == "POCSAG",
			"capture the existing rule before missing-only import");
		const pdw::archive::CapcodeEntry originalPocsag = beforeMissing[0];
		pdw::archive::CapcodeEntry dormantAny;
		dormantAny.protocol.clear();
		dormantAny.address = "7654321";
		dormantAny.displayName = "Existing dormant Any rule";
		dormantAny.enabled = false;
		dormantAny.filterType = 0;
		Expect(MessageArchiveUpsertCapcode(dormantAny, error),
			"insert dormant Any-protocol collision fixture");
		pdw::archive::CapcodeEntry activeAny;
		activeAny.protocol.clear();
		activeAny.address = "8765432";
		activeAny.displayName = "Existing active Any rule";
		activeAny.filterType = 0;
		Expect(MessageArchiveUpsertCapcode(activeAny, error),
			"insert active Any-protocol runtime fixture");
		std::vector<pdw::archive::CapcodeEntry> beforeReload;
		Expect(MessageArchiveListCapcodes(std::string(), beforeReload, error),
			"read Any-protocol runtime fixture IDs");
		long long activeAnyId = 0;
		for (std::vector<pdw::archive::CapcodeEntry>::const_iterator item = beforeReload.begin();
			item != beforeReload.end(); ++item)
			if (item->address == activeAny.address && item->protocol.empty()) activeAnyId = item->id;
		Expect(activeAnyId > 0 && MessageArchiveReloadRuntimeFilters(error),
			"publish the active Any-protocol runtime fixture");
		for (std::vector<FILTER>::iterator filter = Profile.filters.begin();
			filter != Profile.filters.end(); ++filter)
		{
			if (filter->directory_id == originalPocsag.id)
			{
				filter->hitcounter = 14;
				std::strcpy(filter->lasthit_date, "27-11-26");
				std::strcpy(filter->lasthit_time, "10:45:00");
			}
			else if (filter->directory_id == activeAnyId)
			{
				filter->hitcounter = 20 + filter->type;
				std::strcpy(filter->lasthit_date, "27-11-26");
				char time[16] = {};
				snprintf(time, sizeof(time), "10:45:%02d", filter->type);
				std::strcpy(filter->lasthit_time, time);
			}
		}
		std::vector<pdw::archive::CapcodeEntry> candidates;
		pdw::archive::CapcodeEntry existing;
		existing.protocol = "POCSAG";
		existing.address = "1110001";
		existing.displayName = "Feed must not replace this";
		existing.filterType = POCSAG_FILTER;
		candidates.push_back(existing);
		pdw::archive::CapcodeEntry sameAddressFlex(existing);
		sameAddressFlex.protocol = "FLEX";
		sameAddressFlex.filterType = FLEX_FILTER;
		candidates.push_back(sameAddressFlex);
		pdw::archive::CapcodeEntry longFlex(sameAddressFlex);
		longFlex.address = "123456789";
		candidates.push_back(longFlex);
		pdw::archive::CapcodeEntry anyCollision(existing);
		anyCollision.address = "7654321";
		candidates.push_back(anyCollision);
		pdw::archive::CapcodeEntry invalid(sameAddressFlex);
		invalid.address = "12345-7";
		candidates.push_back(invalid);
		pdw::archive::CapcodeAddMissingStats stats;
		Expect(MessageArchiveAddMissingCapcodes(candidates, stats, error) &&
			stats.added == 2 && stats.skippedExisting == 2 &&
			stats.skippedUnsupported == 1,
			"missing-only import inserts only supported new protocol/address pairs");
		std::vector<pdw::archive::CapcodeEntry> afterImport;
		Expect(MessageArchiveListCapcodes(std::string(), afterImport, error) &&
			afterImport.size() == 5,
			"missing-only import preserves dormant Any rule and adds FLEX rows");
		const pdw::archive::CapcodeEntry* preserved = NULL;
		const pdw::archive::CapcodeEntry* insertedFlex = NULL;
		const pdw::archive::CapcodeEntry* insertedLongFlex = NULL;
		for (std::vector<pdw::archive::CapcodeEntry>::const_iterator item = afterImport.begin();
			item != afterImport.end(); ++item)
		{
			if (item->protocol == "POCSAG") preserved = &*item;
			else if (item->address == "1110001") insertedFlex = &*item;
			else if (item->address == "123456789") insertedLongFlex = &*item;
		}
		Expect(preserved != NULL,
			"missing-only import retains the original POCSAG directory rule");
		Expect(preserved->id == originalPocsag.id &&
			preserved->displayName == originalPocsag.displayName &&
			preserved->agency == originalPocsag.agency &&
			preserved->notes == originalPocsag.notes,
			"missing-only import leaves existing display metadata untouched");
		Expect(preserved->hitCounter == originalPocsag.hitCounter &&
			preserved->lastHitDate == originalPocsag.lastHitDate &&
			preserved->lastHitTime == originalPocsag.lastHitTime,
			"missing-only import leaves existing persisted hit statistics untouched");
		Expect(insertedFlex && insertedLongFlex &&
			insertedFlex->outputRoutingConfigured && insertedFlex->outputRoutes == 0 &&
			insertedFlex->filterEnabled && !insertedFlex->reject &&
			!insertedFlex->separateFileEnabled &&
			insertedLongFlex->protocol == "FLEX" &&
			Profile.filters.size() == 8,
			"missing-only import publishes clean local-only POCSAG/FLEX runtime filters");
		bool retainedRuntimeHit = false;
		std::map<int, unsigned int> retainedAnyHits;
		for (std::vector<FILTER>::const_iterator filter = Profile.filters.begin();
			filter != Profile.filters.end(); ++filter)
		{
			if (filter->directory_id == preserved->id)
				retainedRuntimeHit = filter->hitcounter == 14 &&
					std::strcmp(filter->lasthit_date, "27-11-26") == 0 &&
					std::strcmp(filter->lasthit_time, "10:45:00") == 0;
			if (filter->directory_id == activeAnyId)
				retainedAnyHits[filter->type] = filter->hitcounter;
		}
		Expect(retainedRuntimeHit && retainedAnyHits.size() == 5 &&
			retainedAnyHits[FLEX_FILTER] == 20 + FLEX_FILTER &&
			retainedAnyHits[POCSAG_FILTER] == 20 + POCSAG_FILTER &&
			retainedAnyHits[ERMES_FILTER] == 20 + ERMES_FILTER &&
			retainedAnyHits[ACARS_FILTER] == 20 + ACARS_FILTER &&
			retainedAnyHits[MOBITEX_FILTER] == 20 + MOBITEX_FILTER,
			"missing-only import preserves live hits for protocol-specific and Any-protocol runtime filters");
		Expect(MessageArchiveDeleteCapcode("FLEX", "1110001", error) &&
			MessageArchiveDeleteCapcode("FLEX", "123456789", error) &&
			MessageArchiveDeleteCapcode("", "7654321", error) &&
			MessageArchiveDeleteCapcode("", "8765432", error) &&
			MessageArchiveReloadRuntimeFilters(error) && Profile.filters.size() == 1,
			"remove synthetic missing-only rows after exercising insertion");
	}
	{
		bool dummyReloaded = true;
		Expect(MessageArchiveSyncExternalDirectoryChanges(false, &dummyReloaded) && !dummyReloaded,
			"unchanged external database does not trigger redundant filter reload");

		Profile.filters[0].hitcounter = 14;
		std::strcpy(Profile.filters[0].lasthit_date, "27-11-26");
		std::strcpy(Profile.filters[0].lasthit_time, "10:45:00");

		pdw::archive::MessageArchive externalUpdater;
		Expect(externalUpdater.Open(folder + "\\manager-other.sqlite3", error),
			"external updater opens live WAL archive database");
		std::vector<pdw::archive::CapcodeEntry> externalRows;
		Expect(externalUpdater.ListCapcodes(std::string(), externalRows, error) &&
			externalRows.size() == 1, "external updater reads current directory row");
		externalRows[0].agency = "SAAS";
		externalRows[0].displayName = "Campbelltown Ambulance - Night Crew (CB181)";
		externalRows[0].agencyLabelPosition = PDW_AGENCY_LABEL_BEFORE;
		Expect(externalUpdater.UpsertCapcode(externalRows[0], error),
			"external updater commits canonical SA label");

		pdw::archive::CapcodeEntry addedSaRow;
		addedSaRow.protocol = "FLEX";
		addedSaRow.address = "0456789";
		addedSaRow.agency = "SA MFS";
		addedSaRow.displayName = "Adelaide 201 (Pumper)";
		addedSaRow.agencyLabelPosition = PDW_AGENCY_LABEL_BEFORE;
		addedSaRow.filterType = FLEX_FILTER;
		Expect(externalUpdater.UpsertCapcode(addedSaRow, error),
			"external updater inserts newly discovered capcode");
		externalUpdater.Close();

		bool hotReloaded = false;
		Expect(MessageArchiveSyncExternalDirectoryChanges(true, &hotReloaded) && hotReloaded,
			"external WAL commit triggers silent runtime filter hot-reload");
		Expect(Profile.filters.size() == 2, "hot-reload publishes newly added SA directory row");

		bool sawPreservedHit = false;
		bool sawAddedMfs = false;
		for (std::size_t idx = 0; idx < Profile.filters.size(); ++idx)
		{
			if (std::strcmp(Profile.filters[idx].capcode, "1110001") == 0)
			{
				Expect(Profile.filters[idx].hitcounter == 14 &&
					std::strstr(Profile.filters[idx].label, "SAAS - Campbelltown Ambulance") != NULL,
					"hot-reload updates SA label while preserving unpersisted hit counter");
				sawPreservedHit = true;
			}
			else if (std::strcmp(Profile.filters[idx].capcode, "0456789") == 0)
			{
				Expect(std::strcmp(Profile.filters[idx].label, "SA MFS - Adelaide 201 (Pumper)") == 0,
					"hot-reload formats newly added SA MFS rule");
				sawAddedMfs = true;
			}
		}
		Expect(sawPreservedHit && sawAddedMfs, "both updated and added SA rules active in runtime filters");

		Expect(MessageArchiveDeleteCapcode("FLEX", "0456789", error) &&
			MessageArchiveReloadRuntimeFilters(error) && Profile.filters.size() == 1,
			"remove extra external test row cleanly");
		Profile.filters[0].hitcounter = 9;
	}

	// A decoder retaining a filter reference must exclude even an empty reload.
	Expect(MessageArchiveDeleteCapcode(Profile.filters[0].directory_id, error), "remove final directory rule");
	HANDLE publication = CreateEvent(NULL, TRUE, FALSE, NULL);
	HANDLE completed = CreateEvent(NULL, TRUE, FALSE, NULL);
	MessageArchiveManagerSetTestHook(PublicationHook, publication);
	bool reloaded = false;
	SignalDecoderStateEnter();
	const FILTER* retained = &Profile.filters[0];
	std::thread reload([&] { std::string reloadError; reloaded = MessageArchiveReloadRuntimeFilters(reloadError); SetEvent(completed); });
	Expect(WaitForSingleObject(publication, 5000) == WAIT_OBJECT_0, "reload reaches publication boundary");
	Expect(WaitForSingleObject(completed, 100) == WAIT_TIMEOUT && retained == &Profile.filters[0] && retained->hitcounter == 9,
		"decoder reference stays valid while publication waits");
	SignalDecoderStateLeave();
	Expect(WaitForSingleObject(completed, 5000) == WAIT_OBJECT_0, "publication completes after decoder releases state");
	reload.join();
	Expect(reloaded && Profile.filters.empty(), "empty vector safely replaces old filter allocation");
	MessageArchiveManagerSetTestHook(NULL, NULL);
	CloseHandle(publication); CloseHandle(completed);
	MessageArchiveManagerShutdown();
	const std::string database = folder + "\\manager-test.sqlite3";
	const std::string otherDatabase = folder + "\\manager-other.sqlite3";
	DeleteFileA((database + "-wal").c_str());
	DeleteFileA((database + "-shm").c_str());
	DeleteFileA(database.c_str());
	DeleteFileA((otherDatabase + "-wal").c_str());
	DeleteFileA((otherDatabase + "-shm").c_str());
	DeleteFileA(otherDatabase.c_str());
	RemoveDirectoryA(folder.c_str());
	std::cout << "Message archive manager tests passed\n";
	return 0;
}
