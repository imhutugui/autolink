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

#include "autolink/transport/shm/win_shm.hpp"

#if defined(_WIN32)

#include <windows.h>

#include <cstdio>

namespace autolink {
namespace transport {
namespace win_shm {
namespace {

constexpr const char* kPrefix = "Local\\autolink_shm_";

// A mapped view is a single reserved region, so VirtualQuery at its base
// reports the whole size handed out by CreateFileMapping.
uint64_t ViewSize(const void* addr) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(addr, &info, sizeof(info)) == 0) {
        return 0;
    }
    return static_cast<uint64_t>(info.RegionSize);
}

bool Attach(HANDLE handle, Mapping* mapping) {
    void* addr = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (addr == nullptr) {
        const DWORD error = GetLastError();
        CloseHandle(handle);
        SetLastError(error);
        return false;
    }
    mapping->handle = handle;
    mapping->addr = addr;
    mapping->size = ViewSize(addr);
    return true;
}

}  // namespace

std::string SegmentName(uint64_t channel_id) {
    return std::string(kPrefix) + "seg_" + std::to_string(channel_id);
}

std::string NotifierName() {
    return std::string(kPrefix) + "notifier";
}

bool CreateOrOpen(const std::string& name, uint64_t size, Mapping* mapping,
                  bool* created) {
    if (mapping == nullptr || created == nullptr || size == 0) {
        return false;
    }
    *mapping = Mapping();
    *created = false;

    const DWORD size_high = static_cast<DWORD>(size >> 32);
    const DWORD size_low = static_cast<DWORD>(size & 0xffffffffull);
    HANDLE handle = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr,
                                       PAGE_READWRITE, size_high, size_low,
                                       name.c_str());
    if (handle == nullptr) {
        return false;
    }

    // Must be read before any other Win32 call overwrites it.
    const bool is_new = (GetLastError() != ERROR_ALREADY_EXISTS);
    if (!Attach(handle, mapping)) {
        return false;
    }
    *created = is_new;
    return true;
}

bool Open(const std::string& name, Mapping* mapping) {
    if (mapping == nullptr) {
        return false;
    }
    *mapping = Mapping();

    HANDLE handle = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
    if (handle == nullptr) {
        return false;
    }
    return Attach(handle, mapping);
}

void Close(Mapping* mapping) {
    if (mapping == nullptr) {
        return;
    }
    if (mapping->addr != nullptr) {
        UnmapViewOfFile(mapping->addr);
    }
    if (mapping->handle != nullptr) {
        CloseHandle(mapping->handle);
    }
    *mapping = Mapping();
}

std::string LastErrorMessage() {
    const DWORD error = GetLastError();
    char text[256] = {0};
    const DWORD len = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
        error, 0, text, sizeof(text) - 1, nullptr);
    std::string message = "error " + std::to_string(error);
    if (len > 0) {
        std::string detail(text, len);
        while (!detail.empty() && (detail.back() == '\r' ||
                                   detail.back() == '\n' ||
                                   detail.back() == ' ')) {
            detail.pop_back();
        }
        if (!detail.empty()) {
            message += ": " + detail;
        }
    }
    return message;
}

}  // namespace win_shm
}  // namespace transport
}  // namespace autolink

#endif  // defined(_WIN32)
