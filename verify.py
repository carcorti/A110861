#!/usr/bin/env python3
"""Fail-closed local package checks; all generated files live outside the payload."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parent
NAUTY = '9fc4edae04f88a0f5883985be3b39cf7f898fd6cc96e96b9ee25452743cc1b5b'


def need(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def js(path):
    return json.loads(path.read_text())


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    obj = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(obj)
    return obj


def inventory():
    expected = {}
    for line in (ROOT / 'checks.sha256').read_text().splitlines():
        digest, name = line.split('  ', 1)
        p = PurePosixPath(name)
        need(len(digest) == 64 and not p.is_absolute() and '..' not in p.parts
             and name not in expected, 'Invalid checksum manifest')
        expected[name] = digest
    found = set()
    allowed_dirs = {str(p) for name in expected for p in PurePosixPath(name).parents
                    if str(p) != '.'}
    for directory, dirs, files in os.walk(ROOT, followlinks=False):
        base = Path(directory)
        if base == ROOT and '.git' in dirs:
            need(not (base / '.git').is_symlink(), 'Symlink metadata')
            dirs.remove('.git')
        for name in dirs + files:
            p = base / name
            rel = p.relative_to(ROOT).as_posix()
            need(not p.is_symlink(), 'Symlink in payload: ' + rel)
            if p.is_dir():
                need(rel in allowed_dirs, 'Unexpected directory: ' + rel)
            else:
                found.add(rel)
    need(found == set(expected) | {'checks.sha256'},
         'Missing/unexpected payload: ' + str(sorted(found ^ (set(expected) | {'checks.sha256'}))))
    for name, digest in expected.items():
        need(sha((ROOT / name).read_bytes()) == digest, 'Changed payload: ' + name)
    return len(found)


def members(path):
    """Read and validate the complete archive before any extraction."""
    answer = {}
    with tarfile.open(path, 'r:gz') as archive:
        for member in archive:
            p = PurePosixPath(member.name)
            need(member.isfile() and not p.is_absolute() and '..' not in p.parts
                 and '\\' not in member.name and member.name not in answer,
                 'Unsafe/duplicate archive member')
            data = archive.extractfile(member).read()
            need(len(data) == member.size, 'Truncated archive member')
            answer[member.name] = data
    return answer


def gaussian(m, k):
    row = [1] + [0] * k
    for i in range(1, m + 1):
        row = [1] + [row[j] + (1 << (i-j)) * row[j-1] if j <= i else 0
                     for j in range(1, k+1)]
    return row[k]


def afile():
    lines = ['# A110861 supporting census counters. Carlo Corti, December 2026.',
             '# n length ambient FSD_incl SD isodual_excl isodual_incl FSD_excl labeled_mass',
             '# n=9 reproduces Han (2012); n=10 is the native length-20 census.',
             '# FSD_excl is A110859(n). isodual_excl is A110861(n).',
             '# Positive catalogs validate witnesses; they do not prove negative coverage.']
    for n in (9, 10):
        r = js(ROOT / f'runs/n{n:02}/result.json')
        fsd, sd, a = (int(r[k]) for k in ('formally_self_dual', 'self_dual', 'a'))
        lines.append(' '.join(map(str, [n, 2*n, int(r['ambient']), fsd, sd, a,
                                       a+sd, fsd-sd, int(r['mass'])])))
    return ('\n'.join(lines) + '\n\n').encode()


def data_checks(work, full):
    algebra = load('algebra', ROOT / 'check/validate.py')
    shutil.copytree(ROOT/'data', work/'data', ignore=shutil.ignore_patterns('*.tgz'))
    raw = (ROOT / 'data/b110861.txt').read_bytes()
    need(raw.endswith(b'\n\n') and not raw.endswith(b'\n\n\n') and b'\r' not in raw,
         'b-file framing')
    expected = [0, 0, 1, 3, 8, 20, 67, 331, 2515, 40290]
    need(raw == (''.join(f'{i} {a}\n' for i, a in enumerate(expected, 1)) + '\n').encode(),
         'Canonical b-file')
    baseline = (ROOT / 'data/ref8.txt').read_text().splitlines()
    need([tuple(map(int, x.split())) for x in baseline if x] == list(enumerate(expected[:8], 1)),
         'Historical OEIS prefix')
    need((ROOT / 'data/a110861.txt').read_bytes() == afile(), 'a-file regeneration')
    report = {}
    for n in (9, 10):
        source = ROOT / f'runs/n{n:02}'
        r, valid = js(source / 'result.json'), js(source / 'valid.json')
        need(r['status'] == 'COMPLETE' and int(r['a']) == expected[n-1], 'Census result')
        need(int(r['mass']) == int(r['expected_mass']) == gaussian(2*n-2, n-1), 'Gaussian mass')
        need(sha((source / 'result.json').read_bytes()) == valid['generation']['result.json'], 'Result provenance')
        for name in ('plan.json', 'bind.json'):
            need(sha((source / name).read_bytes()) == valid['generation'][name], 'Run input provenance')
        for receipt, field in [('indep.json', 'independent_receipt_sha256'), ('audit.tsv', 'native_audit_sha256')]:
            need(sha((source / receipt).read_bytes()) == valid[field], 'Audit receipt identity')
        independent = js(source / 'indep.json')
        proof = independent.pop('proof_sha256')
        need(proof == sha(json.dumps(independent, sort_keys=True, separators=(',', ':')).encode()), 'Audit proof digest')
        need(independent['status'] == 'COMPLETE' and independent['verified_records'] == int(r['a']), 'Independent coverage receipt')
        packed = members(ROOT / f'data/n{n:02}.tgz')
        need(set(packed) == {'codes.bin'}, 'Catalog archive inventory')
        payload = packed['codes.bin']
        need(sha(payload) == valid['generation']['codes.bin'] and len(payload) == 128 * int(r['a']), 'Catalog identity')
        root = work / f'runs/n{n:02}'
        shutil.copytree(source, root)
        (root / 'codes.bin').write_bytes(payload)
        total = len(payload) // 128
        chosen = set(range(total)) if full else {i*(total-1)//15 for i in range(16)}
        for i in range(total):
            rec = payload[128*i:128*(i+1)]
            need(rec[:2] == bytes((n, 1)) and sha(rec[:96]) == rec[96:].hex(), 'Record identity')
            if i not in chosen:
                continue
            rows = struct.unpack_from(f'<{n}I', rec, 8)
            need(all(0 < x < 1 << (2*n) and x.bit_count() % 2 == 0 for x in rows), 'Generator boundary')
            words = set(algebra.words(rows))
            dual = set(algebra.words(algebra.dual(rows, 2*n)))
            perm = rec[52:52+2*n]
            need((1 << (2*n))-1 in words and words != dual and sorted(perm) == list(range(2*n)), 'Code conditions')
            need({sum(((w >> j) & 1) << perm[j] for j in range(2*n)) for w in words} == dual, 'Duality witness')
        report[n] = dict(records=total, record_hashes=total, independent_witnesses=len(chosen))
    ops = members(ROOT / 'evidence/ops.tgz')
    need(set(ops) == {f'{i:06}/{name}.json' for i in range(1,22) for name in ('call','done')}, 'Operation archive inventory')
    sessions = [json.loads(ops[f'{i:06}/done.json']) for i in range(4,20)]
    elapsed = sum(o['wall_seconds'] for o in sessions)
    need(all(o['status'] == 'OK' for o in sessions) and round(elapsed) == 51425, 'Generation timing receipts')
    need(json.loads(ops['000019/done.json'])['answer'] == js(ROOT/'runs/n10/result.json'), 'Final operation counters')
    return report


def run(args, cwd, timeout=180):
    p = subprocess.run(list(map(str, args)), cwd=cwd, text=True, capture_output=True,
                       timeout=timeout, env={**os.environ, 'PYTHONDONTWRITEBYTECODE': '1'})
    need(p.returncode == 0, f'Command failed: {args}\n{p.stdout}\n{p.stderr}')
    return p.stdout


def build(work, archive):
    archive = Path(archive).resolve()
    need(sha(archive.read_bytes()) == NAUTY, 'Pinned nauty archive hash mismatch')
    # Validate upstream archive safety before the canonical Makefile extracts it.
    with tarfile.open(archive, 'r:gz') as t:
        for m in t:
            p = PurePosixPath(m.name)
            need(not p.is_absolute() and '..' not in p.parts and p.parts[0] == 'nauty2_9_3'
                 and (m.isfile() or m.isdir()), 'Unsafe upstream source archive')
    shutil.copytree(ROOT/'src', work/'src')
    (work/'reference').mkdir()
    shutil.copyfile(archive, work/'reference/nauty.tgz')
    shutil.copytree(ROOT/'check', work/'check')
    run(['make', '-C', work/'src'], work, 180)
    return work/'src/a110861'


def full_checks(work, archive):
    exe = build(work, archive)
    algebra = load('oracle_algebra', ROOT/'check/validate.py')
    # Faithful new small-case traversals, never a length-20 census.
    for n in range(1,5):
        universe, lookup, classes = algebra.finite_oracle(n)
        native = [json.loads(x) for x in run([exe,'audit',n], work).splitlines()]
        seen = set()
        for row in native[:-1]:
            ident = lookup[algebra.words(row['rows'])]
            need(ident not in seen and row['class'] == classes[ident]['class']
                 and int(row['aut']) == classes[ident]['aut'], 'Independent orbit-set mismatch')
            seen.add(ident)
        need(seen == set(range(len(classes))) and int(native[-1]['mass']) == len(universe), 'Orbit coverage')
        new = work/f'small{n}'
        run([exe,'init',new,n,64*1024**2], work)
        result = json.loads(run([exe,'next',new,10,1,10**12], work))
        need(result['status'] == 'COMPLETE' and int(result['a']) == [0,0,1,3][n-1], 'Small traversal')
        run([exe,'verify',new], work)
        algebra.verify_positive_file(new)
    catalog = json.loads(run([sys.executable,'-B',work/'check/catalog.py'], work))
    original = js(ROOT/'evidence/catalog.json')
    need(catalog['catalogs'] == original['catalogs'], 'Catalog summary mismatch')
    run([sys.executable,'-B',work/'check/han.py'], work)
    harness = work/'distinct'
    run(['gcc','-O3','-std=c17','-DWORDSIZE=64','-I'+str(work/'src'),'-isystem',work/'src/.dep',
         '-DSOURCE_SHA="audit"','-DMAKE_SHA="audit"','-DBACKEND_SHA="audit"',
         work/'check/distinct.c',work/'src/.dep/nauty.a','-lcrypto','-lm','-o',harness], work)
    witness = json.loads(run([sys.executable,'-B',work/'check/witness.py',harness], work))
    need(witness == js(ROOT/'evidence/witness.json'), 'Supplemental witness/distinctness mismatch')
    return dict(build='PASS (fresh executable)', finite_orbit_sets='n=1..4',
                small_traversal='n=1..4', catalog_analysis='PASS', Han='212 enumerators / 2515 records',
                distinctness='Shared production graph backend', extremal='7 distinct signatures')


def tex_check(work):
    source = ROOT/'paper/A110861_v4.tex'
    for _ in range(3):
        run(['pdflatex','-draftmode','-halt-on-error','-interaction=nonstopmode',
             '-output-directory',work,source], work)
    log = (work/'A110861_v4.log').read_text()
    need(not any(x in log for x in ('LaTeX Warning:', 'Overfull', 'undefined references')), 'TeX warnings')
    return 'PASS (draftmode, no PDF generated)'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--full', action='store_true', help='All witnesses, build, small orbits and catalog analyses')
    p.add_argument('--nauty', type=Path, help='Explicit external nauty 2.9.3 source archive')
    p.add_argument('--build', type=Path, help='Create a new, persistent build root outside this package')
    p.add_argument('--tex', action='store_true', help='Compile TeX in draftmode only')
    p.add_argument('--restore', type=Path, help='Restore catalogs and matching small metadata to a new external root')
    args = p.parse_args()
    need(not sys.flags.optimize, 'Python assertions must be enabled')
    need(not (args.full or args.build) or args.nauty is not None, '--full/--build require --nauty')
    count = inventory()
    result = dict(status='PASS', files=count, scope='Local bounded package validation; no full n10 regeneration')
    with tempfile.TemporaryDirectory(prefix='a110861-public-') as tmp:
        work = Path(tmp)
        result['catalogs'] = data_checks(work, args.full)
        if args.full:
            result['full'] = full_checks(work, args.nauty)
        if args.tex:
            result['tex'] = tex_check(work)
        if args.restore:
            dest = args.restore.resolve()
            need(not dest.exists() and not dest.is_relative_to(ROOT), 'Restore requires a new external root')
            shutil.copytree(work/'runs', dest/'runs')
            shutil.copytree(ROOT/'data', dest/'data', ignore=shutil.ignore_patterns('*.tgz'))
            result['restored'] = str(dest)
    if args.build:
        dest = args.build.resolve()
        need(not dest.exists() and not dest.is_relative_to(ROOT), 'Build requires a new external root')
        dest.mkdir(parents=True)
        result['executable'] = str(build(dest, args.nauty))
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        print('FAIL: ' + str(error), file=sys.stderr)
        sys.exit(1)
