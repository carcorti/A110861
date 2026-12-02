#!/usr/bin/env python3
"""Independent finite oracle, positive-file verifier, and bounded candidate tests.

No nauty is used by the Python mathematics. The complete oracle is n<=4 only.
--verify independently checks each retained positive and all byte-range hashes;
it does not independently re-enumerate the large search or certify aut orders.
"""
import argparse
from collections import deque
from datetime import datetime, timezone
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import platform
import pty
import random
import signal
import shutil
import struct
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def words(rows):
    s = [0]
    for row in rows:
        s += [w ^ row for w in s]
    assert len(set(s)) == len(s)
    return tuple(sorted(s))


def dual(rows, length):
    # Gaussian nullspace, independent of the C traversal/canonicalizer.
    a = list(rows)
    pivots = []
    for c in range(length):
        k = next((j for j in range(len(pivots), len(a)) if a[j] >> c & 1), None)
        if k is None:
            continue
        r = len(pivots)
        a[r], a[k] = a[k], a[r]
        for j in range(len(a)):
            if j != r and a[j] >> c & 1:
                a[j] ^= a[r]
        pivots.append(c)
    assert len(pivots) == len(rows)
    return [1 << f | sum(((a[j] >> f) & 1) << p for j, p in enumerate(pivots))
            for f in range(length) if f not in pivots]


def hist(rows, length):
    h = [0]*(length+1)
    for w in words(rows):
        h[w.bit_count()] += 1
    return h


def quotient_spaces(d, k):
    # Exactly one RREF basis per labelled k-subspace of F2^d.
    for pivots in itertools.combinations(range(d), k):
        free = [j for j in range(d) if j not in pivots]
        positions = [(i, j) for i, p in enumerate(pivots) for j in free if j > p]
        for mask in range(1 << len(positions)):
            rows = [1 << p for p in pivots]
            for bit, (i, j) in enumerate(positions):
                rows[i] |= ((mask >> bit) & 1) << j
            yield rows


def finite_oracle(n):
    length = 2*n
    universe = {}
    for rows in quotient_spaces(length-2, n-1):
        lifted = [(1 << length)-1]
        for r in rows:
            lifted.append(r | ((r.bit_count() & 1) << (length-1)))
        space = words(lifted)
        assert all(w.bit_count() % 2 == 0 for w in space)
        assert space not in universe
        universe[space] = lifted
    remaining = set(universe)
    lookup, classes = {}, []
    while remaining:
        seed = min(remaining)
        orbit = {seed}
        queue = deque([seed])
        while queue:
            space = queue.popleft()
            for j in range(length-1):
                # Adjacent coordinate transpositions generate the whole S_L.
                image = tuple(sorted(w ^ (3 << j) if ((w >> j) ^ (w >> (j+1))) & 1 else w
                                     for w in space))
                assert image in universe
                if image not in orbit:
                    orbit.add(image)
                    queue.append(image)
        ident = len(classes)
        for space in orbit:
            lookup[space] = ident
        remaining -= orbit
        classes.append({'rows': universe[seed], 'orbit_size': len(orbit),
                        'aut': math.factorial(length)//len(orbit)})
    for c in classes:
        space = words(c['rows'])
        d = words(dual(c['rows'], length))
        c['class'] = 1 if space == d else 2 if lookup[space] == lookup[d] else 3 if hist(c['rows'], length) == hist(dual(c['rows'], length), length) else 4
    return universe, lookup, classes


def information_set_equivalent(systematic, other, n):
    # Enumerate ordered information sets, modulo permutations of the chosen basis.
    # This is an exact finite equivalence algorithm, not a second nauty wrapper.
    length = 2*n
    cols = lambda r: [sum(((w >> j) & 1) << i for i, w in enumerate(r)) for j in range(length)]
    target, source = cols(systematic), cols(other)
    assert target[:n] == [1 << i for i in range(n)]
    targets = {tuple(sorted(sum(((v >> i) & 1) << p[i] for i in range(n)) for v in target))
               for p in itertools.permutations(range(n))}
    for indices in itertools.combinations(range(length), n):
        basis = [source[j] for j in indices]
        images = [0]
        for b in basis:
            images += [v ^ b for v in images]
        if len(set(images)) != 1 << n:
            continue
        inverse = {value: i for i, value in enumerate(images)}
        if tuple(sorted(inverse[v] for v in source)) in targets:
            return True
    return False


def verify_positive_file(root):
    root = Path(root)
    plan = json.loads((root/'plan.json').read_text())
    n = plan['n']
    assert 1 <= n <= 11
    payload_path = root/'codes.bin'
    payload_size = payload_path.stat().st_size
    assert payload_size % 128 == 0
    seen = set()
    with payload_path.open('rb') as stream:
      for pos in range(0, payload_size, 128):
        rec = stream.read(128)
        assert hashlib.sha256(rec[:96]).digest() == rec[96:]
        assert rec[0] == n and rec[1] == 1
        rows = list(struct.unpack_from('<11I', rec, 8)[:n])
        assert all(0 < r < 1 << (2*n) and r.bit_count() % 2 == 0 for r in rows)
        s = words(rows)
        d = words(dual(rows, 2*n))
        assert (1 << (2*n))-1 in s and s != d
        p = list(rec[52:52+2*n])
        assert sorted(p) == list(range(2*n))
        assert {sum(((w >> i) & 1) << p[i] for i in range(2*n)) for w in s} == set(d)
        if n <= 4:
            assert s not in seen
            seen.add(s)
    chain = hashlib.sha256((root/'plan.json').read_bytes()+(root/'bind.json').read_bytes()).hexdigest()
    end = 0
    seq = 0
    with (root/'units.bin').open('rb') as units, payload_path.open('rb') as codes, (root/'journal.tsv').open('rb') as journal:
      for seq, line in enumerate(journal, 1):
        assert line.endswith(b'\n')
        f = line[:-1].decode().split('\t')
        assert len(f) == 8 and int(f[0]) == seq and f[6] == chain
        assert hashlib.sha256(('\t'.join(f[:7])+'\t').encode()).hexdigest() == f[7]
        uoff, newend = int(f[2]), int(f[3])
        assert uoff == (seq-1)*512 and end <= newend <= payload_size
        h = hashlib.sha256()
        remaining = newend-end
        while remaining:
            block = codes.read(min(16384, remaining))
            assert block
            h.update(block)
            remaining -= len(block)
        assert h.hexdigest() == f[4]
        u = units.read(512)
        assert len(u) == 512 and hashlib.sha256(u[:480]).digest() == u[480:]
        assert u[480:].hex() == f[5]
        chain, end = f[7], newend
    assert end == payload_size and (root/'units.bin').stat().st_size == 512*seq
    if (root/'result.json').exists():
        result = json.loads((root/'result.json').read_text())
        assert result['status'] == 'COMPLETE' and int(result['a']) == payload_size//128
    return {'n': n, 'positive_records': payload_size//128, 'bytes': payload_size,
            'scope': 'Streaming exact positive membership/duality witnesses and stream hashes; labelled-duplicate test only n<=4; no large independent omission, inequivalence or aut-order claim.'}


def suite(exe, output):
    exe = Path(exe).resolve()
    output = Path(output).resolve()
    if output.exists():
        raise SystemExit('NO-CLOBBER: choose a new evidence output')
    evidence = {'owner': 'Luna / Codex; internal maintainer checks, not independent external review',
                'started_at_utc': datetime.now(timezone.utc).isoformat(), 'host': platform.platform(),
                'source_sha256': sha(ROOT/'src/a110861.c'), 'makefile_sha256': sha(ROOT/'src/Makefile'),
                'executable_sha256': sha(exe), 'validator_sha256': sha(__file__), 'tests': [],
                'limits': {'native_command_seconds_max': 60, 'total_native_wall_seconds_max': 240,
                           'replay_n_max': 8, 'full_independent_set_oracle_n_max': 4,
                           'n9': 'NOT_EXECUTED', 'origin': 'Assistant-selected development limits under current implementation mandate'}}
    charged = 0.0

    def save():
        evidence['charged_native_wall_seconds'] = charged
        output.write_text(json.dumps(evidence, indent=2)+'\n')

    def call(args, expected=0, env=None, timeout=15, label=None, stdin=subprocess.DEVNULL):
        nonlocal charged
        assert charged + timeout <= 240, 'Native validation reservation exhausted'
        t = time.monotonic()
        p = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True,
                           timeout=timeout, env={**os.environ, **(env or {})}, stdin=stdin)
        elapsed = time.monotonic()-t
        charged += elapsed
        row = {'label': label or str(args[0]), 'args': list(map(str, args)), 'environment_delta': env,
               'returncode': p.returncode, 'stdout': p.stdout, 'stderr': p.stderr, 'wall_seconds': elapsed,
               'pass': p.returncode == expected if isinstance(expected, int) else p.returncode in expected}
        evidence['tests'].append(row)
        save()
        assert row['pass'], row
        return p

    save()
    try:
        # Complete independent labelled-subspace generation and orbit sets.
        evidence['oracle'] = []
        for n in range(1, 5):
            t = time.monotonic()
            universe, lookup, classes = finite_oracle(n)
            native = [json.loads(line) for line in call(['audit', n], label=f'oracle_n{n}').stdout.splitlines()]
            seen = set()
            for row in native[:-1]:
                space = words(row['rows'])
                assert space in universe
                c = lookup[space]
                assert c not in seen and int(row['aut']) == classes[c]['aut'] and row['class'] == classes[c]['class']
                seen.add(c)
            assert seen == set(range(len(classes)))
            assert int(native[-1]['mass']) == len(universe)
            evidence['oracle'].append({'n': n, 'labelled_spaces': len(universe), 'class_count': len(classes),
                                      'classes': classes, 'wall_seconds': time.monotonic()-t,
                                      'set_comparison': 'PASS: complete, no duplicate native orbit, all native groups/classifications agree'})
            save()
        evidence['negative_fixtures'] = []
        rng = random.Random(110861)
        found_fsd = found_nonfsd = False
        for n in (5, 6):
            odds = [x for x in range(1 << n) if x.bit_count() & 1]
            for _ in range(32):
                cols = [1 << i for i in range(n)] + [rng.choice(odds) for _ in range(n-1)]
                last = 0
                for c in cols:
                    last ^= c
                cols.append(last)
                rows = [sum(((c >> i) & 1) << j for j, c in enumerate(cols)) for i in range(n)]
                d = dual(rows, 2*n)
                if hist(rows, 2*n) != hist(d, 2*n) and not found_nonfsd:
                    expected_type = 4
                    found_nonfsd = True
                elif n == 5 and not found_fsd and not information_set_equivalent(rows, d, n):
                    expected_type = 3
                    found_fsd = True
                else:
                    continue
                row = json.loads(call(['classify', n, *rows], label=f'independent_negative_type{expected_type}').stdout)
                assert row['class'] == expected_type
                evidence['negative_fixtures'].append({'n': n, 'rows': rows, 'class': expected_type,
                                                      'oracle': 'unequal histograms' if expected_type == 4 else 'exhaustive information-set equivalence rejection'})
                save()
            if found_fsd and found_nonfsd:
                break
        assert found_fsd and found_nonfsd
        b = json.loads(call(['bounds']).stdout)
        assert b['mass_bits'] == 102 and b['trial_bits'] == 116 and b['wide_serialization'] is True
        for n in (10, 11):
            rows = [(1 << i) | (1 << (n+i)) for i in range(n)]
            row = json.loads(call(['classify', n, *rows], label=f'max_boundary_positive_scale_n{n}').stdout)
            assert row['class'] == 1 and int(row['aut']) == (1 << n)*math.factorial(n)
        mixed = [3, 5, 57] + [(1 << (6+i)) | (1 << (14+i)) for i in range(8)]
        row = json.loads(call(['classify', 11, *mixed], label='n11_nonselfdual_isodual_witness_path').stdout)
        assert row['class'] == 2
        maximum_record = bytes.fromhex(row['record_hex'])
        assert len(maximum_record) == 128 and hashlib.sha256(maximum_record[:96]).digest() == maximum_record[96:]
        maximum_rows = list(struct.unpack_from('<11I', maximum_record, 8))
        maximum_map = maximum_record[52:74]
        assert sorted(maximum_map) == list(range(22))
        assert {sum(((w >> i) & 1) << maximum_map[i] for i in range(22)) for w in words(maximum_rows)} == set(words(dual(maximum_rows, 22)))
        with tempfile.TemporaryDirectory(prefix='a110861-validation-') as tmp:
            temp = Path(tmp)
            def init(name, n=5):
                path = temp/name
                call(['init', path, n, 64*1024**2], label='init_'+name)
                return path
            def advance(path, workers=1, steps=10**12, expected=0, env=None, seconds=10):
                p = call(['next', path, seconds, workers, steps], expected=expected, env=env, timeout=min(60, seconds+5))
                return json.loads(p.stdout) if p.stdout.strip() else None
            known = [None, 0, 0, 1, 3, 8, 20, 67, 331]
            evidence['replay'] = []
            for n in range(1, 9):
                path = init(f'replay{n}', n)
                result = advance(path, seconds=50 if n == 8 else 10)
                assert result['status'] == 'COMPLETE' and int(result['a']) == known[n]
                verified = json.loads(call(['verify', path], timeout=30, label=f'native_verify_n{n}').stdout)
                assert verified == result
                positive = verify_positive_file(path)
                evidence['replay'].append({'n': n, 'result': result, 'independent_positive_audit': positive})
                save()
            serial = init('serial')
            parallel = init('parallel')
            segmented = init('segmented')
            a = advance(serial)
            bb = advance(parallel, workers=4)
            c = None
            for _ in range(30):
                c = advance(segmented, workers=2, steps=23)
                if c['status'] == 'COMPLETE':
                    break
            assert c['status'] == 'COMPLETE'
            scientific = ('n', 'tried', 'accepted', 'ambient', 'self_dual', 'formally_self_dual', 'a', 'mass', 'expected_mass')
            assert all(a[k] == bb[k] == c[k] for k in scientific)
            positive_sets = []
            for path in (serial, parallel, segmented):
                call(['verify', path])
                verify_positive_file(path)
                raw = (path/'codes.bin').read_bytes()
                positive_sets.append({raw[i:i+128] for i in range(0, len(raw), 128)})
            assert positive_sets[0] == positive_sets[1] == positive_sets[2]
            evidence['parallel_segment_equivalence'] = 'PASS: scientific counters and exact positive-record sets; backend cache-call/commit counts intentionally depend on segmentation.'
            chunks = temp/'chunks'
            shutil.copytree(serial, chunks)
            protected = {x.name: sha(x) for x in chunks.iterdir()}
            v = json.loads(call(['verify', chunks, 1], label='verification_chunk_one').stdout)
            assert v['verification'] == 'INCOMPLETE' and v['verified_records'] == 1
            v = json.loads(call(['verify', chunks, 2], label='verification_chunk_two').stdout)
            assert v['verified_records'] == 3
            with (chunks/'audit.tsv').open('ab') as f:
                f.write(b'uncommitted audit receipt')
            v = json.loads(call(['verify', chunks, 3], label='verification_chunk_tail_recovery').stdout)
            assert v['verified_records'] == 6
            call(['verify', chunks, 1], expected=2, env={'A110861_FAULT': 'BACKEND'}, label='verification_error_preserves_previous_chunks')
            v = json.loads(call(['verify', chunks, 2], label='verification_chunk_complete').stdout)
            assert v['verification'] == 'COMPLETE' and v['verified_records'] == v['total_records'] == 8
            assert all(sha(chunks/name) == digest for name, digest in protected.items())
            call(['verify', chunks], label='full_audit_after_chunked_audit')
            resumed_audit = temp/'resumed_audit'
            shutil.copytree(serial, resumed_audit)
            call(['verify', resumed_audit, 2], expected=93, env={'A110861_FAULT': 'CRASH_AUDIT'}, label='verification_receipt_crash')
            v = json.loads(call(['verify', resumed_audit, 2], label='verification_receipt_crash_recovery').stdout)
            assert v['verified_records'] == 2
            raw = bytearray((resumed_audit/'audit.tsv').read_bytes())
            raw[20] ^= 1
            (resumed_audit/'audit.tsv').write_bytes(raw)
            call(['verify', resumed_audit, 1], expected=2, label='verification_receipt_corruption')
            for event, code in [('CRASH_CODES', 90), ('CRASH_UNITS', 91), ('CRASH_JOURNAL', 92), ('BACKEND', 2), ('IOERROR', 2)]:
                path = init(event.lower())
                advance(path, expected=code, env={'A110861_FAULT': event})
                assert not (path/'result.json').exists()
                restored = advance(path)
                assert restored['status'] == 'COMPLETE' and int(restored['a']) == 8
                call(['verify', path])
                verify_positive_file(path)
            short = init('short')
            assert int(advance(short, env={'A110861_FAULT': 'SHORT'})['a']) == 8
            call(['verify', short])
            for sig in (signal.SIGTERM, signal.SIGKILL):
                path = init('signal_'+str(sig), 8)
                t = time.monotonic()
                process = subprocess.Popen([str(exe), 'next', str(path), '3', '4', str(10**12)],
                                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                time.sleep(0.05)
                if sig == signal.SIGTERM:
                    call(['next', path, 1, 1, 1], expected=2, label='exclusive_lock_contention')
                process.send_signal(sig)
                stdout, stderr = process.communicate(timeout=8)
                elapsed = time.monotonic()-t
                charged += elapsed
                evidence['tests'].append({'label': 'asynchronous_'+str(sig), 'returncode': process.returncode,
                                          'stdout': stdout, 'stderr': stderr, 'wall_seconds': elapsed,
                                          'pass': process.returncode == (0 if sig == signal.SIGTERM else -signal.SIGKILL)})
                save()
                assert evidence['tests'][-1]['pass']
                time.sleep(0.05)  # Let kernel parent-death delivery close inherited worker locks.
                resumed = advance(path, steps=1)
                assert resumed['status'] == 'INCOMPLETE'
                call(['verify', path])
            terminal = init('terminal', 3)
            master, slave = pty.openpty()
            try:
                call(['next', terminal, 2, 2, 1000], stdin=slave, timeout=5, label='pty_no_input')
            finally:
                os.close(slave)
                os.close(master)
            call(['verify', terminal])
            maximum = temp/'maxparams'
            call(['init', maximum, 1, (1 << 63)-1], label='maximum_quota_parameter')
            call(['next', maximum, 3500, 4, 10**12], timeout=5, label='maximum_invocation_parameters_on_tiny_complete_domain')
            call(['verify', maximum])
            v = json.loads(call(['verify', maximum, 1], label='empty_positive_set_chunk_audit').stdout)
            assert v['verification'] == 'COMPLETE' and v['total_records'] == 0
            for value in ('0', '3501', '+2'):
                call(['verify', maximum], env={'A110861_STEP_SECONDS': value}, expected=2, label='invalid_step_budget')
            call(['next', maximum, 1, 1, 1], env={'A110861_STEP_SECONDS': '3500'}, label='maximum_step_budget')
            # Existing roots, malformed calls and upper boundaries fail closed.
            call(['init', serial, 5, 1048576], expected=2, label='no_clobber')
            for args in (['init', temp/'invalid', 0, 1048576], ['init', temp/'invalid', 12, 1048576],
                         ['init', temp/'invalid', '-1', 1048576], ['init', temp/'invalid', '+5', 1048576],
                         ['init', temp/'invalid', ' 5', 1048576], ['next', serial, 1, 0, 1],
                         ['next', serial, 1, 5, 1], ['next', serial, 3501, 1, 1],
                         ['next', serial, 1, 1, 0], ['next', serial, 1, 1, 1, 'extra'],
                         ['audit', 5], ['bounds', 'extra'], ['unknown']):
                call(args, expected=2, label='invalid_cli')
            boundary = init('boundary11', 11)
            first = advance(boundary, workers=1, steps=1)
            assert first['status'] == 'INCOMPLETE' and first['tried'] == '1' and first['ambient'] == '0'
            call(['verify', boundary])
            call(['verify', boundary, 1], expected=2, label='chunk_audit_requires_complete_generation')
            for name in ('journal.tsv', 'codes.bin', 'units.bin', 'result.json'):
                path = temp/('corrupt_'+name.replace('.', '_'))
                shutil.copytree(serial, path)
                p = path/name
                raw = bytearray(p.read_bytes())
                assert raw
                raw[len(raw)//2] ^= 1
                p.write_bytes(raw)
                before = {x.name: sha(x) for x in path.iterdir()}
                call(['verify', path], expected=2, label='corrupt_'+name)
                assert before == {x.name: sha(x) for x in path.iterdir()}
            for replacement in ('0', '-5', '12', '184467440737095516160000', '5.0'):
                path = temp/('plan_'+replacement.replace('.', '_'))
                shutil.copytree(serial, path)
                p = path/'plan.json'
                p.write_text(p.read_text().replace('"n":5', '"n":'+replacement))
                before = {x.name: sha(x) for x in path.iterdir()}
                call(['verify', path], expected=2, label='malformed_plan_number')
                assert before == {x.name: sha(x) for x in path.iterdir()}
            tail = temp/'tail'
            shutil.copytree(serial, tail)
            with (tail/'codes.bin').open('ab') as f:
                f.write(b'uncommitted')
            with (tail/'units.bin').open('ab') as f:
                f.write(b'uncommitted')
            with (tail/'journal.tsv').open('ab') as f:
                f.write(b'partial')
            call(['verify', tail], expected=2, label='read_only_tail_rejection')
            assert int(advance(tail)['a']) == 8
            call(['verify', tail])
            # A corrupt derived cache is rebuilt by scanning the intact journal.
            path = temp/'cache'
            shutil.copytree(serial, path)
            (path/'state.json').write_text('invalid derived cache\n')
            assert int(advance(path)['a']) == 8
            call(['verify', path])
            # Deliberately synthetic, valid zero-progress checkpoint history.
            # This is a quota fault fixture, not a claimed enumeration history.
            quota = temp/'quota'
            call(['init', quota, 8, 1048576], label='quota_fixture_init')
            advance(quota, steps=1)
            original_row = (quota/'journal.tsv').read_text().splitlines()[-1].split('\t')
            snapshot = (quota/'units.bin').read_bytes()[-512:]
            seq, uid = int(original_row[0]), int(original_row[1])
            chain = original_row[7]
            with (quota/'units.bin').open('ab') as units, (quota/'journal.tsv').open('ab') as journal:
                total = (quota/'units.bin').stat().st_size + (quota/'journal.tsv').stat().st_size
                while total < 1048576-2048:
                    prefix = f'{seq+1}\t{uid}\t{seq*512}\t0\t{hashlib.sha256(b"").hexdigest()}\t{snapshot[480:].hex()}\t{chain}\t'
                    chain = hashlib.sha256(prefix.encode()).hexdigest()
                    line = (prefix+chain+'\n').encode()
                    units.write(snapshot)
                    journal.write(line)
                    seq += 1
                    total += 512+len(line)
            call(['next', quota, 5, 1, 1], expected=2, label='synthetic_quota_exhaustion')
            assert not (quota/'result.json').exists()
            call(['verify', quota], label='quota_failure_preserves_valid_prefix')
        evidence['status'] = 'PASS'
    except BaseException as error:
        evidence['status'] = 'FAIL'
        evidence['error'] = repr(error)
        save()
        raise
    evidence['completed_at_utc'] = datetime.now(timezone.utc).isoformat()
    save()
    print(json.dumps({'status': evidence['status'], 'tests': len(evidence['tests']),
                      'native_wall_seconds': charged, 'receipt': str(output)}, indent=2))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, default=ROOT/'src/a110861')
    parser.add_argument('--output', type=Path, default=ROOT/'check/suite.json')
    parser.add_argument('--verify', type=Path)
    args = parser.parse_args()
    if args.verify:
        print(json.dumps(verify_positive_file(args.verify), indent=2))
    else:
        suite(args.exe, args.output)
