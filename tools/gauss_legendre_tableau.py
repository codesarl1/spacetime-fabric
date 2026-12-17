#!/usr/bin/env python3
# Copyright (c) 2026 Jaydeep Saravaiya
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.

"""Generate the Butcher tableaux of the Gauss-Legendre collocation methods.

The s-stage Gauss-Legendre Runge-Kutta method is the collocation method whose
nodes c_i are the roots of the Legendre polynomial of degree s, shifted to
[0, 1]. It has order 2s. With l_j the Lagrange basis polynomials on the nodes:

    b_j  = integral of l_j over [0, 1]
    a_ij = integral of l_j over [0, c_i]

Everything is computed in 60-digit decimal arithmetic and printed with 25
significant digits, so each literal rounds to the nearest double when
compiled. The output is pasted into src/dynamics/gauss_legendre_tableau.cppm;
tests/dynamics/test_gauss_legendre_tableau.cpp checks the order conditions
independently of this script.

Usage: python3 tools/gauss_legendre_tableau.py
Uses the Python standard library only.
"""

from decimal import Decimal, getcontext

getcontext().prec = 60


def legendre(n: int, x: Decimal) -> tuple[Decimal, Decimal]:
    """Value and derivative of the Legendre polynomial P_n at x."""
    p_prev, p = Decimal(1), x
    if n == 0:
        return Decimal(1), Decimal(0)
    for k in range(2, n + 1):
        p_prev, p = p, ((2 * k - 1) * x * p - (k - 1) * p_prev) / k
    derivative = n * (x * p - p_prev) / (x * x - 1)
    return p, derivative


def legendre_roots(n: int) -> list[Decimal]:
    """Roots of P_n in increasing order, by Newton's method."""
    import math
    roots = []
    for i in range(1, n + 1):
        x = Decimal(repr(-math.cos(math.pi * (i - 0.25) / (n + 0.5))))
        for _ in range(100):
            value, derivative = legendre(n, x)
            step = value / derivative
            x -= step
            if abs(step) < Decimal(10) ** -55:
                break
        roots.append(x)
    return sorted(roots)


def poly_mul(p: list[Decimal], q: list[Decimal]) -> list[Decimal]:
    out = [Decimal(0)] * (len(p) + len(q) - 1)
    for i, a in enumerate(p):
        for j, b in enumerate(q):
            out[i + j] += a * b
    return out


def poly_integral_from_zero(p: list[Decimal], upper: Decimal) -> Decimal:
    """Integral over [0, upper] of the polynomial with coefficients p (lowest degree first)."""
    return sum(coefficient * upper ** (k + 1) / (k + 1) for k, coefficient in enumerate(p))


def tableau(s: int):
    c = [(1 + x) / 2 for x in legendre_roots(s)]
    basis = []
    for j in range(s):
        p = [Decimal(1)]
        for k in range(s):
            if k != j:
                p = poly_mul(p, [-c[k] / (c[j] - c[k]), 1 / (c[j] - c[k])])
        basis.append(p)
    b = [poly_integral_from_zero(basis[j], Decimal(1)) for j in range(s)]
    a = [[poly_integral_from_zero(basis[j], c[i]) for j in range(s)] for i in range(s)]
    return c, b, a


def literal(x: Decimal) -> str:
    return f"{x:.25e}".replace("e+00", "").replace("e-0", "e-")


def main() -> None:
    for s in (2, 3, 4):
        c, b, a = tableau(s)
        # Self-check with exact conditions before printing.
        assert abs(sum(b) - 1) < Decimal(10) ** -50
        for i in range(s):
            assert abs(sum(a[i]) - c[i]) < Decimal(10) ** -50
        print(f"// s = {s} (order {2 * s})")
        print("    .c = {" + ", ".join(literal(x) for x in c) + "},")
        print("    .b = {" + ", ".join(literal(x) for x in b) + "},")
        print("    .a = {")
        for row in a:
            print("        " + ", ".join(literal(x) for x in row) + ",")
        print("    },")
        print()


if __name__ == "__main__":
    main()
