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

#include <cstdlib>
#include <cstring>
#include <iostream>

#include "autolink/common/log.hpp"

#if !defined(_WIN32)
extern "C" {
extern void ctx_swap(void**, void**) asm("ctx_swap");
};
#endif

namespace autolink {
namespace croutine {

constexpr size_t STACK_SIZE = 2 * 1024 * 1024;

typedef void (*func)(void*);

#if defined(_WIN32)

// Windows keeps the routine stack on a fiber created by MakeContext, so the
// context only tracks the fiber handle instead of a private stack.
struct RoutineContext {
    func entry = nullptr;
    void* arg = nullptr;
    // Fiber handle. It is also the value SwapContext switches through, which
    // keeps GetStack()/GetMainStack() unchanged on both platforms.
    char* sp = nullptr;
};

void MakeContext(const func& f1, const void* arg, RoutineContext* ctx);

// The POSIX port only needs a register swap. Using fibers, the destination
// fiber resumes exactly where it last switched away, so dest_sp is enough and
// src_sp is only used to install the calling thread's fiber on first switch.
void SwapContext(char** src_sp, char** dest_sp);

#else  // !defined(_WIN32)

#if defined __aarch64__
constexpr size_t REGISTERS_SIZE = 160;
#else
constexpr size_t REGISTERS_SIZE = 56;
#endif

struct RoutineContext {
    char stack[STACK_SIZE];
    char* sp = nullptr;
#if defined __aarch64__
} __attribute__((aligned(16)));
#else
};
#endif

void MakeContext(const func& f1, const void* arg, RoutineContext* ctx);

inline void SwapContext(char** src_sp, char** dest_sp) {
    ctx_swap(reinterpret_cast<void**>(src_sp),
             reinterpret_cast<void**>(dest_sp));
}

#endif  // defined(_WIN32)

}  // namespace croutine
}  // namespace autolink
