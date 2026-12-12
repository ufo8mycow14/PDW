#pragma once

#include "update_feed.h"

namespace pdw::updates {

bool SafeDirectory(const std::filesystem::path& folder);
bool MatchesBuild(const std::filesystem::path& folder, const std::string& commit);
Result InstallWithBackup(const std::filesystem::path& current, const std::filesystem::path& backup,
	const Manifest& files, const std::function<bool()>& install, const std::function<bool()>& restart = {});

}
