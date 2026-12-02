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

// The protobuf arena transport maps a POSIX System V shared-memory segment at a
// fixed base address (shmget/shmat) so both processes share the same pointers.
// Windows named shared memory cannot be mapped at a chosen address, so the arena
// backend is unavailable there. These stubs keep the symbols defined; Enable()
// reports failure and callers keep using the regular shm path.

#include "autolink/transport/shm/protobuf_arena_manager.hpp"

#if defined(_WIN32)

#include "autolink/common/log.hpp"

namespace autolink {
namespace transport {

const int32_t ArenaSegmentBlock::kRWLockFree = 0;
const int32_t ArenaSegmentBlock::kWriteExclusive = -1;
const int32_t ArenaSegmentBlock::kMaxTryLockTimes = 5;

ArenaSegment::ArenaSegment()
    : state_(nullptr),
      blocks_(nullptr),
      channel_id_(0),
      key_id_(0),
      base_address_(nullptr),
      shm_address_(nullptr),
      message_capacity_(0) {}

ArenaSegment::ArenaSegment(uint64_t channel_id) : ArenaSegment() {
    channel_id_ = channel_id;
}

ArenaSegment::ArenaSegment(uint64_t channel_id, void* base_address)
    : ArenaSegment(channel_id) {
    base_address_ = base_address;
}

ArenaSegment::ArenaSegment(uint64_t channel_id, uint64_t message_size,
                           uint64_t block_num, void* base_address)
    : ArenaSegment(channel_id, base_address) {
    (void)message_size;
    (void)block_num;
}

ArenaSegment::~ArenaSegment() {}

bool ArenaSegment::Init(uint64_t message_size, uint64_t block_num) {
    (void)message_size;
    (void)block_num;
    return false;
}

bool ArenaSegment::Open(uint64_t message_size, uint64_t block_num) {
    (void)message_size;
    (void)block_num;
    return false;
}

bool ArenaSegment::OpenOrCreate(uint64_t message_size, uint64_t block_num) {
    (void)message_size;
    (void)block_num;
    return false;
}

void* ArenaSegment::GetShmAddress() {
    return nullptr;
}

uint64_t ArenaSegment::GetNextWritableBlockIndex() {
    return 0;
}

bool ArenaSegment::AddBlockWriteLock(uint64_t block_index) {
    (void)block_index;
    return false;
}

void ArenaSegment::RemoveBlockWriteLock(uint64_t block_index) {
    (void)block_index;
}

bool ArenaSegment::AddBlockReadLock(uint64_t block_index) {
    (void)block_index;
    return false;
}

void ArenaSegment::RemoveBlockReadLock(uint64_t block_index) {
    (void)block_index;
}

bool ArenaSegment::AcquireBlockToWrite(uint64_t size,
                                       ArenaSegmentBlockInfo* block_info) {
    (void)size;
    (void)block_info;
    return false;
}

void ArenaSegment::ReleaseWrittenBlock(
    const ArenaSegmentBlockInfo& block_info) {
    (void)block_info;
}

bool ArenaSegment::AcquireBlockToRead(ArenaSegmentBlockInfo* block_info) {
    (void)block_info;
    return false;
}

void ArenaSegment::ReleaseReadBlock(const ArenaSegmentBlockInfo& block_info) {
    (void)block_info;
}

ProtobufArenaManager::ArenaAllocCallback ProtobufArenaManager::arena_alloc_cb_ =
    nullptr;

ProtobufArenaManager::ProtobufArenaManager() : init_(false) {}

ProtobufArenaManager::~ProtobufArenaManager() {}

uint64_t ProtobufArenaManager::GetBaseAddress(
    const message::ArenaMessageWrapper* wrapper) {
    (void)wrapper;
    return 0;
}

bool ProtobufArenaManager::Enable() {
    AERROR << "protobuf arena requires POSIX shared memory; it is unavailable "
              "on Windows. Channels fall back to the regular shm transport.";
    return false;
}

bool ProtobufArenaManager::EnableSegment(uint64_t channel_id) {
    (void)channel_id;
    return false;
}

bool ProtobufArenaManager::Destroy() {
    return true;
}

void ProtobufArenaManager::SetMessageChannelId(
    message::ArenaMessageWrapper* wrapper, uint64_t channel_id) {
    (void)wrapper;
    (void)channel_id;
}

uint64_t ProtobufArenaManager::GetMessageChannelId(
    message::ArenaMessageWrapper* wrapper) {
    (void)wrapper;
    return 0;
}

void ProtobufArenaManager::SetMessageAddressOffset(
    message::ArenaMessageWrapper* wrapper, uint64_t offset) {
    (void)wrapper;
    (void)offset;
}

uint64_t ProtobufArenaManager::GetMessageAddressOffset(
    message::ArenaMessageWrapper* wrapper) {
    (void)wrapper;
    return 0;
}

std::vector<uint64_t> ProtobufArenaManager::GetMessageRelatedBlocks(
    message::ArenaMessageWrapper* wrapper) {
    (void)wrapper;
    return {};
}

void ProtobufArenaManager::ResetMessageRelatedBlocks(
    message::ArenaMessageWrapper* wrapper) {
    (void)wrapper;
}

void ProtobufArenaManager::AddMessageRelatedBlock(
    message::ArenaMessageWrapper* wrapper, uint64_t block_index) {
    (void)wrapper;
    (void)block_index;
}

std::shared_ptr<ArenaSegment> ProtobufArenaManager::GetSegment(
    uint64_t channel_id) {
    (void)channel_id;
    return nullptr;
}

void* ProtobufArenaManager::SetMessage(message::ArenaMessageWrapper* wrapper,
                                       const void* message) {
    (void)wrapper;
    (void)message;
    return nullptr;
}

void* ProtobufArenaManager::GetMessage(message::ArenaMessageWrapper* wrapper) {
    (void)wrapper;
    return nullptr;
}

void* ProtobufArenaManager::ArenaAlloc(uint64_t size) {
    (void)size;
    return nullptr;
}

void ProtobufArenaManager::ArenaDealloc(void* addr, uint64_t size) {
    (void)addr;
    (void)size;
}

}  // namespace transport
}  // namespace autolink

#endif  // defined(_WIN32)
