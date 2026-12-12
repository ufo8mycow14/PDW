#include "update_install.h"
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

bool StaticFile(const std::string& name)
{
	return name != "PDW.INI" && name != "filters.ini" && name != "base-ids.txt" && name != "language.df" &&
		name.find("Receivers/") != 0 && name.find("Wavfiles/") != 0;
}

bool Managed(const fs::path& name, const Manifest& files, const fs::path& executable)
{
	if (name == executable || name == L"installation-architecture.txt") return true;
	const auto encoded = name.generic_u8string();
	const std::string relative(encoded.begin(), encoded.end());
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
		for (const auto& entry : fs::recursive_directory_iterator(folder))
		{
			const auto path = entry.path();
			Check(!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT));
			if (entry.is_directory()) continue;
			const auto relative = path.lexically_relative(folder);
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
