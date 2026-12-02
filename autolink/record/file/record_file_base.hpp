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

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <sys/types.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "autolink/proto/record.pb.h"

namespace autolink {
namespace record {

const int HEADER_LENGTH = 2048;

class RecordFileBase
{
public:
    RecordFileBase() = default;
    virtual ~RecordFileBase() = default;
    virtual bool Open(const std::string& path) = 0;
    virtual void Close() = 0;
    const std::string& GetPath() const {
        return path_;
    }
    const proto::Header& GetHeader() const {
        return header_;
    }
    const proto::Index& GetIndex() const {
        return index_;
    }
    int64_t CurrentPosition();
    bool SetPosition(int64_t position);

protected:
    // Record files are plain byte streams; keep the POSIX descriptor API on
    // Unix and map it onto the CRT equivalents on Windows.
#if defined(_WIN32)
    using SsizeT = int;
    static constexpr int kOpenReadOnly = _O_RDONLY | _O_BINARY;
    static constexpr int kOpenWriteCreate = _O_CREAT | _O_WRONLY | _O_BINARY;
    static constexpr int kCreateMode = _S_IREAD | _S_IWRITE;

    static int OpenFd(const std::string& path, int flags) {
        return ::_open(path.c_str(), flags, kCreateMode);
    }
    static void CloseFd(int fd) {
        ::_close(fd);
    }
    static SsizeT ReadFd(int fd, void* buffer, size_t size) {
        return ::_read(fd, buffer, static_cast<unsigned int>(size));
    }
    static SsizeT WriteFd(int fd, const void* buffer, size_t size) {
        return ::_write(fd, buffer, static_cast<unsigned int>(size));
    }
    static int64_t SeekFd(int fd, int64_t offset, int whence) {
        return ::_lseeki64(fd, offset, whence);
    }
#else
    using SsizeT = ssize_t;
    static constexpr int kOpenReadOnly = O_RDONLY;
    static constexpr int kOpenWriteCreate = O_CREAT | O_WRONLY;
    static constexpr int kCreateMode = S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH;

    static int OpenFd(const std::string& path, int flags) {
        return ::open(path.c_str(), flags, kCreateMode);
    }
    static void CloseFd(int fd) {
        ::close(fd);
    }
    static SsizeT ReadFd(int fd, void* buffer, size_t size) {
        return ::read(fd, buffer, size);
    }
    static SsizeT WriteFd(int fd, const void* buffer, size_t size) {
        return ::write(fd, buffer, size);
    }
    static int64_t SeekFd(int fd, int64_t offset, int whence) {
        return static_cast<int64_t>(::lseek(fd, offset, whence));
    }
#endif

    std::mutex mutex_;
    std::string path_;
    proto::Header header_;
    proto::Index index_;
    int fd_ = -1;
};

}  // namespace record
}  // namespace autolink
