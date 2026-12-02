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

#include <string>

#include "autolink/transport/shm/segment.hpp"

namespace autolink {
namespace transport {

// Windows backend: one named file mapping per channel, see win_shm.hpp.
class WinSegment : public Segment
{
public:
    explicit WinSegment(uint64_t channel_id);
    virtual ~WinSegment();

    static const char* Type() {
        return "win";
    }

private:
    void Reset() override;
    bool Remove() override;
    bool OpenOnly() override;
    bool OpenOrCreate() override;

    // Lays out (create) or re-attaches (open) the fields inside the mapping.
    bool Attach(const void* mapping, uint64_t mapping_size, bool create);

    std::string shm_name_;
    void* map_handle_ = nullptr;
};

}  // namespace transport
}  // namespace autolink
