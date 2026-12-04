#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent polynomial stationary-distance witness, without tessellation."""
import math


def evaluate(coefficients, t):
    value = 0.0
    for c in reversed(coefficients):
        value = value*t+c
    return value


def derivative(coefficients):
    return [i*c for i, c in enumerate(coefficients)][1:]


def roots_unit(coefficients):
    """Separate monotone intervals at derivative roots, then bisect each."""
    p = list(coefficients)
    while p and p[-1] == 0:
        p.pop()
    if len(p) <= 1:
        return []
    critical = [0.0]+roots_unit(derivative(p))+[1.0]
    roots = []
    epsilon = 1e-12*max(1, sum(abs(c) for c in p))
    for t in critical:
        if abs(evaluate(p, t)) < epsilon:
            roots.append(t)
    for lo, hi in zip(critical, critical[1:]):
        a, b = evaluate(p, lo), evaluate(p, hi)
        if a*b >= 0:
            continue
        for _ in range(70):
            mid = (lo+hi)/2
            if evaluate(p, mid)*a > 0:
                lo = mid
            else:
                hi = mid
        roots.append((lo+hi)/2)
    return sorted(set(roots))


def cubic_distance(points, query):
    """Return the global minimum distance and all stationary witnesses."""
    x, y = [], []
    for axis, destination in enumerate((x, y)):
        a, b, c, d = [p[axis] for p in points]
        destination.extend([a-query[axis], 3*(b-a), 3*(a-2*b+c), d-a+3*(b-c)])
    polynomial = [0.0]*6
    for p in (x, y):
        for i, a in enumerate(p):
            for j, b in enumerate(derivative(p)):
                polynomial[i+j] += a*b
    stationary = roots_unit(polynomial)
    candidates = [(math.hypot(evaluate(x, t), evaluate(y, t)), t) for t in [0, 1]+stationary]
    return min(candidates), candidates


def validate():
    # A double root must be discovered at a derivative extremum, not only by
    # sign changes. The second polynomial exercises both interval endpoints.
    found = roots_unit([-.032, .36, -1.2, 1])  # (t-.2)^2 * (t-.8)
    assert any(abs(t-.2) < 1e-7 for t in found)
    assert any(abs(t-.8) < 1e-7 for t in found)
    assert roots_unit([0, -1, 1]) == [0.0, 1.0]
    line = [[0, 0], [10/3, 0], [20/3, 0], [10, 0]]
    (distance, t), _ = cubic_distance(line, [8, 4])
    assert abs(distance-4) < 1e-10 and abs(t-.8) < 1e-10
    arch = [[0, 0], [0, 4], [4, 4], [4, 0]]
    (distance, t), _ = cubic_distance(arch, [2, 4])
    assert abs(distance-1) < 1e-10 and abs(t-.5) < 1e-10


if __name__ == '__main__':
    validate()
    print('PASS independent polynomial endpoint/double-root/straight-line/symmetric-curve checks')
