#!/usr/bin/env python3
"""Compare contiguous capture series at a fixed origin and diagnose phase drift."""
import argparse
import hashlib
from pathlib import Path


def series(pattern, first, last):
    return [hashlib.sha256(Path(pattern.format(i)).read_bytes()).digest()
            for i in range(first, last + 1)]


def measure(a, b, radius):
    if radius < 0 or len(a) < 2 or len(b) != len(a) + 2 * radius:
        raise ValueError("need at least two frames and a complete reference window")
    def score(delta):
        start = radius + delta
        return sum(x != y for x, y in zip(a, b[start:start + len(a)]))
    offsets = range(-radius, radius + 1)
    errors = {d: score(d) for d in offsets}
    best = min(offsets, key=lambda d: (errors[d], abs(d)))
    ref = b[radius + best:radius + best + len(a)]
    def transitions(seq):
        return [x != y for x, y in zip(seq, seq[1:])]
    left, right = transitions(a), transitions(ref)
    return dict(frames=len(a), fixed_errors=errors[0], delta=best,
                errors=errors[best], ties=list(errors.values()).count(errors[best]),
                changes=sum(left), ref_changes=sum(right),
                transition_errors=sum(x != y for x, y in zip(left, right)),
                first_error=next((i for i, (x, y) in enumerate(zip(a, ref)) if x != y), None))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", help="e.g. snap{:04}.ppm")
    parser.add_argument("reference", help="e.g. ym{:04}.ppm")
    for field in ("first", "last", "origin", "radius"):
        parser.add_argument(field, type=int)
    args = parser.parse_args()
    result = measure(series(args.candidate, args.first, args.last),
                     series(args.reference, args.first + args.origin - args.radius,
                            args.last + args.origin + args.radius), args.radius)
    if result["first_error"] is not None:
        result["first_error"] += args.first
    print(*(f"{k}={v}" for k, v in result.items()))
