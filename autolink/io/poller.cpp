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

#include "autolink/io/poller.hpp"

#include <cerrno>
#include <csignal>
#include <cstring>

#ifndef _WIN32
#include <pthread.h>
#endif

#include "autolink/common/log.hpp"
#include "autolink/scheduler/scheduler_factory.hpp"
#include "autolink/time/time.hpp"

namespace autolink {
namespace io {

using base::AtomicRWLock;
using base::ReadLockGuard;
using base::WriteLockGuard;

Poller::Poller() {
    if (!Init()) {
        AERROR << "Poller init failed!";
        Clear();
    }
}

Poller::~Poller() {
    Shutdown();
}

void Poller::Shutdown() {
    if (is_shutdown_.exchange(true)) {
        return;
    }
    Clear();
}

bool Poller::Register(const PollRequest& req) {
    if (is_shutdown_.load()) {
        return false;
    }

    if (req.fd == kInvalidSocket || req.callback == nullptr) {
        AERROR << "input is invalid";
        return false;
    }

    PollCtrlParam ctrl_param{};
    ctrl_param.fd = req.fd;
    SetEventHandle(&ctrl_param.event, req.fd);
    ctrl_param.event.events = req.events;

    {
        WriteLockGuard<AtomicRWLock> lck(poll_data_lock_);
        if (requests_.count(req.fd) == 0) {
            ctrl_param.operation = EPOLL_CTL_ADD;
            requests_[req.fd] = std::make_shared<PollRequest>();
        } else {
            ctrl_param.operation = EPOLL_CTL_MOD;
        }
        *requests_[req.fd] = req;
        ctrl_params_[ctrl_param.fd] = ctrl_param;
    }

    Notify();
    return true;
}

bool Poller::Unregister(const PollRequest& req) {
    if (is_shutdown_.load()) {
        return false;
    }

    if (req.fd == kInvalidSocket || req.callback == nullptr) {
        AERROR << "input is invalid";
        return false;
    }

    {
        WriteLockGuard<AtomicRWLock> lck(poll_data_lock_);
        auto size = requests_.erase(req.fd);
        if (size == 0) {
            AERROR << "unregister failed, can't find fd: " << req.fd;
            return false;
        }

        PollCtrlParam ctrl_param{};
        ctrl_param.operation = EPOLL_CTL_DEL;
        ctrl_param.fd = req.fd;
        SetEventHandle(&ctrl_param.event, req.fd);
        ctrl_params_[ctrl_param.fd] = ctrl_param;
    }

    Notify();
    return true;
}

bool Poller::Init() {
    epoll_fd_ = epoll_create(kPollSize);
    if (epoll_fd_ == kInvalidEpollHandle) {
        AERROR << "epoll create failed, " << SocketErrorMessage(errno);
        return false;
    }

    // Wake-up channel, set non-blocking.
    if (!CreateNotifierPair(&notifier_fd_[0], &notifier_fd_[1])) {
        AERROR << "create notify channel failed, "
               << SocketErrorMessage(LastSocketError());
        return false;
    }

    // Watch the read end of the wake-up channel.
    auto request = std::make_shared<PollRequest>();
    request->fd = notifier_fd_[0];
    request->events = EPOLLIN;
    request->timeout_ms = -1;
    request->callback = [this](const PollResponse&) {
        DrainNotifier(notifier_fd_[0]);
    };
    requests_[request->fd] = request;

    PollCtrlParam ctrl_param{};
    ctrl_param.operation = EPOLL_CTL_ADD;
    ctrl_param.fd = notifier_fd_[0];
    SetEventHandle(&ctrl_param.event, notifier_fd_[0]);
    ctrl_param.event.events = EPOLLIN;
    ctrl_params_[ctrl_param.fd] = ctrl_param;

    is_shutdown_.store(false);
    thread_ = std::thread(&Poller::ThreadFunc, this);
    scheduler::Instance()->SetInnerThreadAttr("io_poller", &thread_);
    return true;
}

void Poller::Clear() {
    if (thread_.joinable()) {
        thread_.join();
    }

    if (epoll_fd_ != kInvalidEpollHandle) {
#ifdef _WIN32
        epoll_close(epoll_fd_);
#else
        close(epoll_fd_);
#endif
        epoll_fd_ = kInvalidEpollHandle;
    }

    for (auto& fd : notifier_fd_) {
        if (fd != kInvalidSocket) {
            CloseSocket(fd);
            fd = kInvalidSocket;
        }
    }

    {
        WriteLockGuard<AtomicRWLock> lck(poll_data_lock_);
        requests_.clear();
        ctrl_params_.clear();
    }
}

void Poller::Poll(int timeout_ms) {
    epoll_event evt[kPollSize];
    auto before_time_ns = Time::Now().ToNanosecond();
    int ready_num = epoll_wait(epoll_fd_, evt, kPollSize, timeout_ms);
    auto after_time_ns = Time::Now().ToNanosecond();
    int interval_ms =
        static_cast<int>((after_time_ns - before_time_ns) / 1000000);
    if (interval_ms == 0) {
        interval_ms = 1;
    }

    std::unordered_map<SocketHandle, PollResponse> responses;
    {
        ReadLockGuard<AtomicRWLock> lck(poll_data_lock_);
        for (auto& item : requests_) {
            auto& request = item.second;
            if (ctrl_params_.count(request->fd) != 0) {
                continue;
            }

            if (request->timeout_ms > 0) {
                request->timeout_ms -= interval_ms;
                if (request->timeout_ms < 0) {
                    request->timeout_ms = 0;
                }
            }

            if (request->timeout_ms == 0) {
                responses[item.first] = PollResponse();
                request->timeout_ms = -1;
            }
        }
    }

    if (ready_num > 0) {
        for (int i = 0; i < ready_num; ++i) {
            SocketHandle fd = EventHandle(evt[i]);
            if (fd == kInvalidSocket) {
                continue;
            }
            responses[fd] = PollResponse(evt[i].events);
        }
    }

    for (auto& item : responses) {
        SocketHandle fd = item.first;
        auto& response = item.second;

        ReadLockGuard<AtomicRWLock> lck(poll_data_lock_);
        auto search = requests_.find(fd);
        if (search != requests_.end()) {
            search->second->timeout_ms = -1;
            search->second->callback(response);
        }
    }

    if (ready_num < 0 && !IsInterrupted(errno)) {
        AERROR << "epoll wait failed, " << SocketErrorMessage(errno);
    }
}

void Poller::ThreadFunc() {
#ifndef _WIN32
    // block all signals in this thread
    sigset_t signal_set;
    sigfillset(&signal_set);
    pthread_sigmask(SIG_BLOCK, &signal_set, nullptr);
#endif

    while (!is_shutdown_.load()) {
        HandleChanges();
        int timeout_ms = GetTimeoutMs();
        ADEBUG << "this poll timeout ms: " << timeout_ms;
        Poll(timeout_ms);
    }
}

void Poller::HandleChanges() {
    CtrlParamMap local_params;
    {
        ReadLockGuard<AtomicRWLock> lck(poll_data_lock_);
        if (ctrl_params_.empty()) {
            return;
        }
        local_params.swap(ctrl_params_);
    }

    for (auto& pair : local_params) {
        auto& item = pair.second;
        ADEBUG << "epoll ctl, op[" << item.operation << "] fd[" << item.fd
               << "] events[" << item.event.events << "]";
        if (epoll_ctl(epoll_fd_, item.operation, item.fd, &item.event) != 0 &&
            errno != EBADF) {
            AERROR << "epoll ctl failed, " << SocketErrorMessage(errno);
        }
    }
}

// min heap can be used to optimize
int Poller::GetTimeoutMs() {
    int timeout_ms = kPollTimeoutMs;
    ReadLockGuard<AtomicRWLock> lck(poll_data_lock_);
    for (auto& item : requests_) {
        auto& req = item.second;
        if (req->timeout_ms >= 0 && req->timeout_ms < timeout_ms) {
            timeout_ms = req->timeout_ms;
        }
    }
    return timeout_ms;
}

void Poller::Notify() {
    std::unique_lock<std::mutex> lock(notify_mutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        return;
    }

    if (WriteNotifier(notifier_fd_[1]) < 0) {
        AWARN << "notify failed, " << SocketErrorMessage(LastSocketError());
    }
}

}  // namespace io
}  // namespace autolink
