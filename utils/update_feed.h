#pragma once

#include "update_policy.h"
#include <filesystem>
#include <functional>
#include <map>
#include <string_view>

namespace pdw::updates {

constexpr size_t maxArchive = 64 * 1024 * 1024;
using Fetch = std::function<std::string(const std::wstring&)>;
using Manifest = std::map<std::string, std::string>;

struct Candidate
{
	std::string commit, package, executable, digest;
	uint64_t artifact = 0;
	size_t bytes = 0;
};

struct Payload
{
	std::string_view setup;
	std::string digest;
	Manifest files;
};

std::string Hash(std::string_view data);
std::string HashFile(const std::filesystem::path& file);
std::string Head(const Fetch& fetch);
Candidate FindCandidate(const std::string& base, const Fetch& fetch);
Payload VerifyArchive(const Candidate& target, std::string_view bytes, const std::string& architecture);
bool TrustedBlob(std::wstring_view url);
std::string Api(const std::wstring& path);
std::string Download(const Candidate& target);

}
