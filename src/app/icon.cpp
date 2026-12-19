// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <GLFW/glfw3.h>

#if defined(__APPLE__)
#  include <objc/message.h>
#  include <objc/runtime.h>
#endif

#include <cstdint>
#include <vector>

module stf.app;

import stf.icon;

namespace stf::app {

namespace {

// The name the program goes by on Linux desktops: that of its .desktop file and its icon.
constexpr const char* desktop_name = "spacetime-fabric";

#if defined(__APPLE__)
// Sends an Objective-C message: the runtime's objc_msgSend called as a function of the
// message's own arguments and result, as the runtime expects it to be.
template <typename Result, typename... Arguments>
Result send(id receiver, const char* selector, Arguments... arguments) {
    using Function = Result (*)(id, SEL, Arguments...);
    return reinterpret_cast<Function>(&objc_msgSend)(receiver, sel_registerName(selector), arguments...);
}

// A class of Objective-C's, as an object to send messages to.
id class_named(const char* name) {
    return reinterpret_cast<id>(objc_getClass(name));
}
#endif

} // namespace

void name_windows_for_the_desktop() {
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, desktop_name);
    glfwWindowHintString(GLFW_X11_CLASS_NAME, desktop_name);
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, desktop_name);
}

void show_icon([[maybe_unused]] GLFWwindow* window) {
#if defined(__APPLE__)
    // A program that is not in an app bundle has no icon of its own: the Dock would show a
    // terminal's. It is given one while it runs: [NSApp setApplicationIconImage:].
    const std::vector<std::uint8_t> picture = stf::icon::png(stf::icon::draw(256, stf::icon::Fit::macos));
    id data = send<id>(send<id>(class_named("NSData"), "alloc"),
                       "initWithBytes:length:", static_cast<const void*>(picture.data()),
                       static_cast<unsigned long>(picture.size()));
    id image = send<id>(send<id>(class_named("NSImage"), "alloc"), "initWithData:", data);
    if (image != nullptr) {
        send<void>(send<id>(class_named("NSApplication"), "sharedApplication"), "setApplicationIconImage:", image);
        send<void>(image, "release");
    }
    send<void>(data, "release");
#else
    if (glfwGetPlatform() != GLFW_PLATFORM_X11) {
        return;
    }
    std::vector<stf::icon::Image> pictures;
    std::vector<GLFWimage> images;
    for (const int size : {16, 32, 48, 64, 128}) {
        pictures.push_back(stf::icon::draw(size));
    }
    for (stf::icon::Image& picture : pictures) {
        images.push_back({picture.size, picture.size, picture.rgba.data()});
    }
    glfwSetWindowIcon(window, static_cast<int>(images.size()), images.data());
#endif
}

} // namespace stf::app
