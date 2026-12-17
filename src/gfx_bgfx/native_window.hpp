// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// What bgfx needs to know of a GLFW window: the operating system's own handles for it.
//
// Kept out of the module's implementation unit because finding the handles means including
// the operating system's headers (and, on Linux, X11's, which define macros with everyday
// names).
#pragma once

struct GLFWwindow;

namespace stf::gfx::bgfx_detail {

struct NativeWindow {
    void* window = nullptr;  ///< NSWindow*, HWND, X11 Window or wl_surface*
    void* display = nullptr; ///< X11 Display* or wl_display*; nothing elsewhere
    bool wayland = false;    ///< the handles are Wayland's, not X11's
    int width = 0;           ///< what there is to draw to [pixels]
    int height = 0;
};

/// The handles of `window`; `window` in the result is null if they cannot be found.
[[nodiscard]] NativeWindow native_window(GLFWwindow* window);

} // namespace stf::gfx::bgfx_detail
