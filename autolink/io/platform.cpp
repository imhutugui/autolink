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

#include "autolink/io/platform.hpp"

#include <cerrno>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#include <cstdio>
#else
#include <fcntl.h>
#endif

namespace autolink {
namespace io {

#ifdef _WIN32
namespace {

std::once_flag g_winsock_once;
int g_winsock_status = 0;

void InitWinsock() {
    WSADATA data;
    g_winsock_status = WSAStartup(MAKEWORD(2, 2), &data);
}

}  // namespace
#endif

bool EnsureSocketLibrary() {
#ifdef _WIN32
    std::call_once(g_winsock_once, InitWinsock);
    return g_winsock_status == 0;
#else
    return true;
#endif
}

int LastSocketError() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

const char* SocketErrorMessage(int error) {
#if defined(_MSC_VER)
    static thread_local char buffer[256];
    buffer[0] = '\0';
    strerror_s(buffer, sizeof(buffer), error);
    return buffer;
#else
    return std::strerror(error);
#endif
}

bool IsWouldBlock(int error) {
#ifdef _WIN32
    return error == WSAEWOULDBLOCK;
#else
    return error == EAGAIN || error == EWOULDBLOCK;
#endif
}

bool IsConnectInProgress(int error) {
#ifdef _WIN32
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
#else
    return error == EINPROGRESS;
#endif
}

bool IsInterrupted(int error) {
#ifdef _WIN32
    return error == WSAEINTR;
#else
    return error == EINTR;
#endif
}

int SetNonBlocking(SocketHandle fd) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(fd, FIONBIO, &mode);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
}

int CloseSocket(SocketHandle fd) {
#ifdef _WIN32
    return closesocket(fd);
#else
    return close(fd);
#endif
}

bool CreateNotifierPair(SocketHandle* read_fd, SocketHandle* write_fd) {
    if (read_fd == nullptr || write_fd == nullptr) {
        return false;
    }
    *read_fd = kInvalidSocket;
    *write_fd = kInvalidSocket;

    if (!EnsureSocketLibrary()) {
        return false;
    }

#ifdef _WIN32
    // A connected request/response UDP pair on the loopback interface.
    // Everything sent through write_fd is readable from read_fd, and no other
    // process can inject wake-ups into the poller.
    SocketHandle reader = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (reader == kInvalidSocket) {
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(reader, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) ==
        SOCKET_ERROR) {
        CloseSocket(reader);
        return false;
    }

    int addr_len = static_cast<int>(sizeof(addr));
    if (getsockname(reader, reinterpret_cast<sockaddr*>(&addr), &addr_len) ==
        SOCKET_ERROR) {
        CloseSocket(reader);
        return false;
    }

    SocketHandle writer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (writer == kInvalidSocket) {
        CloseSocket(reader);
        return false;
    }

    if (connect(writer, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) ==
        SOCKET_ERROR) {
        CloseSocket(writer);
        CloseSocket(reader);
        return false;
    }

    if (SetNonBlocking(reader) != 0 || SetNonBlocking(writer) != 0) {
        CloseSocket(writer);
        CloseSocket(reader);
        return false;
    }

    *read_fd = reader;
    *write_fd = writer;
    return true;
#else
    int fds[2] = {-1, -1};
    if (pipe(fds) == -1) {
        return false;
    }
    if (SetNonBlocking(fds[0]) != 0 || SetNonBlocking(fds[1]) != 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }

    *read_fd = fds[0];
    *write_fd = fds[1];
    return true;
#endif
}

void DrainNotifier(SocketHandle read_fd) {
    char buffer[64];
#ifdef _WIN32
    while (recv(read_fd, buffer, sizeof(buffer), 0) > 0) {
    }
#else
    while (read(read_fd, buffer, sizeof(buffer)) > 0) {
    }
#endif
}

int WriteNotifier(SocketHandle write_fd) {
    const char message = 'C';
#ifdef _WIN32
    if (send(write_fd, &message, 1, 0) == SOCKET_ERROR) {
        return -1;
    }
    return 1;
#else
    return static_cast<int>(write(write_fd, &message, 1));
#endif
}

}  // namespace io
}  // namespace autolink
