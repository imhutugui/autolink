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

#include "autolink/transport/shm/win_segment.hpp"

#if defined(_WIN32)

#include <mutex>

#include "autolink/common/log.hpp"
#include "autolink/transport/shm/block.hpp"
#include "autolink/transport/shm/segment.hpp"
#include "autolink/transport/shm/shm_conf.hpp"
#include "autolink/transport/shm/state.hpp"
#include "autolink/transport/shm/win_shm.hpp"

namespace autolink {
namespace transport {

WinSegment::WinSegment(uint64_t channel_id) : Segment(channel_id) {
    shm_name_ = win_shm::SegmentName(channel_id);
}

WinSegment::~WinSegment() {
    Destroy();
}

bool WinSegment::OpenOrCreate() {
    if (init_) {
        return true;
    }

    win_shm::Mapping mapping;
    bool created = false;
    if (!win_shm::CreateOrOpen(shm_name_, conf_.managed_shm_size(), &mapping,
                               &created)) {
        AERROR << "create shm [" << shm_name_
               << "] failed: " << win_shm::LastErrorMessage();
        return false;
    }

    if (!Attach(mapping.addr, mapping.size, created)) {
        win_shm::Close(&mapping);
        return false;
    }

    map_handle_ = mapping.handle;
    if (!created) {
        ADEBUG << "shm already exist, open only.";
    }
    init_ = true;
    return true;
}

bool WinSegment::OpenOnly() {
    if (init_) {
        return true;
    }

    win_shm::Mapping mapping;
    if (!win_shm::Open(shm_name_, &mapping)) {
        AERROR << "get shm [" << shm_name_
               << "] failed: " << win_shm::LastErrorMessage();
        return false;
    }

    if (!Attach(mapping.addr, mapping.size, false)) {
        win_shm::Close(&mapping);
        return false;
    }

    map_handle_ = mapping.handle;
    init_ = true;
    ADEBUG << "open only true.";
    return true;
}

bool WinSegment::Attach(const void* mapping, uint64_t mapping_size,
                        bool create) {
    managed_shm_ = const_cast<void*>(mapping);
    char* base = static_cast<char*>(managed_shm_);

    if (create) {
        state_ = new (base) State(conf_.ceiling_msg_size());
        conf_.Update(state_->ceiling_msg_size());

        blocks_ = new (base + sizeof(State)) Block[conf_.block_num()];
        arena_blocks_ =
            new (base + sizeof(State) + conf_.block_num() * sizeof(Block))
                Block[ShmConf::ARENA_BLOCK_NUM];

        // Create block buf.
        uint32_t i = 0;
        for (; i < conf_.block_num(); ++i) {
            uint8_t* addr =
                new (base + sizeof(State) +
                     conf_.block_num() * sizeof(Block) +
                     ShmConf::ARENA_BLOCK_NUM * sizeof(Block) +
                     i * conf_.block_buf_size()) uint8_t[conf_.block_buf_size()];
            std::lock_guard<std::mutex> lg(block_buf_lock_);
            block_buf_addrs_[i] = addr;
        }

        // Create arena block buf.
        uint32_t ai = 0;
        for (; ai < ShmConf::ARENA_BLOCK_NUM; ++ai) {
            uint8_t* addr =
                new (base + sizeof(State) +
                     conf_.block_num() * sizeof(Block) +
                     ShmConf::ARENA_BLOCK_NUM * sizeof(Block) +
                     conf_.block_num() * conf_.block_buf_size() +
                     ai * ShmConf::ARENA_MESSAGE_SIZE)
                    uint8_t[ShmConf::ARENA_MESSAGE_SIZE];
            std::lock_guard<std::mutex> lg(arena_block_buf_lock_);
            arena_block_buf_addrs_[ai] = addr;
        }

        if (i != conf_.block_num() || ai != ShmConf::ARENA_BLOCK_NUM) {
            AERROR << "create arena block or block buf failed.";
            state_->~State();
            state_ = nullptr;
            blocks_ = nullptr;
            arena_blocks_ = nullptr;
            {
                std::lock_guard<std::mutex> lg(block_buf_lock_);
                block_buf_addrs_.clear();
            }
            {
                std::lock_guard<std::mutex> lg(arena_block_buf_lock_);
                arena_block_buf_addrs_.clear();
            }
            return false;
        }
    } else {
        state_ = reinterpret_cast<State*>(base);
        conf_.Update(state_->ceiling_msg_size());

        // A smaller section than the layout below needs means a stale object
        // from an older configuration; mapping it would corrupt the segment.
        if (mapping_size < conf_.managed_shm_size()) {
            AERROR << "shm [" << shm_name_ << "] is too small: mapped "
                   << mapping_size << " bytes, need "
                   << conf_.managed_shm_size()
                   << " bytes. Stop every process using it so the section can "
                      "be recreated.";
            state_ = nullptr;
            managed_shm_ = nullptr;
            return false;
        }

        blocks_ = reinterpret_cast<Block*>(base + sizeof(State));
        arena_blocks_ = reinterpret_cast<Block*>(
            base + sizeof(State) + sizeof(Block) * conf_.block_num());

        uint32_t i = 0;
        for (; i < conf_.block_num(); ++i) {
            uint8_t* addr = reinterpret_cast<uint8_t*>(
                base + sizeof(State) + conf_.block_num() * sizeof(Block) +
                ShmConf::ARENA_BLOCK_NUM * sizeof(Block) +
                i * conf_.block_buf_size());
            std::lock_guard<std::mutex> lg(block_buf_lock_);
            block_buf_addrs_[i] = addr;
        }

        uint32_t ai = 0;
        for (; ai < ShmConf::ARENA_BLOCK_NUM; ++ai) {
            uint8_t* addr = reinterpret_cast<uint8_t*>(
                base + sizeof(State) + conf_.block_num() * sizeof(Block) +
                ShmConf::ARENA_BLOCK_NUM * sizeof(Block) +
                conf_.block_num() * conf_.block_buf_size() +
                ai * ShmConf::ARENA_MESSAGE_SIZE);
            std::lock_guard<std::mutex> lg(arena_block_buf_lock_);
            arena_block_buf_addrs_[ai] = addr;
        }

        if (i != conf_.block_num() || ai != ShmConf::ARENA_BLOCK_NUM) {
            AERROR << "open only failed.";
            state_ = nullptr;
            blocks_ = nullptr;
            arena_blocks_ = nullptr;
            {
                std::lock_guard<std::mutex> lg(block_buf_lock_);
                block_buf_addrs_.clear();
            }
            {
                std::lock_guard<std::mutex> lg(arena_block_buf_lock_);
                arena_block_buf_addrs_.clear();
            }
            managed_shm_ = nullptr;
            return false;
        }
    }

    state_->IncreaseReferenceCounts();
    return true;
}

bool WinSegment::Remove() {
    // Windows has no shm_unlink(): the section is reference counted by handle
    // and disappears when the last process unmaps it (Reset / process exit).
    ADEBUG << "shm [" << shm_name_
           << "] released; it is removed once the last handle closes.";
    return true;
}

void WinSegment::Reset() {
    state_ = nullptr;
    blocks_ = nullptr;
    arena_blocks_ = nullptr;
    {
        std::lock_guard<std::mutex> lg(block_buf_lock_);
        block_buf_addrs_.clear();
    }
    {
        std::lock_guard<std::mutex> lg(arena_block_buf_lock_);
        arena_block_buf_addrs_.clear();
    }
    if (managed_shm_ != nullptr) {
        win_shm::Mapping mapping;
        mapping.addr = managed_shm_;
        mapping.handle = map_handle_;
        win_shm::Close(&mapping);
        managed_shm_ = nullptr;
        map_handle_ = nullptr;
        return;
    }
}

}  // namespace transport
}  // namespace autolink

#endif  // defined(_WIN32)
