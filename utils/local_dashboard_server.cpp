#include "local_dashboard_server.h"
#include "dashboard_assets.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <sstream>
#include <vector>

#include "headers\message_archive_manager.h"
#include "history_window.h"

namespace pdw
{
namespace dashboard
{
namespace
{
	const std::size_t MaxHeaderBytes = 8192;
	const std::size_t MaxWorkerThreads = 8;
	const std::size_t MaxPendingClients = 8;
	const ULONGLONG HeaderDeadlineMs = 1500ULL;
	const DWORD SendTimeoutMs = 1500;

	bool IsValidUtf8(const std::string& text)
	{
		const unsigned char* bytes = reinterpret_cast<const unsigned char*>(text.data());
		const std::size_t length = text.size();
		std::size_t i = 0;
		while (i < length)
		{
			const unsigned char c = bytes[i];
			if (c == 0x00u) return false;
			if (c < 0x80u) { ++i; continue; }
			if (c >= 0xC2u && c <= 0xDFu)
			{
				if (i + 1 >= length || (bytes[i + 1] & 0xC0u) != 0x80u) return false;
				i += 2;
				continue;
			}
			if (c == 0xE0u)
			{
				if (i + 2 >= length || bytes[i + 1] < 0xA0u || bytes[i + 1] > 0xBFu ||
					(bytes[i + 2] & 0xC0u) != 0x80u) return false;
				i += 3;
				continue;
			}
			if ((c >= 0xE1u && c <= 0xECu) || (c >= 0xEEu && c <= 0xEFu))
			{
				if (i + 2 >= length || (bytes[i + 1] & 0xC0u) != 0x80u ||
					(bytes[i + 2] & 0xC0u) != 0x80u) return false;
				i += 3;
				continue;
			}
			if (c == 0xEDu)
			{
				if (i + 2 >= length || bytes[i + 1] < 0x80u || bytes[i + 1] > 0x9Fu ||
					(bytes[i + 2] & 0xC0u) != 0x80u) return false;
				i += 3;
				continue;
			}
			if (c == 0xF0u)
			{
				if (i + 3 >= length || bytes[i + 1] < 0x90u || bytes[i + 1] > 0xBFu ||
					(bytes[i + 2] & 0xC0u) != 0x80u || (bytes[i + 3] & 0xC0u) != 0x80u) return false;
				i += 4;
				continue;
			}
			if (c >= 0xF1u && c <= 0xF3u)
			{
				if (i + 3 >= length || (bytes[i + 1] & 0xC0u) != 0x80u ||
					(bytes[i + 2] & 0xC0u) != 0x80u || (bytes[i + 3] & 0xC0u) != 0x80u) return false;
				i += 4;
				continue;
			}
			if (c == 0xF4u)
			{
				if (i + 3 >= length || bytes[i + 1] < 0x80u || bytes[i + 1] > 0x8Fu ||
					(bytes[i + 2] & 0xC0u) != 0x80u || (bytes[i + 3] & 0xC0u) != 0x80u) return false;
				i += 4;
				continue;
			}
			return false;
		}
		return true;
	}

	bool SendAll(SOCKET client, const char* data, std::size_t size)
	{
		std::size_t sent = 0;
		while (sent < size)
		{
			const int result = send(client, data + sent,
				static_cast<int>((std::min)(size - sent, static_cast<std::size_t>(16384))), 0);
			if (result <= 0) return false;
			sent += static_cast<std::size_t>(result);
		}
		return true;
	}

	void SendResponse(SOCKET client, int status, const char* statusText,
		const char* contentType, const std::string& body)
	{
		std::ostringstream header;
		header << "HTTP/1.1 " << status << ' ' << statusText << "\r\n"
			<< "Content-Type: " << contentType << "\r\n"
			<< "Content-Length: " << body.size() << "\r\n"
			<< "Cache-Control: no-store\r\n"
			<< "X-Content-Type-Options: nosniff\r\n"
			<< "X-Frame-Options: DENY\r\n"
			<< "Cross-Origin-Resource-Policy: same-origin\r\n"
			<< "Referrer-Policy: no-referrer\r\n"
			<< "Content-Security-Policy: default-src 'none'; style-src 'self'; script-src 'self'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'\r\n"
			<< "Connection: close\r\n\r\n";
		const std::string head = header.str();
		SendAll(client, head.data(), head.size());
		SendAll(client, body.data(), body.size());
	}

	int IntegerQuery(const std::string& query, const char* name, int defaultValue,
		int minimum, int maximum)
	{
		const std::string text = QueryValue(query, name);
		if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) return defaultValue;
		char* end = NULL;
		const long value = std::strtol(text.c_str(), &end, 10);
		if (end != text.c_str() + text.size() || value < minimum || value > maximum) return defaultValue;
		return static_cast<int>(value);
	}
}

struct LocalDashboardServer::State
{
	CRITICAL_SECTION lock;
	SOCKET listener;
	std::vector<SOCKET> activeClients;
	std::deque<SOCKET> pendingSockets;
	HANDLE stopEvent;
	HANDLE queueSemaphore;
	HANDLE thread;
	std::vector<HANDLE> workers;
	volatile LONG running;
	unsigned short boundPort;
	bool socketsStarted;
	std::string status;

	State() : listener(INVALID_SOCKET), stopEvent(NULL), queueSemaphore(NULL), thread(NULL), running(0),
		boundPort(0), socketsStarted(false), status("Local dashboard is stopped.")
	{
		InitializeCriticalSection(&lock);
	}

	~State()
	{
		DeleteCriticalSection(&lock);
	}
};

bool ParseRequestTarget(const std::string& request, std::string& path,
	std::string& query)
{
	path.clear();
	query.clear();
	const std::size_t lineEnd = request.find("\r\n");
	if (lineEnd == std::string::npos) return false;
	const std::string firstLine = request.substr(0, lineEnd);
	if (firstLine.compare(0, 4, "GET ") != 0) return false;
	const std::size_t targetEnd = firstLine.find(' ', 4);
	if (targetEnd == std::string::npos) return false;
	const std::string version = firstLine.substr(targetEnd + 1);
	if (version != "HTTP/1.0" && version != "HTTP/1.1") return false;
	const std::string target = firstLine.substr(4, targetEnd - 4);
	if (target.empty() || target[0] != '/' || target.size() > 2048) return false;
	for (unsigned char character : target)
		if (character < 33 || character == 127 || character == '#' || character == '\\') return false;
	const std::size_t question = target.find('?');
	path = target.substr(0, question);
	if (question != std::string::npos) query = target.substr(question + 1);
	return path.find("..") == std::string::npos;
}

bool HasAllowedHostHeader(const std::string& request, unsigned short boundPort)
{
	const std::size_t firstLineEnd = request.find("\r\n");
	if (firstLineEnd == std::string::npos) return false;
	std::size_t lineStart = firstLineEnd + 2;
	bool foundHost = false;
	while (lineStart < request.size())
	{
		const std::size_t lineEnd = request.find("\r\n", lineStart);
		if (lineEnd == std::string::npos) return false;
		if (lineEnd == lineStart) return foundHost;
		const std::string line = request.substr(lineStart, lineEnd - lineStart);
		const std::size_t colon = line.find(':');
		if (colon == std::string::npos || !colon) return false;
		for (unsigned char character : line)
			if ((character < 32 && character != '\t') || character == 127) return false;
		std::string name = line.substr(0, colon);
		if (name.find_first_of(" \t") != std::string::npos) return false;
		for (std::size_t index = 0; index < name.size(); ++index)
			name[index] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[index])));
		if (name == "host")
		{
			if (foundHost) return false;
			foundHost = true;
			std::size_t valueStart = colon + 1;
			while (valueStart < line.size() && (line[valueStart] == ' ' || line[valueStart] == '\t')) ++valueStart;
			std::size_t valueEnd = line.size();
			while (valueEnd > valueStart && (line[valueEnd - 1] == ' ' || line[valueEnd - 1] == '\t')) --valueEnd;
			std::string value = line.substr(valueStart, valueEnd - valueStart);
			for (std::size_t index = 0; index < value.size(); ++index)
				value[index] = static_cast<char>(std::tolower(static_cast<unsigned char>(value[index])));

			std::string host = value;
			std::string portText;
			const std::size_t portSeparator = value.rfind(':');
			if (portSeparator != std::string::npos)
			{
				host = value.substr(0, portSeparator);
				portText = value.substr(portSeparator + 1);
			}
			if (host != "localhost" && host != "127.0.0.1") return false;
			if (!portText.empty())
			{
				if (portText.find_first_not_of("0123456789") != std::string::npos ||
					std::strtoul(portText.c_str(), NULL, 10) != boundPort) return false;
			}
			else if (portSeparator != std::string::npos) return false;
		}
		lineStart = lineEnd + 2;
	}
	return false;
}

bool UrlDecodeStrict(const std::string& value, std::string& output)
{
	output.clear();
	std::string result;
	result.reserve(value.size());
	for (std::size_t index = 0; index < value.size(); ++index)
	{
		if (value[index] == '\0') return false;
		if (value[index] == '+') result += ' ';
		else if (value[index] == '%' && index + 2 < value.size() &&
			std::isxdigit(static_cast<unsigned char>(value[index + 1])) &&
			std::isxdigit(static_cast<unsigned char>(value[index + 2])))
		{
			const std::string hex = value.substr(index + 1, 2);
			const unsigned long decoded = std::strtoul(hex.c_str(), NULL, 16);
			if (decoded == 0) return false;
			result += static_cast<char>(decoded);
			index += 2;
		}
		else result += value[index];
	}
	if (!IsValidUtf8(result)) return false;
	output.swap(result);
	return true;
}

std::string UrlDecode(const std::string& value)
{
	std::string result;
	if (!UrlDecodeStrict(value, result)) return std::string();
	return result;
}

static bool HasValidQueryEncoding(const std::string& query)
{
	if (query.empty()) return true;
	std::size_t start = 0;
	while (start <= query.size())
	{
		const std::size_t end = query.find('&', start);
		const std::string part = query.substr(start,
			end == std::string::npos ? std::string::npos : end - start);
		const std::size_t equals = part.find('=');
		std::string decoded;
		if (!UrlDecodeStrict(part.substr(0, equals), decoded)) return false;
		if (equals != std::string::npos && !UrlDecodeStrict(part.substr(equals + 1), decoded)) return false;
		if (end == std::string::npos) break;
		start = end + 1;
	}
	return true;
}

static bool ReadQueryValue(const std::string& query, const std::string& name, std::string& value, bool strict)
{
	value.clear();
	std::size_t start = 0;
	while (start <= query.size())
	{
		const std::size_t end = query.find('&', start);
		const std::string part = query.substr(start,
			end == std::string::npos ? std::string::npos : end - start);
		const std::size_t equals = part.find('=');
		std::string decodedName;
		if (!UrlDecodeStrict(part.substr(0, equals), decodedName)) return false;
		if (decodedName == name)
		{
			if (strict && (!value.empty() || equals == std::string::npos || equals + 1 == part.size())) return false;
			if (equals != std::string::npos && !UrlDecodeStrict(part.substr(equals + 1), value)) return false;
			if (!strict) break;
		}
		if (end == std::string::npos) break;
		start = end + 1;
	}
	return true;
}

std::string QueryValue(const std::string& query, const std::string& name)
{
	std::string value;
	ReadQueryValue(query, name, value, false);
	return value;
}

std::string BuildDashboardHtml()
{
	return DashboardHtml;
}

namespace
{
	void HandleClient(LocalDashboardServer::State* state, SOCKET client)
	{
		DWORD sendTimeout = SendTimeoutMs;
		setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
			reinterpret_cast<const char*>(&sendTimeout), sizeof(sendTimeout));
		const ULONGLONG headerDeadline = GetTickCount64() + HeaderDeadlineMs;
		std::string request;
		char buffer[2048];
		while (request.size() < MaxHeaderBytes && request.find("\r\n\r\n") == std::string::npos)
		{
			if (WaitForSingleObject(state->stopEvent, 0) == WAIT_OBJECT_0) break;
			const ULONGLONG now = GetTickCount64();
			if (now >= headerDeadline) break;
			DWORD remainingMs = static_cast<DWORD>((std::max)(1ULL, headerDeadline - now));
			setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
				reinterpret_cast<const char*>(&remainingMs), sizeof(remainingMs));
			const int maxChunk = static_cast<int>((std::min)(
				sizeof(buffer), MaxHeaderBytes - request.size()));
			const int count = recv(client, buffer, maxChunk, 0);
			if (count <= 0) break;
			request.append(buffer, static_cast<std::size_t>(count));
		}
		const bool headerComplete = request.find("\r\n\r\n") != std::string::npos;
		std::string path, query;
		if (!headerComplete && request.size() == MaxHeaderBytes)
			SendResponse(client, 431, "Request Header Fields Too Large", "text/plain; charset=utf-8", "Request header fields are too large.\n");
		else if (!headerComplete || !ParseRequestTarget(request, path, query))
			SendResponse(client, 400, "Bad Request", "text/plain; charset=utf-8", "Invalid read-only dashboard request.\n");
		else if (!HasAllowedHostHeader(request, state->boundPort))
			SendResponse(client, 403, "Forbidden", "text/plain; charset=utf-8", "The dashboard only accepts a local Host header.\n");
		else if (!HasValidQueryEncoding(query))
			SendResponse(client, 400, "Bad Request", "text/plain; charset=utf-8", "Invalid query encoding.\n");
		else if (path == "/" || path == "/index.html")
			SendResponse(client, 200, "OK", "text/html; charset=utf-8", BuildDashboardHtml());
		else if (path == "/dashboard.css")
			SendResponse(client, 200, "OK", "text/css; charset=utf-8", DashboardStyles);
		else if (path == "/dashboard.js")
			SendResponse(client, 200, "OK", "text/javascript; charset=utf-8", DashboardScript);
		else if (path == "/api/v1/messages")
		{
			pdw::archive::HistoryQuery review;
			review.limit = IntegerQuery(query, "limit", 200, 1, 500);
			review.offset = IntegerQuery(query, "offset", 0, 0, 100000000);
			review.filteredOnly = QueryValue(query, "filtered") == "1";
			review.protocol = QueryValue(query, "protocol");
			review.search = QueryValue(query, "q");
			const auto assembly = QueryValue(query, "assembly");
			const auto hours = QueryValue(query, "hours");
			std::string token;
			pdw::archive::HistoryReview boundary;
			const bool validReview = ReadQueryValue(query, "review", token, true) &&
				(token.empty() || token == "start" || boundary.Parse(token));
			if (assembly == "incomplete") review.assembly = pdw::archive::AssemblyFilter::Incomplete;
			if (assembly == "joined") review.assembly = pdw::archive::AssemblyFilter::Joined;
			if (!hours.empty()) review.sinceUtc = pdw::archive::HistorySinceHours(IntegerQuery(query, "hours", 0, 1, 168), boundary.at);
			if (!validReview || (!assembly.empty() && review.assembly == pdw::archive::AssemblyFilter::All) ||
				(!hours.empty() && review.sinceUtc.empty()))
				SendResponse(client, 400, "Bad Request", "text/plain; charset=utf-8", "Invalid review filter.\n");
			else SendResponse(client, 200, "OK", "application/json; charset=utf-8",
				MessageArchiveBuildMessagesJson(review, token.empty() ? nullptr : &boundary));
		}
		else if (path == "/api/v1/capcodes")
			SendResponse(client, 200, "OK", "application/json; charset=utf-8",
				MessageArchiveBuildCapcodesJson(QueryValue(query, "q")));
		else if (path == "/health")
			SendResponse(client, 200, "OK", "application/json; charset=utf-8", "{\"status\":\"ok\",\"local_only\":true}\n");
		else SendResponse(client, 404, "Not Found", "text/plain; charset=utf-8", "Not found.\n");
		shutdown(client, SD_SEND);
		if (!headerComplete || request.size() == MaxHeaderBytes)
		{
			DWORD drainTimeoutMs = 50;
			setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
				reinterpret_cast<const char*>(&drainTimeoutMs), sizeof(drainTimeoutMs));
			std::size_t drained = 0;
			const ULONGLONG drainDeadline = GetTickCount64() + 100ULL;
			while (drained < 65536 && GetTickCount64() < drainDeadline &&
				WaitForSingleObject(state->stopEvent, 0) != WAIT_OBJECT_0)
			{
				const int extra = recv(client, buffer, sizeof(buffer), 0);
				if (extra <= 0) break;
				drained += static_cast<std::size_t>(extra);
			}
		}
		shutdown(client, SD_BOTH);
		closesocket(client);
	}

	DWORD WINAPI ClientWorkerThread(LPVOID argument)
	{
		LocalDashboardServer::State* state = static_cast<LocalDashboardServer::State*>(argument);
		HANDLE waits[2] = { state->stopEvent, state->queueSemaphore };
		for (;;)
		{
			const DWORD result = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
			if (result != WAIT_OBJECT_0 + 1) break;
			SOCKET client = INVALID_SOCKET;
			EnterCriticalSection(&state->lock);
			if (WaitForSingleObject(state->stopEvent, 0) != WAIT_OBJECT_0 && !state->pendingSockets.empty())
			{
				client = state->pendingSockets.front();
				state->pendingSockets.pop_front();
				state->activeClients.push_back(client);
			}
			LeaveCriticalSection(&state->lock);
			if (client == INVALID_SOCKET) continue;
			HandleClient(state, client);
			EnterCriticalSection(&state->lock);
			std::vector<SOCKET>::iterator found = std::find(
				state->activeClients.begin(), state->activeClients.end(), client);
			if (found != state->activeClients.end()) state->activeClients.erase(found);
			LeaveCriticalSection(&state->lock);
		}
		return 0;
	}

	DWORD WINAPI ServerThread(LPVOID argument)
	{
		LocalDashboardServer::State* state = static_cast<LocalDashboardServer::State*>(argument);
		while (WaitForSingleObject(state->stopEvent, 0) != WAIT_OBJECT_0)
		{
			fd_set readSet;
			FD_ZERO(&readSet);
			FD_SET(state->listener, &readSet);
			timeval timeout = {0, 250000};
			const int ready = select(0, &readSet, NULL, NULL, &timeout);
			if (ready <= 0) continue;
			SOCKET client = accept(state->listener, NULL, NULL);
			if (client == INVALID_SOCKET) continue;
			bool stoppingNow = false;
			bool queued = false;
			EnterCriticalSection(&state->lock);
			stoppingNow = WaitForSingleObject(state->stopEvent, 0) == WAIT_OBJECT_0;
			if (!stoppingNow && state->pendingSockets.size() < MaxPendingClients)
			{
				state->pendingSockets.push_back(client);
				queued = ReleaseSemaphore(state->queueSemaphore, 1, NULL) != FALSE;
				if (!queued) state->pendingSockets.pop_back();
			}
			LeaveCriticalSection(&state->lock);
			if (stoppingNow)
			{
				shutdown(client, SD_BOTH);
				closesocket(client);
				break;
			}
			if (!queued)
			{
				DWORD briefTimeout = 100;
				setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
					reinterpret_cast<const char*>(&briefTimeout), sizeof(briefTimeout));
				SendResponse(client, 503, "Service Unavailable", "text/plain; charset=utf-8", "Dashboard is busy.\n");
				shutdown(client, SD_BOTH);
				closesocket(client);
			}
		}
		InterlockedExchange(&state->running, 0);
		return 0;
	}
}

LocalDashboardServer::LocalDashboardServer() : state_(new State) {}

LocalDashboardServer::~LocalDashboardServer()
{
	Stop();
	delete state_;
}

bool LocalDashboardServer::Start(unsigned short port, std::string& error)
{
	error.clear();
	if (!state_) { error = "Local dashboard state is unavailable."; return false; }
	if (IsRunning())
	{
		if (BoundPort() == port) return true;
		Stop();
	}
	if (port == 0) { error = "Local dashboard port must be between 1 and 65535."; return false; }
	WSADATA sockets = {};
	if (WSAStartup(MAKEWORD(2, 2), &sockets) != 0)
	{
		error = "Windows Sockets could not start the local dashboard.";
		return false;
	}
	state_->socketsStarted = true;
	state_->listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (state_->listener == INVALID_SOCKET)
	{
		error = "The local dashboard could not create its listener.";
		WSACleanup();
		state_->socketsStarted = false;
		return false;
	}
	BOOL exclusive = TRUE;
	sockaddr_in endpoint = {};
	endpoint.sin_family = AF_INET;
	endpoint.sin_port = htons(port);
	endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (setsockopt(state_->listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
		reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) == SOCKET_ERROR ||
		::bind(state_->listener, reinterpret_cast<sockaddr*>(&endpoint), sizeof(endpoint)) == SOCKET_ERROR ||
		listen(state_->listener, SOMAXCONN) == SOCKET_ERROR)
	{
		error = "The local dashboard could not bind 127.0.0.1 on the selected port.";
		closesocket(state_->listener);
		state_->listener = INVALID_SOCKET;
		WSACleanup();
		state_->socketsStarted = false;
		return false;
	}
	state_->stopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
	state_->queueSemaphore = CreateSemaphore(NULL, 0,
		static_cast<LONG>(MaxPendingClients + MaxWorkerThreads), NULL);
	if (!state_->stopEvent || !state_->queueSemaphore)
	{
		error = "The local dashboard could not create its synchronization objects.";
		if (state_->stopEvent) CloseHandle(state_->stopEvent);
		if (state_->queueSemaphore) CloseHandle(state_->queueSemaphore);
		state_->stopEvent = NULL;
		state_->queueSemaphore = NULL;
		closesocket(state_->listener);
		state_->listener = INVALID_SOCKET;
		WSACleanup();
		state_->socketsStarted = false;
		return false;
	}
	state_->boundPort = port;
	InterlockedExchange(&state_->running, 1);
	for (std::size_t index = 0; index < MaxWorkerThreads; ++index)
	{
		HANDLE worker = CreateThread(NULL, 0, ClientWorkerThread, state_, 0, NULL);
		if (!worker)
		{
			error = "The local dashboard could not start its client worker pool.";
			Stop();
			return false;
		}
		state_->workers.push_back(worker);
	}
	state_->thread = CreateThread(NULL, 0, ServerThread, state_, 0, NULL);
	if (!state_->thread)
	{
		error = "The local dashboard could not start its listener worker.";
		Stop();
		return false;
	}
	EnterCriticalSection(&state_->lock);
	state_->status = "Local dashboard is listening on 127.0.0.1.";
	LeaveCriticalSection(&state_->lock);
	return true;
}

void LocalDashboardServer::RequestStop()
{
	if (!state_) return;
	if (state_->stopEvent) SetEvent(state_->stopEvent);
	if (state_->listener != INVALID_SOCKET) shutdown(state_->listener, SD_BOTH);
	EnterCriticalSection(&state_->lock);
	for (SOCKET client : state_->activeClients)
		if (client != INVALID_SOCKET) shutdown(client, SD_BOTH);
	for (SOCKET client : state_->pendingSockets)
		if (client != INVALID_SOCKET) shutdown(client, SD_BOTH);
	LeaveCriticalSection(&state_->lock);
}

void LocalDashboardServer::Stop()
{
	if (!state_) return;
	RequestStop();
	if (state_->thread)
	{
		// Receive/send timeouts and SQLite's busy timeout bound all work in the
		// listener and worker pool. Join before releasing State so shutdown cannot
		// race a request that is still using its sockets or critical section.
		WaitForSingleObject(state_->thread, INFINITE);
		CloseHandle(state_->thread);
	}
	state_->thread = NULL;
	if (!state_->workers.empty())
	{
		WaitForMultipleObjects(static_cast<DWORD>(state_->workers.size()),
			state_->workers.data(), TRUE, INFINITE);
		for (HANDLE worker : state_->workers) CloseHandle(worker);
		state_->workers.clear();
	}
	if (state_->listener != INVALID_SOCKET) closesocket(state_->listener);
	state_->listener = INVALID_SOCKET;
	EnterCriticalSection(&state_->lock);
	for (SOCKET client : state_->pendingSockets)
		if (client != INVALID_SOCKET) closesocket(client);
	state_->pendingSockets.clear();
	state_->activeClients.clear();
	state_->status = "Local dashboard is stopped.";
	LeaveCriticalSection(&state_->lock);
	if (state_->stopEvent) CloseHandle(state_->stopEvent);
	if (state_->queueSemaphore) CloseHandle(state_->queueSemaphore);
	state_->stopEvent = NULL;
	state_->queueSemaphore = NULL;
	state_->boundPort = 0;
	InterlockedExchange(&state_->running, 0);
	if (state_->socketsStarted)
	{
		WSACleanup();
		state_->socketsStarted = false;
	}
}

bool LocalDashboardServer::IsRunning() const
{
	return state_ && InterlockedCompareExchange(&state_->running, 0, 0) != 0;
}

unsigned short LocalDashboardServer::BoundPort() const
{
	return state_ ? state_->boundPort : 0;
}

std::string LocalDashboardServer::Status() const
{
	if (!state_) return "Local dashboard is unavailable.";
	EnterCriticalSection(&state_->lock);
	const std::string status = state_->status;
	LeaveCriticalSection(&state_->lock);
	return status;
}

} // namespace dashboard
} // namespace pdw
