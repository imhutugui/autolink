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

#include "autolink/transport/shm/segment_factory.hpp"

#include <memory>
#include <string>

#include "autolink/common/global_data.hpp"
#include "autolink/common/log.hpp"
#if defined(_WIN32)
#include "autolink/transport/shm/win_segment.hpp"
#else
#include "autolink/transport/shm/posix_segment.hpp"
#include "autolink/transport/shm/xsi_segment.hpp"
#endif

namespace autolink {
namespace transport {

using autolink::common::GlobalData;

auto SegmentFactory::CreateSegment(uint64_t channel_id) -> SegmentPtr {
#if defined(_WIN32)
    // Windows has one backend: named shared memory (win_segment).
    std::string segment_type(WinSegment::Type());
    auto& shm_conf = GlobalData::Instance()->Config();
    const std::string& configured =
        shm_conf.transport_conf().shm_conf().shm_type();
    if (!configured.empty() && configured != segment_type) {
        AWARN << "shm_type [" << configured
              << "] is not available on Windows, using [" << segment_type
              << "].";
    }

    ADEBUG << "segment type: " << segment_type;
    return std::make_shared<WinSegment>(channel_id);
#else
    std::string segment_type(XsiSegment::Type());
    auto& shm_conf = GlobalData::Instance()->Config();
    if (!shm_conf.transport_conf().shm_conf().shm_type().empty()) {
        segment_type = shm_conf.transport_conf().shm_conf().shm_type();
    }

    ADEBUG << "segment type: " << segment_type;

    if (segment_type == PosixSegment::Type()) {
        return std::make_shared<PosixSegment>(channel_id);
    }

    return std::make_shared<XsiSegment>(channel_id);
#endif  // defined(_WIN32)
}

}  // namespace transport
}  // namespace autolink
