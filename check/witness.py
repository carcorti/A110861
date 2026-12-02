from collections import Counter
import hashlib
from itertools import combinations
import json
from pathlib import Path
import struct
import subprocess
import sys

def extremal_signature(words):
    minimum_words = [word for word in words if word.bit_count() == 6]
    coordinates = range(20)
    by_coordinate = []
    for i in coordinates:
        counts = []
        for j, k in combinations((j for j in coordinates if j != i), 2):
            mask = (1 << i) | (1 << j) | (1 << k)
            counts.append(sum((word & mask) == mask for word in minimum_words))
        by_coordinate.append(tuple(sorted(counts)))
    return tuple(sorted(by_coordinate))


checks = {}
for n in (9, 10):
    root = Path(f"runs/n{n:02}")
    payload = (root / "codes.bin").read_bytes()
    receipt = json.loads((root / "valid.json").read_text())
    digest = hashlib.sha256(payload).hexdigest()
    assert digest == receipt["generation"]["codes.bin"]
    assert len(payload) == 128 * int(receipt["a"])
    inputs = []
    distances = Counter()
    histograms = Counter()
    extremal = []
    signatures = set()
    for index in range(len(payload) // 128):
        record = payload[128*index:128*(index+1)]
        assert record[:2] == bytes((n, 1))
        assert hashlib.sha256(record[:96]).digest() == record[96:]
        rows = struct.unpack_from(f"<{n}I", record, 8)
        assert all(0 < row < 1 << (2*n) and row.bit_count() % 2 == 0 for row in rows)
        words = [0]
        for row in rows:
            words += [word ^ row for word in words]
        assert len(set(words)) == 1 << n and (1 << (2*n))-1 in words
        perm = tuple(record[52:52+2*n])
        assert sorted(perm) == list(range(2*n))
        image_basis = [sum(((row >> i) & 1) << j for i, j in enumerate(perm))
                       for row in rows]
        assert all((u & v).bit_count() % 2 == 0 for u in rows for v in image_basis)
        assert any((u & v).bit_count() % 2 for u in rows for v in rows)
        histogram = tuple(sorted(Counter(word.bit_count() for word in words).items()))
        histograms[histogram] += 1
        distance = min(weight for weight, _ in histogram if weight)
        distances[distance] += 1
        if n == 10 and distance == 6:
            signatures.add(extremal_signature(words))
            extremal.append(dict(index=index, rows=rows, permutation=perm))
        inputs.append(" ".join(map(str, (n, *rows))))
    output = subprocess.run([sys.argv[1]], input="\n".join(inputs) + "\n",
                            text=True, capture_output=True, check=True, timeout=100)
    keys = [tuple(map(int, line.split())) for line in output.stdout.splitlines()]
    assert len(keys) == len(inputs) and all(len(key) == n for key in keys)
    assert len(set(keys)) == len(keys)
    if n == 10:
        assert len(signatures) == len(extremal) == 7
    checks[n] = dict(records=len(inputs), sha256=digest, direct_orthogonality="PASS",
                     distinct_native_keys=len(set(keys)), distances=dict(distances),
                     distinct_weight_enumerators=len(histograms),
                     distinct_extremal_signatures=len(signatures), extremal_length20=extremal)
print(json.dumps(checks, indent=2))
