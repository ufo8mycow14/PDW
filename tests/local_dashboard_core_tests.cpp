#include "local_dashboard_server.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include "message_archive.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

std::string MessageArchiveBuildMessagesJson(const pdw::archive::HistoryQuery& query,
	pdw::archive::HistoryReview* review)
{
	if (review)
	{
		if (query.search == "clock" && (review->through != 21 || review->revision != 91 ||
			query.sinceUtc != pdw::archive::HistorySinceHours(24, 134000000000000000ULL)))
			return "{\"error\":\"Review not preserved\"}";
		if (review->through < 0) review->through = 0;
		return "{\"version\":1,\"total\":0,\"offset\":0,\"review\":\"" + review->Token() + "\",\"events\":[]}";
	}
	if (query.limit == 50 && query.offset == 100 && query.search == "Test & check" && query.protocol == "FLEX" &&
		query.filteredOnly && query.assembly == pdw::archive::AssemblyFilter::Incomplete && query.sinceUtc.size() == 24)
		return "{\"version\":1,\"total\":100,\"offset\":100,\"events\":[]}";
	if (query.search == "defaults" && (query.limit != 200 || query.offset != 0))
		return "{\"version\":1,\"error\":\"unexpected pagination\",\"events\":[]}";
	return "{\"version\":1,\"total\":0,\"offset\":0,\"events\":[]}";
}
std::string MessageArchiveBuildCapcodesJson(const std::string&) { return "{\"capcodes\":[]}"; }

namespace
{
	void Expect(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAILED: " << message << '\n';
			std::exit(1);
		}
	}

	std::string Exchange(const sockaddr_in& endpoint, const std::string& request)
	{
		SOCKET client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		Expect(client != INVALID_SOCKET && connect(client, reinterpret_cast<const sockaddr*>(&endpoint),
			sizeof(endpoint)) == 0, "loopback request connects");
		const DWORD timeout = 5000;
		Expect(setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout),
			sizeof(timeout)) == 0, "client timeout set");
		std::size_t sent = 0;
		while (sent < request.size())
		{
			const int count = send(client, request.data() + sent, static_cast<int>(request.size() - sent), 0);
			Expect(count > 0, "request sent");
			sent += count;
		}
		std::string response;
		char buffer[2048];
		int count = 0;
		while ((count = recv(client, buffer, sizeof(buffer), 0)) > 0) response.append(buffer, count);
		closesocket(client);
		Expect(count == 0, "response completes without socket error");
		return response;
	}
}

int main(int argc, char** argv)
{
	std::string path, query;
	Expect(pdw::dashboard::ParseRequestTarget(
		"GET /api/v1/messages?q=Station+Alpha&limit=50 HTTP/1.1\r\nHost: localhost\r\n\r\n",
		path, query), "valid GET target parses");
	Expect(path == "/api/v1/messages", "request path parsed");
	Expect(pdw::dashboard::HasAllowedHostHeader(
		"GET / HTTP/1.1\r\nHost: localhost:8090\r\n\r\n", 8090),
		"localhost Host header accepted");
	Expect(pdw::dashboard::HasAllowedHostHeader(
		"GET / HTTP/1.1\r\nhOsT: 127.0.0.1\r\n\r\n", 8090),
		"loopback Host header accepted case-insensitively");
	Expect(!pdw::dashboard::HasAllowedHostHeader(
		"GET / HTTP/1.1\r\nHost: attacker.example\r\n\r\n", 8090),
		"non-local Host header rejected");
	Expect(!pdw::dashboard::HasAllowedHostHeader(
		"GET / HTTP/1.1\r\nHost: localhost:9000\r\n\r\n", 8090),
		"wrong local port rejected");
	Expect(!pdw::dashboard::HasAllowedHostHeader(
		"GET / HTTP/1.1\r\nHost: localhost:+8090\r\n\r\n", 8090),
		"only decimal digits are accepted in the local port");
	Expect(!pdw::dashboard::HasAllowedHostHeader(
		"GET / HTTP/1.1\r\nHost: localhost\r\nHost: 127.0.0.1\r\n\r\n", 8090),
		"duplicate Host header rejected");
	Expect(pdw::dashboard::QueryValue(query, "q") == "Station Alpha", "query value decoded");
	Expect(!pdw::dashboard::ParseRequestTarget("POST / HTTP/1.1\r\n\r\n", path, query),
		"non-GET request rejected");
	for (const char* request : { "GET / HTTP/1.1", "GET /path\t HTTP/1.1\r\n", "GET / HTTP/1.1 extra\r\n",
		"GET / HTTP/2.0\r\n", "GET /#fragment HTTP/1.1\r\n", "GET /bad\\path HTTP/1.0\r\n" })
		Expect(!pdw::dashboard::ParseRequestTarget(request, path, query), "ambiguous request line rejected");
	for (const char* field : { "Host: localhost\r\n", "Host: localhost\r\n Host: localhost\r\n\r\n",
		"Host: localhost\r\nHost : localhost\r\n\r\n", "Host: localhost\r\nX-Test: a\nb\r\n\r\n" })
		Expect(!pdw::dashboard::HasAllowedHostHeader(std::string("GET / HTTP/1.1\r\n") + field, 8090),
			"incomplete, folded or malformed header rejected");
	Expect(!pdw::dashboard::ParseRequestTarget("GET /../secret HTTP/1.1\r\n\r\n", path, query),
		"path traversal rejected");
	const std::string html = pdw::dashboard::BuildDashboardHtml();
	Expect(html.find("/dashboard.js") != std::string::npos && html.find("/dashboard.css") != std::string::npos,
		"dashboard references embedded assets");

	pdw::dashboard::LocalDashboardServer server;
	std::string error;
	unsigned short port = 0;
	for (unsigned short candidate = 49190; candidate < 49210 && !port; ++candidate)
		if (server.Start(candidate, error)) port = candidate;
	Expect(port != 0 && server.IsRunning(), "loopback dashboard listener starts");
	if (argc == 2 && std::string(argv[1]) == "--serve-fixture")
	{
		std::cout << port << std::endl;
		std::cin.get();
		return 0;
	}
	WSADATA sockets = {};
	Expect(WSAStartup(MAKEWORD(2, 2), &sockets) == 0, "test client sockets start");
	sockaddr_in endpoint = {};
	endpoint.sin_family = AF_INET;
	endpoint.sin_port = htons(port);
	inet_pton(AF_INET, "127.0.0.1", &endpoint.sin_addr);
	const std::string script = Exchange(endpoint, "GET /dashboard.js HTTP/1.1\r\nHost: localhost\r\n\r\n");
	Expect(script.find("Content-Type: text/javascript") != std::string::npos &&
		script.find("/api/v1/messages") != std::string::npos && script.find("address_name") != std::string::npos,
		"dashboard script renders directory names using the versioned API");
	const std::string home = Exchange(endpoint, "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");
	for (const char* route : { "/", "/index.html", "/dashboard.css", "/dashboard.js", "/health",
		"/api/v1/messages", "/api/v1/capcodes" })
	{
		const std::string target = std::string("GET ") + route + " HTTP/1.1\r\n";
		const std::string response = Exchange(endpoint, target + "Host: 127.0.0.1\r\n\r\n");
		Expect(response.find("HTTP/1.1 200 OK") == 0 && response.find("Cache-Control: no-store") != std::string::npos &&
			response.find("Cross-Origin-Resource-Policy: same-origin") != std::string::npos &&
			response.find("X-Content-Type-Options: nosniff") != std::string::npos &&
			response.find("Access-Control-Allow-Origin:") == std::string::npos, "local route privacy contract");
		Expect(Exchange(endpoint, target + "Host: not-local.invalid\r\n\r\n").find("HTTP/1.1 403 ") == 0,
			"every local route requires an allowed host");
	}
	Expect(home.find("Content-Security-Policy: default-src 'none'") != std::string::npos &&
		home.find("unsafe-inline") == std::string::npos && home.find(html) != std::string::npos,
		"dashboard content uses the local asset policy");
	const std::string prefix = "GET /health HTTP/1.1\r\nHost: localhost\r\nX-Test: ";
	const std::string exact = prefix + std::string(8192 - prefix.size() - 4, 'A') + "\r\n\r\n";
	Expect(Exchange(endpoint, exact).find("HTTP/1.1 200 OK") == 0, "8 KiB header is accepted");
	Expect(Exchange(endpoint, prefix + "A" + exact.substr(prefix.size())).find("HTTP/1.1 431 ") == 0,
		"a complete header one byte above 8 KiB is rejected");
	const std::string page = Exchange(endpoint, "GET /api/v1/messages?limit=50&offset=100&q=Test+%26+check"
		"&protocol=FLEX&filtered=1&assembly=incomplete&hours=24 HTTP/1.1\r\nHost: localhost\r\n\r\n");
	Expect(page.find("HTTP/1.1 200 OK") == 0 && page.find("Cache-Control: no-store") != std::string::npos &&
		page.find("\"offset\":100") != std::string::npos, "versioned API forwards every typed page parameter");
	const auto start = Exchange(endpoint, "GET /api/v1/messages?review=start HTTP/1.1\r\nHost: localhost\r\n\r\n");
	Expect(start.find("\"review\":\"0.0.") != std::string::npos, "a new review has a clock even on an empty archive");
	const auto resumed = Exchange(endpoint, "GET /api/v1/messages?q=clock&hours=24&review=21.91.134000000000000000 HTTP/1.1\r\nHost: localhost\r\n\r\n");
	Expect(resumed.find("\"review\":\"21.91.134000000000000000\"") != std::string::npos,
		"resuming a review preserves the original UTC window and insertion boundary");
	for (const char* invalid : { "hours=3", "hours=24x", "assembly=unknown", "assembly=joined%00",
		"review", "review=", "review=start&review=start", "review=start&%72eview=21.91.134000000000000000",
		"review=start%00", "review=1.1", "review=1.1.0", "review=1..134000000000000000",
		"review=0.1.134000000000000000", "review=-1.1.134000000000000000", "review=1.1.134000000000000000.",
		"review=9223372036854775808.1.134000000000000000", "review=1.18446744073709551616.134000000000000000",
		"review=1.1.18446744073709551616", "review=1.1.134000000000000000%00",
		"limit=2%00a&offset=1%00b", "q=a%00b", "q=%FF", "q=%C0%AF", "q=%E0%80%AF", "q=%ED%A0%80", "q=%F4%90%80%80" })
	{
		const std::string request = std::string("GET /api/v1/messages?") + invalid + " HTTP/1.1\r\nHost: localhost\r\n\r\n";
		Expect(Exchange(endpoint, request).find("HTTP/1.1 400 ") == 0, "invalid review filters, %00, and invalid UTF-8 return 400");
	}
	Expect(Exchange(endpoint, "GET /api/v1/capcodes?q=%00 HTTP/1.1\r\nHost: localhost\r\n\r\n").find("HTTP/1.1 400 ") == 0 &&
		Exchange(endpoint, "GET /api/v1/capcodes?q=%FF HTTP/1.1\r\nHost: localhost\r\n\r\n").find("HTTP/1.1 400 ") == 0,
		"capcodes endpoint rejects %00 and invalid UTF-8");
	std::string decodedOut;
	Expect(!pdw::dashboard::UrlDecodeStrict("a%00b", decodedOut) &&
		!pdw::dashboard::UrlDecodeStrict("%FF", decodedOut) &&
		pdw::dashboard::UrlDecodeStrict("caf%C3%A9+test", decodedOut) && decodedOut == "caf\xC3\xA9 test",
		"UrlDecodeStrict enforces NUL-free valid UTF-8");
	for (const char* invalid : { "limit=501&offset=100000001",
		"limit=%2B10&offset=+50", "limit=-1&offset=99999999999999999999" })
	{
		const std::string request = std::string("GET /api/v1/messages?q=defaults&") + invalid +
			" HTTP/1.1\r\nHost: localhost\r\n\r\n";
		Expect(Exchange(endpoint, request).find("\"offset\":0,\"events\":[]") != std::string::npos,
			"invalid pagination uses documented defaults");
	}
	// Verify a stalled slow client cannot starve /health.
	{
		SOCKET slow = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		Expect(slow != INVALID_SOCKET && connect(slow, reinterpret_cast<const sockaddr*>(&endpoint),
			sizeof(endpoint)) == 0, "slow client connects");
		const char partial[] = "GET /health HTTP/1.1\r\nHost: localhost\r\n";
		Expect(send(slow, partial, static_cast<int>(sizeof(partial) - 1), 0) > 0, "slow client sends partial header");
		const ULONGLONG healthStart = GetTickCount64();
		const std::string fastHealth = Exchange(endpoint, "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
		const ULONGLONG elapsed = GetTickCount64() - healthStart;
		closesocket(slow);
		Expect(fastHealth.find("HTTP/1.1 200 OK") == 0 && elapsed < 1000ULL,
			"slow partial client cannot starve /health");
	}
	const std::string directory = Exchange(endpoint, "GET /api/v1/capcodes HTTP/1.1\r\nHost: localhost\r\n\r\n");
	Expect(directory.find("\"capcodes\":[]") != std::string::npos, "capcodes endpoint returns the directory");
	Expect(Exchange(endpoint, "GET /missing HTTP/1.1\r\nHost: localhost\r\n\r\n").find("HTTP/1.1 404 ") == 0,
		"only fixed asset and API routes are served");
	const ULONGLONG started = GetTickCount64();
	std::vector<std::thread> clients;
	for (int worker = 0; worker < 8; ++worker)
	{
		clients.emplace_back([&endpoint]() {
			for (int iteration = 0; iteration < 32; ++iteration)
			{
				const std::string reply = Exchange(endpoint, "GET /api/v1/messages HTTP/1.1\r\nHost: localhost\r\n\r\n");
				Expect(reply.find("HTTP/1.1 200 OK") == 0 && reply.find("\"events\":[]") != std::string::npos,
					"concurrent synthetic requests preserve the response contract");
			}
		});
	}
	for (auto& worker : clients) worker.join();
	std::cout << "256 synthetic loopback requests with 8 clients: " << (GetTickCount64() - started) << " ms\n";
	const std::string health = Exchange(endpoint, "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
	Expect(health.find("HTTP/1.1 200 OK") == 0 && health.find("\"local_only\":true") != std::string::npos,
		"health endpoint confirms loopback-only listener");
	Expect(Exchange(endpoint, "GET /health HTTP/1.1\r\nHost: attacker.example\r\n\r\n").find("HTTP/1.1 403 ") == 0,
		"live dashboard rejects a DNS-rebinding Host header");
	Expect(Exchange(endpoint, prefix + std::string(9000, 'A') + "\r\n\r\n").find("HTTP/1.1 431 ") == 0,
		"live dashboard delivers HTTP 431 without TCP reset when headers exceed 8 KiB");
	WSACleanup();

	server.Stop();
	Expect(!server.IsRunning(), "dashboard listener stops cleanly");
	std::cout << "Local dashboard core tests passed\n";
	return 0;
}
