// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// See native_window.hpp.
#include "native_window.hpp"

#if defined(_WIN32)
#  define GLFW_EXPOSE_NATIVE_WIN32
#elif defined(__APPLE__)
#  define GLFW_EXPOSE_NATIVE_COCOA
#else
#  if defined(STF_GLFW_HAS_X11)
#    define GLFW_EXPOSE_NATIVE_X11
#  endif
#  if defined(STF_GLFW_HAS_WAYLAND)
#    define GLFW_EXPOSE_NATIVE_WAYLAND
#  endif
#endif

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <cstdint>

namespace stf::gfx::bgfx_detail {

NativeWindow native_window(GLFWwindow* window) {
    NativeWindow native;
    if (window == nullptr) {
        return native;
    }
    glfwGetFramebufferSize(window, &native.width, &native.height);
#if defined(_WIN32)
    native.window = glfwGetWin32Window(window);
#elif defined(__APPLE__)
    native.window = glfwGetCocoaWindow(window);
#else
#  if defined(STF_GLFW_HAS_WAYLAND)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        native.window = glfwGetWaylandWindow(window);
        native.display = glfwGetWaylandDisplay();
        native.wayland = true;
        return native;
    }
#  endif
#  if defined(STF_GLFW_HAS_X11)
    if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
        // An X11 window is a number; bgfx takes it in the place of a pointer.
        native.window = reinterpret_cast<void*>(static_cast<std::uintptr_t>(glfwGetX11Window(window)));
        native.display = glfwGetX11Display();
    }
#  endif
#endif
    return native;
}

} // namespace stf::gfx::bgfx_detail
