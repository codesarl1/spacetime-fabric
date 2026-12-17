// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Structure-of-arrays storage for 3-vectors and symmetric 3x3 tensors.
//
// Per-body and per-sample quantities are stored as separate x, y and z arrays rather than as
// an array of 3-vectors. Loops over many bodies or field points then read contiguous memory
// per component, which is the layout SIMD kernels need.
module;

#include <Eigen/Core>

#include <cstddef>
#include <span>
#include <vector>

export module stf.core:soa;

import :types;

export namespace stf {

/// Read-only view of an array of 3-vectors.
struct ConstVec3ArrayView {
    std::span<const double> x, y, z;

    [[nodiscard]] std::size_t size() const noexcept { return x.size(); }
};

/// Writable view of an array of 3-vectors.
struct Vec3ArrayView {
    std::span<double> x, y, z;

    [[nodiscard]] std::size_t size() const noexcept { return x.size(); }
    // NOLINTNEXTLINE(google-explicit-constructor): a writable view is usable as a read-only one.
    operator ConstVec3ArrayView() const noexcept { return {x, y, z}; }
};

/// An array of 3-vectors that owns its storage.
struct Vec3Array {
    std::vector<double> x, y, z;

    Vec3Array() = default;
    explicit Vec3Array(std::size_t count) : x(count), y(count), z(count) {}

    [[nodiscard]] std::size_t size() const noexcept { return x.size(); }

    void resize(std::size_t count) {
        x.resize(count);
        y.resize(count);
        z.resize(count);
    }

    void fill(double value) {
        x.assign(x.size(), value);
        y.assign(y.size(), value);
        z.assign(z.size(), value);
    }

    [[nodiscard]] Vec3 operator[](std::size_t i) const { return {x[i], y[i], z[i]}; }

    void set(std::size_t i, const Vec3& value) {
        x[i] = value.x();
        y[i] = value.y();
        z[i] = value.z();
    }

    void push_back(const Vec3& value) {
        x.push_back(value.x());
        y.push_back(value.y());
        z.push_back(value.z());
    }

    [[nodiscard]] Vec3ArrayView view() noexcept { return {x, y, z}; }
    [[nodiscard]] ConstVec3ArrayView view() const noexcept { return {x, y, z}; }
};

/// Read-only view of an array of symmetric 3x3 tensors: six independent components each.
struct ConstSymTensorArrayView {
    std::span<const double> xx, xy, xz, yy, yz, zz;

    [[nodiscard]] std::size_t size() const noexcept { return xx.size(); }
};

/// Writable view of an array of symmetric 3x3 tensors.
struct SymTensorArrayView {
    std::span<double> xx, xy, xz, yy, yz, zz;

    [[nodiscard]] std::size_t size() const noexcept { return xx.size(); }
    // NOLINTNEXTLINE(google-explicit-constructor): a writable view is usable as a read-only one.
    operator ConstSymTensorArrayView() const noexcept { return {xx, xy, xz, yy, yz, zz}; }
};

/// An array of symmetric 3x3 tensors that owns its storage.
struct SymTensorArray {
    std::vector<double> xx, xy, xz, yy, yz, zz;

    SymTensorArray() = default;
    explicit SymTensorArray(std::size_t count) : xx(count), xy(count), xz(count), yy(count), yz(count), zz(count) {}

    [[nodiscard]] std::size_t size() const noexcept { return xx.size(); }

    void resize(std::size_t count) {
        for (std::vector<double>* component : {&xx, &xy, &xz, &yy, &yz, &zz}) {
            component->resize(count);
        }
    }

    [[nodiscard]] Mat3 operator[](std::size_t i) const {
        Mat3 tensor;
        tensor << xx[i], xy[i], xz[i], xy[i], yy[i], yz[i], xz[i], yz[i], zz[i];
        return tensor;
    }

    [[nodiscard]] SymTensorArrayView view() noexcept { return {xx, xy, xz, yy, yz, zz}; }
    [[nodiscard]] ConstSymTensorArrayView view() const noexcept { return {xx, xy, xz, yy, yz, zz}; }
};

} // namespace stf
