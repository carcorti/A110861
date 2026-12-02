# A110861: even binary isodual codes of length 20

Carlo Corti · December 2026. Software release v1.0.2.
The package includes the final manuscript source and PDF, the exact census
data and the programs needed for bounded verification and reproduction.
Repository: https://github.com/carcorti/A110861 .
Release: https://github.com/carcorti/A110861/releases/tag/v1.0.2 .
Zenodo release series: https://doi.org/10.5281/zenodo.24757939 .
The series DOI follows the latest deposit; each deposited version has its own
DOI. No OEIS submission is implied.

A110861 counts coordinate-permutation classes of even binary linear codes of
length `2n` that are isodual and are not self-dual. The canonical table covers
`n=1..10`: `0, 0, 1, 3, 8, 20, 67, 331, 2515, 40290`.
The archived OEIS prefix ends at `n=8`. Han (2012) supplies the prior
length-18 inclusive count `2524`, including `9` self-dual classes, hence
`a(9)=2515`. The native length-20 census gives `a(10)=40290` and the auxiliary
A110859 value `2262420-16=2262404`. No result at `n=11` is asserted.

The full length-20 census visits `10219448` ambient classes and has labeled
mass `8339787869494479328087443 = [18 choose 9]_2`. Its positive catalog has
`40290` records. The result relies on the native traversal and its predicates.
Mass agreement is a consistency check. Positive membership/witness audits
do not certify absence of missing classes, independently establish
inequivalence, or independently check automorphism orders. The supplemental
canonical-key comparison reuses the production graph backend.

The producer uses fixed-dimension canonical augmentation from a systematic
identity generator, with odd-column orbits, invariant canonical deletion and
a forced final parity column. Colored graphs built from complete weight layers
through spanning rank are canonicalized with nauty. Every final ambient class
contributes to the exact orbit mass before the self-duality, weight-enumerator
and dual-equivalence filters. Counters use checked unsigned 128-bit integers;
parallelism uses up to four worker processes.

## Files and provenance

| Path | Essential role |
| --- | --- |
| `src/a110861.c`, `src/Makefile` | Exact reviewed and executed C17 source and build recipe; unchanged bytes |
| `figures/a3count.png` | Author-selected supplementary illustration; preserved original PNG |
| `paper/A110861.tex` | Final monolithic English manuscript; inline bibliography; self-contained scientific source |
| `paper/A110861.pdf` | Matching compiled manuscript, included in the checksum inventory |
| `.gitignore` | Generated TeX/Python/build artifacts excluded; delivered PDF remains tracked |
| `data/b110861.txt` | Canonical contiguous `n a(n)` table, one terminal blank line |
| `data/ref8.txt` | Historical OEIS prefix, expressly limited to `n=1..8` |
| `data/a110861.txt` | Documentary census table at `n=9,10`; column definitions are in its comments |
| `data/n09.tgz`, `data/n10.tgz` | Lossless original positive catalogs; each archive contains only `codes.bin` |
| `data/han.tsv` | 227 factual rows transcribed from Han's Tables 3 and 4: `a b N_FSD N_ISO N_SD`, inclusive counts |
| `runs/n09`, `runs/n10` | Small original result, plan, executable binding, final checkpoint cache, native audit intervals and independent validation receipts |
| `check/validate.py` | Frozen Python algebra, complete independent orbit-set oracle through `n=4`, native test suite and original full-state verifier |
| `check/checkpos.py` | Exact original independent positive-audit helper, relocated from `runbooks/`; unchanged root resolution |
| `check/catalog.py` | Exact original distance/hull/weight-enumerator analysis and small/sample cross-checks |
| `check/distinct.c`, `check/witness.py` | Exact runnable sources extracted from the round-02 supplemental audit; orthogonality, seven extremal signatures, and native canonical-key distinctness |
| `check/han.py` | Original Han multiplicity calculation, with public table/PDF input routing; independently rerun after extraction |
| `check/oracle.py` | Unchanged additional exhaustive Python orbit oracle supplied during manuscript review, supports `n<=5` |
| `evidence` | Compact original observations, not substitute validators: final source test/tool receipts, census reconciliation, final audits, catalog analysis and supplemental result |
| `evidence/ops.tgz` | Exact original 21 operation call/completion pairs; 42 members; original timings and commands |
| `verify.py` | Public integrity, restoration, bounded checks, fresh build and analysis driver; packaging-stage orchestration, not the historical producer |
| `checks.sha256` | Exact payload inventory and SHA-256 digests, excluding itself |
| `LICENSE`, `CITATION.cff` | Existing MIT license, preserved byte for byte; citation metadata |

The final cache `state.json` contains the last five completed root snapshots;
it does not replace the full transaction history. Receipts retain original paths,
program hashes and diagnostic commands as history. A path mentioned there does
not promise that its target is in this package. The public reproduction routes
below require only this payload and the explicit external dependencies.

The final manuscript uses the release-series DOI and is supplied as both
[TeX](paper/A110861.tex) and [PDF](paper/A110861.pdf).
The supplementary [a3count.png](figures/a3count.png) illustration is included
at the author's request. It is not a TeX build dependency. The other workspace
illustrations, obsolete drafts, private review conversations and transport
copies, old binaries, system libraries and operational forecasts are excluded.
The optional original-state archives (`runs/n09.tzst`,
`runs/n10.tzst`, together 123414928 bytes) remain in the local workspace.
They are unnecessary for source-based reproduction and are not uploaded here.
Their journals/snapshots expand to 637078640 bytes. Replaying those exact
transaction histories is a separate local forensic operation; the package's
historical reconciliation receipts report those checks.

Archive sizes (compressed / restored bytes): `n09.tgz` 150872 / 321920;
`n10.tgz` 2436633 / 5157120. The archive members retain exact original bytes.
Restore only into a new scratch root; normal checks do this automatically.

## Dependencies and exact source build

Use Linux/POSIX on a 64-bit platform, GCC with unsigned `__int128`, GNU make,
`ar`, a POSIX shell, tar/gzip and OpenSSL development headers/library (`libcrypto`).
Python 3.10+ suffices for the public driver; original audits used Python 3.12.3.
The original producer used GCC 13.3.0, nauty 2.9.3 with 64-bit graph words and
TLS disabled, and the unchanged strict C17 flags in `src/Makefile`.
New builds have their own executable/backend identities; they are never the
historical executable merely because the source bytes match.

Nauty is an explicitly acquired third-party build dependency. Its upstream
source/license is not covered by this project's MIT grant. Acquire the original
compressed distribution (5496724 bytes) outside the payload, then verify the
pinned SHA-256. No hidden private archive, binary, library or cache is required.
The URL is the original recorded acquisition locator; the digest is decisive.

```sh
curl --fail --location --output /tmp/nauty.tgz \
  https://users.cecs.anu.edu.au/~bdm/nauty/nauty2_9_3.tar.gz
printf '%s\n' '9fc4edae04f88a0f5883985be3b39cf7f898fd6cc96e96b9ee25452743cc1b5b  /tmp/nauty.tgz' | sha256sum --check
python3 -B verify.py --build /tmp/a861-build --nauty /tmp/nauty.tgz
```

The build destination must not exist and must be outside this package.
The driver stages the exact source/Makefile, public check sources and pinned
upstream archive under the historical `src/`, `check/`, `reference/` layout in
the new root, then invokes the original Makefile. That layout is temporary
build output, outside the short-name publication tree. Compile flags, linkage,
numerical implementation, source and Makefile bytes are unchanged.
The expanded upstream distribution alone occupies about 100 MB during build;
the canonical build removes its unneeded expanded files afterward.

## Bounded verification

Run from this package root, or call `verify.py` by its absolute path from any
working directory. Python assertions must be enabled: do not use `-O` or
`PYTHONOPTIMIZE`. No command silently starts a length-20 census.

```sh
python3 -B verify.py
python3 -B verify.py --full --tex --nauty /tmp/nauty.tgz
```

The default command verifies the exact inventory, every archive member,
all 42805 positive-record hashes, canonical table regeneration, independent
Gaussian masses, original receipt digests and 16 deterministic independent
membership/duality samples per catalog. It rejects missing, modified,
unexpected and symlink payload files. Only a root `.git/` metadata directory
is exempt. This is a bounded package check, not a new complete census.

`--full` verifies every positive independently (42805 records), builds a fresh
producer, compares complete native orbit sets, classifications and group orders
with the independent oracle at `n=1..4`, and performs fresh small traversals and
native/full-state Python verification at those same lengths. It regenerates
all distance/hull summaries, compares 212 Han weight-enumerator multiplicities,
and repeats full positive-catalog canonical-key distinctness and the seven-code
extremal signature/orthogonality checks. Native automorphism fields remain
inherited from the original audit, rather than a second independent group oracle.
Expect roughly one to several minutes for full checks, depending on hardware.
Scratch directories are removed on success or failure. A nonzero exit means
failure; inspect the diagnostic and stop.

`--tex` uses three `pdflatex -draftmode` passes and fails on unresolved
references or layout warnings. It requires TeX Live with the packages listed
in the manuscript. It generates no PDF. The paper has no external images,
`.bib`, BibTeX, scientific `input` or `include` dependencies.

To restore the catalogs and their small metadata for direct analysis:

```sh
python3 -B verify.py --restore /tmp/a861-data
cd /tmp/a861-data
python3 -B /absolute/path/to/package/check/han.py
```

Restoration requires a new external destination and never overwrites it.
`check/han.py` accepts the locally acquired original Han PDF as an optional
argument; it then uses Poppler `pdftotext -layout` to compare all 227 source
rows before the same calculation. The published package uses the audited
factual transcription. No third-party paper PDF is redistributed.
For the original complete native test suite, use the staged build:
`make -C /tmp/a861-build/src test`. Its recorded historical result is
`evidence/suite.json`; packaging does not repeat all compiler/sanitizer,
persistence and interruption diagnostics. Those original diagnostic observations
are historical reports; their complete diagnostic environment is not offered
as a separately replayable suite in this payload. `check/validate.py --verify` and
`check/checkpos.py` in their full-state modes require a newly generated complete
run (including journals/snapshots), not just restored positive catalogs.

## Full sequence reproduction (expensive, not a packaging check)

The fresh executable supports `n=1..11`; this is a software range. Reproduce
only the reported `n=9` and `n=10` results here. Choose a new run directory on a
filesystem with at least 1 GB free. Example for the length-20 result:

```sh
/tmp/a861-build/src/a110861 init /tmp/a861-n10 10 750000000
/tmp/a861-build/src/a110861 next /tmp/a861-n10 3300 4 1000000000000
```

Inspect the JSON after each `next`. If `status` is `INCOMPLETE`, repeat the
same `next` command; stop on any nonzero exit, worker error or identity failure.
Never initialize an existing directory. Never delete or edit committed files
between invocations. `A110861_STEP_SECONDS` defaults to 30. Each segment uses
up to four processes and is bounded at 3300 seconds, with durable checkpoints;
synchronous I/O/closure can overrun the nominal budget. On the recorded AMD
Ryzen 9 7940HS/Linux Mint 22.3 host the 16 generation sessions totaled about
51425 seconds (14 hours 17 minutes), excluding pauses. This is a historical
measurement, not a new-host time guarantee. The native worker address-space
limit is 768 MiB per process. Original committed data used about 639 MB;
capacity/quota are separate from physical free-space requirements.

After `COMPLETE`, with `a=40290`, `ambient=10219448`, `self_dual=16`,
`formally_self_dual=2262420` and the stated mass:

```sh
/tmp/a861-build/src/a110861 verify /tmp/a861-n10
python3 -B /tmp/a861-build/check/validate.py --verify /tmp/a861-n10
python3 -B /tmp/a861-build/check/checkpos.py /tmp/a861-n10 3300
```

The last command must report `COMPLETE`; an `INCOMPLETE` progress receipt
requires another invocation. Original catalog byte order depends on scheduling,
so a new full census need not reproduce the original `codes.bin` SHA-256.
Compare scientific counters and validated class sets. For `n=9`, substitute
`9`, a new run path and quota `200000000`; expected `a=2515`, `ambient=83820`,
`FSD=26568`, `SD=9`, mass `63379954960524853651`.
The original negative verdicts and full ambient accounting have not been
independently exhaustively regenerated at `n=10` during packaging.

## Build the manuscript PDF

The delivered PDF was compiled from paper/A110861.tex with pdfLaTeX and TeX
Live, using the packages listed in the source. It has no external figure,
scientific input/include or bibliography-file dependencies. To rebuild from
the package root in a fresh external directory:

~~~sh
a861_paper_dir=$(mktemp -d /tmp/a861-paper-XXXXXX)
export SOURCE_DATE_EPOCH=1796169600
export FORCE_SOURCE_DATE=1
pdflatex -halt-on-error -interaction=nonstopmode -output-directory "$a861_paper_dir" paper/A110861.tex
pdflatex -halt-on-error -interaction=nonstopmode -output-directory "$a861_paper_dir" paper/A110861.tex
pdflatex -halt-on-error -interaction=nonstopmode -output-directory "$a861_paper_dir" paper/A110861.tex
printf '%s\n' "$a861_paper_dir/A110861.pdf"
~~~

The resulting A110861.pdf is in the printed directory. The fixed build epoch
corresponds to 2 December 2026 UTC. Check the last log for warnings and confirm
that references have settled. The public --tex option is a separate three-pass
draft-mode syntax check; the delivered PDF itself is protected by checks.sha256.
Generated auxiliaries are not part of the publication payload.

## Attribution, citation and limits

Han, *Classification of binary formally self-dual even codes of length 18*,
J. Chungcheong Math. Soc. 25 (2012), 633–642:
https://koreascience.kr/article/JAKO201218955784520.page .
The factual table transcription and exact published comparisons are attributed
to this work. The seven length-20 distance-6 classes reproduce the already
classified extremal family of Fields, Gaborit, Huffman and Pless (2001).
Full references and the AI-use disclosure are in the manuscript. The additional
`check/oracle.py` was supplied by Claude during manuscript review; the retained
supplemental scripts are audit tools, not an independently reviewed producer.
`verify.py` and the extracted input adapter were prepared during packaging.

Public repository: https://github.com/carcorti/A110861 .
Zenodo release-series DOI: https://doi.org/10.5281/zenodo.24757939 .
Use CITATION.cff for the software and article citation metadata. The concept
DOI identifies the series; release-specific records identify fixed deposited
bytes. Actual GitHub and Zenodo downloads require separate release verification.
