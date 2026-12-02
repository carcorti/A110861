#!/usr/bin/env python3
"""Han multiplicity calculation extracted from manuscript audit; input routing adapted.

Run from the restored package root. Optional PDF argument independently compares
all table rows with the original paper using pdftotext -layout, pages 7--8.
"""
from collections import Counter
from pathlib import Path
import math, re, struct, subprocess, sys
assert not sys.flags.optimize, 'Assertions must be enabled'
source = [tuple(map(int, line.split())) for line in Path('data/han.tsv').read_text().splitlines() if not line.startswith('#')]
assert len(source) == len(set(source)) == 227
if len(sys.argv) > 1:
    pages = subprocess.check_output(['pdftotext','-layout','-f','7','-l','8',sys.argv[1],'-'],text=True)
    observed = [tuple(map(int,row)) for row in re.findall(r'\(\s*(-?\d+),\s*(-?\d+)\)\s+(\d+)\s+(\d+)\s+(\d+)',pages.replace('−','-'))]
    assert source == observed, 'Han PDF/transcription mismatch'
expected = Counter()
for a, b, _, ni, ns in source:
    coefficients = [0]*10
    for j, scalar in enumerate((1, a, b)):
        for i in range(10-4*j):
            for k in range(2*j+1):
                coefficients[i+j+k] += scalar*math.comb(9-4*j,i)*(-1)**k*math.comb(2*j,k)
    if ni > ns:
        expected[tuple(coefficients)] = ni - ns
actual = Counter()
catalog = Path("runs/n09/codes.bin").read_bytes()
for offset in range(0, len(catalog), 128):
    words = [0]
    for row in struct.unpack_from("<9I", catalog, offset+8):
        words += [word ^ row for word in words]
    assert all(word.bit_count() % 2 == 0 for word in words)
    histogram = Counter(word.bit_count()//2 for word in words)
    actual[tuple(histogram[i] for i in range(10))] += 1
assert actual == expected
assert [sum(row[i] for row in source) for i in (2,3,4)] == [26568,2524,9]
print(f"PASS: {len(source)} Han rows; {len(actual)} weight enumerators; {sum(actual.values())} records")
