#!/usr/bin/env python3
"""Reviewer's own exhaustive oracle for X_n, n<=5 (no author code, no nauty).

Parametrisation (different from validate.py): a code in X_n is <1> (+) U where
U = C cap {x : x_{L-1} = 0} is an (n-1)-subspace of the even vectors supported on
coordinates 0..L-2.  U is enumerated through RREF coefficient matrices over the
adjacent-pair basis e_i+e_{i+1} (i=0..L-3) of that even space.
Orbits: BFS under the generators (0 1) and the L-cycle of S_L.
"""
import itertools, math, sys
from collections import deque

def span(rows):
    s = [0]
    for r in rows:
        s += [w ^ r for w in s]
    return s

def key(rows):
    return frozenset(span(rows))

def rref_subspaces(d, k):
    for piv in itertools.combinations(range(d), k):
        free = [(i, j) for i, p in enumerate(piv) for j in range(p + 1, d) if j not in piv]
        for m in range(1 << len(free)):
            rows = [1 << p for p in piv]
            for b, (i, j) in enumerate(free):
                if m >> b & 1:
                    rows[i] |= 1 << j
            yield rows

def perm_word(w, p):
    return sum(1 << p[i] for i in range(len(p)) if w >> i & 1)

def run(n):
    L = 2 * n; one = (1 << L) - 1
    basis = [(1 << i) | (1 << (i + 1)) for i in range(L - 2)]  # even space on coords 0..L-2
    universe = set()
    for coeff in rref_subspaces(L - 2, n - 1):
        U = [0] * len(coeff)
        for t, c in enumerate(coeff):
            for j in range(L - 2):
                if c >> j & 1:
                    U[t] ^= basis[j]
        S = key([one] + U)
        assert len(S) == 1 << n and all(bin(w).count('1') % 2 == 0 for w in S)
        universe.add(S)
    gens = [[1, 0] + list(range(2, L)), [(i + 1) % L for i in range(L)]]
    seen = {}; reps = []
    for S in universe:
        if S in seen:
            continue
        cid = len(reps); orbit = {S}; q = deque([S])
        while q:
            T = q.popleft()
            for g in gens:
                I = frozenset(perm_word(w, g) for w in T)
                if I not in orbit:
                    orbit.add(I); q.append(I)
        for T in orbit:
            seen[T] = cid
        reps.append((S, len(orbit)))
    out = dict(ambient=len(reps), sd=0, fsd=0, iso=0, mass=0, aut=[])
    for S, size in reps:
        D = frozenset(v for v in range(1 << L) if all(bin(v & c).count('1') % 2 == 0 for c in S))
        assert len(D) == 1 << n
        h = sorted(bin(w).count('1') for w in S); hd = sorted(bin(w).count('1') for w in D)
        out['mass'] += size
        if S == D:
            out['sd'] += 1; out['fsd'] += 1
        elif h == hd:
            out['fsd'] += 1
            if seen[D] == seen[S]:
                out['iso'] += 1
        out['aut'].append(math.factorial(L) // size)
    out['labelled'] = len(universe)
    return out

if __name__ == '__main__':
    for n in range(1, int(sys.argv[1]) + 1):
        r = run(n)
        print(f"n={n}: labelled={r['labelled']} mass={r['mass']} ambient={r['ambient']} sd={r['sd']} "
              f"fsd_incl={r['fsd']} A110859={r['fsd']-r['sd']} A110861={r['iso']} aut_multiset={sorted(r['aut'])[:12]}{'...' if r['ambient']>12 else ''}")
