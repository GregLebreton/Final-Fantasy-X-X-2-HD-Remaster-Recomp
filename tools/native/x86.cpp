#include "x86.h"
#include <algorithm>

bool Section::code() const { return flags & 0x20000000 || flags & 0x20; }

u32 Section::end() const { return rva + std::max(vsize, rsize); }

static std::vector<u8> slurp(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) die("cannot read " + path);
    fseek(f, 0, SEEK_END);
    std::vector<u8> d(ftell(f));
    fseek(f, 0, SEEK_SET);
    if (fread(d.data(), 1, d.size(), f) != d.size()) die("cannot read " + path);
    fclose(f);
    return d;
}

void Image::load(const std::string &path, u32 at) {
    data = slurp(path);
    auto r32 = [&](size_t o) -> u32 { if (o + 4 > data.size()) die(path + ": cut off"); return get32(&data[o]); };
    auto r16 = [&](size_t o) -> u32 { return r32(o) & 0xFFFF; };
    if (data.size() < 0x40 || r16(0) != 0x5A4D) die(path + ": no PE");
    size_t pe = r32(0x3C), opt = pe + 24;
    if (r32(pe) != 0x4550 || r16(opt) != 0x10B) die(path + ": not a 32-bit PE");
    entry = r32(opt + 16), base = r32(opt + 28);
    u32 dirs = r32(opt + 92);
    size_t sec = opt + r16(pe + 20);
    for (u32 i = 0, n = r16(pe + 6); i < n; i++, sec += 40) {
        r32(sec + 36);
        char nm[9] = {0};
        memcpy(nm, &data[sec], 8);
        secs.push_back({nm, r32(sec + 12), r32(sec + 8), r32(sec + 20), r32(sec + 16), r32(sec + 36)});
    }
    u32 lo = ~0u, hi = 0;
    for (auto &s : secs) {
        if (!s.code()) continue;
        if (s.name != ".bind") codes.push_back({s.rva + base, s.rva + base + s.rsize, (int64_t)s.raw - (s.rva + base)});
        if (s.name == ".bind" || s.name == ".rsrc" || s.name == ".reloc") continue;
        lo = std::min(lo, s.rva), hi = std::max(hi, s.end());
    }
    if (!hi) die(path + ": no code");
    code_start = base + lo, code_end = base + hi;

    auto off = [&](u32 rva) -> size_t {
        for (auto &s : secs) if (rva >= s.rva && rva < s.rva + std::max(s.vsize, s.rsize)) return rva - s.rva + s.raw;
        return 0;
    };
    if (at && at != base) {
        u32 delta = at - base, rva = dirs > 5 ? r32(opt + 136) : 0, size = dirs > 5 ? r32(opt + 140) : 0;
        if (!size) die(path + ": no relocations");
        for (size_t b = off(rva), end = b + size; b < end && r32(b + 4);) {
            u32 page = r32(b), len = r32(b + 4);
            for (size_t e = b + 8; e + 2 <= b + len; e += 2) {
                u32 v = data[e] | data[e + 1] << 8;
                if (v >> 12 == 0) continue;
                if (v >> 12 != 3) die(path + ": unknown relocation");
                size_t o = off(page + (v & 0xFFF));
                u32 x = r32(o) + delta;
                memcpy(&data[o], &x, 4);
            }
            b += len;
        }
        for (auto &c : codes) c.lo += delta, c.hi += delta, c.adj -= (int64_t)at - base;
        base = at, code_start += delta, code_end += delta;
    }
    if (dirs >= 1 && r32(opt + 96) && r32(opt + 100)) {
        size_t e = off(r32(opt + 96));
        if (e) for (u32 i = 0, n = r32(e + 20), f = (u32)off(r32(e + 28)); f && i < n; i++) exports.push_back(r32(f + 4 * i));
    }
    if (dirs >= 2 && r32(opt + 104)) {
        for (size_t d = off(r32(opt + 104)); d && r32(d + 12); d += 20) {
            u32 slot = r32(d + 16);
            size_t names = off(r32(d) ? r32(d) : slot);
            for (; names && r32(names); names += 4, slot += 4) iat.push_back(base + slot);
        }
        std::sort(iat.begin(), iat.end());
    }
}

int64_t Image::read(u32 va, int64_t n, const u8 **p) const {
    int64_t o = -1;
    int c = sec_of(va);
    if (c >= 0) o = va + codes[c].adj;
    else {
        int64_t rva = (int64_t)va - base;
        for (auto &s : secs) if (rva >= s.rva && rva < (int64_t)s.rva + s.rsize) { o = s.raw + (rva - s.rva); break; }
        if (o < 0) return -1;
    }
    int64_t have = std::min<int64_t>(n, (int64_t)data.size() - o);
    if (have <= 0) return 0;
    *p = &data[o];
    return have;
}

Decoder::Decoder(const Image &im, int jobs) : im(im) {
    lo = ~0u, hi = 0;
    for (auto &c : im.codes) lo = std::min(lo, c.lo), hi = std::max(hi, c.hi);
    hi += 0x4000;                         /* a scan may run past its section */
    table = std::vector<std::atomic<Insn *>>(hi - lo);
    cs.resize(jobs), tmp.resize(jobs), mem.resize(jobs);
    for (int i = 0; i < jobs; i++) {
        if (cs_open(CS_ARCH_X86, CS_MODE_32, &cs[i])) die("capstone does not start");
        cs_option(cs[i], CS_OPT_DETAIL, CS_OPT_ON);
        tmp[i] = cs_malloc(cs[i]);
    }
    memset((void *)&bad, 0, sizeof bad);
}

Decoder::~Decoder() { for (size_t i = 0; i < cs.size(); i++) cs_free(tmp[i], 1), cs_close(&cs[i]); }

static u8 kind_of(const char *m) {
    static const char *jcc[] = {"je", "jne", "jz", "jnz", "ja", "jae", "jb", "jbe", "jg", "jge", "jl", "jle", "js", "jns", "jo",
                                "jno", "jp", "jnp", "jcxz", "jecxz", "loop", "loope", "loopz", "loopne", "loopnz"};
    static const char *not_code[] = {"arpl", "bound", "into", "salc", "sldt", "str", "lsl", "lar", "ud2", "daa", "das", "aaa", "aas"};
    if (!strcmp(m, "call")) return K_CALL;
    if (!strcmp(m, "jmp")) return K_JMP;
    if (!strcmp(m, "ret") || !strcmp(m, "retn") || !strcmp(m, "retf")) return K_RET;
    if (!strcmp(m, "int3")) return K_INT3;
    if (*m == 'j' || *m == 'l') for (auto j : jcc) if (!strcmp(m, j)) return K_JCC;
    for (auto j : not_code) if (!strcmp(m, j)) return K_NOTCODE;
    return 0;
}

Insn *Decoder::decode(u32 va, int t) {
    /* the bytes are where va's section puts them in the file; past its end the file simply goes on */
    int c = im.sec_of(va);
    for (size_t i = 0; c < 0 && i < im.codes.size(); i++) if (va >= im.codes[i].hi && va < im.codes[i].hi + 0x4000) c = (int)i;
    Insn *r = &bad;
    if (c >= 0) {
        int64_t o = va + im.codes[c].adj, left = (int64_t)im.data.size() - o;
        const u8 *p = left > 0 ? &im.data[o] : nullptr;
        size_t n = (size_t)std::min<int64_t>(left, 16);
        uint64_t a = va;
        cs_insn *i = tmp[t];
        if (p && cs_disasm_iter(cs[t], &p, &n, &a, i)) {
            r = (Insn *)mem[t].take(sizeof(Insn));
            memset((void *)r, 0, sizeof *r);
            r->addr = va, r->size = (u8)i->size;
            memcpy(r->bytes, i->bytes, 15);
            if (strlen(i->mnemonic) >= sizeof r->mnem) die(std::string("long name: ") + i->mnemonic);
            strcpy(r->mnem, i->mnemonic);
            r->kind = kind_of(r->mnem);
            size_t l = strlen(i->op_str) + 1;
            r->ops_text = (char *)memcpy(mem[t].take(l), i->op_str, l);
            const cs_x86 &x = i->detail->x86;
            r->nops = (u8)std::min<int>(x.op_count, 4);
            for (int k = 0; k < r->nops; k++) {
                const cs_x86_op &q = x.operands[k];
                Op &w = r->op[k];
                w.type = (u8)q.type, w.size = q.size;
                if (q.type == X86_OP_REG) w.reg = (uint16_t)q.reg;
                else if (q.type == X86_OP_IMM) w.v = q.imm;
                else if (q.type == X86_OP_MEM)
                    w.seg = (uint16_t)q.mem.segment, w.base = (uint16_t)q.mem.base, w.index = (uint16_t)q.mem.index,
                    w.scale = (u8)q.mem.scale, w.v = q.mem.disp;
            }
        }
    }
    Insn *none = nullptr;
    return table[va - lo].compare_exchange_strong(none, r, std::memory_order_acq_rel) ? r : none;
}
