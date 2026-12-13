#ifndef PDW_MESSAGE_ARCHIVE_MANAGER_H
#define PDW_MESSAGE_ARCHIVE_MANAGER_H

#include <ostream>
#include <string>
#include <vector>

#include "../utils/message_archive.h"
#include "pdw.h"

void MessageArchiveManagerInitialize(void);
void MessageArchiveManagerShutdown(void);
void MessageArchiveSettingsChanged(void);
bool MessageArchivePagerCounts(pdw::pagers::Minute begin, pdw::pagers::Minute end, pdw::pagers::Counts& counts);
void MessageArchivePublishEvent(const pdw::publishing::PublishEvent& event);
bool MessageArchiveAnnotateEvent(pdw::publishing::PublishEvent& event);

bool MessageArchiveListCapcodes(const std::string& search,
	std::vector<pdw::archive::CapcodeEntry>& entries, std::string& error);
bool MessageArchiveUpsertCapcode(const pdw::archive::CapcodeEntry& entry,
	std::string& error);
bool MessageArchiveImportCapcodes(
	const std::vector<pdw::archive::CapcodeEntry>& imported,
	pdw::archive::CapcodeImportStats& stats, std::string& error);
bool MessageArchiveAddMissingCapcodes(
	const std::vector<pdw::archive::CapcodeEntry>& imported,
	pdw::archive::CapcodeAddMissingStats& stats, std::string& error);
bool MessageArchiveDeleteCapcode(long long id, std::string& error);
bool MessageArchiveDeleteCapcode(const std::string& protocol,
	const std::string& address, std::string& error);
bool MessageArchiveResetCapcodeHitCounter(long long id, std::string& error);
bool MessageArchiveReloadRuntimeFilters(std::string& error);
bool MessageArchivePersistRuntimeFilterState(std::string& error);
bool MessageArchiveSyncExternalDirectoryChanges(bool persistPendingHits,
	bool* reloaded = NULL);
bool MessageArchiveExportCapcodesCsv(std::string& csv, std::string& error);
bool MessageArchiveReplaceCapcodesCsv(const std::string& csv, int& rejected,
	std::string& error);
bool MessageArchiveReplaceLegacyFilters(const FILTERLIST& filters,
	std::string& error);
void MessageArchiveConvertLegacyFilters(const FILTERLIST& filters,
	std::vector<pdw::archive::CapcodeEntry>& entries);
bool MessageArchiveMergeLegacyFilters(const FILTERLIST& filters,
	std::string& error);
bool MessageArchiveQueryHistory(const pdw::archive::HistoryQuery& query,
	std::vector<pdw::archive::HistoryRow>& rows, int& total, std::string& error,
	pdw::archive::HistoryReview* review = nullptr);
bool MessageArchiveExportHistoryCsv(const pdw::archive::HistoryQuery& query,
	std::ostream& output, int& exported, std::string& error,
	const pdw::archive::HistoryReview* review = nullptr);
bool MessageArchivePurgeHistory(unsigned int retentionDays, int& removed,
	std::string& error);

std::string MessageArchiveBuildMessagesJson(const pdw::archive::HistoryQuery& query,
	pdw::archive::HistoryReview* review = nullptr);
std::string MessageArchiveBuildCapcodesJson(const std::string& search);
std::string MessageArchiveStatusText(void);
unsigned short MessageArchiveDashboardPort(void);

#ifdef PDW_MESSAGE_ARCHIVE_MANAGER_TEST_HOOKS
enum MessageArchiveManagerTestHookStage
{
	MESSAGE_ARCHIVE_TEST_BEFORE_OPERATION_LOCK = 1,
	MESSAGE_ARCHIVE_TEST_AFTER_ARCHIVE_OPEN = 2,
	MESSAGE_ARCHIVE_TEST_BEFORE_FILTER_PUBLICATION = 3
};

typedef void (*MessageArchiveManagerTestHook)(MessageArchiveManagerTestHookStage stage,
	const char* resolvedPath, void* context);
void MessageArchiveManagerSetTestHook(MessageArchiveManagerTestHook hook, void* context);
#endif

#endif
