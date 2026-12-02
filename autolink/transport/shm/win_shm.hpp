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
#include <string>

namespace autolink {
namespace transport {
namespace win_shm {

// Thin wrapper over named, pagefile-backed file mappings, the Windows
// counterpart of shm_open()/shmget() + mmap()/shmat().
//
// Names live in "Local\": every process of the same logon session (and the same
// integrity level) sees the same object, which covers the usual multi-process
// autolink deployment. Cross-session sharing would need "Global\" plus
// SeCreateGlobalPrivilege, so it is deliberately not used here.
//
// The object is reference counted by handle: it disappears once the last
// handle is closed, so Remove() cannot guarantee that a later CreateOrOpen()
// starts from a fresh, larger section while peers still map it.

struct Mapping {
    void* handle = nullptr;  // file mapping handle
    void* addr = nullptr;    // mapped base address
    uint64_t size = 0;       // size of the mapped view
};

std::string SegmentName(uint64_t channel_id);
std::string NotifierName();

// Creates the section or attaches to the existing one. `created` reports which
// of the two happened.
bool CreateOrOpen(const std::string& name, uint64_t size, Mapping* mapping,
                  bool* created);

// Attaches to an existing section only.
bool Open(const std::string& name, Mapping* mapping);

void Close(Mapping* mapping);

// Message for the last failed call (GetLastError).
std::string LastErrorMessage();

}  // namespace win_shm
}  // namespace transport
}  // namespace autolink
