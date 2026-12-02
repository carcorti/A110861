#!/usr/bin/env python3
"""Summarize existing positive records; no enumeration or native invocation.

Automorphism orders are inherited native fields. This is not a new order oracle.
Run from any directory: python3 -B check/catalog.py > check/catalog.json
"""
from collections import Counter
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import time

ROOT = Path(__file__).resolve().parents[1]


def histogram(rows, length):
    # Gray traversal, distinct from the validator's list-doubling traversal.
    result = [0] * (length + 1)
    result[0] = 1
    word = 0
    for i in range(1, 1 << len(rows)):
        word ^= rows[(i & -i).bit_length() - 1]
        result[word.bit_count()] += 1
    return tuple(result)


def rank(rows):
    pivots = {}
    for word in rows:
        while word:
            p = word.bit_length() - 1
            if p in pivots:
                word ^= pivots[p]
            else:
                pivots[p] = word
                break
    return len(pivots)


def hull(rows):
    # Kernel of the Gram matrix on message vectors is C intersect C^perp.
    gram = [sum(((a & b).bit_count() & 1) << j
                for j, b in enumerate(rows)) for a in rows]
    return len(rows) - rank(gram)


def main():
    start = time.monotonic()
    validator = ROOT / 'check/validate.py'
    assert hashlib.sha256(validator.read_bytes()).hexdigest() == \
        '1dce9597344dd9d607bea4698638210d2b06a87d8510ee2af3ba33e5cd12a49c'
    spec = importlib.util.spec_from_file_location('algebra', validator)
    algebra = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(algebra)
    # Hand-computable self-dual and non-self-orthogonal boundaries.
    for rows, length, expected_h, expected_dim in [
            ([3], 2, (1, 0, 1), 1),
            ([3, 12], 4, (1, 0, 2, 0, 1), 2),
            ([3, 5], 3, (1, 0, 3, 0), 0)]:
        assert histogram(rows, length) == expected_h
        assert hull(rows) == expected_dim
        assert histogram(rows, length) == tuple(algebra.hist(rows, length))
        words = set(algebra.words(rows))
        dual = set(algebra.words(algebra.dual(rows, length)))
        assert len(words & dual) == 1 << hull(rows)
    answer = dict(schema=1, scope='Summaries of retained non-self-dual isodual positives only; native automorphism fields inherited.',
                  program_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                  validator_sha256=hashlib.sha256(validator.read_bytes()).hexdigest(),
                  fixtures='Hand-computable small histograms and hulls; explicit-space intersections; sampled real records checked by frozen algebra and coordinate reversal.',
                  catalogs=[])
    for n in (9, 10):
        path = ROOT / f'runs/n{n:02}/codes.bin'
        payload = path.read_bytes()
        expected = json.loads((path.parent / 'result.json').read_text())
        assert len(payload) == int(expected['a']) * 128
        distances, hulls, joint, orders, enumerators = (Counter() for _ in range(5))
        crosschecks = 0
        for index in range(len(payload) // 128):
            record = payload[128*index:128*(index+1)]
            assert record[0] == n and record[1] == 1
            assert hashlib.sha256(record[:96]).digest() == record[96:]
            rows = struct.unpack_from('<11I', record, 8)[:n]
            assert rank(rows) == n and all(r < 1 << (2*n) for r in rows)
            h = histogram(rows, 2*n)
            assert sum(h) == 1 << n and h[0] == h[-1] == 1
            assert h == h[::-1] and not any(h[1::2])
            dim = hull(rows)
            assert 0 < dim < n
            distance = next(i for i in range(1, 2*n+1) if h[i])
            order = int.from_bytes(record[80:96], 'little')
            assert order > 0
            distances[distance] += 1
            hulls[dim] += 1
            joint[f'{distance},{dim}'] += 1
            orders[order] += 1
            enumerators[h] += 1
            if index % 2000 == 0 or index == len(payload)//128-1:
                assert h == tuple(algebra.hist(rows, 2*n))
                words = set(algebra.words(rows))
                dual = set(algebra.words(algebra.dual(rows, 2*n)))
                assert len(words & dual) == 1 << dim
                reversed_rows = [int(f'{r:0{2*n}b}'[::-1], 2) for r in rows]
                assert histogram(reversed_rows, 2*n) == h
                assert hull(reversed_rows) == dim
                crosschecks += 1
        if n == 9:
            assert distances == {2: 1773, 4: 741, 6: 1}, 'Han Theorem1.1 subtraction'
        answer['catalogs'].append(dict(n=n, input=str(path.relative_to(ROOT)),
            bytes=len(payload), sha256=hashlib.sha256(payload).hexdigest(),
            records=len(payload)//128, distance=dict(sorted(distances.items())),
            hull_dimension=dict(sorted(hulls.items())), distance_hull=dict(sorted(joint.items())),
            distinct_weight_enumerators=len(enumerators),
            native_automorphism_orders=dict(sorted(orders.items())),
            sampled_algebra_crosschecks=crosschecks))
    answer['wall_seconds'] = time.monotonic() - start
    answer['status'] = 'PASS'
    print(json.dumps(answer, indent=2))


if __name__ == '__main__':
    main()
