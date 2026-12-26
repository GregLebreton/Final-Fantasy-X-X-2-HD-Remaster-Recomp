"""Survey DXBC shaders: shader models, instructions, operand kinds and declarations used.

Reads a folder of .dxbc files (FFX_SHADER_DUMP's output: game data, never committed) and prints
counts, so the translator (runtime/host/d3d11/dxbc*.c) covers what the game uses.

Usage: python tools/dxbc_survey.py build/win/ffx/shaders [--dis FILE]
"""
import glob
import os
import struct
import sys
from collections import Counter

OPS = ('add and break breakc call callc case continue continuec cut default deriv_rtx deriv_rty discard div dp2 dp3 '
       'dp4 else emit emitthencut endif endloop endswitch eq exp frc ftoi ftou ge iadd if ieq ige ilt imad imax imin '
       'imul ine ineg ishl ishr itof label ld ld_ms log loop lt mad min max customdata mov movc mul ne nop not or '
       'resinfo ret retc round_ne round_ni round_pi round_z rsq sample sample_c sample_c_lz sample_l sample_d sample_b '
       'sqrt switch sincos udiv ult uge umul umad umax umin ushr utof xor dcl_resource dcl_constantbuffer dcl_sampler '
       'dcl_index_range dcl_gs_output_topology dcl_gs_input dcl_max_output_vertex_count dcl_input dcl_input_sgv '
       'dcl_input_siv dcl_input_ps dcl_input_ps_sgv dcl_input_ps_siv dcl_output dcl_output_sgv dcl_output_siv '
       'dcl_temps dcl_indexable_temp dcl_global_flags reserved0 lod gather4 sample_pos sample_info').split()
OPERAND = {0: 'r', 1: 'v', 2: 'o', 3: 'x', 4: 'l', 5: 'd', 6: 's', 7: 't', 8: 'cb', 9: 'icb', 10: 'label',
           11: 'vPrim', 12: 'oDepth', 13: 'null', 14: 'rast', 15: 'oMask'}


def chunks(b):
    n = struct.unpack_from('<I', b, 28)[0]
    out = {}
    for i in range(n):
        off = struct.unpack_from('<I', b, 32 + 4 * i)[0]
        tag = b[off:off + 4].decode('latin-1')
        size = struct.unpack_from('<I', b, off + 4)[0]
        out[tag] = b[off + 8:off + 8 + size]
    return out


def operand(t, i, stats):
    tok = t[i]; i += 1
    ncomp = tok & 3
    typ = (tok >> 12) & 0xFF
    dims = (tok >> 20) & 3
    stats['operand ' + OPERAND.get(typ, str(typ))] += 1
    ext = tok >> 31
    while ext:
        e = t[i]; i += 1
        mod = (e >> 6) & 0xFF
        if (e & 0x3F) == 1 and mod:
            stats['modifier ' + {1: 'neg', 2: 'abs', 3: 'absneg'}.get(mod, str(mod))] += 1
        ext = e >> 31
    if typ in (4, 5):
        n = {1: 1, 2: 4}.get(ncomp, 0) * (2 if typ == 5 else 1)
        return i + n
    for d in range(dims):
        rep = (tok >> (22 + 3 * d)) & 7
        if rep != 0:
            stats['index repr %d' % rep] += 1
        if rep in (0, 3):
            i += 1
        elif rep in (1, 4):
            i += 2
        if rep in (2, 3, 4):
            i = operand(t, i, stats)
    return i


def survey(path, stats):
    b = open(path, 'rb').read()
    c = chunks(b)
    code = c.get('SHDR') or c.get('SHEX')
    t = struct.unpack('<%dI' % (len(code) // 4), code)
    ver = t[0]
    stats['model %s_%d_%d' % ({0: 'ps', 1: 'vs', 2: 'gs'}.get(ver >> 16, '?'), (ver >> 4) & 15, ver & 15)] += 1
    i = 2
    while i < len(t):
        tok = t[i]
        op = tok & 0x7FF
        ln = (tok >> 24) & 0x7F
        if op == 53:
            ln = t[i + 1]
            stats['customdata class %d' % ((tok >> 11) & 0x1F)] += 1
        name = OPS[op] if op < len(OPS) else 'op%d' % op
        if (tok >> 13) & 1 and op < 88:
            name += '_sat'
        stats['op ' + name] += 1
        if op == 88:
            stats['resource dim %d' % ((tok >> 11) & 0x1F)] += 1
        if op in (98, 99, 100):
            stats['interp %d' % ((tok >> 11) & 0xF)] += 1
        if op in (96, 97, 99, 100, 102, 103):
            stats['sysval %d' % t[i + ln - 1]] += 1
        if op < 88 and op != 53:                        # walk operands for their kinds
            j = i + 1
            ext = tok >> 31
            while ext:
                e = t[j]; j += 1
                stats['opcode ext %d' % (e & 0x3F)] += 1
                ext = e >> 31
            while j < i + ln:
                j = operand(t, j, stats)
        i += ln or 1


def main():
    d = sys.argv[1]
    stats = Counter()
    files = sorted(glob.glob(os.path.join(d, '*.dxbc')))
    for f in files:
        survey(f, stats)
    print(len(files), 'shaders')
    for k, v in sorted(stats.items()):
        print('%-28s %d' % (k, v))


if __name__ == '__main__':
    main()
