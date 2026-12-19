// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Waiting out the rest of a frame, to within about a millisecond.

module;

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <ratio>
#include <thread>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

module stf.app;

namespace stf::app {

#if defined(_WIN32)

// Windows sleeps until the next tick of its clock, every 15.6 ms unless a program asks for
// more ticks for the whole system. A waitable timer of high resolution (Windows 10 1803 and
// later) wakes within a millisecond without that. Where there is none, a plain sleep.
void wait_until(std::chrono::steady_clock::time_point deadline) {
    const auto rest = deadline - std::chrono::steady_clock::now();
    if (rest <= rest.zero()) {
        return;
    }
    // One for each thread that waits, kept for as long as the program runs.
    thread_local const HANDLE timer =
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (timer != nullptr) {
        using hundred_nanoseconds = std::chrono::duration<long long, std::ratio<1, 10'000'000>>;
        LARGE_INTEGER due{};
        due.QuadPart = -std::chrono::duration_cast<hundred_nanoseconds>(rest).count(); // negative: from now
        if (SetWaitableTimerEx(timer, &due, 0, nullptr, nullptr, nullptr, 0) != 0 &&
            WaitForSingleObject(timer, INFINITE) == WAIT_OBJECT_0) {
            return;
        }
    }
    std::this_thread::sleep_until(deadline);
}

#else

// macOS and Linux sleep to within a fraction of a millisecond as they are.
void wait_until(std::chrono::steady_clock::time_point deadline) {
    std::this_thread::sleep_until(deadline);
}

#endif

std::chrono::steady_clock::duration shortest_wait_for_a_display() {
    int count = 0;
    GLFWmonitor** const monitors = glfwGetMonitors(&count);
    int fastest = 0; // pictures a second
    for (int i = 0; i < count; ++i) {
        if (const GLFWvidmode* const mode = glfwGetVideoMode(monitors[i]); mode != nullptr) {
            fastest = std::max(fastest, mode->refreshRate);
        }
    }
    if (fastest <= 0) {
        return std::chrono::milliseconds(4);
    }
    return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(0.5 / fastest));
}

} // namespace stf::app
