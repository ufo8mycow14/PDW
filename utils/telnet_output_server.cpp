#ifndef STRICT
#define STRICT 1
#endif

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <process.h>

#include "telnet_output_server.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <vector>

#include "data_output_core.h"

namespace pdw
{
namespace outputs
{

namespace
{
	struct ClientSlot
	{
		std::mutex ioLock;
		SOCKET socket;
		explicit ClientSlot(SOCKET s) : socket(s) {}
	};
}

struct TelnetOutputServer::State
{
	State()
		: initialized(false), winsock(false), listener(INVALID_SOCKET), stopEvent(NULL),
		  thread(NULL), running(0), boundPort(0), status("Telnet JSON output is stopped.") {}

	CRITICAL_SECTION lock;
	bool initialized;
	bool winsock;
	SOCKET listener;
	HANDLE stopEvent;
	HANDLE thread;
	volatile LONG running;
	unsigned short boundPort;
	std::vector<std::shared_ptr<ClientSlot>> clients;
	std::string status;
};

namespace
{
	const std::size_t MAX_CLIENTS = 16;
	const ULONGLONG CLIENT_SEND_DEADLINE_MS = 500ULL;

	void SetStatus(TelnetOutputServer::State* state, const std::string& status)
	{
		EnterCriticalSection(&state->lock);
		state->status = status;
		LeaveCriticalSection(&state->lock);
	}

	void CloseSocket(SOCKET socketValue)
	{
		if (socketValue == INVALID_SOCKET) return;
		shutdown(socketValue, SD_BOTH);
		closesocket(socketValue);
	}

	bool SendAllClient(SOCKET client, const char* data, std::size_t size)
	{
		const ULONGLONG deadline = GetTickCount64() + CLIENT_SEND_DEADLINE_MS;
		std::size_t totalSent = 0;
		while (totalSent < size)
		{
			const ULONGLONG now = GetTickCount64();
			if (now >= deadline) return false;
			const int chunk = static_cast<int>((std::min)(size - totalSent, static_cast<std::size_t>(65536)));
			const int sent = send(client, data + totalSent, chunk, 0);
			if (sent > 0)
			{
				totalSent += static_cast<std::size_t>(sent);
				continue;
			}
			if (sent == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
			{
				const ULONGLONG remainingMs = (std::min)(250ULL, deadline - now);
				fd_set writeSet;
				FD_ZERO(&writeSet);
				FD_SET(client, &writeSet);
				timeval timeout = { 0, static_cast<long>(remainingMs * 1000ULL) };
				if (select(0, NULL, &writeSet, NULL, &timeout) > 0)
					continue;
			}
			return false;
		}
		return true;
	}

	unsigned int __stdcall AcceptWorker(void* argument)
	{
		TelnetOutputServer::State* state = static_cast<TelnetOutputServer::State*>(argument);
		while (WaitForSingleObject(state->stopEvent, 0) != WAIT_OBJECT_0)
		{
			fd_set readSet;
			FD_ZERO(&readSet);
			FD_SET(state->listener, &readSet);
			std::vector<std::shared_ptr<ClientSlot>> trackedClients;
			EnterCriticalSection(&state->lock);
			trackedClients = state->clients;
			LeaveCriticalSection(&state->lock);
			std::vector<std::pair<std::shared_ptr<ClientSlot>, SOCKET>> polledClients;
			polledClients.reserve(trackedClients.size());
			for (std::size_t idx = 0; idx < trackedClients.size() && idx + 1 < FD_SETSIZE; ++idx)
			{
				SOCKET clientSocket = INVALID_SOCKET;
				{
					std::lock_guard<std::mutex> ioGuard(trackedClients[idx]->ioLock);
					clientSocket = trackedClients[idx]->socket;
				}
				if (clientSocket != INVALID_SOCKET)
				{
					FD_SET(clientSocket, &readSet);
					polledClients.push_back(std::make_pair(trackedClients[idx], clientSocket));
				}
			}
			timeval timeout;
			timeout.tv_sec = 0;
			timeout.tv_usec = 250000;
			const int selected = select(0, &readSet, NULL, NULL, &timeout);
			if (selected == SOCKET_ERROR)
			{
				if (WaitForSingleObject(state->stopEvent, 0) == WAIT_OBJECT_0) break;
				SetStatus(state, "Telnet JSON listener stopped after a socket error.");
				break;
			}
			if (!selected) continue;

			for (std::size_t idx = 0; idx < polledClients.size(); ++idx)
			{
				const std::shared_ptr<ClientSlot>& slot = polledClients[idx].first;
				const SOCKET clientSocket = polledClients[idx].second;
				if (!FD_ISSET(clientSocket, &readSet)) continue;
				bool disconnected = false;
				{
					std::lock_guard<std::mutex> ioGuard(slot->ioLock);
					if (slot->socket == clientSocket)
					{
						char discard[256];
						const int readBytes = recv(clientSocket, discard, sizeof(discard), 0);
						if (readBytes == 0 || (readBytes == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK))
						{
							CloseSocket(clientSocket);
							slot->socket = INVALID_SOCKET;
							disconnected = true;
						}
					}
				}
				if (disconnected)
				{
					EnterCriticalSection(&state->lock);
					std::vector<std::shared_ptr<ClientSlot>>::iterator found = std::find(
						state->clients.begin(), state->clients.end(), slot);
					if (found != state->clients.end())
					{
						state->clients.erase(found);
						if (state->clients.empty())
							state->status = "Telnet JSON output is listening; no clients are connected.";
					}
					LeaveCriticalSection(&state->lock);
				}
			}

			if (!FD_ISSET(state->listener, &readSet)) continue;
			SOCKET client = accept(state->listener, NULL, NULL);
			if (client == INVALID_SOCKET) continue;
			u_long nonBlocking = 1;
			ioctlsocket(client, FIONBIO, &nonBlocking);
			bool hasRoom = false;
			EnterCriticalSection(&state->lock);
			hasRoom = state->clients.size() < MAX_CLIENTS;
			LeaveCriticalSection(&state->lock);
			if (!hasRoom)
			{
				CloseSocket(client);
				continue;
			}
			static const char greeting[] = "PDW JSON message stream (read only)\r\n";
			if (!SendAllClient(client, greeting, sizeof(greeting) - 1))
			{
				CloseSocket(client);
				continue;
			}
			std::shared_ptr<ClientSlot> slot = std::make_shared<ClientSlot>(client);
			bool accepted = false;
			EnterCriticalSection(&state->lock);
			if (WaitForSingleObject(state->stopEvent, 0) != WAIT_OBJECT_0 && state->clients.size() < MAX_CLIENTS)
			{
				state->clients.push_back(slot);
				accepted = true;
				state->status = "Telnet JSON client connected.";
			}
			LeaveCriticalSection(&state->lock);
			if (!accepted) CloseSocket(client);
		}
		InterlockedExchange(&state->running, 0);
		return 0;
	}
}

TelnetOutputServer::TelnetOutputServer() : state_(new State)
{
	InitializeCriticalSection(&state_->lock);
	state_->initialized = true;
}

TelnetOutputServer::~TelnetOutputServer()
{
	Stop();
	if (state_)
	{
		if (state_->initialized) DeleteCriticalSection(&state_->lock);
		delete state_;
		state_ = NULL;
	}
}

bool TelnetOutputServer::Start(const std::string& bindAddress, unsigned short port,
	bool allowRemote, std::string& error)
{
	error.clear();
	if (IsRunning())
	{
		error = "Telnet JSON output is already running.";
		return false;
	}
	if (!ValidateTelnetEndpoint(bindAddress, port ? port : 1, allowRemote, error) && port != 0)
		return false;
	if (port == 0 && !IsLoopbackBindAddress(bindAddress))
	{
		error = "Automatic test ports are restricted to loopback.";
		return false;
	}

	WSADATA winsockData;
	if (WSAStartup(MAKEWORD(2, 2), &winsockData) != 0)
	{
		error = "Windows Sockets could not start for Telnet JSON output.";
		return false;
	}
	state_->winsock = true;

	addrinfo hints = {};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	char portText[8];
	_snprintf_s(portText, sizeof(portText), _TRUNCATE, "%u", static_cast<unsigned int>(port));
	addrinfo* addresses = NULL;
	const int lookup = getaddrinfo(bindAddress.c_str(), portText, &hints, &addresses);
	if (lookup != 0)
	{
		error = "Telnet bind address could not be resolved.";
		Stop();
		return false;
	}
	for (addrinfo* address = addresses; address; address = address->ai_next)
	{
		SOCKET listener = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
		if (listener == INVALID_SOCKET) continue;
		BOOL exclusive = TRUE;
		setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
			reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
		if (bind(listener, address->ai_addr, static_cast<int>(address->ai_addrlen)) == 0 &&
			listen(listener, SOMAXCONN) == 0)
		{
			state_->listener = listener;
			break;
		}
		CloseSocket(listener);
	}
	freeaddrinfo(addresses);
	if (state_->listener == INVALID_SOCKET)
	{
		error = "Telnet JSON output could not bind or listen on the selected endpoint.";
		Stop();
		return false;
	}

	sockaddr_storage localAddress = {};
	int localLength = sizeof(localAddress);
	if (getsockname(state_->listener, reinterpret_cast<sockaddr*>(&localAddress), &localLength) == 0)
	{
		if (localAddress.ss_family == AF_INET)
			state_->boundPort = ntohs(reinterpret_cast<sockaddr_in*>(&localAddress)->sin_port);
		else if (localAddress.ss_family == AF_INET6)
			state_->boundPort = ntohs(reinterpret_cast<sockaddr_in6*>(&localAddress)->sin6_port);
	}
	state_->stopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
	if (!state_->stopEvent)
	{
		error = "Telnet JSON output could not create its stop event.";
		Stop();
		return false;
	}
	InterlockedExchange(&state_->running, 1);
	const uintptr_t thread = _beginthreadex(NULL, 0, AcceptWorker, state_, 0, NULL);
	state_->thread = reinterpret_cast<HANDLE>(thread);
	if (!state_->thread)
	{
		InterlockedExchange(&state_->running, 0);
		error = "Telnet JSON output could not start its listener worker.";
		Stop();
		return false;
	}
	SetStatus(state_, "Telnet JSON output is listening.");
	return true;
}

void TelnetOutputServer::Stop()
{
	if (!state_) return;
	if (state_->stopEvent) SetEvent(state_->stopEvent);
	SOCKET listener = state_->listener;
	CloseSocket(listener);
	if (state_->thread)
	{
		WaitForSingleObject(state_->thread, 10000);
		CloseHandle(state_->thread);
		state_->thread = NULL;
	}
	state_->listener = INVALID_SOCKET;
	std::vector<std::shared_ptr<ClientSlot>> toClose;
	EnterCriticalSection(&state_->lock);
	toClose.swap(state_->clients);
	state_->status = "Telnet JSON output is stopped.";
	LeaveCriticalSection(&state_->lock);
	for (std::vector<std::shared_ptr<ClientSlot>>::iterator client = toClose.begin(); client != toClose.end(); ++client)
	{
		std::lock_guard<std::mutex> ioGuard((*client)->ioLock);
		CloseSocket((*client)->socket);
		(*client)->socket = INVALID_SOCKET;
	}
	if (state_->stopEvent) CloseHandle(state_->stopEvent);
	state_->stopEvent = NULL;
	state_->boundPort = 0;
	InterlockedExchange(&state_->running, 0);
	if (state_->winsock) WSACleanup();
	state_->winsock = false;
}

bool TelnetOutputServer::Broadcast(const std::string& jsonLine)
{
	if (!IsRunning()) return false;
	std::string wire(jsonLine);
	while (!wire.empty() && (wire[wire.size() - 1] == '\r' || wire[wire.size() - 1] == '\n'))
		wire.erase(wire.size() - 1);
	wire += "\r\n";
	std::vector<std::shared_ptr<ClientSlot>> snapshot;
	EnterCriticalSection(&state_->lock);
	snapshot = state_->clients;
	LeaveCriticalSection(&state_->lock);
	bool delivered = false;
	std::vector<std::shared_ptr<ClientSlot>> failed;
	for (std::size_t idx = 0; idx < snapshot.size(); ++idx)
	{
		const std::shared_ptr<ClientSlot>& slot = snapshot[idx];
		std::lock_guard<std::mutex> ioGuard(slot->ioLock);
		if (slot->socket == INVALID_SOCKET)
		{
			failed.push_back(slot);
			continue;
		}
		if (SendAllClient(slot->socket, wire.data(), wire.size()))
		{
			delivered = true;
		}
		else
		{
			CloseSocket(slot->socket);
			slot->socket = INVALID_SOCKET;
			failed.push_back(slot);
		}
	}
	EnterCriticalSection(&state_->lock);
	for (std::size_t idx = 0; idx < failed.size(); ++idx)
	{
		std::vector<std::shared_ptr<ClientSlot>>::iterator found = std::find(
			state_->clients.begin(), state_->clients.end(), failed[idx]);
		if (found != state_->clients.end()) state_->clients.erase(found);
	}
	state_->status = delivered ? "Telnet JSON message delivered." :
		(state_->clients.empty() ? "Telnet JSON output is listening; no clients are connected." :
		 "Telnet JSON clients could not accept the message.");
	LeaveCriticalSection(&state_->lock);
	return delivered;
}

bool TelnetOutputServer::IsRunning() const
{
	return state_ && InterlockedCompareExchange(&state_->running, 0, 0) != 0;
}

unsigned short TelnetOutputServer::BoundPort() const
{
	return state_ ? state_->boundPort : 0;
}

std::size_t TelnetOutputServer::ClientCount() const
{
	if (!state_) return 0;
	EnterCriticalSection(&state_->lock);
	const std::size_t count = state_->clients.size();
	LeaveCriticalSection(&state_->lock);
	return count;
}

std::string TelnetOutputServer::Status() const
{
	if (!state_) return "Telnet JSON output is unavailable.";
	EnterCriticalSection(&state_->lock);
	const std::string status(state_->status);
	LeaveCriticalSection(&state_->lock);
	return status;
}

} // namespace outputs
} // namespace pdw
