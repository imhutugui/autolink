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

#include <atomic>
#include <list>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "autolink/base/atomic_rw_lock.hpp"
#include "autolink/common/macros.hpp"
#include "autolink/io/poll_data.hpp"

namespace autolink {
namespace io {

class Poller
{
public:
    using RequestPtr = std::shared_ptr<PollRequest>;
    using RequestMap = std::unordered_map<SocketHandle, RequestPtr>;
    using CtrlParamMap = std::unordered_map<SocketHandle, PollCtrlParam>;

    virtual ~Poller();

    void Shutdown();

    bool Register(const PollRequest& req);
    bool Unregister(const PollRequest& req);

private:
    bool Init();
    void Clear();
    void Poll(int timeout_ms);
    void ThreadFunc();
    void HandleChanges();
    int GetTimeoutMs();
    void Notify();

    EpollHandle epoll_fd_ = kInvalidEpollHandle;
    std::thread thread_;
    std::atomic<bool> is_shutdown_ = {true};

    // Pipe on POSIX, connected loopback socket pair on Windows.
    SocketHandle notifier_fd_[2] = {kInvalidSocket, kInvalidSocket};
    std::mutex notify_mutex_;

    RequestMap requests_;
    CtrlParamMap ctrl_params_;
    base::AtomicRWLock poll_data_lock_;

    // static: used as an array bound in Poll(), which MSVC needs to be a
    // constant expression rather than a per-object const member.
    static constexpr int kPollSize = 32;
    static constexpr int kPollTimeoutMs = 100;

    DECLARE_SINGLETON(Poller)
};

}  // namespace io
}  // namespace autolink
