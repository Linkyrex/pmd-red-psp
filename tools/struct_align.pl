#!/usr/bin/perl -0777p
# The game expects the GBA compiler's rule that every struct and union is
# aligned and padded to 4 bytes. ARM GCC has -mstructure-size-boundary=32 for
# it, MIPS GCC has nothing: so every definition in the preprocessed source gets
# an aligned(4) attribute. Definitions that already carry an attribute (the
# packed ones) are left alone, as the ARM switch does.
s/\b(struct|union)\b((?:\s+[A-Za-z_]\w*)?\s*\{)/$1 __attribute__((aligned(4)))$2/g;
