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

#include <memory>

#include "autolink/io/platform.hpp"
#include "autolink/io/poll_handler.hpp"

namespace autolink {
namespace io {

class Session
{
public:
    using SessionPtr = std::shared_ptr<Session>;
    using PollHandlerPtr = std::unique_ptr<PollHandler>;

    Session();
    explicit Session(SocketHandle fd);
    virtual ~Session() = default;

    SocketHandle Socket(int domain, int type, int protocol);
    int Listen(int backlog);
    int Bind(const struct sockaddr* addr, socklen_t addrlen);
    SessionPtr Accept(struct sockaddr* addr, socklen_t* addrlen);
    int Connect(const struct sockaddr* addr, socklen_t addrlen);
    int Close();

    // timeout_ms < 0, keep trying until the operation is successfully
    // timeout_ms == 0, try once
    // timeout_ms > 0, keep trying while there is still time left
    SsizeT Recv(void* buf, size_t len, int flags, int timeout_ms = -1);
    SsizeT RecvFrom(void* buf, size_t len, int flags,
                    struct sockaddr* src_addr, socklen_t* addrlen,
                    int timeout_ms = -1);

    SsizeT Send(const void* buf, size_t len, int flags, int timeout_ms = -1);
    SsizeT SendTo(const void* buf, size_t len, int flags,
                  const struct sockaddr* dest_addr, socklen_t addrlen,
                  int timeout_ms = -1);

    SsizeT Read(void* buf, size_t count, int timeout_ms = -1);
    SsizeT Write(const void* buf, size_t count, int timeout_ms = -1);

    SocketHandle fd() const {
        return fd_;
    }

private:
    void set_fd(SocketHandle fd) {
        fd_ = fd;
        poll_handler_->set_fd(fd);
    }

    SocketHandle fd_;
    PollHandlerPtr poll_handler_;
};

}  // namespace io
}  // namespace autolink
