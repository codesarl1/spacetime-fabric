// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

module;

#include <Eigen/Core>

#include <cstddef>
#include <vector>

export module stf.view:section;

import stf.core;
import stf.dynamics;
import stf.spacetime;
import :fabric;
import :settings;

// A cut through the sheet: its depth along a straight line in its plane, to be looked at in
// profile. In the picture the wells are seen from above and at an angle; in profile each can
// be measured, and the sheet can be compared with what it would be without one of the bodies.

export namespace stf::view {

/// A body along a cut.
struct SectionMark {
    std::size_t body = 0;
    double along = 0.0; ///< where the cut passes closest to its foot in the sheet's plane [m]
    double aside = 0.0; ///< how far from the cut that foot is [m]: nothing for the bodies it runs through
    double depth = 0.0; ///< depth of the sheet there, on the cut [m]
    double level = 0.0; ///< what the sheet graphs there: the clock slowing, less the sheet's trend
};

/// A cut through a sheet.
struct SheetSection {
    Vec3 start = Vec3::Zero();      ///< where distances along it are counted from: the foot of the first body [m]
    Vec3 direction = Vec3::UnitX(); ///< unit vector along it, in the sheet's plane
    /// Distances along the cut [m], increasing. Closely spaced where the sheet changes
    /// quickly, around the bodies: a well may be a ten-thousandth of the cut wide.
    std::vector<double> along;
    std::vector<double> level; ///< what the sheet graphs at each: the clock slowing, less the sheet's trend
    std::vector<double> depth; ///< the depth it is drawn at [m]
    /// The same for the sheet as it would be without one body, on the same scale; empty if
    /// that was not asked for. The difference is what the body does to the sheet.
    std::vector<double> depth_without;
    std::vector<SectionMark> marks; ///< the bodies on the cut or near it, in order along it
    int through_a = -1;             ///< the bodies it was laid through, or -1
    int through_b = -1;
    int without = -1; ///< the body left out of depth_without, or -1

    /// The point of the sheet's plane that is `distance` along the cut [m].
    [[nodiscard]] Vec3 point(double distance) const { return start + distance * direction; }
};

/// Cuts the sheet along the line through the feet of two bodies in its plane, from a third of
/// their distance before the first to a third beyond the second. With one body, or two that
/// are over the same place, the cut runs through the first along the sheet's first axis, half
/// the sheet's radius each way; with none, through the middle of the sheet. `shown` holds
/// the bodies' positions.
[[nodiscard]] SheetSection cut_sheet(const SheetPlan& sheet, const State& shown, const SectionSettings& settings);

/// What one body adds to what the sheet graphs at `point`: the clock slowing it causes there,
/// less its part of the sheet's trend. Positive lowers the sheet. The parts of all the bodies
/// add up to what the sheet graphs. `source` counts the masses of the sheet (see
/// SheetPlan::bodies).
[[nodiscard]] double sheet_share(const SheetPlan& sheet, std::size_t source, const Vec3& point);

/// What one body adds to the sheet at a place.
struct SectionShare {
    std::size_t body = 0;
    double share = 0.0; ///< its part of what the sheet graphs there: see sheet_share
};

/// The sheet at one place of a cut, taken apart.
struct SectionReading {
    double along = 0.0; ///< the place [m along the cut]
    double level = 0.0; ///< what the sheet graphs there
    double depth = 0.0; ///< the depth it is drawn at [m]
    /// Each body's part of the level, the largest in size first. They add up to the level.
    std::vector<SectionShare> shares;
};

/// Reads the sheet at a distance along a cut: at exactly that place, not between the cut's samples.
[[nodiscard]] SectionReading read_section(const SheetPlan& sheet, const SheetSection& section, double along);

/// A place on the scale of depth to put a number at.
struct LevelTick {
    double level = 0.0; ///< clock slowing, as the sheet graphs it
    double depth = 0.0; ///< where the sheet draws it [m]
};

/// Round values of the clock slowing to label the depths from 0 to `deepest` [m] with: the
/// level the sheet hangs from first (as it is, round or not), then `most` values spread
/// evenly over the depth, each the roundest number near its place. Round, that is, when
/// multiplied by `per`: the seconds in a day, if the labels are to say what a clock loses
/// in a day.
[[nodiscard]] std::vector<LevelTick> level_ticks(const SheetMapping& mapping, double deepest, std::size_t most = 5,
                                                 double per = 1.0);

/// The number with the fewest significant digits that is not less than `low` and not more
/// than `high`; of those, the one nearest the middle. Nothing, if the range holds it. If
/// `high` is less than `low`, `low`.
[[nodiscard]] double roundest_between(double low, double high);

} // namespace stf::view
