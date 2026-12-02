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

#include "autolink/croutine/detail/routine_context.hpp"

#if defined(_WIN32)

#include <windows.h>

#include <cstdio>

namespace autolink {
namespace croutine {
namespace {

// Fiber entry point. A routine body always ends in Yield(FINISHED), which
// switches away and never comes back here; returning would unwind a stack the
// scheduler no longer owns, so treat it as fatal like the POSIX port does.
void WINAPI FiberEntry(void* param) {
    RoutineContext* ctx = static_cast<RoutineContext*>(param);
    ctx->entry(ctx->arg);
    std::fprintf(stderr, "[croutine] routine returned from its entry function\n");
    std::abort();
}

}  // namespace

void MakeContext(const func& f1, const void* arg, RoutineContext* ctx) {
    if (ctx->sp != nullptr) {
        // The previous routine already yielded FINISHED, so its fiber is
        // suspended on the switch in FiberEntry and safe to destroy here.
        DeleteFiber(ctx->sp);
        ctx->sp = nullptr;
    }

    ctx->entry = f1;
    ctx->arg = const_cast<void*>(arg);

    void* fiber = CreateFiber(STACK_SIZE, FiberEntry, ctx);
    if (fiber == nullptr) {
        std::fprintf(stderr, "[croutine] CreateFiber failed, error: %lu\n",
                     GetLastError());
        std::abort();
    }
    ctx->sp = static_cast<char*>(fiber);
}

void SwapContext(char** src_sp, char** dest_sp) {
    if (*src_sp == nullptr) {
        // A thread must be converted before it can switch to a fiber. The
        // handle doubles as the "main context" saved in main_stack_.
        void* fiber = ConvertThreadToFiber(nullptr);
        if (fiber == nullptr) {
            if (GetLastError() != ERROR_ALREADY_FIBER) {
                std::fprintf(stderr,
                             "[croutine] ConvertThreadToFiber failed, error: "
                             "%lu\n",
                             GetLastError());
                std::abort();
            }
            // Someone else already converted this thread; GetCurrentFiber
            // returns the same fiber address that SwitchToFiber takes.
            fiber = GetCurrentFiber();
        }
        *src_sp = static_cast<char*>(fiber);
    }

    SwitchToFiber(static_cast<void*>(*dest_sp));
}

}  // namespace croutine
}  // namespace autolink

#else  // !defined(_WIN32)

namespace autolink {
namespace croutine {

//  The stack layout looks as follows:
//
//              +------------------+
//              |      Reserved    |
//              +------------------+
//              |  Return Address  |   f1
//              +------------------+
//              |        RDI       |   arg
//              +------------------+
//              |        R12       |
//              +------------------+
//              |        R13       |
//              +------------------+
//              |        ...       |
//              +------------------+
// ctx->sp  =>  |        RBP       |
//              +------------------+
void MakeContext(const func& f1, const void* arg, RoutineContext* ctx) {
    ctx->sp = ctx->stack + STACK_SIZE - 2 * sizeof(void*) - REGISTERS_SIZE;
    std::memset(ctx->sp, 0, REGISTERS_SIZE);
#ifdef __aarch64__
    char* sp = ctx->stack + STACK_SIZE - sizeof(void*);
#else
    char* sp = ctx->stack + STACK_SIZE - 2 * sizeof(void*);
#endif
    *reinterpret_cast<void**>(sp) = reinterpret_cast<void*>(f1);
    sp -= sizeof(void*);
    *reinterpret_cast<void**>(sp) = const_cast<void*>(arg);
}

}  // namespace croutine
}  // namespace autolink

#endif  // defined(_WIN32)
