// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

module stf.spacetime;

import stf.core;
import stf.kernels;

namespace stf {

namespace {

// The field at a point with what moving a corner onto a surface needs besides: its gradient,
// and how large the numbers were that it is the sum and difference of, which says how
// closely it can be known.
struct Sample {
    double value = 0.0;
    Vec3 gradient = Vec3::Zero();
    double size = 0.0;
};

Sample sample(const SlowingField& field, const Vec3& point) {
    Sample result;
    const FieldSources& sources = field.sources;
    for (std::size_t a = 0; a < sources.size(); ++a) {
        const double strength = sources.gm[a] * field.inverse_c2;
        if (strength == 0.0) {
            continue; // a massless body produces no field, even at its own position
        }
        const Vec3 offset = point - Vec3(sources.position.x[a], sources.position.y[a], sources.position.z[a]);
        const double r2 = offset.squaredNorm();
        const double radius = sources.radius.empty() ? 0.0 : sources.radius[a];
        double part = 0.0;
        if (r2 < radius * radius) {
            const double radius3 = radius * radius * radius;
            part = strength * (3.0 * radius * radius - r2) / (2.0 * radius3);
            result.gradient -= strength / radius3 * offset;
        } else if (r2 > 0.0) {
            const double r = std::sqrt(r2);
            part = strength / r;
            result.gradient -= strength / (r2 * r) * offset;
        }
        result.value += part;
        result.size += std::abs(part);
    }
    const double trend = field.trend.at(point);
    result.value -= trend;
    result.gradient -= field.trend.gradient;
    result.size += std::abs(trend);
    return result;
}

// How far from a level a value may be and still be on it: a few of the last bits of the
// numbers it was worked out from.
double closeness(const Sample& at) {
    return 32.0 * std::numeric_limits<double>::epsilon() * at.size;
}

// The nodes and cells of a grid.
//
// Spheres are numbered from 0 (the innermost) to `layers`; on each, parallels from 0 (the
// pole the axis points to) to `parallels` (the other pole) and meridians from 0 round to
// `meridians`, which is 0 again. Each pole is one node whatever the meridian, and so is the
// centre, which stands in for a sphere numbered -1.
//
// Cell (a, j, k) lies between spheres a and a + 1, parallels j and j + 1, meridians k and
// k + 1. With cells to the centre, a starts at -1: those cells are cones with their tip at
// the centre.
struct Lattice {
    explicit Lattice(const ShellGrid& grid)
        : layers(static_cast<std::int32_t>(grid.layers)), parallels(grid.parallels), meridians(grid.meridians),
          first_layer(grid.to_center ? -1 : 0),
          per_sphere(std::size_t{2} + std::size_t{grid.parallels - 1} * grid.meridians),
          centre(static_cast<std::size_t>(layers + 1) * per_sphere) {}

    std::int32_t layers;
    std::uint32_t parallels;
    std::uint32_t meridians;
    std::int32_t first_layer;
    std::size_t per_sphere;
    std::size_t centre; // the centre's node, if there is one: after all the others

    [[nodiscard]] std::size_t node_count() const { return centre + (first_layer < 0 ? 1 : 0); }
    [[nodiscard]] std::size_t cell_count() const {
        return static_cast<std::size_t>(layers - first_layer) * parallels * meridians;
    }

    [[nodiscard]] std::size_t node(std::int32_t sphere, std::uint32_t parallel, std::uint32_t meridian) const {
        if (sphere < 0) {
            return centre;
        }
        const std::size_t base = static_cast<std::size_t>(sphere) * per_sphere;
        if (parallel == 0) {
            return base;
        }
        if (parallel == parallels) {
            return base + 1;
        }
        return base + 2 + std::size_t{parallel - 1} * meridians + meridian % meridians;
    }

    [[nodiscard]] std::size_t cell(std::int32_t layer, std::uint32_t parallel, std::uint32_t meridian) const {
        return (static_cast<std::size_t>(layer - first_layer) * parallels + parallel) * meridians +
               meridian % meridians;
    }

    // The corners of a cell: four on its inner sphere, round the cell, then the four
    // outside them.
    [[nodiscard]] std::array<std::size_t, 8> corners(std::int32_t layer, std::uint32_t parallel,
                                                     std::uint32_t meridian) const {
        return {node(layer, parallel, meridian),
                node(layer, parallel + 1, meridian),
                node(layer, parallel + 1, meridian + 1),
                node(layer, parallel, meridian + 1),
                node(layer + 1, parallel, meridian),
                node(layer + 1, parallel + 1, meridian),
                node(layer + 1, parallel + 1, meridian + 1),
                node(layer + 1, parallel, meridian + 1)};
    }
};

// The twelve edges of a cell, as pairs of its corners.
constexpr std::array<std::array<std::uint8_t, 2>, 12> cell_edges = {{
    {0, 1},
    {1, 2},
    {2, 3},
    {3, 0},
    {4, 5},
    {5, 6},
    {6, 7},
    {7, 4},
    {0, 4},
    {1, 5},
    {2, 6},
    {3, 7},
}};

bool usable(const ShellGrid& grid) {
    return grid.layers >= 1 && grid.parallels >= 2 && grid.meridians >= 3 && grid.inner_radius > 0.0 &&
           grid.outer_radius > grid.inner_radius && std::isfinite(grid.outer_radius) && grid.axis.norm() > 0.0;
}

// What is found of one surface.
struct Found {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<std::uint32_t> triangles;
};

constexpr std::uint32_t none = std::numeric_limits<std::uint32_t>::max();

// Where the corner of a cell may be, as seen from the centre of the grid: in the direction
// of the cell, no further from its middle than the furthest of its nodes is.
struct Home {
    Vec3 direction = Vec3::UnitZ(); // towards the middle of the cell
    double least_cosine = -1.0;     // of the angle to that direction
};

// A place inside a surface and one outside it: the surface crosses the stretch between them.
struct Sides {
    Vec3 inside = Vec3::Zero();
    Vec3 outside = Vec3::Zero();
};

// See round_levels: amounts closer together than by this factor are divided evenly.
constexpr double even_below = 3.0;

} // namespace

double SlowingField::at(const Vec3& point) const {
    return sample(*this, point).value;
}

Vec3 SlowingField::gradient(const Vec3& point) const {
    return sample(*this, point).gradient;
}

double ShellGrid::radius(std::uint32_t sphere) const {
    if (sphere == 0 || layers == 0) {
        return inner_radius;
    }
    if (sphere >= layers) {
        return outer_radius;
    }
    return inner_radius * std::pow(outer_radius / inner_radius, static_cast<double>(sphere) / layers);
}

LevelSurfaces level_surfaces(const SlowingField& field, const ShellGrid& grid, std::span<const double> levels,
                             const kernels::KernelSet* kernels) {
    LevelSurfaces result;
    result.surfaces.resize(levels.size());
    for (std::size_t i = 0; i < levels.size(); ++i) {
        result.surfaces[i].level = levels[i];
    }
    if (levels.empty() || !usable(grid)) {
        return result;
    }

    // The levels in rising order: a cell or an edge whose values run from `low` to `high` is
    // crossed by those from the first above `low` up to the last not above `high`. (A place
    // is inside a surface if the value there is the surface's or more.)
    std::vector<std::size_t> order(levels.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return levels[a] < levels[b]; });
    std::vector<double> rising(levels.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        rising[i] = levels[order[i]];
    }
    const auto crossed_by = [&](double low, double high) {
        const auto first = std::ranges::upper_bound(rising, low);
        const auto last = std::ranges::upper_bound(rising, high);
        return std::pair{static_cast<std::size_t>(first - rising.begin()),
                         static_cast<std::size_t>(last - rising.begin())};
    };

    // The nodes, and the field at each.
    const Lattice lattice(grid);
    const Vec3 axis = grid.axis.normalized();
    const Vec3 across = axis.unitOrthogonal();
    const Vec3 third = axis.cross(across);

    Vec3Array nodes(lattice.node_count());
    for (std::int32_t sphere = 0; sphere <= lattice.layers; ++sphere) {
        const double radius = grid.radius(static_cast<std::uint32_t>(sphere));
        nodes.set(lattice.node(sphere, 0, 0), grid.center + radius * axis);
        nodes.set(lattice.node(sphere, lattice.parallels, 0), grid.center - radius * axis);
        for (std::uint32_t parallel = 1; parallel < lattice.parallels; ++parallel) {
            const double polar = std::numbers::pi * parallel / lattice.parallels;
            for (std::uint32_t meridian = 0; meridian < lattice.meridians; ++meridian) {
                const double azimuth = 2.0 * std::numbers::pi * meridian / lattice.meridians;
                const Vec3 direction =
                    std::sin(polar) * (std::cos(azimuth) * across + std::sin(azimuth) * third) + std::cos(polar) * axis;
                nodes.set(lattice.node(sphere, parallel, meridian), grid.center + radius * direction);
            }
        }
    }
    if (lattice.first_layer < 0) {
        nodes.set(lattice.centre, grid.center);
    }

    std::vector<double> values(nodes.size());
    evaluate_potential(field.sources, nodes.view(), values, kernels);
    for (std::size_t i = 0; i < values.size(); ++i) {
        values[i] = values[i] * field.inverse_c2 - field.trend.at(nodes[i]);
    }

    // A corner in every cell a surface passes through, on the surface.
    std::vector<Found> found(levels.size()); // in rising order of the levels
    std::vector<std::uint32_t> corner_of(lattice.cell_count() * levels.size(), none);

    const auto at_home = [&](const Vec3& point, const Home& home) {
        const Vec3 from_centre = point - grid.center;
        return from_centre.dot(home.direction) >= home.least_cosine * from_centre.norm();
    };

    // Moves a point near a surface onto it and adds it to the surface's corners: along the
    // gradient (Newton's method), no further at a time than `reach`, and to nowhere but
    // `home`. For where that fails: `either_side` are two nodes, inside the surface and
    // outside it, and `cell` the nodes of the cell whose corner this is, if it is one's.
    const auto settle = [&](Vec3 point, double level, double reach, const Home& home, const Sides& either_side,
                            const std::array<std::size_t, 8>* cell, Found& surface) {
        bool arrived = false;
        Sample here;
        for (int step = 0; step < 16 && !arrived; ++step) {
            here = sample(field, point);
            const double error = here.value - level;
            if (std::abs(error) <= closeness(here)) {
                arrived = true;
                break;
            }
            const double slope2 = here.gradient.squaredNorm();
            if (!(slope2 > 0.0)) {
                break;
            }
            Vec3 move = -error / slope2 * here.gradient;
            const double length = move.norm();
            if (length > reach) {
                move *= reach / length;
            }
            point += move;
        }
        // A corner belongs to its cell. Where the field changes across a cell nothing like
        // evenly (the cells at the centre of a grid around a body reach from its middle
        // outwards, and a shell can be far smaller than they are) the steps lead through the
        // body, and may come to the surface on its far side: that is not this cell's corner.
        if (arrived && !at_home(point, home)) {
            arrived = false;
        }
        if (!arrived) {
            // Following the slope fails there, and where the slope all but vanishes (between
            // two bodies, where their pulls balance). The surface does cross any stretch
            // from a place inside it to one outside: halve the part of it that it must be
            // in. From the middle of the cell's nodes that are inside to the middle of those
            // outside, if those are: through the midst of the cell, so that the corners of
            // neighbouring cells stay apart. Else between two nodes, which is certain.
            Vec3 in = either_side.inside;
            Vec3 out = either_side.outside;
            if (cell != nullptr) {
                Sides middles;
                int inner = 0;
                for (const std::size_t node : *cell) {
                    const bool is_inside = values[node] >= level;
                    (is_inside ? middles.inside : middles.outside) += nodes[node];
                    inner += is_inside ? 1 : 0;
                }
                middles.inside /= inner;
                middles.outside /= 8 - inner;
                const bool sides_as_hoped =
                    sample(field, middles.inside).value >= level && sample(field, middles.outside).value < level;
                if (sides_as_hoped) {
                    in = middles.inside;
                    out = middles.outside;
                }
            }
            // The place is `along` the stretch, from 0 at the inside end to 1 at the other,
            // and known to be between `low` and `high`. From the middle of those, by the
            // slope along the stretch (Newton's method again, in one dimension, where it
            // cannot go astray) as long as that stays between the two and gets nearer by at
            // least half each time; by halving otherwise.
            const Vec3 stretch = out - in;
            double low = 0.0;
            double high = 1.0;
            double along = 0.5;
            double last_step = 1.0;
            for (int attempt = 0; attempt < 200; ++attempt) {
                point = in + along * stretch;
                here = sample(field, point);
                const double error = here.value - level;
                if (std::abs(error) <= closeness(here) || along == low || along == high) {
                    break;
                }
                (error >= 0.0 ? low : high) = along;
                const double by_slope = along - error / here.gradient.dot(stretch);
                const bool trusted = by_slope > low && by_slope < high && std::abs(by_slope - along) <= 0.5 * last_step;
                const double next = trusted ? by_slope : 0.5 * (low + high);
                last_step = std::abs(next - along);
                along = next;
            }
        }

        const double slope = here.gradient.norm();
        surface.positions.push_back(point);
        surface.normals.push_back(slope > 0.0 ? Vec3(-here.gradient / slope) : axis);
        return static_cast<std::uint32_t>(surface.positions.size() - 1);
    };

    // Where a surface crosses the edge between two nodes, taking the field to change evenly
    // along it.
    const auto crossing = [&](std::size_t a, std::size_t b, double level) {
        const double share = (level - values[a]) / (values[b] - values[a]);
        return Vec3(nodes[a] + std::clamp(share, 0.0, 1.0) * (nodes[b] - nodes[a]));
    };

    // Where the cells between two parallels and two meridians are as seen from the grid's
    // centre, at whatever distance: in which direction, and how wide (to the furthest of
    // their nodes).
    std::vector<Home> homes(std::size_t{lattice.parallels} * lattice.meridians);
    for (std::uint32_t parallel = 0; parallel < lattice.parallels; ++parallel) {
        for (std::uint32_t meridian = 0; meridian < lattice.meridians; ++meridian) {
            const std::array<std::size_t, 8> corners = lattice.corners(0, parallel, meridian);
            Vec3 towards = Vec3::Zero();
            for (std::size_t i = 0; i < 4; ++i) {
                towards += nodes[corners[i]] - grid.center;
            }
            Home& home = homes[std::size_t{parallel} * lattice.meridians + meridian];
            home.direction = towards.normalized();
            home.least_cosine = 1.0;
            for (std::size_t i = 0; i < 4; ++i) {
                home.least_cosine =
                    std::min(home.least_cosine, (nodes[corners[i]] - grid.center).normalized().dot(home.direction));
            }
        }
    }

    const auto place = [&](const std::array<std::size_t, 8>& corners, const Home& home, double level, Found& surface) {
        // The middle of where the surface crosses the edges of the cell: in the cell and
        // near the surface.
        Vec3 start = Vec3::Zero();
        int crossings = 0;
        std::size_t inside = corners[0];
        std::size_t outside = corners[0];
        double reach = 0.0;
        for (const auto& edge : cell_edges) {
            const std::size_t a = corners[edge[0]];
            const std::size_t b = corners[edge[1]];
            if (a == b) {
                continue;
            }
            reach = std::max(reach, (nodes[a] - nodes[b]).norm());
            if ((values[a] >= level) == (values[b] >= level)) {
                continue;
            }
            start += crossing(a, b, level);
            ++crossings;
            inside = values[a] >= level ? a : b;
            outside = values[a] >= level ? b : a;
        }
        return settle(start / crossings, level, reach, home, {.inside = nodes[inside], .outside = nodes[outside]},
                      &corners, surface);
    };

    for (std::int32_t layer = lattice.first_layer; layer < lattice.layers; ++layer) {
        for (std::uint32_t parallel = 0; parallel < lattice.parallels; ++parallel) {
            for (std::uint32_t meridian = 0; meridian < lattice.meridians; ++meridian) {
                const std::array<std::size_t, 8> corners = lattice.corners(layer, parallel, meridian);
                double low = values[corners[0]];
                double high = low;
                for (const std::size_t corner : corners) {
                    low = std::min(low, values[corner]);
                    high = std::max(high, values[corner]);
                }
                const auto [first, last] = crossed_by(low, high);
                for (std::size_t level = first; level < last; ++level) {
                    corner_of[lattice.cell(layer, parallel, meridian) * levels.size() + level] =
                        place(corners, homes[std::size_t{parallel} * lattice.meridians + meridian], rising[level],
                              found[level]);
                }
            }
        }
    }

    // Where the corner on an edge along the axis may be: no further from the axis than a
    // cell is wide, on the edge's side of the centre.
    const auto along_axis = [&](std::size_t from, std::size_t to) {
        return Home{.direction = (nodes[from] + nodes[to] - 2.0 * grid.center).normalized(),
                    .least_cosine = std::cos(std::numbers::pi / lattice.parallels)};
    };

    // The corners of the cells around every edge of the grid that a surface crosses, joined:
    // four of them, or as many as there are meridians around an edge on the axis.
    std::vector<std::size_t> around;
    std::vector<std::uint32_t> ring;
    const auto join = [&](std::size_t from, std::size_t to) {
        if (values[from] == values[to]) {
            return;
        }
        const auto [first, last] = crossed_by(std::min(values[from], values[to]), std::max(values[from], values[to]));
        for (std::size_t level = first; level < last; ++level) {
            Found& surface = found[level];
            ring.clear();
            for (const std::size_t cell : around) {
                ring.push_back(corner_of[cell * levels.size() + level]);
            }
            // Which way round: so that the triangles face the way their corners' normals do.
            Vec3 centre = Vec3::Zero();
            Vec3 outwards = Vec3::Zero();
            for (const std::uint32_t corner : ring) {
                centre += surface.positions[corner];
                outwards += surface.normals[corner];
            }
            centre /= static_cast<double>(ring.size());
            Vec3 facing = Vec3::Zero();
            for (std::size_t i = 0; i < ring.size(); ++i) {
                facing += (surface.positions[ring[i]] - centre)
                              .cross(surface.positions[ring[(i + 1) % ring.size()]] - centre);
            }
            if (facing.dot(outwards) < 0.0) {
                std::ranges::reverse(ring);
            }
            if (ring.size() > 4) {
                // Around the axis: a corner where the surface crosses the axis itself, and a
                // triangle from it to each side of the ring. (Triangles from one corner of
                // the ring to all the others would be slivers, and some of them would face
                // the wrong way wherever the ring is not convex.)
                const bool from_inside = values[from] >= rising[level];
                const Sides ends = {.inside = nodes[from_inside ? from : to],
                                    .outside = nodes[from_inside ? to : from]};
                const std::uint32_t middle =
                    settle(crossing(from, to, rising[level]), rising[level], (nodes[from] - nodes[to]).norm(),
                           along_axis(from, to), ends, nullptr, surface);
                for (std::size_t i = 0; i < ring.size(); ++i) {
                    surface.triangles.insert(surface.triangles.end(), {middle, ring[i], ring[(i + 1) % ring.size()]});
                }
                continue;
            }
            if (ring.size() == 4) {
                // Along one of the two diagonals: the one that leaves both triangles facing
                // outwards (four corners need not lie in a plane, nor be convex), and the
                // shorter where both do.
                const auto least_facing = [&](std::size_t first) {
                    double least = 1.0;
                    for (const std::size_t second : {first + 1, first + 2}) {
                        const Vec3& a = surface.positions[ring[first]];
                        const Vec3& b = surface.positions[ring[second % 4]];
                        const Vec3& c = surface.positions[ring[(second + 1) % 4]];
                        const Vec3 normal = (b - a).cross(c - a);
                        const double size = normal.norm() * outwards.norm();
                        least = std::min(least, size > 0.0 ? normal.dot(outwards) / size : 0.0);
                    }
                    return least;
                };
                const double one = least_facing(0);
                const double other = least_facing(1);
                const double one_length = (surface.positions[ring[0]] - surface.positions[ring[2]]).squaredNorm();
                const double other_length = (surface.positions[ring[1]] - surface.positions[ring[3]]).squaredNorm();
                constexpr double well = 0.5; // facing outwards to within 60 degrees: either will do
                const bool take_other = (one >= well && other >= well) ? other_length < one_length : other > one;
                if (take_other) {
                    std::ranges::rotate(ring, ring.begin() + 1);
                }
            }
            for (std::size_t i = 1; i + 1 < ring.size(); ++i) {
                surface.triangles.insert(surface.triangles.end(), {ring[0], ring[i], ring[i + 1]});
            }
        }
    };

    const std::uint32_t last_meridian = lattice.meridians - 1;
    for (std::int32_t layer = lattice.first_layer; layer < lattice.layers; ++layer) {
        // Edges from one sphere to the next: on the axis first, then the others.
        for (const std::uint32_t pole : {std::uint32_t{0}, lattice.parallels}) {
            around.clear();
            for (std::uint32_t meridian = 0; meridian < lattice.meridians; ++meridian) {
                around.push_back(lattice.cell(layer, pole == 0 ? 0 : lattice.parallels - 1, meridian));
            }
            join(lattice.node(layer, pole, 0), lattice.node(layer + 1, pole, 0));
        }
        for (std::uint32_t parallel = 1; parallel < lattice.parallels; ++parallel) {
            for (std::uint32_t meridian = 0; meridian < lattice.meridians; ++meridian) {
                const std::uint32_t before = meridian == 0 ? last_meridian : meridian - 1;
                around = {lattice.cell(layer, parallel - 1, before), lattice.cell(layer, parallel, before),
                          lattice.cell(layer, parallel, meridian), lattice.cell(layer, parallel - 1, meridian)};
                join(lattice.node(layer, parallel, meridian), lattice.node(layer + 1, parallel, meridian));
            }
        }
    }
    // Edges on a sphere that has cells inside it and outside.
    for (std::int32_t sphere = lattice.first_layer + 1; sphere < lattice.layers; ++sphere) {
        for (std::uint32_t meridian = 0; meridian < lattice.meridians; ++meridian) {
            const std::uint32_t before = meridian == 0 ? last_meridian : meridian - 1;
            for (std::uint32_t parallel = 0; parallel < lattice.parallels; ++parallel) {
                // Along a meridian.
                around = {lattice.cell(sphere - 1, parallel, before), lattice.cell(sphere, parallel, before),
                          lattice.cell(sphere, parallel, meridian), lattice.cell(sphere - 1, parallel, meridian)};
                join(lattice.node(sphere, parallel, meridian), lattice.node(sphere, parallel + 1, meridian));
            }
            for (std::uint32_t parallel = 1; parallel < lattice.parallels; ++parallel) {
                // Along a parallel.
                around = {lattice.cell(sphere - 1, parallel - 1, meridian),
                          lattice.cell(sphere, parallel - 1, meridian), lattice.cell(sphere, parallel, meridian),
                          lattice.cell(sphere - 1, parallel, meridian)};
                join(lattice.node(sphere, parallel, meridian), lattice.node(sphere, parallel, meridian + 1));
            }
        }
    }

    // One after another, in the order asked.
    std::size_t corner_count = 0;
    std::size_t index_count = 0;
    for (const Found& surface : found) {
        corner_count += surface.positions.size();
        index_count += surface.triangles.size();
    }
    result.positions.reserve(corner_count);
    result.normals.reserve(corner_count);
    result.triangles.reserve(index_count);
    std::vector<std::size_t> place_of(levels.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        place_of[order[i]] = i;
    }
    for (std::size_t asked = 0; asked < levels.size(); ++asked) {
        const Found& surface = found[place_of[asked]];
        LevelSurfaces::Surface& entry = result.surfaces[asked];
        entry.first_vertex = static_cast<std::uint32_t>(result.positions.size());
        entry.vertex_count = static_cast<std::uint32_t>(surface.positions.size());
        entry.first_index = static_cast<std::uint32_t>(result.triangles.size());
        entry.index_count = static_cast<std::uint32_t>(surface.triangles.size());
        result.positions.insert(result.positions.end(), surface.positions.begin(), surface.positions.end());
        result.normals.insert(result.normals.end(), surface.normals.begin(), surface.normals.end());
        for (const std::uint32_t index : surface.triangles) {
            result.triangles.push_back(entry.first_vertex + index);
        }
    }
    return result;
}

std::vector<double> round_levels(double lowest, double highest, std::size_t most) {
    std::vector<double> levels;
    if (!(lowest > 0.0) || !(highest > lowest) || !std::isfinite(highest) || most == 0) {
        return levels;
    }
    // Six to the decade, then 1, 2 and 5, then 1 and 3, then one to every `stride` decades.
    struct Spacing {
        std::array<double, 6> leading;
        std::size_t count;
        int stride;
    };
    const int from = static_cast<int>(std::floor(std::log10(lowest))) - 1;
    const int to = static_cast<int>(std::ceil(std::log10(highest))) + 1;
    const auto fill = [&](const Spacing& spacing) {
        levels.clear();
        for (int decade = from; decade <= to; ++decade) {
            // Decades that are whole multiples of the stride, so that the values stay the
            // same ones while the range moves.
            if (decade % spacing.stride != 0) {
                continue;
            }
            for (std::size_t i = 0; i < spacing.count; ++i) {
                // A power of ten is exact up to 1e22: multiplied or divided by it, the value
                // is the nearest there is to the round number.
                const double power = std::pow(10.0, std::abs(decade));
                const double value = decade >= 0 ? spacing.leading[i] * power : spacing.leading[i] / power;
                if (value > lowest && value < highest) {
                    levels.push_back(value);
                }
            }
        }
    };
    // The closest together of these that are no more than asked for.
    fill({.leading = {1.0, 1.5, 2.0, 3.0, 5.0, 7.0}, .count = 6, .stride = 1});
    if (levels.size() > most) {
        fill({.leading = {1.0, 2.0, 5.0, 0.0, 0.0, 0.0}, .count = 3, .stride = 1});
    }
    if (levels.size() > most) {
        fill({.leading = {1.0, 3.0, 0.0, 0.0, 0.0, 0.0}, .count = 2, .stride = 1});
    }
    for (int stride = 1; levels.size() > most && stride <= to - from + 1; ++stride) {
        fill({.leading = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0}, .count = 1, .stride = stride});
    }
    if (highest >= even_below * lowest) {
        return levels;
    }

    // Between amounts this close to each other those are few or none. Evenly spaced ones
    // instead, as the marks of a ruler are: every 1, 2 or 5 of a power of ten, the closest
    // together that are no more than asked for.
    std::vector<double> even;
    const int largest = static_cast<int>(std::floor(std::log10(highest - lowest))) + 1;
    for (int power = largest; power >= largest - 20; --power) {
        bool too_many = false;
        for (const double leading : {5.0, 2.0, 1.0}) {
            // Whole multiples of the step: counted in whole numbers, and each worked out
            // from its number, so that it is the nearest there is to the round value.
            const double scale = std::pow(10.0, std::abs(power));
            const auto in_steps = [&](double value) { return (power >= 0 ? value / scale : value * scale) / leading; };
            const double first = std::floor(in_steps(lowest)) + 1.0;
            const double last = std::ceil(in_steps(highest)) - 1.0;
            std::vector<double> marks;
            for (double number = first; number <= last && marks.size() <= most; number += 1.0) {
                const double value = power >= 0 ? number * leading * scale : number * leading / scale;
                if (value > lowest && value < highest) {
                    marks.push_back(value);
                }
            }
            if (marks.size() > most) {
                // (If no larger step has a mark between the two, these are one too many: 12
                // and 14 where one is asked for and neither 10 nor 15 is in reach. The
                // first of them then.)
                if (even.empty()) {
                    marks.resize(most);
                    even = std::move(marks);
                }
                too_many = true;
                break;
            }
            if (!marks.empty()) {
                even = std::move(marks);
            }
        }
        if (too_many) {
            break;
        }
    }
    return even.size() > levels.size() ? even : levels;
}

} // namespace stf
