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

#include "autolink/io/session.hpp"

#include <cerrno>

#include "autolink/common/log.hpp"

namespace autolink {
namespace io {
namespace {

SocketHandle AcceptNonBlocking(SocketHandle fd, struct sockaddr* addr,
                               socklen_t* addrlen) {
#if defined(__linux__)
    return accept4(fd, addr, addrlen, SOCK_NONBLOCK);
#else
    SocketHandle sock_fd = accept(fd, addr, addrlen);
    if (sock_fd != kInvalidSocket && SetNonBlocking(sock_fd) != 0) {
        CloseSocket(sock_fd);
        return kInvalidSocket;
    }
    return sock_fd;
#endif
}

}  // namespace

Session::Session() : Session(kInvalidSocket) {}

Session::Session(SocketHandle fd) : fd_(fd), poll_handler_(nullptr) {
    poll_handler_.reset(new PollHandler(fd_));
}

SocketHandle Session::Socket(int domain, int type, int protocol) {
    if (fd_ != kInvalidSocket) {
        AINFO << "session has hold a valid fd[" << fd_ << "]";
        return kInvalidSocket;
    }
#ifdef _WIN32
    // Winsock must be initialized before the first socket call; the poller does
    // this for itself too, but a session may create its socket first.
    if (!EnsureSocketLibrary()) {
        AERROR << "WSAStartup failed, cannot create a socket.";
        return kInvalidSocket;
    }
#endif
#if defined(__linux__)
    SocketHandle sock_fd = socket(domain, type | SOCK_NONBLOCK, protocol);
#else
    SocketHandle sock_fd = socket(domain, type, protocol);
    if (sock_fd == kInvalidSocket) {
        return kInvalidSocket;
    }
    if (SetNonBlocking(sock_fd) != 0) {
        CloseSocket(sock_fd);
        return kInvalidSocket;
    }
#endif
    if (sock_fd != kInvalidSocket) {
        set_fd(sock_fd);
    }
    return sock_fd;
}

int Session::Listen(int backlog) {
    ACHECK(fd_ != kInvalidSocket);
    return listen(fd_, backlog);
}

int Session::Bind(const struct sockaddr* addr, socklen_t addrlen) {
    ACHECK(fd_ != kInvalidSocket);
    ACHECK(addr != nullptr);
    return bind(fd_, addr, addrlen);
}

auto Session::Accept(struct sockaddr* addr, socklen_t* addrlen) -> SessionPtr {
    ACHECK(fd_ != kInvalidSocket);

    SocketHandle sock_fd = AcceptNonBlocking(fd_, addr, addrlen);
    while (sock_fd == kInvalidSocket && IsWouldBlock(LastSocketError())) {
        poll_handler_->Block(-1, true);
        sock_fd = AcceptNonBlocking(fd_, addr, addrlen);
    }

    if (sock_fd == kInvalidSocket) {
        return nullptr;
    }

    return std::make_shared<Session>(sock_fd);
}

int Session::Connect(const struct sockaddr* addr, socklen_t addrlen) {
    ACHECK(fd_ != kInvalidSocket);

    int optval = 0;
    socklen_t optlen = sizeof(optval);
    int res = connect(fd_, addr, addrlen);
    if (res == -1 && IsConnectInProgress(LastSocketError())) {
        poll_handler_->Block(-1, false);
#if defined(_WIN32)
        // Winsock takes char* / int* here, POSIX takes void* / socklen_t*.
        getsockopt(fd_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&optval),
                   &optlen);
#else
        getsockopt(fd_, SOL_SOCKET, SO_ERROR, reinterpret_cast<void*>(&optval),
                   &optlen);
#endif
        if (optval == 0) {
            res = 0;
        } else {
            errno = optval;
        }
    }
    return res;
}

int Session::Close() {
    ACHECK(fd_ != kInvalidSocket);

    poll_handler_->Unblock();
    int res = CloseSocket(fd_);
    fd_ = kInvalidSocket;
    return res;
}

SsizeT Session::Recv(void* buf, size_t len, int flags, int timeout_ms) {
    ACHECK(buf != nullptr);
    ACHECK(fd_ != kInvalidSocket);

    SsizeT nbytes = recv(fd_, static_cast<char*>(buf),
                         static_cast<int>(len), flags);
    if (timeout_ms == 0) {
        return nbytes;
    }

    while (nbytes == -1 && IsWouldBlock(LastSocketError())) {
        if (poll_handler_->Block(timeout_ms, true)) {
            nbytes = recv(fd_, static_cast<char*>(buf),
                          static_cast<int>(len), flags);
        }
        if (timeout_ms > 0) {
            break;
        }
    }
    return nbytes;
}

SsizeT Session::RecvFrom(void* buf, size_t len, int flags,
                         struct sockaddr* src_addr, socklen_t* addrlen,
                         int timeout_ms) {
    ACHECK(buf != nullptr);
    ACHECK(fd_ != kInvalidSocket);

    SsizeT nbytes =
        recvfrom(fd_, static_cast<char*>(buf), static_cast<int>(len), flags,
                 src_addr, addrlen);
    if (timeout_ms == 0) {
        return nbytes;
    }

    while (nbytes == -1 && IsWouldBlock(LastSocketError())) {
        if (poll_handler_->Block(timeout_ms, true)) {
            nbytes = recvfrom(fd_, static_cast<char*>(buf),
                              static_cast<int>(len), flags, src_addr, addrlen);
        }
        if (timeout_ms > 0) {
            break;
        }
    }
    return nbytes;
}

SsizeT Session::Send(const void* buf, size_t len, int flags, int timeout_ms) {
    ACHECK(buf != nullptr);
    ACHECK(fd_ != kInvalidSocket);

    SsizeT nbytes = send(fd_, static_cast<const char*>(buf),
                         static_cast<int>(len), flags);
    if (timeout_ms == 0) {
        return nbytes;
    }

    while (nbytes == -1 && IsWouldBlock(LastSocketError())) {
        if (poll_handler_->Block(timeout_ms, false)) {
            nbytes = send(fd_, static_cast<const char*>(buf),
                          static_cast<int>(len), flags);
        }
        if (timeout_ms > 0) {
            break;
        }
    }
    return nbytes;
}

SsizeT Session::SendTo(const void* buf, size_t len, int flags,
                       const struct sockaddr* dest_addr, socklen_t addrlen,
                       int timeout_ms) {
    ACHECK(buf != nullptr);
    ACHECK(dest_addr != nullptr);
    ACHECK(fd_ != kInvalidSocket);

    SsizeT nbytes =
        sendto(fd_, static_cast<const char*>(buf), static_cast<int>(len), flags,
               dest_addr, addrlen);
    if (timeout_ms == 0) {
        return nbytes;
    }

    while (nbytes == -1 && IsWouldBlock(LastSocketError())) {
        if (poll_handler_->Block(timeout_ms, false)) {
            nbytes = sendto(fd_, static_cast<const char*>(buf),
                            static_cast<int>(len), flags, dest_addr, addrlen);
        }
        if (timeout_ms > 0) {
            break;
        }
    }
    return nbytes;
}

SsizeT Session::Read(void* buf, size_t count, int timeout_ms) {
    ACHECK(buf != nullptr);
    ACHECK(fd_ != kInvalidSocket);

#ifdef _WIN32
    // On Windows a Session always wraps a socket, so Read/Write are recv/send.
    return Recv(buf, count, 0, timeout_ms);
#else
    SsizeT nbytes = read(fd_, buf, count);
    if (timeout_ms == 0) {
        return nbytes;
    }

    while (nbytes == -1 && IsWouldBlock(LastSocketError())) {
        if (poll_handler_->Block(timeout_ms, true)) {
            nbytes = read(fd_, buf, count);
        }
        if (timeout_ms > 0) {
            break;
        }
    }
    return nbytes;
#endif
}

SsizeT Session::Write(const void* buf, size_t count, int timeout_ms) {
    ACHECK(buf != nullptr);
    ACHECK(fd_ != kInvalidSocket);

#ifdef _WIN32
    return Send(buf, count, 0, timeout_ms);
#else
    SsizeT nbytes = write(fd_, buf, count);
    if (timeout_ms == 0) {
        return nbytes;
    }

    while (nbytes == -1 && IsWouldBlock(LastSocketError())) {
        if (poll_handler_->Block(timeout_ms, false)) {
            nbytes = write(fd_, buf, count);
        }
        if (timeout_ms > 0) {
            break;
        }
    }
    return nbytes;
#endif
}

}  // namespace io
}  // namespace autolink
