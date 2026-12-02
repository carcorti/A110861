# Canonical offline build for A110861. Copyright (c) 2026 Carlo Corti.
CC = gcc
CFLAGS = -O3 -g -std=c17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Wformat=2 -Wstrict-prototypes -Werror
CPPFLAGS =
LDLIBS = -lcrypto -lm
DEP = .dep
OUT = ../check/suite.json

.DELETE_ON_ERROR:
.PHONY: all clean test
all: a110861

$(DEP)/nauty.a: ../reference/nauty.tgz
	python3 -c 'import hashlib,pathlib; p=pathlib.Path("../reference/nauty.tgz"); assert hashlib.sha256(p.read_bytes()).hexdigest()=="9fc4edae04f88a0f5883985be3b39cf7f898fd6cc96e96b9ee25452743cc1b5b"'
	mkdir -p $(DEP)
	tar -xzf ../reference/nauty.tgz -C $(DEP) --strip-components=1
	cd $(DEP) && ./configure --disable-tls CFLAGS='-O2 -DWORDSIZE=64' > config.log.txt
	cd $(DEP) && $(CC) -O2 -DWORDSIZE=64 -c nauty.c nautil.c naugraph.c schreier.c naurng.c
	cd $(DEP) && ar cr nauty.a nauty.o nautil.o naugraph.o schreier.o naurng.o
	python3 -c 'from pathlib import Path; p=Path(".dep"); keep={"nauty.a","nauty.h","COPYRIGHT","config.log.txt"}; import shutil; [(shutil.rmtree(x) if x.is_dir() else x.unlink()) for x in p.iterdir() if x.name not in keep]'

$(DEP)/nauty.h: $(DEP)/nauty.a
	test -f $@

a110861: a110861.c Makefile $(DEP)/nauty.a $(DEP)/nauty.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -DWORDSIZE=64 -isystem $(DEP) \
	  -DSOURCE_SHA='"$(shell sha256sum a110861.c | cut -d" " -f1)"' \
	  -DMAKE_SHA='"$(shell sha256sum Makefile | cut -d" " -f1)"' \
	  -DBACKEND_SHA='"$(shell sha256sum $(DEP)/nauty.a | cut -d" " -f1)"' \
	  a110861.c $(DEP)/nauty.a $(LDLIBS) -o $@

clean:
	rm -f a110861

test: a110861
	python3 ../check/validate.py --exe ./a110861 --output $(OUT)
