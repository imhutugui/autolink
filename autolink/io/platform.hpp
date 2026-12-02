/******************************************************************************
 * Copyright 2025 The Openbot Authors (duyongquan)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *****************************************************************************/

#pragma once

#include <cstdint>

// The io module is the only place that talks to the OS readiness API.
// Linux uses epoll(7) directly; Windows uses wepoll, which exposes the same
// epoll API on top of IOCP/AFD (see https://github.com/piscisaureus/wepoll).
// wepoll is available from vcpkg as the "wepoll" port.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "wepoll.h"

// <winsock2.h> pulls in <windows.h>, which brings two macros that collide with
// autolink: <wingdi.h> defines ERROR (breaking the severity token pasting in
// autolink/common/log.hpp) and <WinBase.h> defines Yield() as an empty
// function-like macro (breaking croutine::CRoutine::Yield). Drop both here
// whenever this header is what brought Windows headers into a translation unit.
#if defined(ERROR)
#undef ERROR
#endif
#if defined(Yield)
#undef Yield
#endif
#else
// <netinet/in.h>/<arpa/inet.h> carry sockaddr_in and htons()/ntohs(), which
// every caller of the socket API needs (Winsock 2 provides them on Windows).
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace autolink {
namespace io {

#ifdef _WIN32
using SocketHandle = SOCKET;
using EpollHandle = HANDLE;

constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
constexpr EpollHandle kInvalidEpollHandle = nullptr;

// MSVC has no ssize_t, and the io API keeps the POSIX-style signed size.
using SsizeT = std::intptr_t;
#else
using SocketHandle = int;
using EpollHandle = int;

constexpr SocketHandle kInvalidSocket = -1;
constexpr EpollHandle kInvalidEpollHandle = -1;

using SsizeT = ssize_t;
#endif

using EventMask = std::uint32_t;

// wepoll has no edge-triggered mode. autolink arms every wait with
// EPOLLONESHOT and rearms it before the next wait, so level-triggered
// one-shot delivery matches the previous Linux behaviour.
#ifdef _WIN32
constexpr EventMask kEdgeTriggered = 0;
#else
constexpr EventMask kEdgeTriggered = EPOLLET;
#endif

// WSAStartup on Windows, no-op elsewhere. Safe to call repeatedly.
bool EnsureSocketLibrary();

// Socket calls report errors through WSAGetLastError() on Windows and errno
// elsewhere; these helpers keep that difference out of the call sites.
int LastSocketError();
const char* SocketErrorMessage(int error);
bool IsWouldBlock(int error);
bool IsConnectInProgress(int error);
bool IsInterrupted(int error);

int SetNonBlocking(SocketHandle fd);
int CloseSocket(SocketHandle fd);

// Wake-up channel of the poller: a pipe on POSIX, and a connected loopback UDP
// socket pair on Windows because wepoll can only watch sockets.
bool CreateNotifierPair(SocketHandle* read_fd, SocketHandle* write_fd);
void DrainNotifier(SocketHandle read_fd);
int WriteNotifier(SocketHandle write_fd);

// epoll_event::data is a 32-bit fd on POSIX and a 64-bit SOCKET on Windows.
inline void SetEventHandle(epoll_event* event, SocketHandle handle) {
#ifdef _WIN32
    event->data.sock = handle;
#else
    event->data.fd = handle;
#endif
}

inline SocketHandle EventHandle(const epoll_event& event) {
#ifdef _WIN32
    return event.data.sock;
#else
    return event.data.fd;
#endif
}

}  // namespace io
}  // namespace autolink
