#include "update_feed.h"
#include <winhttp.h>
#include <memory>
#include <vector>

namespace pdw::updates {
namespace {
using Internet = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

void Check(bool ok)
{
	if (!ok) throw Result::Offline;
}

std::string Request(const std::wstring& host, const std::wstring& path, size_t limit, std::wstring* redirect = nullptr)
{
	const auto started = GetTickCount64();
	Internet session(WinHttpOpen(L"PDW-Update/1", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
	Check(session && WinHttpSetTimeouts(session.get(), 10000, 10000, 15000, 20000));
	Internet server(WinHttpConnect(session.get(), host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
	Check(server != nullptr);
	Internet request(WinHttpOpenRequest(server.get(), L"GET", path.c_str(), nullptr, nullptr, nullptr,
		WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH), WinHttpCloseHandle);
	DWORD disabled = WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
	Check(request && WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)));
	const auto headers = host == L"api.github.com" ?
		(path.find(L"/contents/") != std::wstring::npos ? L"Accept: application/vnd.github.raw+json" :
			L"Accept: application/vnd.github+json") : L"Accept: */*";
	Check(WinHttpSendRequest(request.get(), headers, static_cast<DWORD>(-1), nullptr, 0, 0, 0) &&
		WinHttpReceiveResponse(request.get(), nullptr));
	DWORD status = 0, length = sizeof(status);
	Check(WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
		nullptr, &status, &length, nullptr) != FALSE);
	if (redirect)
	{
		std::vector<wchar_t> location(8192);
		length = static_cast<DWORD>(location.size() * sizeof(wchar_t));
		Check(status == 302 && WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION,
			nullptr, location.data(), &length, nullptr));
		redirect->assign(location.data(), length / sizeof(wchar_t));
		return {};
	}
	Check(status == 200);
	std::string data;
	if (limit > 4096 * 1024) data.reserve(limit);
	std::vector<char> buffer(32768);
	for (;;)
	{
		DWORD count = 0;
		Check(GetTickCount64() - started < 120000 && WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count));
		if (!count) return data;
		if (count > limit - data.size()) throw Result::InvalidDownload;
		data.append(buffer.data(), count);
	}
}
}

bool TrustedBlob(std::wstring_view url)
{
	constexpr std::wstring_view prefix = L"https://productionresultssa";
	constexpr std::wstring_view suffix = L".blob.core.windows.net/actions-results/";
	if (url.substr(0, prefix.size()) != prefix || url.size() > 8192) return false;
	url.remove_prefix(prefix.size());
	const auto digits = url.find_first_not_of(L"0123456789");
	if (!digits || digits > 3 || url.substr(digits, suffix.size()) != suffix) return false;
	for (const auto character : url)
		if (character < 33 || character > 126 || character == L'\\' || character == L'#') return false;
	return true;
}

std::string Api(const std::wstring& path)
{
	return Request(L"api.github.com", L"/repos/ufo8mycow14/PDW" + path, 4 * 1024 * 1024);
}

std::string Download(const Candidate& target)
{
	if (!target.artifact || !target.bytes || target.bytes > maxArchive) throw Result::InvalidDownload;
	std::wstring location;
	Request(L"nightly.link", L"/ufo8mycow14/PDW/actions/artifacts/" + std::to_wstring(target.artifact) + L".zip", 0, &location);
	if (!TrustedBlob(location)) throw Result::Untrusted;
	const auto split = location.find(L'/', 8);
	return Request(location.substr(8, split - 8), location.substr(split), target.bytes);
}
}
