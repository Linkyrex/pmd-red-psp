#!/usr/bin/env python3
"""Compares every struct, union and enum of two builds: compare_structs.py ARM_DIR PSP_DIR

Reads the debug information of objects with the same name in both folders and
reports types whose size or member offsets differ.
"""
import os, sys
from concurrent.futures import ProcessPoolExecutor
from elftools.elf.elffile import ELFFile

TAGS = {'DW_TAG_structure_type', 'DW_TAG_union_type', 'DW_TAG_enumeration_type'}


def layouts(path):
    out = {}
    with open(path, 'rb') as f:
        elf = ELFFile(f)
        if not elf.has_dwarf_info():
            return out
        for cu in elf.get_dwarf_info().iter_CUs():
            lines = cu.dwarfinfo.line_program_for_CU(cu)
            for die in cu.iter_DIEs():
                if die.tag not in TAGS or 'DW_AT_byte_size' not in die.attributes:
                    continue
                a = die.attributes
                name = a['DW_AT_name'].value.decode() if 'DW_AT_name' in a else ''
                members = []
                for c in die.iter_children():
                    if c.tag == 'DW_TAG_member':
                        m = c.attributes
                        members.append((m['DW_AT_name'].value.decode() if 'DW_AT_name' in m else '',
                                        m['DW_AT_data_member_location'].value if 'DW_AT_data_member_location' in m else 0,
                                        m['DW_AT_data_bit_offset'].value if 'DW_AT_data_bit_offset' in m else -1))
                line = a['DW_AT_decl_line'].value if 'DW_AT_decl_line' in a else 0
                col = a['DW_AT_decl_column'].value if not name and 'DW_AT_decl_column' in a else 0
                key = (die.tag[7:-5], name, line, tuple(m[0] for m in members) if not name else ())
                out.setdefault(key, set()).add((a['DW_AT_byte_size'].value, tuple(members)))
    return out


def one(job):
    rel, a, b = job
    return rel, layouts(a), layouts(b)


def main(da, db):
    jobs = []
    for root, _, files in os.walk(db):
        for f in files:
            p = os.path.join(root, f)
            rel = os.path.relpath(p, db)
            q = os.path.join(da, rel)
            if f.endswith('.o') and os.path.exists(q) and not rel.startswith('songs/'):
                jobs.append((rel, q, p))
    total, types, bad, missing = 0, set(), {}, 0
    with ProcessPoolExecutor() as ex:
        for rel, a, b in ex.map(one, jobs, chunksize=4):
            for k in a.keys() & b.keys():
                total += 1
                types.add(k)
                if a[k] != b[k]:
                    bad.setdefault(k, (rel, a[k], b[k]))
            missing += len(a.keys() ^ b.keys())
    print(f'{len(jobs)} objects, {len(types)} types ({total} occurrences), {len(bad)} differ, {missing} in one build only')
    for k, (rel, a, b) in sorted(bad.items()):
        print('DIFF', k[:3], rel, '\n   arm', sorted(a)[0], '\n   psp', sorted(b)[0])
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:3]))
