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
//
// Adapted from poco/Foundation/src/SharedLibrary_UNIX.cpp
//
// Copyright (c) 2004-2006, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier: BSL-1.0
//
#include "autolink/class_loader/shared_library/shared_library.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace autolink {
namespace class_loader {

std::mutex SharedLibrary::mutex_;

SharedLibrary::SharedLibrary(const std::string& path) {
    Load(path, 0);
}

SharedLibrary::SharedLibrary(const std::string& path, int flags) {
    Load(path, flags);
}

void SharedLibrary::Load(const std::string& path) {
    Load(path, 0);
}

void SharedLibrary::Load(const std::string& path, int flags) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_)
        throw LibraryAlreadyLoadedException(path);

#if defined(_WIN32)
    // Windows has a single loader scope; SHLIB_LOCAL/SHLIB_GLOBAL do not apply.
    (void)flags;
    HMODULE module = ::LoadLibraryA(path.c_str());
    if (module == nullptr) {
        char buffer[512] = {0};
        ::FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                         nullptr, ::GetLastError(), 0, buffer,
                         sizeof(buffer), nullptr);
        throw LibraryLoadException(buffer[0] != '\0' ? std::string(buffer)
                                                     : path);
    }
    handle_ = reinterpret_cast<void*>(module);
#else
    int real_flag = RTLD_LAZY;
    if (flags & SHLIB_LOCAL) {
        real_flag |= RTLD_LOCAL;
    } else {
        real_flag |= RTLD_GLOBAL;
    }
    handle_ = dlopen(path.c_str(), real_flag);
    if (!handle_) {
        const char* err = dlerror();
        throw LibraryLoadException(err ? std::string(err) : path);
    }
#endif

    path_ = path;
}

void SharedLibrary::Unload() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_) {
#if defined(_WIN32)
        ::FreeLibrary(reinterpret_cast<HMODULE>(handle_));
#else
        dlclose(handle_);
#endif
        handle_ = nullptr;
    }
}

bool SharedLibrary::IsLoaded() {
    std::lock_guard<std::mutex> lock(mutex_);
    return handle_ != nullptr;
}

bool SharedLibrary::HasSymbol(const std::string& name) {
    return GetSymbol(name) != nullptr;
}

void* SharedLibrary::GetSymbol(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!handle_)
        return nullptr;

#if defined(_WIN32)
    void* result = reinterpret_cast<void*>(
        ::GetProcAddress(reinterpret_cast<HMODULE>(handle_), name.c_str()));
#else
    void* result = dlsym(handle_, name.c_str());
#endif
    if (!result) {
        throw SymbolNotFoundException(name);
    }

    return result;
}

SharedLibrary::~SharedLibrary() {}

}  // namespace class_loader
}  // namespace autolink
