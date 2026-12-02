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

#include "autolink/logger/logger_util.hpp"

#if defined(_WIN32)
#include <process.h>
#else
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

#include "glog/logging.h"

namespace autolink {
namespace logger {

namespace {

int32_t CurrentProcessId() {
#if defined(_WIN32)
    return static_cast<int32_t>(::_getpid());
#else
    return static_cast<int32_t>(::getpid());
#endif
}

}  // namespace

static int32_t g_main_thread_pid = CurrentProcessId();

int32_t GetMainThreadPid() {
    return g_main_thread_pid;
}

bool PidHasChanged() {
    int32_t pid = CurrentProcessId();
    if (g_main_thread_pid == pid) {
        return false;
    }
    g_main_thread_pid = pid;
    return true;
}

}  // namespace logger
}  // namespace autolink
