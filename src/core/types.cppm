// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Basic linear-algebra types. Eigen is the project's single math library.
//
// Eigen is a header library, so it lives in the global module fragment. Code that does
// arithmetic on these types must also include the Eigen header itself: importing this module
// makes the type names available, not Eigen's free-function operators.
module;

#include <Eigen/Core>

export module stf.core:types;

export namespace stf {

using Vec3 = Eigen::Vector3d;
using Vec4 = Eigen::Vector4d;
using Mat3 = Eigen::Matrix3d;
using Mat4 = Eigen::Matrix4d;

} // namespace stf
