#!/usr/bin/env python3
"""Bounded independent positive-record audit; imports the frozen Python algebra.

No enumeration, nauty, large-domain omission or automorphism-order oracle.
One atomic progress file; native files are read-only. Called by operate.py.
"""
import hashlib
import fcntl
import importlib.util
import json
import os
from pathlib import Path
import struct
import sys
import time

P = Path(__file__).resolve().parents[1]
VALIDATOR_SHA = '1dce9597344dd9d607bea4698638210d2b06a87d8510ee2af3ba33e5cd12a49c'


def need(ok, message):
    if not ok:
        raise RuntimeError(message)


def digest(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        for b in iter(lambda: f.read(1048576), b''):
            h.update(b)
    return h.hexdigest()


def generation(root):
    return {p: digest(root/p) for p in ['plan.json', 'bind.json', 'codes.bin',
                                       'units.bin', 'journal.tsv', 'result.json']}


def atomic(path, obj):
    data = (json.dumps(obj, sort_keys=True, separators=(',', ':'))+'\n').encode()
    temp = path.with_suffix('.new')
    if temp.exists():
        need(temp.is_file() and not temp.is_symlink(), 'invalid progress staging file')
        temp.unlink()
    fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'wb') as f:
        f.write(data); f.flush(); os.fsync(f.fileno())
    os.replace(temp, path)
    fd = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def _audit(root, seconds):
    start = time.monotonic()
    need(not sys.flags.optimize, 'Python optimization is not qualified')
    validator = P/'check/validate.py'
    need(digest(validator) == VALIDATOR_SHA, 'independent algebra source changed')
    spec = importlib.util.spec_from_file_location('a110861_algebra', validator)
    algebra = importlib.util.module_from_spec(spec); spec.loader.exec_module(algebra)
    before = generation(root)
    plan = json.loads((root/'plan.json').read_text()); n = plan['n']
    result = json.loads((root/'result.json').read_text())
    size = (root/'codes.bin').stat().st_size
    need(1 <= n <= 11 and size % 128 == 0 and result['status'] == 'COMPLETE', 'incomplete input')
    total = size//128
    need(int(result['a']) == total and result['mass'] == result['expected_mass'], 'result/count/mass mismatch')
    path = root/'indep.json'; cursor = 0
    if path.exists():
        old = json.loads(path.read_text()); proof = old.pop('proof_sha256', None)
        need(proof == hashlib.sha256(json.dumps(old, sort_keys=True, separators=(',', ':')).encode()).hexdigest(), 'independent receipt checksum')
        need(old['generation'] == before and old['total_records'] == total and
             old['checker_sha256'] == digest(Path(__file__)), 'independent input/checker changed')
        cursor = old['verified_records']
        need(type(cursor) is int and 0 <= cursor <= total, 'independent cursor')
    first = cursor
    with (root/'codes.bin').open('rb') as f:
        f.seek(cursor*128)
        while cursor < total and time.monotonic()-start < seconds:
            rec = f.read(128)
            need(len(rec) == 128 and hashlib.sha256(rec[:96]).digest() == rec[96:], 'positive record hash')
            need(rec[0] == n and rec[1] == 1, 'positive record identity')
            rows = list(struct.unpack_from('<11I', rec, 8)[:n])
            need(all(0 < r < 1 << (2*n) and r.bit_count() % 2 == 0 for r in rows), 'positive rows')
            words = algebra.words(rows); dual = algebra.words(algebra.dual(rows, 2*n))
            need((1 << (2*n))-1 in words and words != dual, 'all-one/nonselfdual condition')
            perm = list(rec[52:52+2*n])
            need(sorted(perm) == list(range(2*n)), 'positive permutation')
            transformed = {sum(((w >> i) & 1) << perm[i] for i in range(2*n)) for w in words}
            need(transformed == set(dual), 'independent dual witness')
            cursor += 1
            if cursor % 1000 == 0:
                print(f'independent verified={cursor}/{total}', file=sys.stderr, flush=True)
    need(generation(root) == before, 'native files changed during independent audit')
    answer = dict(schema=1, n=n, status='COMPLETE' if cursor == total else 'INCOMPLETE',
                  total_records=total, verified_records=cursor, generation=before,
                  checker_sha256=digest(Path(__file__)),
                  validator_sha256=VALIDATOR_SHA,
                  scope='Independent exact positive membership/duality witnesses; no large-domain omission/inequivalence/aut-order oracle.')
    answer['proof_sha256'] = hashlib.sha256(json.dumps(answer, sort_keys=True, separators=(',', ':')).encode()).hexdigest()
    atomic(path, answer)
    return dict(**answer, newly_verified=cursor-first)


def audit(root, seconds):
    fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(fd, fcntl.LOCK_SH | fcntl.LOCK_NB)
        return _audit(root, seconds)
    finally:
        os.close(fd)


if __name__ == '__main__':
    try:
        need(len(sys.argv) == 3, 'usage: checkpos.py ROOT SECONDS (operator helper)')
        root = Path(sys.argv[1]); seconds = int(sys.argv[2])
        need(1 <= seconds <= 3300, 'audit time domain')
        print(json.dumps(audit(root, seconds)))
    except Exception as e:
        print('INDEPENDENT ERROR: '+str(e), file=sys.stderr)
        sys.exit(2)
