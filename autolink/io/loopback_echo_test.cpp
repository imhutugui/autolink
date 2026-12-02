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

/**
 * @file
 *
 * Loopback echo smoke test for the io module.
 *
 * One croutine listens on 127.0.0.1 with an ephemeral port and echoes
 * everything it receives; a second croutine connects to it, sends a 64 KiB
 * payload and checks that the bytes come back unchanged. That drives Poller
 * (accept/connect readiness, one-shot rearm, wake-up channel) and Session
 * (bind/listen/accept/connect/recv/send) end to end inside a single process,
 * without any transport layer, so it can be used to check a new platform port.
 *
 * It has its own main() instead of gtest so the binary only needs the core
 * library.
 */

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "autolink/io/platform.hpp"
#include "autolink/io/session.hpp"
#include "autolink/scheduler/scheduler_factory.hpp"

namespace {

constexpr size_t kPayloadSize = 64 * 1024;
constexpr int kTimeoutMs = 5000;
constexpr int kOverallTimeoutMs = 30000;

using autolink::io::Session;
using autolink::scheduler::Instance;

/// Collects the outcome of both sides so main() can wait for them.
class Report {
public:
    void Done(bool is_client, bool ok, const std::string& detail) {
        std::lock_guard<std::mutex> lock(mutex_);
        bool& reported = is_client ? client_reported_ : server_reported_;
        if (reported) {
            return;
        }
        reported = true;
        bool& result = is_client ? client_ok_ : server_ok_;
        result = ok;
        if (!detail.empty()) {
            detail_.append(is_client ? "client: " : "server: ")
                .append(detail)
                .append("; ");
        }
        --remaining_;
        cv_.notify_all();
    }

    bool Wait(int timeout_ms) {
        std::unique_lock<std::mutex> lock(mutex_);
        return cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                            [this]() { return remaining_ <= 0; });
    }

    bool Succeeded() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return remaining_ <= 0 && client_ok_ && server_ok_;
    }

    std::string Detail() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return detail_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    int remaining_ = 2;
    bool client_reported_ = false;
    bool server_reported_ = false;
    bool client_ok_ = false;
    bool server_ok_ = false;
    std::string detail_;
};

bool FillLoopback(sockaddr_in* addr, uint16_t port) {
    std::memset(addr, 0, sizeof(*addr));
    addr->sin_family = AF_INET;
    addr->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr->sin_port = htons(port);
    return true;
}

void RunEchoClient(const std::shared_ptr<Report>& report, uint16_t port) {
    Session client;
    if (client.Socket(AF_INET, SOCK_STREAM, 0) == autolink::io::kInvalidSocket) {
        report->Done(true, false, "socket() failed");
        return;
    }

    sockaddr_in server_addr{};
    FillLoopback(&server_addr, port);
    if (client.Connect(reinterpret_cast<sockaddr*>(&server_addr),
                       sizeof(server_addr)) != 0) {
        report->Done(true, false, "connect() failed");
        client.Close();
        return;
    }

    std::vector<char> payload(kPayloadSize);
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<char>((i * 31 + 7) & 0x7f);
    }

    size_t sent = 0;
    while (sent < payload.size()) {
        const auto n = client.Write(payload.data() + sent,
                                    payload.size() - sent, kTimeoutMs);
        if (n <= 0) {
            report->Done(true, false, "write() failed at " +
                                          std::to_string(sent));
            client.Close();
            return;
        }
        sent += static_cast<size_t>(n);
    }

    std::vector<char> echoed(payload.size());
    size_t received = 0;
    while (received < echoed.size()) {
        const auto n = client.Read(echoed.data() + received,
                                   echoed.size() - received, kTimeoutMs);
        if (n <= 0) {
            report->Done(true, false, "read() failed at " +
                                          std::to_string(received));
            client.Close();
            return;
        }
        received += static_cast<size_t>(n);
    }

    client.Close();
    if (std::memcmp(payload.data(), echoed.data(), payload.size()) != 0) {
        report->Done(true, false, "echoed payload differs");
        return;
    }
    report->Done(true, true, "");
}

void RunEchoServer(const std::shared_ptr<Report>& report) {
    Session listener;
    if (listener.Socket(AF_INET, SOCK_STREAM, 0) ==
        autolink::io::kInvalidSocket) {
        report->Done(false, false, "socket() failed");
        report->Done(true, false, "not started");
        return;
    }

    sockaddr_in bind_addr{};
    FillLoopback(&bind_addr, 0);  // let the kernel pick a free port
    if (listener.Bind(reinterpret_cast<sockaddr*>(&bind_addr),
                      sizeof(bind_addr)) != 0) {
        report->Done(false, false, "bind() failed");
        report->Done(true, false, "not started");
        return;
    }
    if (listener.Listen(1) != 0) {
        report->Done(false, false, "listen() failed");
        report->Done(true, false, "not started");
        return;
    }

    sockaddr_in bound_addr{};
    socklen_t bound_len = sizeof(bound_addr);
    if (getsockname(listener.fd(), reinterpret_cast<sockaddr*>(&bound_addr),
                    &bound_len) != 0) {
        report->Done(false, false, "getsockname() failed");
        report->Done(true, false, "not started");
        return;
    }
    const uint16_t port = ntohs(bound_addr.sin_port);
    std::printf("[info] echo server listening on 127.0.0.1:%u\n", port);

    // The client needs the port, so it is started once the listener is bound.
    Instance()->CreateTask([report, port]() { RunEchoClient(report, port); },
                           "loopback_client");

    auto conn = listener.Accept(nullptr, nullptr);
    if (!conn) {
        report->Done(false, false, "accept() failed");
        return;
    }

    std::vector<char> buffer(4096);
    bool ok = true;
    std::string failure;
    for (;;) {
        const auto n = conn->Recv(buffer.data(), buffer.size(), 0, kTimeoutMs);
        if (n == 0) {
            break;  // peer closed the connection
        }
        if (n < 0) {
            ok = false;
            failure = "recv() failed";
            break;
        }
        const auto written =
            conn->Write(buffer.data(), static_cast<size_t>(n), kTimeoutMs);
        if (written != n) {
            ok = false;
            failure = "write() failed";
            break;
        }
    }
    conn->Close();
    report->Done(false, ok, failure);
}

}  // namespace

int main() {
    // Winsock must be up before the first socket call.
    if (!autolink::io::EnsureSocketLibrary()) {
        std::printf("[FAIL] WSAStartup\n");
        return 1;
    }

    auto report = std::make_shared<Report>();
    if (!Instance()->CreateTask([report]() { RunEchoServer(report); },
                                "loopback_server")) {
        std::printf("[FAIL] scheduler CreateTask\n");
        return 1;
    }

    const bool finished = report->Wait(kOverallTimeoutMs);
    const bool ok = finished && report->Succeeded();
    if (!finished) {
        std::printf("[FAIL] timed out after %d ms\n", kOverallTimeoutMs);
    } else if (!report->Succeeded()) {
        std::printf("[FAIL] %s\n", report->Detail().c_str());
    } else {
        std::printf("[ok]   echoed %zu bytes over 127.0.0.1 loopback\n",
                    kPayloadSize);
    }
    std::fflush(stdout);
    return ok ? 0 : 1;
}
