// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The window and the frame loop: the renderer, the interface, the simulation, and another
// program driving it all (--serve).

module;

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module stf.app;

import stf.core;
import stf.gfx;
import stf.kernels;
import stf.renderers;
import stf.scenario;
import stf.sim;
import stf.spacetime;
import stf.ui;
import stf.view;
#if defined(STF_HAS_AUTOMATION)
import stf.control;
#endif

namespace stf::app {

int run(const Options& options, stf::view::Session& session, RunPreferences preferences) {
    // What there is to say to a person goes to the standard output, unless that carries the
    // answers to another program (--serve): then nothing else may be on it.
    std::FILE* const said = options.serve ? stderr : stdout;
    glfwSetErrorCallback(
        [](int code, const char* description) { std::println(stderr, "GLFW error {}: {}", code, description); });
    if (glfwInit() != GLFW_TRUE) {
        std::println(stderr, "error: could not initialise the window system");
        return 1;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // the renderer owns the surface, not GLFW
    // A run of so many frames or seconds is a program's or a test's: its window is shown
    // without taking the focus from what a person is doing meanwhile (on macOS a focused
    // window brings its program to the front).
    if (options.frames || options.run_for) {
        glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
    }
    const std::string title = std::format("Spacetime Fabric {}", stf::version());
    // Until the first frame, what is being done: the window is there before it can be drawn in.
    std::string shown_title = std::format("{} \u2014 starting the GPU", title);
    name_windows_for_the_desktop();
    GLFWwindow* window = glfwCreateWindow(1440, 900, shown_title.c_str(), nullptr, nullptr);
    if (window == nullptr) {
        std::println(stderr, "error: could not create a window");
        glfwTerminate();
        return 1;
    }
    show_icon(window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // The arrangement of the panels is the user's and is kept between runs; an automated run
    // neither reads nor leaves one.
    const std::string layout = (options.frames || options.run_for) ? std::string() : layout_file();
    io.IniFilename = layout.empty() ? nullptr : layout.c_str();
    stf::ui::apply_style(ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor()),
                         preferences.in_use.typeface);
    ImGui_ImplGlfw_InitForOther(window, true);

    int exit_code = 0;
    int frames_drawn = 0;
    int gpu_errors = 0;
    const auto started = std::chrono::steady_clock::now();
    // Renderers replaced while still compiling shaders, kept until they have finished: they
    // cannot be destroyed before (see stf::gfx::Renderer::let_go_of_window).
    std::vector<std::unique_ptr<stf::gfx::Renderer>> set_aside;
    const auto set_renderer_aside = [&](std::unique_ptr<stf::gfx::Renderer>& renderer) {
        renderer->let_go_of_window();
        set_aside.push_back(std::move(renderer));
    };
    {
        // What the renderer is asked for apart from the preferences: a CPU adapter.
        stf::gfx::RendererOptions others;
        others.software = options.renderer.software;
        others.shader_cache = shader_cache_directory(options);
        const std::span<const std::string_view> renderer_names = stf::gfx::renderer_names();
        stf::view::Preferences& in_use = preferences.in_use;
        auto created = stf::gfx::create_renderer(in_use.renderer, window, stf::view::renderer_options(in_use, others));
        if (!created && preferences.from_file) {
            // What the user's file asks for cannot be had here (another machine's file, a
            // driver that is gone): that is no reason not to start. The command line's wishes
            // stay; the file's go.
            std::println(
                stderr, "note: preferences in '{}': cannot draw with {} on {} ({}); left as the program chooses",
                preferences.file.string(), in_use.renderer, stf::gfx::to_string(in_use.gpu_api), created.error());
            in_use.renderer = options.renderer_name.empty() ? preferences.defaults.renderer : options.renderer_name;
            in_use.gpu_api = options.renderer.api;
            created = stf::gfx::create_renderer(in_use.renderer, window, stf::view::renderer_options(in_use, others));
        }
        if (!created) {
            std::println(stderr, "error: {} (see --list-gpu)", created.error());
            exit_code = 1;
        } else {
            std::unique_ptr<stf::gfx::Renderer> renderer = std::move(*created);
            // What draws, said at the start and whenever it changes.
            const auto announce = [&] {
                // The arithmetic the shaders have, which is what was asked for where it can be
                // chosen, and what the GPU API gives where it cannot.
                const stf::gfx::ShaderMath math = renderer->shader_math();
                const std::string arithmetic =
                    math != in_use.shader_math
                        ? std::format(", shader arithmetic as {} has it: {}",
                                      stf::gfx::to_string(renderer->adapter().api), stf::gfx::to_string(math))
                    : math == stf::gfx::ShaderMath::fast           ? ", fast shader arithmetic"
                    : math == stf::gfx::ShaderMath::exact_geometry ? ", shader arithmetic exact for geometry only"
                                                                   : "";
                std::println(said, "GPU: {}  ({}{})", renderer->adapter().description(), renderer->name(), arithmetic);
            };
            announce();

            // What else this rendering library could draw with here, for the interface to offer.
            // Looked for on a thread of its own: Dawn takes up to half a second over it, which
            // the first frame need not wait for. The interface goes without it until then;
            // a program that asks for the choices waits for it.
            std::vector<stf::gfx::AdapterInfo> adapters;
            std::future<std::vector<stf::gfx::AdapterInfo>> adapters_coming;
            const auto look_for_adapters = [&](const std::string& library) {
                adapters.clear();
                adapters_coming = std::async(std::launch::async,
                                             [library, others] { return stf::gfx::list_adapters(library, others); });
            };
            const auto adapters_found = [&](bool wait) -> const std::vector<stf::gfx::AdapterInfo>& {
                if (adapters_coming.valid() &&
                    (wait || adapters_coming.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
                    adapters = adapters_coming.get();
                }
                return adapters;
            };
            look_for_adapters(in_use.renderer);
            const std::string preferences_file = preferences.file.string();

            stf::ui::Workspace workspace;
            // An automated run neither lists nor leaves scenarios of the user's, unless told where.
            if (!options.scenarios_dir.empty() || !(options.frames || options.run_for)) {
                workspace.set_scenario_directory(scenario_directory(options));
            }
            if (options.guide) {
                workspace.start_guide(session, static_cast<std::size_t>(*options.guide - 1));
            }
            if (!options.cut.empty()) {
                workspace.show_panel("Cross-section");
            }
            for (const std::string& panel : options.panels) {
                workspace.show_panel(panel);
            }
            auto previous_frame = std::chrono::steady_clock::now();
            std::chrono::steady_clock::time_point next_frame_due{}; // under a limit on pictures a second
            // How soon a frame that keeps step with the display may come back (see below); looked
            // at again now and then, for a display connected or set to another rate meanwhile.
            auto display_wait = shortest_wait_for_a_display();
            auto display_wait_found = previous_frame;
            [[maybe_unused]] double last_frame_seconds = 0.0; // the real time the frame before took

            // The interface for one frame: described, drawn and shown. Between begin_frame()
            // and whatever comes after a frame.
            const auto draw_interface = [&](double elapsed, double physics_seconds) {
                renderer->begin_ui();
                ImGui_ImplGlfw_NewFrame();
                ImGui::NewFrame();
                workspace.draw(session, *renderer,
                               {.frame_seconds = elapsed,
                                .physics_seconds = physics_seconds,
                                .adapters = adapters_found(false),
                                .renderers = renderer_names,
                                .preferences = in_use,
                                .default_preferences = preferences.defaults,
                                .preferences_file = preferences_file,
                                .shader_cache = others.shader_cache});
                ImGui::Render();
                renderer->end_frame();
                ++frames_drawn;
            };

#if defined(STF_HAS_AUTOMATION)
            // Driven by another program (--serve). Its commands act on the session on this
            // thread, between two frames; what only a program with a window can do for them
            // is done here.
            std::optional<stf::view::Preferences> asked_preferences; // by a command: for this run
            stf::control::Host host;
            host.session = &session;
            if (!options.scenarios_dir.empty() || !(options.frames || options.run_for)) {
                host.scenario_directory = scenario_directory(options);
            }
            host.guide = &workspace.guide();
            host.show_panel = [&](std::string_view name) {
                if (!workspace.show_panel(name)) {
                    return false;
                }
                if (stf::ui::Workspace::same_panel_name(name, "Cross-section")) {
                    // The cut through the sheet is made for this panel: at once, for a
                    // program that asks for the picture next.
                    session.settings().section.shown = true;
                }
                return true;
            };
            host.hide_panel = [&](std::string_view name) { return workspace.hide_panel(name); };
            host.panel_names = [] { return stf::ui::Workspace::panel_names(); };
            host.panel_open = [&](std::string_view name) { return workspace.panel_open(name).value_or(false); };
            host.quit = [&] { glfwSetWindowShouldClose(window, GLFW_TRUE); };
            host.save_picture = [&](const std::filesystem::path& file, std::uint32_t wide, std::uint32_t high) {
                // The scene alone, at the size asked for. The next frame draws it at the
                // panel's size again.
                renderer->render_scene(session.compose(wide, high));
                return renderer->read_scene().and_then(
                    [&](const stf::gfx::Image& image) { return write_png(image, file.string()); });
            };
            host.save_window =
                [&](const std::filesystem::path& file) -> std::expected<stf::control::PictureSize, std::string> {
                // A few frames first: what a command has just asked of the interface (a panel
                // to the front) takes the interface a frame or two to have done. The scene is
                // in them, not what the renderer is still preparing.
                renderer->finish_preparing();
                for (int frame = 0; frame < 3; ++frame) {
                    int wide = 0;
                    int high = 0;
                    glfwGetFramebufferSize(window, &wide, &high);
                    if (!renderer->begin_frame(static_cast<std::uint32_t>(std::max(wide, 0)),
                                               static_cast<std::uint32_t>(std::max(high, 0)))) {
                        return std::unexpected(
                            std::string("the window cannot be drawn to right now (is it minimised?)"));
                    }
                    draw_interface(last_frame_seconds, 0.0);
                }
                return renderer->read_window().and_then([&](const stf::gfx::Image& image) {
                    return write_png(image, file.string()).transform([&] {
                        return stf::control::PictureSize{.width = image.width, .height = image.height};
                    });
                });
            };
            host.preferences = [&] { return in_use; };
            host.preference_choices = [&] {
                stf::control::PreferenceChoices choices;
                for (const std::string_view name : renderer_names) {
                    choices.renderers.emplace_back(name);
                }
                choices.gpu_apis.emplace_back(stf::gfx::to_string(stf::gfx::GpuApi::automatic));
                for (const stf::gfx::AdapterInfo& adapter : adapters_found(true)) {
                    const std::string name(stf::gfx::to_string(adapter.api));
                    if (std::ranges::find(choices.gpu_apis, name) == choices.gpu_apis.end()) {
                        choices.gpu_apis.emplace_back(name);
                    }
                }
                for (const stf::kernels::KernelSet& set : stf::kernels::available()) {
                    choices.kernels.emplace_back(set.name);
                }
                for (const std::string_view name : stf::ui::font_names()) {
                    choices.typefaces.emplace_back(name);
                }
                return choices;
            };
            host.set_preferences = [&](const stf::view::Preferences& wanted) { asked_preferences = wanted; };
            stf::control::Server server(host);
            // Lines are read on a thread of their own, which neither touches the session nor
            // waits on the screen: it hands each message over and waits for this thread's answer.
            std::shared_ptr<stf::control::Exchange> exchange;
            std::optional<stf::control::LineListener> listener;
            if (options.serve) {
                exchange = std::make_shared<stf::control::Exchange>();
                listener.emplace(exchange, std::cin, [](const std::string& answer) {
                    std::cout << answer << '\n' << std::flush;
                });
                std::println(stderr,
                             "Driven through the standard input and output (JSON-RPC 2.0; MCP {} and earlier); ends "
                             "when the input does",
                             stf::control::mcp_revisions().front());
            }
#endif

            while (glfwWindowShouldClose(window) == GLFW_FALSE && !workspace.wants_to_quit()) {
                glfwPollEvents();

#if defined(STF_HAS_AUTOMATION)
                if (exchange) {
                    // What the other program has asked for since the last frame is done now,
                    // whether or not there is a window to draw to.
                    if (const auto [wide, high] = workspace.viewport_size(); wide > 0 && high > 0) {
                        host.width = wide; // a picture is described and saved as it is shown, unless told how large
                        host.height = high;
                    }
                    const bool was_running = workspace.guide().running();
                    const std::size_t was_at = workspace.guide().step();
                    const bool was_cut = session.settings().section.shown;
                    exchange->answer_pending(server);
                    if (session.settings().section.shown != was_cut) {
                        // The cut through the sheet is made for the Cross-section panel:
                        // asked for by command, the panel comes with it, and goes with it.
                        if (was_cut) {
                            workspace.hide_panel("Cross-section");
                        } else {
                            workspace.show_panel("Cross-section");
                        }
                    }
                    if (workspace.guide().running() && (!was_running || workspace.guide().step() != was_at)) {
                        workspace.show_guide(); // as when a person starts it, or goes on in it
                    }
                    if (listener->ended()) {
                        glfwSetWindowShouldClose(window, GLFW_TRUE); // nobody is left to drive it
                    }
                }
#endif

                int width = 0;
                int height = 0;
                glfwGetFramebufferSize(window, &width, &height);
                const int errors_before = renderer->error_count();
                if (!renderer->begin_frame(static_cast<std::uint32_t>(std::max(width, 0)),
                                           static_cast<std::uint32_t>(std::max(height, 0)))) {
                    if (renderer->error_count() > errors_before) {
                        break; // the surface is gone for good (an error from an earlier frame is not this)
                    }
                    // A run that is to last so long ends on time even while its window is
                    // minimised, though it has no picture to save then.
                    if (options.run_for &&
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() >=
                            *options.run_for) {
                        if (!options.screenshot.empty()) {
                            std::println(stderr, "error: the window was minimised: no picture to save");
                            exit_code = 1;
                        }
                        break;
                    }
                    ImGui_ImplGlfw_Sleep(10); // minimised, or being resized: try again shortly
                    continue;
                }

                // While the renderer prepares to draw the scene (compiles its shaders), the
                // picture says so instead, and the simulation waits for it, so that what would
                // have happened meanwhile is not missed. A run of so many frames waits for it
                // before its first, so that every one it counts shows the scene.
                if (options.frames) {
                    renderer->finish_preparing();
                }

                // Real time since the previous frame. An automated run pretends every frame
                // took 1/60 s, so that its result does not depend on the machine's speed. A
                // long stall (the window being dragged, a debugger) is not made up for.
                const auto now = std::chrono::steady_clock::now();
                const double elapsed = std::chrono::duration<double>(now - previous_frame).count();
                previous_frame = now;
                last_frame_seconds = elapsed;
                const double frame_seconds = options.frames ? 1.0 / 60.0 : std::min(elapsed, 0.25);
                std::erase_if(set_aside, [](const auto& old) { return !old->preparing(); }); // finished: they go
                const std::optional<stf::gfx::Preparation> preparation = renderer->preparing();
                if (!preparation) {
                    session.update(frame_seconds);
                }
                // The window's title says it too, where it is seen when the window is not.
                const std::string wanted_title = preparation
                                                     ? std::format("{} \u2014 compiling shaders, {} of {} ready", title,
                                                                   preparation->done, preparation->total)
                                                     : title;
                if (wanted_title != shown_title) {
                    glfwSetWindowTitle(window, wanted_title.c_str());
                    shown_title = wanted_title;
                }
                const double physics_seconds =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - now).count();

                draw_interface(elapsed, physics_seconds);

                // A renderer that is to keep step with the display returns from end_frame when
                // the display has taken the frame, but not always: bgfx shows nothing in a
                // window that cannot be seen (the screen locked, say) and returns at once, and
                // the loop would then run thousands of times a second for nobody. A frame that
                // comes back in less than half the time between two pictures on the fastest
                // display is waited out, with the precise clock: Windows' Sleep of a millisecond
                // or four takes until the next tick of its clock, 15.6 ms, which held a 165 Hz
                // display to 60 pictures a second. Automated runs count their frames and are not
                // held up.
                if (in_use.vsync && !options.frames) {
                    if (now - display_wait_found > std::chrono::seconds(2)) {
                        display_wait = shortest_wait_for_a_display();
                        display_wait_found = now;
                    }
                    wait_until(now + display_wait);
                }
                // A limit on pictures a second (the Preferences panel, --frame-limit), with or
                // without keeping step with the display: a frame that is done sooner is waited
                // out, so that no more are drawn than are wanted. Each is due a period after the
                // one before was due, so that the time it takes to wake up is not added to every
                // frame; after a frame later than that, the count starts again from it.
                if (in_use.frame_limit > 0 && !options.frames) {
                    const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                        std::chrono::duration<double>(1.0 / in_use.frame_limit));
                    next_frame_due += period;
                    if (next_frame_due < now) {
                        next_frame_due = now + period;
                    }
                    wait_until(next_frame_due);
                }

                // Other preferences were asked for (in the Preferences panel), or a test asks for
                // the renderer to be replaced.
                std::optional<stf::view::Preferences> wanted = workspace.take_preferences();
                const bool chosen = wanted.has_value(); // by the user: to be remembered
#if defined(STF_HAS_AUTOMATION)
                // Asked for by a command: for this run, and not against what a person has
                // chosen in the same frame.
                if (std::optional<stf::view::Preferences> asked = std::exchange(asked_preferences, std::nullopt);
                    asked && !wanted) {
                    wanted = std::move(asked);
                }
#endif
                if (options.renew_renderer && frames_drawn == *options.renew_renderer) {
                    wanted = wanted.value_or(in_use);
                    wanted->gpu_api = renderer->adapter().api;
                }
                if (options.switch_renderer && frames_drawn == *options.switch_renderer) {
                    const auto current = std::ranges::find(renderer_names, std::string_view(in_use.renderer));
                    const auto next = static_cast<std::size_t>(current - renderer_names.begin() + 1);
                    wanted = wanted.value_or(in_use);
                    wanted->renderer = std::string(renderer_names[next % renderer_names.size()]);
                }
                if (wanted) {
                    // The inner loops and the typeface change from one frame to the next.
                    if (wanted->kernels != in_use.kernels && stf::kernels::set_active(wanted->kernels)) {
                        in_use.kernels = wanted->kernels;
                    }
                    if (wanted->typeface != in_use.typeface && stf::ui::set_font(wanted->typeface)) {
                        in_use.typeface = wanted->typeface;
                    }
                    // So do the limit on pictures a second and what the mouse does.
                    in_use.frame_limit = std::clamp(wanted->frame_limit, 0, stf::view::most_frames_a_second);
                    in_use.controls = wanted->controls;
                    in_use.controls.zoom_step =
                        std::clamp(wanted->controls.zoom_step, stf::view::least_zoom_step, stf::view::most_zoom_step);
                    // Another rendering library, GPU API, arithmetic of the shaders or pacing:
                    // the renderer is replaced between two frames. Nothing of the scene lives
                    // on the GPU, so the new one simply draws the next. A test's request for
                    // the API in use, or for the next library where there is only one, replaces
                    // the renderer by one like it.
                    const bool another_library = wanted->renderer != in_use.renderer;
                    const bool replace = another_library || wanted->gpu_api != in_use.gpu_api ||
                                         wanted->shader_math != in_use.shader_math || wanted->vsync != in_use.vsync ||
                                         (options.renew_renderer && frames_drawn == *options.renew_renderer) ||
                                         (options.switch_renderer && frames_drawn == *options.switch_renderer);
                    if (replace) {
                        gpu_errors += renderer->error_count();
                        adapters_found(true); // (bgfx's search reads what its renderer found)
                        if (renderer->preparing()) {
                            set_renderer_aside(renderer); // (destroyed, it would wait for its compilers)
                        } else {
                            renderer.reset(); // lets go of the window before the next one takes it
                        }

                        // What is asked for; for another library, failing that, whatever API
                        // it has; and failing that, what worked before.
                        std::vector<stf::view::Preferences> choices;
                        stf::view::Preferences asked = in_use;
                        asked.renderer = wanted->renderer;
                        asked.gpu_api = wanted->gpu_api;
                        asked.shader_math = wanted->shader_math;
                        asked.vsync = wanted->vsync;
                        choices.push_back(asked);
                        if (another_library) {
                            asked.gpu_api = stf::gfx::GpuApi::automatic;
                            choices.push_back(asked);
                        }
                        choices.push_back(in_use);

                        for (const stf::view::Preferences& choice : choices) {
                            auto replaced = stf::gfx::create_renderer(choice.renderer, window,
                                                                      stf::view::renderer_options(choice, others));
                            if (replaced) {
                                renderer = std::move(*replaced);
                                if (choice.renderer != in_use.renderer) {
                                    look_for_adapters(choice.renderer);
                                }
                                in_use = choice;
                                break;
                            }
                            std::println(stderr, "error: cannot draw with {} on {}: {}", choice.renderer,
                                         stf::gfx::to_string(choice.gpu_api), replaced.error());
                        }
                        if (!renderer) {
                            exit_code = 1;
                            break;
                        }
                        announce();
                    }
                    // What the user chose is remembered, as far as it could be had.
                    if (chosen && !preferences.file.empty()) {
                        const auto kept = stf::view::write_preferences(in_use, preferences.defaults, preferences.file);
                        if (!kept) {
                            std::println(stderr, "error: {}", kept.error());
                        }
                    }
                    if (replace) {
                        continue; // the new renderer has not drawn a frame to save yet
                    }
                }

                const double running = std::chrono::duration<double>(now - started).count();
                if ((options.frames && frames_drawn >= *options.frames) ||
                    (options.run_for && running >= *options.run_for)) {
                    if (!options.screenshot.empty()) {
                        const auto saved = renderer->read_window().and_then([&](const stf::gfx::Image& image) {
                            return write_png(image, options.screenshot).transform([&] { return image; });
                        });
                        if (saved) {
                            std::println(said, "Wrote {} ({} x {})", options.screenshot, saved->width, saved->height);
                        } else {
                            std::println(stderr, "error: {}", saved.error());
                            exit_code = 1;
                        }
                    }
                    break;
                }
            }
#if defined(STF_HAS_AUTOMATION)
            if (exchange) {
                // Whoever still waits for an answer gets none, and the last answer given is
                // let out before the program goes.
                exchange->close();
                listener->settle(std::chrono::seconds(1));
            }
#endif
            if (renderer) {
                gpu_errors += renderer->error_count();
                if (renderer->preparing()) {
                    set_renderer_aside(renderer);
                }
            }
        } // the renderer and the workspace go before the interface they draw with
    }
    // A renderer still compiling shaders at the end would keep the program, its window frozen,
    // until its compilers had finished. The window goes at once, and the program does not
    // wait: what has been compiled is kept already, and the rest is compiled at the next start.
    std::erase_if(set_aside, [](const auto& old) { return !old->preparing(); });
    if (!set_aside.empty()) {
        glfwHideWindow(window);
    }

    if (const auto& impact = session.simulation().impact()) {
        std::println(said, "{} The simulation stopped there.",
                     stf::view::describe(*impact, session.simulation().scenario()));
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - started;
    std::println(said, "Drew {} frames in {:.2f} s ({:.2f} ms/frame), simulated {}, {} GPU error(s)", frames_drawn,
                 elapsed.count(), frames_drawn > 0 ? 1000.0 * elapsed.count() / frames_drawn : 0.0,
                 stf::format_duration(session.display_time()), gpu_errors);

    if (!set_aside.empty()) {
        if (const char* layout_file = ImGui::GetIO().IniFilename; layout_file != nullptr) {
            ImGui::SaveIniSettingsToDisk(layout_file); // as ImGui::DestroyContext() would have
        }
        std::println(said, "Not waiting for the shaders still being compiled: the next start compiles them");
        std::fflush(nullptr);
        std::_Exit((exit_code != 0 || gpu_errors > 0) ? 1 : 0);
    }
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return (exit_code != 0 || gpu_errors > 0) ? 1 : 0;
}

} // namespace stf::app
