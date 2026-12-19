// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

module stf.icon;

namespace stf::icon {

namespace {

struct Point {
    double x = 0.0;
    double y = 0.0;
};

/// A colour, each part from 0 to 1 as stored (sRGB): the drawing is mixed in those values, as
/// SVG is.
struct Color {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

constexpr Color from_hex(std::uint32_t rgb) {
    return {static_cast<double>((rgb >> 16U) & 0xFFU) / 255.0, static_cast<double>((rgb >> 8U) & 0xFFU) / 255.0,
            static_cast<double>(rgb & 0xFFU) / 255.0};
}

constexpr std::uint32_t background_inner = 0x1A2347; // the night behind the body
constexpr std::uint32_t background_outer = 0x04050D; // in the corners
constexpr std::uint32_t line_color = 0x8FBCFF;
constexpr std::uint32_t body_light = 0xFFF3D6; // where light falls on the body
constexpr std::uint32_t body_dark = 0xFFB347;  // at its rim, and its glow

// Sizes of the drawing in widths of its rounded square: the numbers are those of Apple's grid,
// in which the square is 824 units wide.
constexpr double unit = 1.0 / 824.0;
constexpr double corner_radius = 185.0 * unit;
constexpr double rim_width = 4.0 * unit; // the faint light line along the square's edge
constexpr double rim_opacity = 0.10;
constexpr Point background_centre{0.5, 0.4}; // where the background is lightest
constexpr double background_radius = 0.72;   // and how far it is from there to the darkest
constexpr double fade_radius = 0.62;         // from the centre to where the lines are faintest
constexpr double fade_start = 0.3;           // part of that out to which they are at full strength
constexpr double line_opacity = 0.95;        // at full strength
constexpr double glow_size = 2.5;            // the glow's radius in radii of the body
constexpr double glow_opacity = 0.5;         // at its centre

/// The drawing, in widths of the rounded square, with (0, 0) at its top left corner.
struct Drawing {
    std::vector<std::vector<Point>> lines;
    double line_width = 0.0;
    double line_opacity_outside = 0.0; ///< of the lines from `fade_radius` out
    Point body{0.5, 0.5};
    double body_radius = 0.0;
    bool glow = false;
};

/// How much of the lattice is drawn: at smaller sizes fewer and thicker lines, which still
/// show there, and a larger body.
struct Detail {
    int lines = 0;                     ///< each way
    double outermost = 0.0;            ///< where the outermost lines are [lattice units]
    double pull = 0.0;                 ///< k below [lattice units squared]
    double softening = 0.0;            ///< s below [lattice units]
    double line_width = 0.0;           ///< [units of Apple's grid]
    double line_opacity_outside = 0.0; ///< of the lines from `fade_radius` out
    double body_radius = 0.0;          ///< [units of Apple's grid]
    bool glow = false;
};

constexpr Detail full_detail{9, 1.15, 0.10, 0.18, 5.5, 0.15, 60.0, true};
constexpr Detail medium_detail{6, 1.1, 0.15, 0.2, 12.0, 0.35, 80.0, true};
constexpr Detail simple_detail{4, 1.0, 0.22, 0.25, 30.0, 0.6, 100.0, false};

Detail detail_for(int size) {
    return size < simple_below ? simple_detail : size < full_detail_from ? medium_detail : full_detail;
}

Drawing make_drawing(const Detail& detail) {
    // A square lattice of n lines each way, every point of which is moved toward the centre by
    // k / sqrt(r^2 + s^2), r being its distance from the centre: the nearer the centre, the
    // more, as space is drawn in around a mass, but never more than nine tenths of the way.
    // Only arithmetic and square roots, which come out the same on every machine, so the
    // drawing does too.
    const int n = detail.lines;
    const double k = detail.pull;
    const double s = detail.softening;
    const double lattice_unit = 330.0 * unit;
    constexpr int segments = 240;
    constexpr double reach = 1.5; // each line runs this far each way, past the square's edges

    Drawing drawing;
    drawing.line_width = detail.line_width * unit;
    drawing.line_opacity_outside = detail.line_opacity_outside;
    drawing.body_radius = detail.body_radius * unit;
    drawing.glow = detail.glow;
    const auto drawn_in = [&](double x, double y) {
        const double r = std::max(std::sqrt(x * x + y * y), 1e-9);
        const double moved = std::min(k / std::sqrt(r * r + s * s), 0.9 * r);
        const double kept = 1.0 - moved / r;
        return Point{0.5 + x * kept * lattice_unit, 0.5 - y * kept * lattice_unit};
    };
    for (int i = 0; i < n; ++i) {
        const double at = -detail.outermost + 2.0 * detail.outermost * i / (n - 1);
        for (const bool across : {true, false}) {
            std::vector<Point>& line = drawing.lines.emplace_back();
            for (int j = 0; j <= segments; ++j) {
                const double along = -reach + 2.0 * reach * j / segments;
                line.push_back(across ? drawn_in(along, at) : drawn_in(at, along));
            }
        }
    }
    return drawing;
}

double margin_of(Fit fit) {
    return fit == Fit::macos ? 100.0 / 1024.0 : 1.0 / 32.0;
}

double distance(Point a, Point b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

double distance_to_segment(Point p, Point a, Point b) {
    const double abx = b.x - a.x;
    const double aby = b.y - a.y;
    const double length_squared = abx * abx + aby * aby;
    double t = length_squared > 0.0 ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / length_squared : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return distance(p, {a.x + t * abx, a.y + t * aby});
}

/// The part of a pixel covered by a line `width` pixels wide whose middle passes `d` pixels
/// from the pixel's centre.
double line_coverage(double d, double width) {
    return std::clamp(width / 2.0 + 0.5 - d, 0.0, std::min(width, 1.0));
}

/// The part of a pixel covered by a shape whose edge is `signed_distance` pixels from the
/// pixel's centre (negative inside).
double fill_coverage(double signed_distance) {
    return std::clamp(0.5 - signed_distance, 0.0, 1.0);
}

double fade(double from, double to, double t) {
    return from + (to - from) * std::clamp(t, 0.0, 1.0);
}

Color mix(Color a, Color b, double t) {
    return {fade(a.r, b.r, t), fade(a.g, b.g, t), fade(a.b, b.b, t)};
}

/// Pixels with their colour multiplied by their alpha, painted one layer over another.
class Canvas {
public:
    explicit Canvas(int size) : size_(size), pixels_(static_cast<std::size_t>(size) * static_cast<std::size_t>(size)) {}

    [[nodiscard]] int size() const { return size_; }

    void paint(int x, int y, Color color, double alpha) {
        if (alpha <= 0.0) {
            return;
        }
        std::array<double, 4>& p = pixels_[index(x, y)];
        p[0] = color.r * alpha + p[0] * (1.0 - alpha);
        p[1] = color.g * alpha + p[1] * (1.0 - alpha);
        p[2] = color.b * alpha + p[2] * (1.0 - alpha);
        p[3] = alpha + p[3] * (1.0 - alpha);
    }

    void scale(int x, int y, double factor) {
        for (double& part : pixels_[index(x, y)]) {
            part *= factor;
        }
    }

    [[nodiscard]] Image image() const {
        Image result;
        result.size = size_;
        result.rgba.reserve(pixels_.size() * 4);
        const auto byte = [](double value) {
            return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
        };
        for (const std::array<double, 4>& p : pixels_) {
            const double alpha = p[3];
            for (int part = 0; part < 3; ++part) {
                result.rgba.push_back(byte(alpha > 0.0 ? p[static_cast<std::size_t>(part)] / alpha : 0.0));
            }
            result.rgba.push_back(byte(alpha));
        }
        return result;
    }

private:
    [[nodiscard]] std::size_t index(int x, int y) const {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(size_) + static_cast<std::size_t>(x);
    }

    int size_;
    std::vector<std::array<double, 4>> pixels_;
};

/// Pixel `x` and `y` of a square `size` pixels wide as a point in pixels: its centre.
Point centre_of(int x, int y) {
    return {x + 0.5, y + 0.5};
}

/// Distance from `p` to the edge of a square with rounded corners, negative inside.
double to_rounded_square(Point p, Point centre, double half_width, double radius) {
    const double qx = std::abs(p.x - centre.x) - (half_width - radius);
    const double qy = std::abs(p.y - centre.y) - (half_width - radius);
    const double ox = std::max(qx, 0.0);
    const double oy = std::max(qy, 0.0);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0) - radius;
}

void check_size(int size) {
    if (size < smallest || size > largest) {
        throw std::invalid_argument(
            std::format("the icon is drawn from {} to {} pixels square, not {}", smallest, largest, size));
    }
}

} // namespace

Image draw(int size, Fit fit) {
    check_size(size);
    const Drawing drawing = make_drawing(detail_for(size));
    const double margin = margin_of(fit) * size;
    const double width = size - 2.0 * margin; // of the rounded square [pixels]
    const auto to_pixels = [&](Point p) { return Point{margin + p.x * width, margin + p.y * width}; };
    const auto to_square = [&](Point p) { return Point{(p.x - margin) / width, (p.y - margin) / width}; };
    Canvas canvas(size);

    // The background.
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const double t = distance(to_square(centre_of(x, y)), background_centre) / background_radius;
            canvas.paint(x, y, mix(from_hex(background_inner), from_hex(background_outer), t), 1.0);
        }
    }

    // The lines, one after another: where two cross, both are painted, as in the SVG.
    const double line_width = std::max(drawing.line_width * width, 1.0);
    const double reach = line_width / 2.0 + 1.0;
    std::vector<double> nearest(static_cast<std::size_t>(size) * static_cast<std::size_t>(size));
    for (const std::vector<Point>& line : drawing.lines) {
        std::ranges::fill(nearest, std::numeric_limits<double>::infinity());
        int x0 = size;
        int y0 = size;
        int x1 = -1;
        int y1 = -1;
        for (std::size_t i = 1; i < line.size(); ++i) {
            const Point a = to_pixels(line[i - 1]);
            const Point b = to_pixels(line[i]);
            const int left = std::max(static_cast<int>(std::floor(std::min(a.x, b.x) - reach)), 0);
            const int right = std::min(static_cast<int>(std::ceil(std::max(a.x, b.x) + reach)), size - 1);
            const int top = std::max(static_cast<int>(std::floor(std::min(a.y, b.y) - reach)), 0);
            const int bottom = std::min(static_cast<int>(std::ceil(std::max(a.y, b.y) + reach)), size - 1);
            for (int y = top; y <= bottom; ++y) {
                for (int x = left; x <= right; ++x) {
                    double& d = nearest[static_cast<std::size_t>(y) * static_cast<std::size_t>(size) +
                                        static_cast<std::size_t>(x)];
                    d = std::min(d, distance_to_segment(centre_of(x, y), a, b));
                }
            }
            x0 = std::min(x0, left);
            y0 = std::min(y0, top);
            x1 = std::max(x1, right);
            y1 = std::max(y1, bottom);
        }
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const double d =
                    nearest[static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x)];
                const double coverage = line_coverage(d, line_width);
                if (coverage > 0.0) {
                    const double r = distance(to_square(centre_of(x, y)), {0.5, 0.5}) / fade_radius;
                    const double opacity =
                        fade(line_opacity, drawing.line_opacity_outside, (r - fade_start) / (1.0 - fade_start));
                    canvas.paint(x, y, from_hex(line_color), coverage * opacity);
                }
            }
        }
    }

    // The body, and the glow around it.
    const Point body = to_pixels(drawing.body);
    const double radius = drawing.body_radius * width;
    const double glow_radius = glow_size * radius;
    // The light falls on the body from the upper left (SVG: a radial gradient centred at 38 %
    // and 32 % of its bounding box, 68 % of it in radius).
    const Point light{body.x - 0.24 * radius, body.y - 0.36 * radius};
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const Point p = centre_of(x, y);
            const double d = distance(p, body);
            if (drawing.glow && d < glow_radius) {
                canvas.paint(x, y, from_hex(body_dark), glow_opacity * (1.0 - d / glow_radius));
            }
            const double coverage = fill_coverage(d - radius);
            if (coverage > 0.0) {
                const double t = distance(p, light) / (1.36 * radius);
                canvas.paint(x, y, mix(from_hex(body_light), from_hex(body_dark), t), coverage);
            }
        }
    }

    // All of it inside the rounded square, and the faint rim along the square's edge.
    const Point middle{size / 2.0, size / 2.0};
    const double rim = rim_width * width;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const double edge = to_rounded_square(centre_of(x, y), middle, width / 2.0, corner_radius * width);
            canvas.scale(x, y, fill_coverage(edge));
            canvas.paint(x, y, {1.0, 1.0, 1.0}, rim_opacity * line_coverage(std::abs(edge + rim / 2.0), rim));
        }
    }
    return canvas.image();
}

std::string svg(Fit fit) {
    const Drawing drawing = make_drawing(full_detail);
    constexpr double canvas = 1024.0;
    const double margin = margin_of(fit) * canvas;
    const double width = canvas - 2.0 * margin;
    const auto number = [](double value) { return std::format("{:.1f}", value); };
    const auto percent = [](double value) { return std::format("{:g}%", value * 100.0); };
    const auto color = [](std::uint32_t rgb) { return std::format("#{:06x}", rgb); };
    const double body_x = margin + drawing.body.x * width;
    const double body_y = margin + drawing.body.y * width;
    const double radius = drawing.body_radius * width;
    const double rim = rim_width * width;

    std::string out;
    out += std::format(
        R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">)svg"
        "\n");
    out += "<!-- Spacetime Fabric's icon. Written by the program that draws it (src/icon): change it there. -->\n";
    out += "<defs>\n";
    out += std::format(R"svg(  <radialGradient id="background" cx="{}" cy="{}" r="{}">)svg"
                       R"svg(<stop offset="0" stop-color="{}"/><stop offset="1" stop-color="{}"/></radialGradient>)svg"
                       "\n",
                       percent(background_centre.x), percent(background_centre.y), percent(background_radius),
                       color(background_inner), color(background_outer));
    out += std::format(R"svg(  <radialGradient id="lines" gradientUnits="userSpaceOnUse" cx="512" cy="512" r="{}">)svg"
                       R"svg(<stop offset="{}" stop-color="{}" stop-opacity="{}"/>)svg"
                       R"svg(<stop offset="1" stop-color="{}" stop-opacity="{}"/></radialGradient>)svg"
                       "\n",
                       number(fade_radius * width), fade_start, color(line_color), line_opacity, color(line_color),
                       drawing.line_opacity_outside);
    out += std::format(R"svg(  <radialGradient id="glow">)svg"
                       R"svg(<stop offset="0" stop-color="{0}" stop-opacity="{1}"/>)svg"
                       R"svg(<stop offset="1" stop-color="{0}" stop-opacity="0"/></radialGradient>)svg"
                       "\n",
                       color(body_dark), glow_opacity);
    out += std::format(R"svg(  <radialGradient id="body" cx="38%" cy="32%" r="68%">)svg"
                       R"svg(<stop offset="0" stop-color="{}"/><stop offset="1" stop-color="{}"/></radialGradient>)svg"
                       "\n",
                       color(body_light), color(body_dark));
    out += std::format(
        R"svg(  <clipPath id="square"><rect x="{0}" y="{0}" width="{1}" height="{1}" rx="{2}"/></clipPath>)svg"
        "\n",
        number(margin), number(width), number(corner_radius * width));
    out += "</defs>\n";
    out += "<g clip-path=\"url(#square)\">\n";
    out += std::format(R"svg(<rect x="{0}" y="{0}" width="{1}" height="{1}" fill="url(#background)"/>)svg"
                       "\n",
                       number(margin), number(width));
    out += std::format(R"svg(<g fill="none" stroke="url(#lines)" stroke-width="{}" stroke-linecap="round" )svg"
                       R"svg(stroke-linejoin="round">)svg"
                       "\n",
                       number(drawing.line_width * width));
    for (const std::vector<Point>& line : drawing.lines) {
        out += "<path d=\"";
        for (std::size_t i = 0; i < line.size(); ++i) {
            out += std::format("{}{},{}", i == 0 ? "M" : " L", number(margin + line[i].x * width),
                               number(margin + line[i].y * width));
        }
        out += "\"/>\n";
    }
    out += "</g>\n";
    out += std::format(R"svg(<circle cx="{}" cy="{}" r="{}" fill="url(#glow)"/>)svg"
                       "\n",
                       number(body_x), number(body_y), number(glow_size * radius));
    out += std::format(R"svg(<circle cx="{}" cy="{}" r="{}" fill="url(#body)"/>)svg"
                       "\n",
                       number(body_x), number(body_y), number(radius));
    out += "</g>\n";
    out += std::format(R"svg(<rect x="{0}" y="{0}" width="{1}" height="{1}" rx="{2}" fill="none" stroke="#ffffff" )svg"
                       R"svg(stroke-opacity="{3}" stroke-width="{4}"/>)svg"
                       "\n",
                       number(margin + rim / 2.0), number(width - rim), number(corner_radius * width - rim / 2.0),
                       rim_opacity, number(rim));
    out += "</svg>\n";
    return out;
}

std::vector<std::uint8_t> png(const Image& image) {
    std::vector<std::uint8_t> bytes;
    const auto append = [](void* context, void* data, int count) {
        auto* out = static_cast<std::vector<std::uint8_t>*>(context);
        const auto* first = static_cast<const std::uint8_t*>(data);
        out->insert(out->end(), first, first + count);
    };
    if (stbi_write_png_to_func(append, &bytes, image.size, image.size, 4, image.rgba.data(), image.size * 4) == 0) {
        throw std::runtime_error("the icon could not be written as PNG");
    }
    return bytes;
}

std::vector<std::uint8_t> ico(std::span<const Image> images) {
    // The format (Windows' ICONDIR): a header, then an entry for each picture, then the
    // pictures, each a whole PNG file. Numbers are little-endian.
    std::vector<std::uint8_t> out;
    const auto put16 = [&](std::size_t value) {
        out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
        out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    };
    const auto put32 = [&](std::size_t value) {
        put16(value & 0xFFFFU);
        put16((value >> 16U) & 0xFFFFU);
    };
    std::vector<std::vector<std::uint8_t>> files;
    for (const Image& image : images) {
        if (image.size < 1 || image.size > 256) {
            throw std::invalid_argument(
                std::format("an .ico holds pictures up to 256 pixels square, not {}", image.size));
        }
        files.push_back(png(image));
    }
    put16(0);             // reserved
    put16(1);             // an icon (2 would be a cursor)
    put16(images.size()); // how many pictures
    std::size_t offset = 6 + 16 * images.size();
    for (std::size_t i = 0; i < images.size(); ++i) {
        const auto side = static_cast<std::size_t>(images[i].size);
        out.push_back(static_cast<std::uint8_t>(side == 256 ? 0 : side)); // width; 0 means 256
        out.push_back(static_cast<std::uint8_t>(side == 256 ? 0 : side)); // height
        out.push_back(0);                                                 // colours in a palette: none
        out.push_back(0);                                                 // reserved
        put16(1);                                                         // colour planes
        put16(32);                                                        // bits a pixel
        put32(files[i].size());
        put32(offset);
        offset += files[i].size();
    }
    for (const std::vector<std::uint8_t>& file : files) {
        out.insert(out.end(), file.begin(), file.end());
    }
    return out;
}

} // namespace stf::icon
