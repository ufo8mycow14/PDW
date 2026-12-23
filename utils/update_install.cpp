#include "update_install.h"
#include <cstring>
#include <fstream>
#include <vector>

namespace pdw::updates {
namespace fs = std::filesystem;
namespace {
using Snapshot = std::map<fs::path, std::string>;

bool PlainFile(const fs::path& path)
{
	const auto attributes = GetFileAttributesW(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY));
}

std::string LowerAscii(std::string value)
{
	for (char& ch : value)
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
	return value;
}

bool EndsWith(const std::string& value, const char* suffix)
{
	const std::size_t length = std::strlen(suffix);
	return value.size() >= length && value.compare(value.size() - length, length, suffix) == 0;
}

bool MutableRuntimeDirectory(const std::string& lowerRelative)
{
	static const char* const dirs[] = {
		"logfiles/", "publishqueue/", "published/", "deadletter/", "backups/"
	};
	for (const char* dir : dirs)
	{
		const std::size_t len = std::strlen(dir);
		if (lowerRelative.compare(0, len, dir) == 0 ||
			(lowerRelative.size() + 1 == len && lowerRelative.compare(0, len - 1, dir, len - 1) == 0))
			return true;
	}
	return false;
}

bool MutableRuntimeFile(const std::string& name)
{
	const std::string lower = LowerAscii(name);
	if (MutableRuntimeDirectory(lower)) return true;
	const std::size_t slash = lower.find_last_of('/');
	const std::string base = slash == std::string::npos ? lower : lower.substr(slash + 1);
	if (base.find("pdw-history.sqlite3") == 0 ||
		base.find("pdw-gateway-outbox.sqlite3") == 0 ||
		base.find("pdw-messages.sqlite3") == 0 ||
		base.find("pdw-pager-counts") == 0)
		return true;
	static const char* const suffixes[] = {
		".sqlite", ".sqlite-wal", ".sqlite-shm", ".sqlite-journal",
		".sqlite3", ".sqlite3-wal", ".sqlite3-shm", ".sqlite3-journal",
		".db", ".db-wal", ".db-shm", ".db-journal",
		".db3", ".db3-wal", ".db3-shm", ".db3-journal",
		".log", ".bak", ".pdwbackup", ".pdwjob", ".pdwjob.tmp"
	};
	for (const char* suffix : suffixes)
		if (EndsWith(base, suffix)) return true;
	return false;
}

std::string GenericUtf8(const fs::path& relative)
{
	const auto encoded = relative.generic_u8string();
	return std::string(encoded.begin(), encoded.end());
}

bool StaticFile(const std::string& name)
{
	const std::string lower = LowerAscii(name);
	return lower != "pdw.ini" && lower != "filters.ini" && lower != "base-ids.txt" && lower != "language.df" &&
		lower.find("receivers/") != 0 && lower.find("wavfiles/") != 0 && !MutableRuntimeFile(lower);
}

bool Managed(const fs::path& name, const Manifest& files, const fs::path& executable)
{
	if (name == executable || name == L"installation-architecture.txt") return true;
	const std::string relative = GenericUtf8(name);
	if (relative.size() == 12 && relative.find("unins") == 0 && relative.find_first_not_of("0123456789", 5) == 8 &&
		(relative.substr(8) == ".exe" || relative.substr(8) == ".dat" || relative.substr(8) == ".msg")) return true;
	return files.count(relative) && StaticFile(relative);
}

void Check(bool valid)
{
	if (!valid) throw Result::BackupFailed;
}

void CopyVerified(const fs::path& source, const fs::path& destination, const std::string& digest, bool replace)
{
	fs::create_directories(destination.parent_path());
	Check(SafeDirectory(destination.parent_path()) && PlainFile(source));
	if (replace && fs::exists(destination))
	{
		Check(PlainFile(destination));
		if (HashFile(destination) == digest) return;
	}
	Check(CopyFileW(source.c_str(), destination.c_str(), !replace) && HashFile(destination) == digest);
}

void RemoveVerifiedCopy(const fs::path& folder, const Snapshot& snapshot)
{
	for (const auto& entry : snapshot)
	{
		auto file = folder / entry.first;
		if (!PlainFile(file) || !SafeDirectory(file.parent_path()) || fs::hard_link_count(file) != 1 ||
			HashFile(file) != entry.second) continue;
		const DWORD attributes = GetFileAttributesW(file.c_str());
		if (attributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(file.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
		if (!DeleteFileW(file.c_str())) continue;
		for (auto parent = file.parent_path(); parent != folder; parent = parent.parent_path())
			if (!RemoveDirectoryW(parent.c_str())) break;
	}
	RemoveDirectoryW(folder.c_str());
}
}

bool SafeDirectory(const fs::path& folder)
{
	if (!folder.is_absolute() || folder == folder.root_path() || GetDriveTypeW(folder.root_path().c_str()) != DRIVE_FIXED) return false;
	for (auto part = folder; part != folder.root_path(); part = part.parent_path())
	{
		const auto attributes = GetFileAttributesW(part.c_str());
		if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
			(attributes & FILE_ATTRIBUTE_REPARSE_POINT) || part.filename() == L".." || part.filename() == L".") return false;
	}
	return true;
}

bool MatchesBuild(const fs::path& folder, const std::string& commit)
{
	const auto marker = folder / L"PDW_BUILD_COMMIT.txt";
	if (!PlainFile(marker) || fs::file_size(marker) > 80) return false;
	std::ifstream input(marker);
	std::string identity, state;
	return std::getline(input, identity) && std::getline(input, state) && identity == "commit=" + commit &&
		state == "state=clean" && input.peek() == EOF;
}

Result InstallWithBackup(const fs::path& current, const fs::path& backup, const Manifest& files,
	const std::function<bool()>& install, const std::function<bool()>& restart)
{
	const auto folder = current.parent_path();
	Snapshot snapshot;
	bool created = false;
	try
	{
		Check(SafeDirectory(folder) && SafeDirectory(backup.parent_path()) && PlainFile(current) && !files.empty());
		for (auto parent = backup.parent_path(); parent != parent.root_path(); parent = parent.parent_path())
			Check(!fs::equivalent(parent, folder));
		Check(fs::create_directory(backup) && SafeDirectory(backup));
		created = true;
		uintmax_t remaining = fs::space(backup).available;
		constexpr uintmax_t reserve = 256 * 1024 * 1024;
		Check(fs::space(folder).available > reserve);
		for (fs::recursive_directory_iterator it(folder), end; it != end; ++it)
		{
			const auto& entry = *it;
			const auto path = entry.path();
			const auto relative = path.lexically_relative(folder);
			const std::string relativeName = GenericUtf8(relative);
			if (entry.is_directory())
			{
				if (MutableRuntimeDirectory(LowerAscii(relativeName)))
				{
					it.disable_recursion_pending();
					continue;
				}
				Check(!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
				continue;
			}
			if (MutableRuntimeFile(relativeName)) continue;
			Check(!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
			Check(PlainFile(path) && fs::hard_link_count(path) == 1 && remaining > reserve && entry.file_size() < remaining - reserve);
			remaining -= entry.file_size();
			const auto digest = HashFile(path);
			CopyVerified(path, backup / relative, digest, false);
			snapshot.emplace(relative, digest);
		}
		Check(snapshot.count(current.filename()) && snapshot.count(L"PDW_BUILD_COMMIT.txt"));
	}
	catch (...)
	{
		try { if (created) RemoveVerifiedCopy(backup, snapshot); } catch (...) {}
		return Result::BackupFailed;
	}
	try
	{
		Check(install());
		for (const auto& entry : files)
		{
			if (!StaticFile(entry.first)) continue;
			const auto path = folder / fs::path(entry.first);
			Check(PlainFile(path) && SafeDirectory(path.parent_path()) && HashFile(path) == entry.second);
		}
		for (const auto& entry : snapshot)
		{
			if (Managed(entry.first, files, current.filename())) continue;
			const auto path = folder / entry.first;
			Check(PlainFile(path) && SafeDirectory(path.parent_path()) && HashFile(path) == entry.second);
		}
	}
	catch (...)
	{
		try
		{
			for (const auto& entry : snapshot)
			{
				const auto original = backup / entry.first;
				Check(HashFile(original) == entry.second);
				CopyVerified(original, folder / entry.first, entry.second, true);
			}
			for (const auto& entry : files)
			{
				const auto relative = fs::path(entry.first);
				const auto path = folder / relative;
				if (!StaticFile(entry.first) || fs::exists(backup / relative) || !fs::exists(path)) continue;
				Check(PlainFile(path) && SafeDirectory(path.parent_path()) && fs::hard_link_count(path) == 1 &&
					HashFile(path) == entry.second && DeleteFileW(path.c_str()));
			}
			return Result::Restored;
		}
		catch (...) { return Result::RecoveryNeeded; }
	}
	try { if (restart && !restart()) return Result::RestartFailed; }
	catch (...) { return Result::RestartFailed; }
	try { RemoveVerifiedCopy(backup, snapshot); } catch (...) {}
	return Result::Installed;
}
}
