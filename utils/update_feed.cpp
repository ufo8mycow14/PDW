#include "update_feed.h"
#include "Headers/version.h"
#include <bcrypt.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <vector>
#include <charconv>
#include <fstream>
#include <set>
#include <sstream>
#include <tuple>

namespace pdw::updates {
namespace {
using winrt::Windows::Data::Json::JsonObject;
constexpr uint64_t repository = 1329372675;
constexpr uint64_t owner = 301272714;
constexpr uint64_t buildWorkflow = 330800294;
constexpr uint64_t scanWorkflow = 330847327;
constexpr uint64_t scheduledScanBot = 62310815;

void Require(bool valid, Result error = Result::Untrusted)
{
	if (!valid) throw error;
}

class Sha256
{
	BCRYPT_HASH_HANDLE state = nullptr;
public:
	Sha256()
	{
		Require(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &state, nullptr, 0, nullptr, 0, 0) >= 0);
	}
	Sha256(const Sha256&) = delete;
	Sha256& operator=(const Sha256&) = delete;
	~Sha256() { BCryptDestroyHash(state); }
	void Add(const char* data, size_t count)
	{
		Require(count <= ULONG_MAX && BCryptHashData(state, reinterpret_cast<PUCHAR>(const_cast<char*>(data)),
			static_cast<ULONG>(count), 0) >= 0);
	}
	std::string Finish()
	{
		constexpr char hex[] = "0123456789abcdef";
		unsigned char bytes[32]{};
		if (BCryptFinishHash(state, bytes, sizeof(bytes), 0) < 0) throw Result::Untrusted;
		std::string output;
		for (const auto value : bytes)
		{
			output += hex[value >> 4];
			output += hex[value & 15];
		}
		return output;
	}
};

bool Hex(std::string_view text, size_t length)
{
	return text.size() == length && text.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

uint64_t Number(const JsonObject& object, const wchar_t* key = L"id")
{
	const double value = object.GetNamedNumber(key);
	Require(value >= 0 && value <= 9007199254740991.0 && value == static_cast<double>(static_cast<uint64_t>(value)));
	return static_cast<uint64_t>(value);
}

JsonObject Read(const Fetch& fetch, const std::wstring& path)
{
	return JsonObject::Parse(winrt::to_hstring(fetch(path)));
}

uint64_t BuildFor(const Fetch& fetch, const std::wstring& head)
{
	constexpr unsigned pageSize = 100;
	constexpr unsigned maxPages = 5;
	uint64_t build = 0, scan = 0;
	uint64_t seen = 0;
	for (unsigned page = 1; page <= maxPages; ++page)
	{
		const auto response = Read(fetch, L"/actions/runs?head_sha=" + head +
			L"&per_page=" + std::to_wstring(pageSize) + L"&page=" + std::to_wstring(page));
		const auto runs = response.GetNamedArray(L"workflow_runs");
		for (const auto& entry : runs)
		{
			const auto run = entry.GetObject();
			const auto workflow = Number(run, L"workflow_id");
			if (workflow != buildWorkflow && workflow != scanWorkflow) continue;
			const bool isBuild = workflow == buildWorkflow;
			if (run.GetNamedString(L"event") != (isBuild ? L"push" : L"dynamic")) continue;
			const auto actor = Number(run.GetNamedObject(L"actor"));
			const auto trigger = Number(run.GetNamedObject(L"triggering_actor"));
			const bool supplemental = !isBuild && actor == scheduledScanBot && trigger == scheduledScanBot &&
				run.GetNamedString(L"name") == L"Scheduled";
			Require(run.GetNamedString(L"path") == (isBuild ? L".github/workflows/build.yml" : L"dynamic/github-code-scanning/codeql") &&
				run.GetNamedString(L"head_branch") == L"master" && run.GetNamedString(L"head_sha") == head &&
				Number(run.GetNamedObject(L"repository")) == repository && Number(run.GetNamedObject(L"head_repository")) == repository &&
				(supplemental || (actor == owner && trigger == owner)));
			Require(run.GetNamedString(L"status") == L"completed" && run.GetNamedString(L"conclusion") == L"success", Result::Pending);
			if (supplemental) continue;
			auto& id = isBuild ? build : scan;
			Require(!id);
			id = Number(run);
		}
		seen += runs.Size();
		if (runs.Size() == 0) break;
		const bool hasTotal = response.HasKey(L"total_count");
		if (hasTotal ? (seen >= Number(response, L"total_count")) : (runs.Size() < pageSize)) break;
	}
	Require(build && scan, Result::Pending);
	return build;
}

bool ParsePackage(const std::string& name, Candidate& target)
{
	const std::string suffix = "-Setup-Unsigned-CI";
	if (name.size() < suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix)) return false;
	const char* cursor = name.data();
	const auto end = cursor + name.size();
	auto consume = [&](std::string_view literal) {
		Require(std::string_view(cursor, static_cast<size_t>(end - cursor)).substr(0, literal.size()) == literal);
		cursor += literal.size();
	};
	auto part = [&]() {
		unsigned value = 0;
		const auto parsed = std::from_chars(cursor, end, value);
		Require(parsed.ec == std::errc() && value <= 65535 && (parsed.ptr - cursor == 1 || *cursor != '0'));
		cursor = parsed.ptr;
		return value;
	};
	consume("PDW-v");
	const auto major = part();
	consume(".");
	const auto minor = part();
	consume(".");
	const auto patch = part();
	consume("-");
	const auto year = part();
	consume("-Release-Setup-Unsigned-CI");
	Require(cursor == end && year >= 2026 && year <= 9999 &&
		std::make_tuple(major, minor, patch) >= std::make_tuple(static_cast<unsigned>(PDW_VERSION_MAJOR),
			static_cast<unsigned>(PDW_VERSION_MINOR), static_cast<unsigned>(PDW_VERSION_PATCH)));
	target.package = name.substr(0, name.size() - suffix.size());
	target.executable = target.package + ".exe";
	std::replace(target.executable.begin(), target.executable.end(), '-', ' ');
	return true;
}

void VerifyWorkflow(const Fetch& fetch, const Candidate& target)
{
	auto workflow = fetch(L"/contents/.github/workflows/build.yml?ref=" + std::wstring(target.commit.begin(), target.commit.end()));
	workflow.erase(std::remove(workflow.begin(), workflow.end(), '\r'), workflow.end());
	size_t offset = 0;
	while ((offset = workflow.find(target.package, offset)) != std::string::npos)
	{
		workflow.replace(offset, target.package.size(), "PDW-PACKAGE");
		offset += 11;
	}
	Require(Hash(workflow) == PDW_WORKFLOW_HASH);
}

uint32_t Field(std::string_view bytes, size_t position, unsigned length)
{
	Require(position <= bytes.size() && length <= bytes.size() - position, Result::InvalidDownload);
	uint32_t value = 0;
	for (unsigned index = 0; index < length; ++index)
		value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[position + index])) << (8 * index);
	return value;
}

std::map<std::string, std::string_view> Entries(std::string_view bytes)
{
	constexpr auto invalid = Result::InvalidDownload;
	Require(bytes.size() >= 22 && bytes.size() <= maxArchive, invalid);
	const size_t end = bytes.size() - 22;
	Require(Field(bytes, end, 4) == 0x06054b50 && !Field(bytes, end + 4, 4) &&
		Field(bytes, end + 8, 4) == 0x00040004 && !Field(bytes, end + 20, 2), invalid);
	const size_t directory = Field(bytes, end + 16, 4);
	Require(directory <= end && Field(bytes, end + 12, 4) == end - directory, invalid);
	std::map<std::string, std::string_view> entries;
	size_t position = directory;
	for (unsigned index = 0; index < 4; ++index)
	{
		Require(position <= end && end - position >= 46 && Field(bytes, position, 4) == 0x02014b50 &&
			!(Field(bytes, position + 8, 2) & ~0x808u) && !Field(bytes, position + 10, 2), invalid);
		const auto size = Field(bytes, position + 24, 4);
		const auto length = Field(bytes, position + 28, 2);
		const size_t local = Field(bytes, position + 42, 4);
		Require(size && size == Field(bytes, position + 20, 4) && length && length < 128 &&
			local <= directory && directory - local >= 30 && Field(bytes, local, 4) == 0x04034b50 &&
			Field(bytes, local + 6, 4) == Field(bytes, position + 8, 4) && Field(bytes, local + 26, 2) == length, invalid);
		const auto name = bytes.substr(position + 46, length);
		const auto start = local + 30 + length + Field(bytes, local + 28, 2);
		Require(name == bytes.substr(local + 30, length) && start <= directory && size <= directory - start &&
			entries.emplace(std::string(name), bytes.substr(start, size)).second, invalid);
		position += 46 + length + Field(bytes, position + 30, 2) + Field(bytes, position + 32, 2);
	}
	Require(position == end, invalid);
	return entries;
}

Manifest ParseManifest(std::string_view contents, const Candidate& target, const std::string& architecture)
{
	constexpr auto invalid = Result::InvalidDownload;
	Require(contents.size() < 512 * 1024, invalid);
	std::istringstream stream{std::string(contents)};
	auto next = [&]() {
		std::string line;
		std::getline(stream, line);
		if (!line.empty() && line.back() == '\r') line.pop_back();
		return line;
	};
	Require(next() == "PDW-INSTALLER-INPUT-MANIFEST v1" && next() == "commit=" + target.commit &&
		next() == "architecture=" + architecture, invalid);
	Manifest files;
	std::set<std::string> unique;
	while (stream.peek() != EOF)
	{
		const auto line = next();
		Require(line.size() > 66 && Hex(line.substr(0, 64), 64) && line.substr(64, 2) == "  ", invalid);
		auto name = line.substr(66);
		Require(name.size() < MAX_PATH && name.front() != '/' && name.back() != '/' && name.back() != '.' &&
			name.back() != ' ' && name.find_first_of("\\:*?\"<>|") == std::string::npos &&
			name.find("..") == std::string::npos && name.find("//") == std::string::npos &&
			name.find("./") == std::string::npos && name.find(" /") == std::string::npos, invalid);
		files.emplace(name, line.substr(0, 64));
		for (auto& character : name)
		{
			Require(character >= ' ' && character <= '~', invalid);
			if (character >= 'A' && character <= 'Z') character += 'a' - 'A';
		}
		Require(unique.insert(name).second, invalid);
	}
	Require(files.count(target.executable) && files.count("PDW_BUILD_COMMIT.txt") && files.count("PDW.INI"), invalid);
	return files;
}
}

std::string Hash(std::string_view data)
{
	Sha256 hash;
	hash.Add(data.data(), data.size());
	return hash.Finish();
}

std::string HashFile(const std::filesystem::path& file)
{
	std::ifstream input(file, std::ios::binary);
	Sha256 hash;
	std::vector<char> buffer(65536);
	while (input.read(buffer.data(), buffer.size()) || input.gcount())
		hash.Add(buffer.data(), static_cast<size_t>(input.gcount()));
	Require(input.eof() && !input.bad(), Result::InvalidDownload);
	return hash.Finish();
}

std::string Head(const Fetch& fetch)
{
	const auto ref = Read(fetch, L"/git/ref/heads/master");
	const auto object = ref.GetNamedObject(L"object");
	const auto head = winrt::to_string(object.GetNamedString(L"sha"));
	Require(ref.GetNamedString(L"ref") == L"refs/heads/master" && object.GetNamedString(L"type") == L"commit" && Hex(head, 40));
	return head;
}

Candidate FindCandidate(const std::string& base, const Fetch& fetch)
{
	Require(Hex(base, 40));
	Candidate target;
	target.commit = Head(fetch);
	if (target.commit == base) throw Result::Current;
	const std::wstring head(winrt::to_hstring(target.commit));
	const auto compare = Read(fetch, L"/compare/" + std::wstring(base.begin(), base.end()) + L"..." + head + L"?per_page=1&page=2");
	Require(compare.GetNamedString(L"status") == L"ahead" && Number(compare, L"ahead_by") && !Number(compare, L"behind_by") &&
		winrt::to_string(compare.GetNamedObject(L"base_commit").GetNamedString(L"sha")) == base);
	const auto runId = BuildFor(fetch, head);
	const auto artifacts = Read(fetch, L"/actions/runs/" + std::to_wstring(runId) + L"/artifacts?per_page=100");
	Require(Number(artifacts, L"total_count") <= 100);
	for (const auto& item : artifacts.GetNamedArray(L"artifacts"))
	{
		const auto artifact = item.GetObject();
		if (!ParsePackage(winrt::to_string(artifact.GetNamedString(L"name")), target)) continue;
		Require(!target.artifact && !artifact.GetNamedBoolean(L"expired"));
		const auto run = artifact.GetNamedObject(L"workflow_run");
		Require(Number(run) == runId && Number(run, L"repository_id") == repository && Number(run, L"head_repository_id") == repository &&
			run.GetNamedString(L"head_sha") == head && run.GetNamedString(L"head_branch") == L"master");
		const auto digest = winrt::to_string(artifact.GetNamedString(L"digest"));
		const auto bytes = Number(artifact, L"size_in_bytes");
		Require(digest.substr(0, 7) == "sha256:" && Hex(digest.substr(7), 64) && bytes && bytes <= maxArchive);
		target.digest = digest.substr(7);
		target.bytes = static_cast<size_t>(bytes);
		target.artifact = Number(artifact);
	}
	Require(target.artifact != 0, Result::Pending);
	VerifyWorkflow(fetch, target);
	return target;
}

Payload VerifyArchive(const Candidate& target, std::string_view bytes, const std::string& architecture)
{
	constexpr auto invalid = Result::InvalidDownload;
	Require(bytes.size() == target.bytes && bytes.size() <= maxArchive && Hash(bytes) == target.digest, invalid);
	const auto entries = Entries(bytes);
	const auto name = target.package + "-Setup.exe";
	auto read = [&](const std::string& key) {
		const auto found = entries.find(key);
		Require(found != entries.end(), invalid);
		return found->second;
	};
	Payload output;
	output.setup = read(name);
	output.digest = Hash(output.setup);
	auto sidecar = read(name + ".sha256");
	while (!sidecar.empty() && (sidecar.back() == '\r' || sidecar.back() == '\n')) sidecar.remove_suffix(1);
	Require(sidecar.size() == 66 + name.size() && sidecar.substr(64) == "  " + name &&
		_strnicmp(output.digest.c_str(), sidecar.data(), 64) == 0, invalid);
	for (const std::string platform : {"Win32", "x64"})
	{
		auto files = ParseManifest(read("PDW-" + platform + ".sha256"), target, platform);
		if (platform == architecture) output.files = std::move(files);
	}
	Require(!output.files.empty(), invalid);
	return output;
}
}
