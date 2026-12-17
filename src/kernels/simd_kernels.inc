// Copyright (c) 2026 Jaydeep Saravaiya
// SPDX-License-Identifier: MPL-2.0
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// The kernels written once for any SIMD library. This file is not a header: it is included
// inside a namespace that has defined, for vectors of doubles of that library,
//
//   V, M                              the vector type and its mask type
//   v_lanes()                         how many doubles a vector holds
//   v_load(p), v_store(v, p)          unaligned
//   v_set(x)                          x in every lane
//   v_add, v_sub, v_mul, v_div, v_sqrt, v_neg     each lane as IEEE 754 says; nothing fused
//   v_less(a, b), v_equal(a, b)       masks: a < b, a == b
//   v_select(m, yes, no)
//   v_sum(v)                          the sum of the lanes
//
// and it defines the five kernels on the types of simd_abi.hpp. Highway includes it once per
// instruction set.
//
// Every lane is computed with the operations of scalar.cpp in the same order, so each term is
// the same to the last bit. The field kernels, which treat points independently, therefore
// give the same results as the scalar reference bit for bit. In the N-body kernels the terms
// are added up in a different order (lane by lane), which changes sums in the last few bits.
// (For a few bodies the module does not come here at all: see simd_glue.cpp.)
//
// Vectors are only ever local variables: some instruction sets (SVE, RVV) have vectors whose
// size is not known to the compiler, which can be nothing else.

// The longest vectors the blocks below are written for [doubles]; longer ones (none exist
// yet) are served by the scalar loops.
constexpr std::size_t max_width = 64;

// 0, 1, 2, ...: the place of each lane in its vector. (Small whole numbers are exact as
// doubles, and so are the numbers of the bodies they are added to.)
constexpr std::array<double, max_width> lane_numbers = [] {
    std::array<double, max_width> numbers{};
    for (std::size_t k = 0; k < max_width; ++k) {
        numbers[k] = static_cast<double>(k);
    }
    return numbers;
}();

// The number of bodies or points that are taken in whole vectors.
inline std::size_t whole_vectors(std::size_t count, std::size_t width) {
    return width <= max_width ? count - count % width : 0;
}

// What the bodies from `first` on do to body i, taken one at a time: the loop of scalar.cpp.
struct NewtonianSum {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double u = 0.0;
};

inline NewtonianSum newtonian_one_by_one(const raw::Bodies& bodies, std::size_t i, std::size_t first) {
    const double* x = bodies.x;
    const double* y = bodies.y;
    const double* z = bodies.z;
    NewtonianSum sum;
    for (std::size_t j = first; j < bodies.count; ++j) {
        if (j == i) {
            continue;
        }
        const double dx = x[j] - x[i];
        const double dy = y[j] - y[i];
        const double dz = z[j] - z[i];
        const double r2 = dx * dx + dy * dy + dz * dz;
        const double inverse_r = 1.0 / std::sqrt(r2);
        const double gm_over_r = bodies.gm[j] * inverse_r;
        const double gm_over_r3 = gm_over_r * inverse_r * inverse_r;
        sum.x += gm_over_r3 * dx;
        sum.y += gm_over_r3 * dy;
        sum.z += gm_over_r3 * dz;
        sum.u += gm_over_r;
    }
    return sum;
}

// See scalar.cpp for the formulas.
void newtonian_gravity(const raw::Bodies& bodies, raw::Vectors acceleration, double* potential) {
    const std::size_t n = bodies.count;
    const std::size_t width = v_lanes();
    const std::size_t whole = whole_vectors(n, width);
    const double* x = bodies.x;
    const double* y = bodies.y;
    const double* z = bodies.z;

    for (std::size_t i = 0; i < n; ++i) {
        const V xi = v_set(x[i]);
        const V yi = v_set(y[i]);
        const V zi = v_set(z[i]);
        const V number_i = v_set(static_cast<double>(i));
        V ax = v_set(0.0);
        V ay = v_set(0.0);
        V az = v_set(0.0);
        V u = v_set(0.0);
        for (std::size_t j = 0; j < whole; j += width) {
            V gm = v_load(bodies.gm + j);
            const V dx = v_sub(v_load(x + j), xi);
            const V dy = v_sub(v_load(y + j), yi);
            const V dz = v_sub(v_load(z + j), zi);
            V r2 = v_add(v_add(v_mul(dx, dx), v_mul(dy, dy)), v_mul(dz, dz));
            if (i >= j && i < j + width) {
                // Body i is among these, and does not pull on itself: its GM counts as zero
                // here and its distance from itself as one, so that nothing divides by zero.
                const M self = v_equal(v_add(v_set(static_cast<double>(j)), v_load(lane_numbers.data())), number_i);
                gm = v_select(self, v_set(0.0), gm);
                r2 = v_select(self, v_set(1.0), r2);
            }
            const V inverse_r = v_div(v_set(1.0), v_sqrt(r2));
            const V gm_over_r = v_mul(gm, inverse_r);
            const V gm_over_r3 = v_mul(v_mul(gm_over_r, inverse_r), inverse_r);
            ax = v_add(ax, v_mul(gm_over_r3, dx));
            ay = v_add(ay, v_mul(gm_over_r3, dy));
            az = v_add(az, v_mul(gm_over_r3, dz));
            u = v_add(u, gm_over_r);
        }
        // The bodies left over.
        const NewtonianSum rest = newtonian_one_by_one(bodies, i, whole);
        acceleration.x[i] = v_sum(ax) + rest.x;
        acceleration.y[i] = v_sum(ay) + rest.y;
        acceleration.z[i] = v_sum(az) + rest.z;
        potential[i] = v_sum(u) + rest.u;
    }
}

// The coefficients of the post-Newtonian correction, as the scalar code forms them.
struct PnCoefficients {
    double own_potential;      // -2 (beta + gamma)
    double other_potential;    // 2 beta - 1
    double own_speed;          // gamma
    double other_speed;        // 1 + gamma
    double speeds;             // 2 (1 + gamma)
    double own_velocity;       // 2 + 2 gamma
    double other_velocity;     // 1 + 2 gamma
    double other_acceleration; // (3 + 4 gamma) / 2
};

inline PnCoefficients pn_coefficients(double beta, double gamma) {
    return {.own_potential = -2.0 * (beta + gamma),
            .other_potential = 2.0 * beta - 1.0,
            .own_speed = gamma,
            .other_speed = 1.0 + gamma,
            .speeds = 2.0 * (1.0 + gamma),
            .own_velocity = 2.0 + 2.0 * gamma,
            .other_velocity = 1.0 + 2.0 * gamma,
            .other_acceleration = 0.5 * (3.0 + 4.0 * gamma)};
}

// What the bodies from `first` on add to the correction of body i (before the factor 1/c^2),
// taken one at a time: the loop of scalar.cpp.
struct PnSum {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline PnSum pn_one_by_one(const raw::Bodies& bodies, raw::ConstVectors newtonian, const double* potential,
                           const PnCoefficients& k, std::size_t i, std::size_t first) {
    const double* x = bodies.x;
    const double* y = bodies.y;
    const double* z = bodies.z;
    const double* vx = bodies.vx;
    const double* vy = bodies.vy;
    const double* vz = bodies.vz;
    const double vi2 = vx[i] * vx[i] + vy[i] * vy[i] + vz[i] * vz[i];
    PnSum sum;
    for (std::size_t j = first; j < bodies.count; ++j) {
        if (j == i) {
            continue;
        }
        const double dx = x[j] - x[i];
        const double dy = y[j] - y[i];
        const double dz = z[j] - z[i];
        const double r2 = dx * dx + dy * dy + dz * dz;
        const double inverse_r = 1.0 / std::sqrt(r2);
        const double gm_over_r = bodies.gm[j] * inverse_r;
        const double gm_over_r3 = gm_over_r * inverse_r * inverse_r;

        const double vj2 = vx[j] * vx[j] + vy[j] * vy[j] + vz[j] * vz[j];
        const double vi_dot_vj = vx[i] * vx[j] + vy[i] * vy[j] + vz[i] * vz[j];
        const double d_dot_vj = dx * vx[j] + dy * vy[j] + dz * vz[j];
        const double d_dot_vi = dx * vx[i] + dy * vy[i] + dz * vz[i];
        const double d_dot_aj = dx * newtonian.x[j] + dy * newtonian.y[j] + dz * newtonian.z[j];
        const double radial_vj = d_dot_vj * inverse_r;

        const double bracket = k.own_potential * potential[i] - k.other_potential * potential[j] + k.own_speed * vi2 +
                               k.other_speed * vj2 - k.speeds * vi_dot_vj - 1.5 * radial_vj * radial_vj +
                               0.5 * d_dot_aj;
        const double velocity_factor = -(k.own_velocity * d_dot_vi - k.other_velocity * d_dot_vj);

        const double pair_scale = gm_over_r3 * bracket;
        const double velocity_scale = gm_over_r3 * velocity_factor;
        const double acceleration_scale = k.other_acceleration * gm_over_r;

        sum.x += pair_scale * dx + velocity_scale * (vx[i] - vx[j]) + acceleration_scale * newtonian.x[j];
        sum.y += pair_scale * dy + velocity_scale * (vy[i] - vy[j]) + acceleration_scale * newtonian.y[j];
        sum.z += pair_scale * dz + velocity_scale * (vz[i] - vz[j]) + acceleration_scale * newtonian.z[j];
    }
    return sum;
}

// See scalar.cpp for the equation (Park et al. 2021, eq. 27, without the Newtonian term).
void post_newtonian_correction(const raw::Bodies& bodies, raw::ConstVectors newtonian, const double* potential,
                               double beta, double gamma, double inverse_c2, raw::Vectors correction) {
    const std::size_t n = bodies.count;
    const std::size_t width = v_lanes();
    const std::size_t whole = whole_vectors(n, width);
    const PnCoefficients k = pn_coefficients(beta, gamma);
    const double* x = bodies.x;
    const double* y = bodies.y;
    const double* z = bodies.z;
    const double* vx = bodies.vx;
    const double* vy = bodies.vy;
    const double* vz = bodies.vz;

    for (std::size_t i = 0; i < n; ++i) {
        const double vi2 = vx[i] * vx[i] + vy[i] * vy[i] + vz[i] * vz[i];
        // What does not depend on the other body: the first term of the bracket, and the
        // third.
        const V from_own_potential = v_set(k.own_potential * potential[i]);
        const V from_own_speed = v_set(k.own_speed * vi2);

        const V xi = v_set(x[i]);
        const V yi = v_set(y[i]);
        const V zi = v_set(z[i]);
        const V vxi = v_set(vx[i]);
        const V vyi = v_set(vy[i]);
        const V vzi = v_set(vz[i]);
        const V number_i = v_set(static_cast<double>(i));
        V cx = v_set(0.0);
        V cy = v_set(0.0);
        V cz = v_set(0.0);
        for (std::size_t j = 0; j < whole; j += width) {
            V gm = v_load(bodies.gm + j);
            const V dx = v_sub(v_load(x + j), xi);
            const V dy = v_sub(v_load(y + j), yi);
            const V dz = v_sub(v_load(z + j), zi);
            V r2 = v_add(v_add(v_mul(dx, dx), v_mul(dy, dy)), v_mul(dz, dz));
            if (i >= j && i < j + width) {
                // Body i itself: see newtonian_gravity.
                const M self = v_equal(v_add(v_set(static_cast<double>(j)), v_load(lane_numbers.data())), number_i);
                gm = v_select(self, v_set(0.0), gm);
                r2 = v_select(self, v_set(1.0), r2);
            }
            const V inverse_r = v_div(v_set(1.0), v_sqrt(r2));
            const V gm_over_r = v_mul(gm, inverse_r);
            const V gm_over_r3 = v_mul(v_mul(gm_over_r, inverse_r), inverse_r);

            const V vxj = v_load(vx + j);
            const V vyj = v_load(vy + j);
            const V vzj = v_load(vz + j);
            const V axj = v_load(newtonian.x + j);
            const V ayj = v_load(newtonian.y + j);
            const V azj = v_load(newtonian.z + j);

            const V vj2 = v_add(v_add(v_mul(vxj, vxj), v_mul(vyj, vyj)), v_mul(vzj, vzj));
            const V vi_dot_vj = v_add(v_add(v_mul(vxi, vxj), v_mul(vyi, vyj)), v_mul(vzi, vzj));
            const V d_dot_vj = v_add(v_add(v_mul(dx, vxj), v_mul(dy, vyj)), v_mul(dz, vzj));
            const V d_dot_vi = v_add(v_add(v_mul(dx, vxi), v_mul(dy, vyi)), v_mul(dz, vzi));
            const V d_dot_aj = v_add(v_add(v_mul(dx, axj), v_mul(dy, ayj)), v_mul(dz, azj));
            const V radial_vj = v_mul(d_dot_vj, inverse_r);

            V bracket = v_sub(from_own_potential, v_mul(v_set(k.other_potential), v_load(potential + j)));
            bracket = v_add(bracket, from_own_speed);
            bracket = v_add(bracket, v_mul(v_set(k.other_speed), vj2));
            bracket = v_sub(bracket, v_mul(v_set(k.speeds), vi_dot_vj));
            bracket = v_sub(bracket, v_mul(v_mul(v_set(1.5), radial_vj), radial_vj));
            bracket = v_add(bracket, v_mul(v_set(0.5), d_dot_aj));

            const V velocity_factor =
                v_neg(v_sub(v_mul(v_set(k.own_velocity), d_dot_vi), v_mul(v_set(k.other_velocity), d_dot_vj)));

            const V pair_scale = v_mul(gm_over_r3, bracket);
            const V velocity_scale = v_mul(gm_over_r3, velocity_factor);
            const V acceleration_scale = v_mul(v_set(k.other_acceleration), gm_over_r);

            cx = v_add(cx, v_add(v_add(v_mul(pair_scale, dx), v_mul(velocity_scale, v_sub(vxi, vxj))),
                                 v_mul(acceleration_scale, axj)));
            cy = v_add(cy, v_add(v_add(v_mul(pair_scale, dy), v_mul(velocity_scale, v_sub(vyi, vyj))),
                                 v_mul(acceleration_scale, ayj)));
            cz = v_add(cz, v_add(v_add(v_mul(pair_scale, dz), v_mul(velocity_scale, v_sub(vzi, vzj))),
                                 v_mul(acceleration_scale, azj)));
        }
        // The bodies left over.
        const PnSum rest = pn_one_by_one(bodies, newtonian, potential, k, i, whole);
        correction.x[i] = (v_sum(cx) + rest.x) * inverse_c2;
        correction.y[i] = (v_sum(cy) + rest.y) * inverse_c2;
        correction.z[i] = (v_sum(cz) + rest.z) * inverse_c2;
    }
}

// ---------------------------------------------------------------------------------------------
// The field at arbitrary points: vectorised across the points, in blocks that stay in the
// first-level cache. For each point the sources are added in their order, as in scalar.cpp.
// ---------------------------------------------------------------------------------------------

constexpr std::size_t block_size = 256;

void field_potential(const raw::Source* sources, std::size_t source_count, const raw::Points& points,
                     double* potential) {
    const std::size_t width = v_lanes();
    for (std::size_t start = 0; start < points.count; start += block_size) {
        const std::size_t length = std::min(block_size, points.count - start);
        const std::size_t whole = whole_vectors(length, width);
        const double* px = points.x + start;
        const double* py = points.y + start;
        const double* pz = points.z + start;
        double* out = potential + start;
        std::fill_n(out, length, 0.0);

        for (std::size_t a = 0; a < source_count; ++a) {
            const raw::Source& source = sources[a];
            const V sx = v_set(source.x);
            const V sy = v_set(source.y);
            const V sz = v_set(source.z);
            for (std::size_t p = 0; p < whole; p += width) {
                const V dx = v_sub(v_load(px + p), sx);
                const V dy = v_sub(v_load(py + p), sy);
                const V dz = v_sub(v_load(pz + p), sz);
                const V r2 = v_add(v_add(v_mul(dx, dx), v_mul(dy, dy)), v_mul(dz, dz));
                const V inside = v_mul(v_set(source.gm_over_2r3), v_sub(v_set(source.three_radius2), r2));
                const V outside = v_mul(v_set(source.gm), v_div(v_set(1.0), v_sqrt(r2)));
                const V term = v_select(v_less(r2, v_set(source.radius2)), inside, outside);
                v_store(v_add(v_load(out + p), term), out + p);
            }
            for (std::size_t p = whole; p < length; ++p) {
                const double dx = px[p] - source.x;
                const double dy = py[p] - source.y;
                const double dz = pz[p] - source.z;
                const double r2 = dx * dx + dy * dy + dz * dz;
                if (r2 < source.radius2) {
                    out[p] += source.gm_over_2r3 * (source.three_radius2 - r2);
                } else {
                    out[p] += source.gm * (1.0 / std::sqrt(r2));
                }
            }
        }
    }
}

void field_gradient(const raw::Source* sources, std::size_t source_count, const raw::Points& points,
                    raw::Vectors gradient) {
    const std::size_t width = v_lanes();
    for (std::size_t start = 0; start < points.count; start += block_size) {
        const std::size_t length = std::min(block_size, points.count - start);
        const std::size_t whole = whole_vectors(length, width);
        const double* px = points.x + start;
        const double* py = points.y + start;
        const double* pz = points.z + start;
        double* gx = gradient.x + start;
        double* gy = gradient.y + start;
        double* gz = gradient.z + start;
        std::fill_n(gx, length, 0.0);
        std::fill_n(gy, length, 0.0);
        std::fill_n(gz, length, 0.0);

        for (std::size_t a = 0; a < source_count; ++a) {
            const raw::Source& source = sources[a];
            const V sx = v_set(source.x);
            const V sy = v_set(source.y);
            const V sz = v_set(source.z);
            for (std::size_t p = 0; p < whole; p += width) {
                const V dx = v_sub(v_load(px + p), sx);
                const V dy = v_sub(v_load(py + p), sy);
                const V dz = v_sub(v_load(pz + p), sz);
                const V r2 = v_add(v_add(v_mul(dx, dx), v_mul(dy, dy)), v_mul(dz, dz));
                const V inverse_r = v_div(v_set(1.0), v_sqrt(r2));
                const V outside = v_mul(v_mul(v_mul(v_set(source.gm), inverse_r), inverse_r), inverse_r);
                const V scale = v_select(v_less(r2, v_set(source.radius2)), v_set(source.gm_over_r3), outside);
                v_store(v_sub(v_load(gx + p), v_mul(scale, dx)), gx + p);
                v_store(v_sub(v_load(gy + p), v_mul(scale, dy)), gy + p);
                v_store(v_sub(v_load(gz + p), v_mul(scale, dz)), gz + p);
            }
            for (std::size_t p = whole; p < length; ++p) {
                const double dx = px[p] - source.x;
                const double dy = py[p] - source.y;
                const double dz = pz[p] - source.z;
                const double r2 = dx * dx + dy * dy + dz * dz;
                double scale = source.gm_over_r3;
                if (!(r2 < source.radius2)) {
                    const double inverse_r = 1.0 / std::sqrt(r2);
                    scale = source.gm * inverse_r * inverse_r * inverse_r;
                }
                gx[p] -= scale * dx;
                gy[p] -= scale * dy;
                gz[p] -= scale * dz;
            }
        }
    }
}

void field_tidal(const raw::Source* sources, std::size_t source_count, const raw::Points& points,
                 raw::Tensors tidal) {
    const std::size_t width = v_lanes();
    for (std::size_t start = 0; start < points.count; start += block_size) {
        const std::size_t length = std::min(block_size, points.count - start);
        const std::size_t whole = whole_vectors(length, width);
        const double* px = points.x + start;
        const double* py = points.y + start;
        const double* pz = points.z + start;
        double* xx = tidal.xx + start;
        double* xy = tidal.xy + start;
        double* xz = tidal.xz + start;
        double* yy = tidal.yy + start;
        double* yz = tidal.yz + start;
        double* zz = tidal.zz + start;
        for (double* component : {xx, xy, xz, yy, yz, zz}) {
            std::fill_n(component, length, 0.0);
        }

        for (std::size_t a = 0; a < source_count; ++a) {
            const raw::Source& source = sources[a];
            const V sx = v_set(source.x);
            const V sy = v_set(source.y);
            const V sz = v_set(source.z);
            for (std::size_t p = 0; p < whole; p += width) {
                const V dx = v_sub(v_load(px + p), sx);
                const V dy = v_sub(v_load(py + p), sy);
                const V dz = v_sub(v_load(pz + p), sz);
                const V r2 = v_add(v_add(v_mul(dx, dx), v_mul(dy, dy)), v_mul(dz, dz));
                // E_ij = isotropic * delta_ij - shear * d_i d_j
                const V inverse_r = v_div(v_set(1.0), v_sqrt(r2));
                const V outside = v_mul(v_mul(v_mul(v_set(source.gm), inverse_r), inverse_r), inverse_r);
                const V outside_shear = v_mul(v_mul(v_mul(v_set(3.0), outside), inverse_r), inverse_r);
                const M within = v_less(r2, v_set(source.radius2));
                const V isotropic = v_select(within, v_set(source.gm_over_r3), outside);
                const V shear = v_select(within, v_set(0.0), outside_shear);
                const V shear_x = v_mul(shear, dx);
                const V shear_y = v_mul(shear, dy);
                v_store(v_add(v_load(xx + p), v_sub(isotropic, v_mul(shear_x, dx))), xx + p);
                v_store(v_add(v_load(yy + p), v_sub(isotropic, v_mul(shear_y, dy))), yy + p);
                v_store(v_add(v_load(zz + p), v_sub(isotropic, v_mul(v_mul(shear, dz), dz))), zz + p);
                v_store(v_sub(v_load(xy + p), v_mul(shear_x, dy)), xy + p);
                v_store(v_sub(v_load(xz + p), v_mul(shear_x, dz)), xz + p);
                v_store(v_sub(v_load(yz + p), v_mul(shear_y, dz)), yz + p);
            }
            for (std::size_t p = whole; p < length; ++p) {
                const double dx = px[p] - source.x;
                const double dy = py[p] - source.y;
                const double dz = pz[p] - source.z;
                const double r2 = dx * dx + dy * dy + dz * dz;
                double isotropic = source.gm_over_r3;
                double shear = 0.0;
                if (!(r2 < source.radius2)) {
                    const double inverse_r = 1.0 / std::sqrt(r2);
                    isotropic = source.gm * inverse_r * inverse_r * inverse_r;
                    shear = 3.0 * isotropic * inverse_r * inverse_r;
                }
                xx[p] += isotropic - shear * dx * dx;
                yy[p] += isotropic - shear * dy * dy;
                zz[p] += isotropic - shear * dz * dz;
                xy[p] -= shear * dx * dy;
                xz[p] -= shear * dx * dz;
                yz[p] -= shear * dy * dz;
            }
        }
    }
}
