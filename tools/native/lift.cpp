#include "lift.h"
#include <algorithm>
#include <string_view>

typedef std::string S;
typedef std::string_view V;
#define RET "{ RECOMP_REGS_OUT(); return; }"
#define AB "_flag_a, _flag_b"

static S cat(std::initializer_list<V> p) {
    size_t n = 0;
    for (auto x : p) n += x.size();
    S r;
    r.reserve(n);
    for (auto x : p) r.append(x);
    return r;
}
static S fmt(const char *f, unsigned long long v) { char b[32]; snprintf(b, sizeof b, f, v); return b; }
static S x8(int64_t v) { return v < 0 ? fmt("-%07llX", -v) : fmt("%08llX", v); }
static S num(int64_t v) { return std::to_string(v); }
static bool in(V m, std::initializer_list<V> l) { for (auto x : l) if (x == m) return true; return false; }
static bool starts(V m, V p) { return m.substr(0, p.size()) == p; }
static bool ends(V m, V p) { return m.size() >= p.size() && m.substr(m.size() - p.size()) == p; }

/* ---- registers ---- */
enum { R32 = 1, R16, R8L, R8H, RST, RMM, RXMM };
struct Reg { u8 kind = 0, n = 0; const char *name = nullptr; };
static const struct Regs {
    Reg r[X86_REG_ENDING];
    Regs() {
        static const char *n[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
        static const int a[] = {X86_REG_EAX, X86_REG_ECX, X86_REG_EDX, X86_REG_EBX, X86_REG_ESP, X86_REG_EBP, X86_REG_ESI, X86_REG_EDI};
        static const int b[] = {X86_REG_AX, X86_REG_CX, X86_REG_DX, X86_REG_BX, X86_REG_SP, X86_REG_BP, X86_REG_SI, X86_REG_DI};
        static const int c[] = {X86_REG_AL, X86_REG_CL, X86_REG_DL, X86_REG_BL}, e[] = {X86_REG_AH, X86_REG_CH, X86_REG_DH, X86_REG_BH};
        for (u8 i = 0; i < 8; i++) {
            r[a[i]] = {R32, i, n[i]}, r[b[i]] = {R16, i, n[i]};
            if (i < 4) r[c[i]] = {R8L, i, n[i]}, r[e[i]] = {R8H, i, n[i]};
            r[X86_REG_ST0 + i] = {RST, i, nullptr}, r[X86_REG_MM0 + i] = {RMM, i, nullptr}, r[X86_REG_XMM0 + i] = {RXMM, i, nullptr};
        }
        r[X86_REG_CS].name = "_seg_cs", r[X86_REG_DS].name = "_seg_ds", r[X86_REG_ES].name = "_seg_es";
        r[X86_REG_FS].name = "_seg_fs", r[X86_REG_GS].name = "_seg_gs", r[X86_REG_SS].name = "_seg_ss";
    }
} REGS;
static const Reg &reg(int id) { return REGS.r[id]; }
static bool is_seg(int r) { return r == X86_REG_CS || r == X86_REG_DS || r == X86_REG_ES || r == X86_REG_FS || r == X86_REG_GS || r == X86_REG_SS; }
static int xi(const Op &o) { return o.isreg() && reg(o.reg).kind == RXMM ? reg(o.reg).n : -1; }
static int mi(const Op &o) { return o.isreg() && reg(o.reg).kind == RMM ? reg(o.reg).n : -1; }
static int sti(const Op &o) { return (int)o.reg - X86_REG_ST0; }
static S st(int i) { return cat({"_ST(", num(i), ")"}); }
static S reg_name(int id) {
    const Reg &r = reg(id);
    return r.name ? S(r.name) : r.kind == RST ? st(r.n) : cat({"0 /* unknown reg ", num(id), " */"});
}
static int bits(const Op &o) { return (o.size ? o.size : 4) * 8; }

/* ---- operands ---- */
S Lifter::address(const Op &o) const {
    S a;
    if (o.base) a = reg_name(o.base);
    if (o.index) {
        if (!a.empty()) a += " + ";
        a += reg_name(o.index);
        if (o.scale > 1) a += " * ", a += num(o.scale);
    }
    if (o.v) {
        if (!a.empty()) a += " + ";
        a += o.v > 0 ? fmt("0x%llX", o.v) : fmt("(-0x%llX)", -o.v);
    }
    if (a.empty()) a = "0";
    if (reg(o.base).kind == R16 || reg(o.index).kind == R16) a = cat({"(uint16_t)(", a, ")"});
    return a;
}
static S seg_address(const Op &o, S a) {
    return o.seg == X86_REG_FS ? cat({"FS_BASE + (", a, ")"}) : o.seg == X86_REG_GS ? cat({"GS_BASE + (", a, ")"}) : a;
}
#define ADDR(o) seg_address(o, address(o))
static const char *mem_macro(int size) { return size == 1 ? "MEM8(" : size == 2 ? "MEM16(" : size == 8 ? "MEM64(" : "MEM32("; }

S Lifter::read(const Op &o) const {
    if (o.isreg()) {
        const Reg &r = reg(o.reg);
        switch (r.kind) {
        case R32: return r.name;
        case R16: return cat({"LO16(", r.name, ")"});
        case R8L: return cat({"LO8(", r.name, ")"});
        case R8H: return cat({"HI8(", r.name, ")"});
        }
        return reg_name(o.reg);
    }
    if (o.imm()) {
        u32 v = (u32)o.v;
        return v > 0xFFFF ? fmt("0x%08llXu", v) : v > 9 ? fmt("0x%llXu", v) : num(v);
    }
    if (o.mem()) return cat({mem_macro(o.size), ADDR(o), ")"});
    return "???";
}

S Lifter::write(const Op &o, V v) const {
    if (o.isreg()) {
        const Reg &r = reg(o.reg);
        switch (r.kind) {
        case R32: return cat({r.name, " = ", v});
        case R16: return cat({"SET_LO16(", r.name, ", ", v, ")"});
        case R8L: return cat({"SET_LO8(", r.name, ", ", v, ")"});
        case R8H: return cat({"SET_HI8(", r.name, ", ", v, ")"});
        case RST: return cat({st(r.n), " = ", v});
        }
        if (o.reg == 11 || o.reg == 17 || o.reg == 28 || o.reg == 29 || o.reg == 30 || o.reg == 49)
            return cat({"(void)(", v, ") /* seg reg write */"});
        return cat({"(void)(", v, ") /* unknown reg ", num(o.reg), " */"});
    }
    if (!o.mem()) return cat({"??? = ", v});
    if (o.size == 1) return cat({"MEM8(", ADDR(o), ") = (uint8_t)(", v, ")"});
    if (o.size == 2) return cat({"MEM16(", ADDR(o), ") = (uint16_t)(", v, ")"});
    return cat({mem_macro(o.size), ADDR(o), ") = ", v});
}

S Lifter::mm_read(const Op &o) const {
    if (mi(o) >= 0) return cat({"_mm[", num(mi(o)), "]"});
    if (o.mem()) return cat({"MEM64(", ADDR(o), ")"});
    return cat({"(uint64_t)(", read(o), ")"});
}
S Lifter::mm_write(const Op &o, V v) const {
    if (mi(o) >= 0) return cat({"_mm[", num(mi(o)), "] = ", v});
    if (o.mem()) return cat({"MEM64(", ADDR(o), ") = ", v});
    return write(o, cat({"(uint32_t)(", v, ")"}));
}
S Lifter::xmm(const Op &o) const { return xi(o) >= 0 ? cat({"_xmm[", num(xi(o)), "]"}) : cat({"xmm_ld(", ADDR(o), ")"}); }
S Lifter::lane(const Op &o, int k, const char *kind) const {
    if (xi(o) >= 0) return cat({"_xmm[", num(xi(o)), "].", kind, "[", num(k), "]"});
    int size = !strcmp(kind, "f64") || !strcmp(kind, "u64") ? 8 : 4;
    S a = ADDR(o);
    if (k) a += " + " + num(k * size);
    if (!strcmp(kind, "f32")) return cat({"sse_f32(MEM32(", a, "))"});
    if (!strcmp(kind, "f64")) return cat({"sse_f64(MEM64(", a, "))"});
    return cat({"MEM", num(size * 8), "(", a, ")"});
}
S Lifter::fpu_src(const Insn &i) const {
    if (!i.nops) return "_ST(1)";
    const Op &o = i.op[i.nops == 1 ? 0 : 1];
    if (o.mem()) return cat({o.size == 4 ? "(double)*(float*)ADDR(" : o.size == 8 ? "*(double*)ADDR(" : "(double)MEM32(", ADDR(o), ")"});
    return o.isreg() ? st(sti(o)) : "_ST(1)";
}
static S fpu_dst(const Insn &i) { return i.nops >= 2 && i.op[0].isreg() ? st(sti(i.op[0])) : "_ST(0)"; }
static S fpu_popdst(const Insn &i) {
    int n = 1;
    if (i.nops && i.op[0].isreg() && reg(i.op[0].reg).kind == RST) n = sti(i.op[0]);
    return st(n ? n - 1 : 0);
}

/* ---- flags ---- */
void Lifter::capture(V a, V b, int w) {
    captured = true, width = insn_width = w;
    if (w >= 32) return line({"_flag_a = (uint32_t)(", a, "); _flag_b = (uint32_t)(", b, ");"});
    S sh = num(32 - w);
    line({"_flag_a = (uint32_t)(", a, ") << ", sh, "; _flag_b = (uint32_t)(", b, ") << ", sh, ";"});
}
S Lifter::count(const Op &o, int &n) const {
    if (o.imm()) { n = (int)(o.v & 31); return num(n) + "u"; }
    n = -1;
    return cat({"((", read(o), ") & 31)"});
}
/* kind: l(eft), r(ight), a(rithmetic right) */
static S shift_out(V a, V c, int n, int w, char kind) {
    if (n == 0) return "_cf";
    if (n > 0) {
        if (kind != 'a' && n > w) return "0u";
        return cat({"(((", a, ") >> ", num(kind == 'l' ? w - n : n <= w ? n - 1 : w - 1), ") & 1u)"});
    }
    if (kind == 'l') return cat({"((", c, ") <= ", num(w), " ? (((", a, ") >> (", num(w), " - (", c, "))) & 1u) : 0u)"});
    if (kind == 'r') return cat({"((", c, ") <= ", num(w), " ? (((", a, ") >> ((", c, ") - 1)) & 1u) : 0u)"});
    return cat({"((", c, ") <= ", num(w), " ? (((", a, ") >> ((", c, ") - 1)) & 1u) : (((", a, ") >> ", num(w - 1), ") & 1u))"});
}
void Lifter::shift_flags(const S &res, const S &c, int w) {
    S r = w >= 32 ? res : cat({"((uint32_t)(", res, ") << ", num(32 - w), ")"});
    line({"if (", c, ") { _flag_a = recomp_flags_pack(", r, ", _cf, 0, 0); _flag_b = 0; _flag_k = FK_EFLAGS; }"});
}

struct Cond { const char *m, *cmp, *test, *cc; };
static const Cond CONDS[] = {
    {"je", "CMP_EQ", "TEST_Z", "CC_E"}, {"jz", "CMP_EQ", "TEST_Z", "CC_E"}, {"jne", "CMP_NE", "TEST_NZ", "CC_NE"},
    {"jnz", "CMP_NE", "TEST_NZ", "CC_NE"}, {"ja", "CMP_A", 0, "CC_A"}, {"jae", "CMP_AE", 0, "CC_AE"}, {"jb", "CMP_B", 0, "CC_B"},
    {"jbe", "CMP_BE", 0, "CC_BE"}, {"jg", "CMP_G", 0, "CC_G"}, {"jge", "CMP_GE", 0, "CC_GE"}, {"jl", "CMP_L", "TEST_S", "CC_L"},
    {"jle", "CMP_LE", 0, "CC_LE"}, {"js", "CMP_S", "TEST_S", "CC_S"}, {"jns", "CMP_NS", "TEST_NS", "CC_NS"}, {"jo", "CMP_O", 0, "CC_O"},
    {"jno", "CMP_NO", 0, "CC_NO"}, {"jp", "CMP_P", 0, "CC_P"}, {"jnp", "CMP_NP", 0, "CC_NP"}};
static const Cond *cond(V tail) { for (auto &c : CONDS) if (tail == c.m + 1) return &c; return nullptr; }

/* m: jcc, setcc or cmovcc */
S Lifter::condition(V m) const {
    const Cond *e = cond(m.substr(starts(m, "cmov") ? 4 : starts(m, "set") ? 3 : 1));
    V j = e->m, cc = e->cc, cmp = e->cmp;
    if (!flags) return cat({"recomp_cond_cf(_flag_k, _flag_a, _flag_b, ", cc, ", _cf)"});
    V s = flags;
    if (in(s, {"inc", "dec"}) && in(j, {"jb", "jae", "ja", "jbe"})) {
        S zf = s == "dec" ? "CMP_EQ(" AB ")" : "recomp_cond(_flag_k, " AB ", CC_E)";
        return j == "jb" ? S("(_cf != 0)") : j == "jae" ? S("(_cf == 0)") : j == "ja" ? cat({"(_cf == 0 && !", zf, ")"}) : cat({"(_cf != 0 || ", zf, ")"});
    }
    bool parity = j == "jp" || j == "jnp", tst = in(s, {"test", "and", "or", "xor"});
    if (parity && (tst || in(s, {"cmp", "sub", "dec", "add", "inc"}))) {
        const char *o = tst ? "&" : in(s, {"add", "inc"}) ? "+" : "-";
        S pf = cat({"RECOMP_PF((_flag_a ", o, " _flag_b), ", num(width < 32 ? 32 - width : 0), ")"});
        return j == "jp" ? pf : cat({"(!", pf, ")"});
    }
    if (s == "eflags") {
        if (parity) return j == "jp" ? "((_flag_a >> 2) & 1u)" : "(!((_flag_a >> 2) & 1u))";
        return cat({"recomp_cond(FK_EFLAGS, _flag_a, 0, ", cc, ")"});
    }
    if (s == "cmp") return cat({cmp, "(" AB ")"});
    if (tst) {
        if (j == "jb") return "0";
        if (j == "jae") return "1";
        V t = j == "jbe" ? "TEST_Z" : j == "ja" ? "TEST_NZ" : j == "jg" ? "TEST_G" : j == "jle" ? "TEST_LE" : j == "jge" ? "TEST_NS"
            : j == "jl" ? "TEST_S" : e->test ? V(e->test) : cmp;
        return cat({t, "(" AB ")"});
    }
    if (s == "sub" || s == "dec") return cat({"/* ", s, " result */ ", cmp, "(" AB ")"});
    if (s == "add" || s == "inc") return cat({"/* ", s, " result */ recomp_cond(_flag_k, " AB ", ", cc, ")"});
    if (cmp == "CMP_B") return "BT_CF(" AB ")";               /* bt */
    if (cmp == "CMP_AE") return "(!BT_CF(" AB "))";
    return cat({"/* bt */ ", cmp, "(" AB ")"});
}
static const char *flag_kind(V s) {
    return s == "cmp" || s == "sub" ? "FK_CMP" : s == "dec" ? "FK_DEC" : s == "add" ? "FK_ADD" : s == "inc" ? "FK_INC"
         : s == "bt" ? "FK_BT" : s == "eflags" ? "FK_EFLAGS" : "FK_TEST";
}

/* ---- lines ---- */
void Lifter::line(Parts p) {
    *out += "    ";
    size_t at = out->size();
    add(p);
    size_t k = out->find_first_not_of(' ', at);
    if (out->compare(k, 2, "/*")) emitted++;
    *out += '\n';
}
bool Lifter::label(int64_t a) const {
    auto i = std::lower_bound(fn->blocks.begin(), fn->blocks.end(), a, [](const Block &b, int64_t v) { return b.start < v; });
    return i != fn->blocks.end() && i->start == a;
}
S Lifter::branch_to(int64_t t) const {
    return label(t) ? cat({"goto L_", x8(t), ";"}) : cat({"{ RECOMP_ITAIL(0x", x8(t), "u); " RET " }"});
}
void Lifter::jump(const S &to) {
    std::vector<u32> arms;
    for (u32 a : fn->arms) if (label(a)) arms.push_back(a);
    if (arms.empty()) return line({"RECOMP_ITAIL(", to, "); " RET " ", comment});
    line({"{ uint32_t _jt = ", to, "; ", comment});
    line({"switch (_jt) {"});
    for (u32 a : arms) line({"case 0x", x8(a), "u: goto L_", x8(a), ";"});
    line({"default: RECOMP_ITAIL(_jt); " RET});
    line({"} }"});
}

/* ---- SSE ---- */
struct Tab { const char *m, *a; int b, c; };
template <size_t N> static const Tab *find(const Tab (&t)[N], V m) { for (auto &x : t) if (m == x.m) return &x; return nullptr; }

bool Lifter::sse(const Insn &i, V m) {
    bool any = false;
    for (int k = 0; k < i.nops; k++) any |= xi(i.op[k]) >= 0;
    if (!any && !starts(m, "cvt") && m != "ldmxcsr" && m != "stmxcsr") return false;
    const Op &d = i.op[0], &s = i.op[1];
    int di = i.nops ? xi(d) : -1, si = i.nops > 1 ? xi(s) : -1;
    int64_t im3 = i.nops > 2 ? i.op[2].v : 0;
    S D = cat({"_xmm[", num(di), "]"}), Z = cat({"_xmm[", num(si), "]"});
    auto one = [&](Parts p) {
        S t = cat(p);
        line({t, " ", comment});
        return true;
    };
    auto bitwise = [&](V op) {
        V a = op == "andn" ? "~" : "", o = op == "and" || op == "andn" ? "&" : op == "or" ? "|" : "^";
        return one({"{ xmm_t _s = ", xmm(s), "; for (int _k = 0; _k < 4; _k++) ", D, ".u32[_k] = ", a, D, ".u32[_k] ", o, " _s.u32[_k]; }"});
    };
    if (m == "ldmxcsr") return one({"g_mxcsr = MEM32(", ADDR(d), ");"});
    if (m == "stmxcsr") return one({"MEM32(", ADDR(d), ") = g_mxcsr;"});
    if ((m == "movss" || m == "movsd") && i.nops == 2) {
        V k = m == "movss" ? "u32" : "u64", mem = m == "movss" ? "MEM32" : "MEM64";
        if (di >= 0 && si >= 0) return one({D, ".", k, "[0] = ", Z, ".", k, "[0];"});
        if (di >= 0) return one({D, ".u64[0] = ", mem, "(", ADDR(s), "); ", D, ".u64[1] = 0;"});
        return one({mem, "(", ADDR(d), ") = ", Z, ".", k, "[0];"});
    }
    if (in(m, {"movaps", "movups", "movapd", "movupd", "movdqa", "movdqu", "lddqu", "movntps", "movntpd", "movntdq"})) {
        if (di >= 0) return one({D, " = ", xmm(s), ";"});
        return one({"xmm_st(", ADDR(d), ", ", Z, ");"});
    }
    if (in(m, {"movlps", "movlpd", "movhps", "movhpd"})) {
        V h = m[3] == 'h' ? "1" : "0";
        if (di >= 0) return one({D, ".u64[", h, "] = MEM64(", ADDR(s), ");"});
        return one({"MEM64(", ADDR(d), ") = ", Z, ".u64[", h, "];"});
    }
    if (m == "movlhps") return one({D, ".u64[1] = ", Z, ".u64[0];"});
    if (m == "movhlps") return one({D, ".u64[0] = ", Z, ".u64[1];"});
    if (m == "movd") {
        if (di >= 0) return one({D, ".u64[0] = (uint32_t)(", read(s), "); ", D, ".u64[1] = 0;"});
        return one({write(d, Z + ".u32[0]"), ";"});
    }
    if (m == "movq") {
        if (di >= 0) return one({D, ".u64[0] = ", si < 0 ? mm_read(s) : Z + ".u64[0]", "; ", D, ".u64[1] = 0;"});
        return one({mm_write(d, Z + ".u64[0]"), ";"});
    }
    if (m == "movdq2q") return one({mm_write(d, Z + ".u64[0]"), ";"});
    if (m == "movq2dq") return one({D, ".u64[0] = ", mm_read(s), "; ", D, ".u64[1] = 0;"});
    if (m == "movmskps" || m == "movmskpd") {
        bool p = m == "movmskps";
        S b;
        for (int j = 0; j < (p ? 4 : 2); j++)
            b += cat({j ? " | " : "", "(uint32_t)((", Z, p ? ".u32[" : ".u64[", num(j), "] >> ", p ? "31" : "63", ") << ", num(j), ")"});
        return one({write(d, cat({"(", b, ")"})), ";"});
    }
    if (in(m, {"comiss", "ucomiss", "comisd", "ucomisd"})) {
        const char *k = ends(m, "ss") ? "f32" : "f64";
        flags = "eflags", captured = true;
        return one({"_flag_a = SSE_COMI(", D, ".", k, "[0], ", lane(s, 0, k), "); _flag_b = 0; _cf = _flag_a & 1u;"});
    }
    V suf = m.size() > 2 ? m.substr(m.size() - 2) : V();
    if (in(suf, {"ss", "ps", "sd", "pd"})) {
        bool f32 = suf[1] == 's', arith = true;
        if (suf == "sd") f32 = false; else if (suf == "pd") f32 = false; else f32 = true;
        const char *kind = f32 ? "f32" : "f64";
        V ct = f32 ? "float" : "double", F = f32 ? "f" : "", t = f32 ? "f" : "d", op = m.substr(0, m.size() - 2);
        int n = suf[0] == 's' ? 1 : f32 ? 4 : 2;
        auto expr = [&](const S &a, const S &b) -> S {
            if (op == "add") return cat({"(", a, " + ", b, ")"});
            if (op == "sub") return cat({"(", a, " - ", b, ")"});
            if (op == "mul") return cat({"(", a, " * ", b, ")"});
            if (op == "div") return cat({"(", a, " / ", b, ")"});
            if (op == "min" || op == "max") return cat({"sse_", op, t, "(", a, ", ", b, ")"});
            if (op == "sqrt") return cat({"sqrt", F, "(", b, ")"});
            if (op == "rcp") return cat({"(1.0", F, " / ", b, ")"});
            if (op == "rsqrt") return cat({"(1.0", F, " / sqrt", F, "(", b, "))"});
            arith = false;
            return "";
        };
        expr("", "");
        if (arith) {
            if (n == 1)
                return one({"{ ", ct, " _s = ", lane(s, 0, kind), "; ", D, ".", kind, "[0] = (", ct, ")", expr(cat({D, ".", kind, "[0]"}), "_s"), "; }"});
            S a, b;
            for (int j = 0; j < n; j++) {
                a += cat({j ? " " : "", ct, " _s", num(j), " = ", lane(s, j, kind), ";"});
                b += cat({j ? " " : "", "_d.", kind, "[", num(j), "] = (", ct, ")", expr(cat({"_d.", kind, "[", num(j), "]"}), "_s" + num(j)), ";"});
            }
            return one({"{ ", a, " xmm_t _d = ", D, "; ", b, " ", D, " = _d; }"});
        }
        if (suf[0] == 'p' && in(op, {"and", "andn", "or", "xor"})) return bitwise(op);
        static const char *pred[] = {"eq", "lt", "le", "unord", "neq", "nlt", "nle", "ord"};
        if (starts(op, "cmp")) {
            int p = op == "cmp" ? (int)(im3 & 7) : -1;
            for (int k = 0; k < 8; k++) if (op.substr(3) == pred[k]) p = k;
            if (p >= 0) {
                S a, b;
                for (int j = 0; j < n; j++) {
                    a += cat({j ? " " : "", "double _s", num(j), " = ", lane(s, j, kind), ";"});
                    b += cat({j ? " " : "", D, f32 ? ".u32[" : ".u64[", num(j), "] = ", f32 ? "" : "(uint64_t)(int64_t)(int32_t)", "sse_cmp_pred(", D, ".",
                              kind, "[", num(j), "], _s", num(j), ", ", num(p), ");"});
                }
                return one({"{ ", a, " ", b, " }"});
            }
        }
    }
    S two = cat({"{ xmm_t _s = ", xmm(s), ", _d = ", D, "; "});
    if (m == "shufps") {
        S b;
        for (int j = 0; j < 4; j++) b += cat({D, ".u32[", num(j), "] = ", j < 2 ? "_d" : "_s", ".u32[", num((im3 >> (2 * j)) & 3), "]; "});
        return one({two, b, "}"});
    }
    if (m == "shufpd") return one({two, D, ".u64[0] = _d.u64[", num(im3 & 1), "]; ", D, ".u64[1] = _s.u64[", num((im3 >> 1) & 1), "]; }"});
    if (m == "pshufd") {
        S b;
        for (int j = 0; j < 4; j++) b += cat({D, ".u32[", num(j), "] = _s.u32[", num((im3 >> (2 * j)) & 3), "]; "});
        return one({"{ xmm_t _s = ", xmm(s), "; ", b, "}"});
    }
    if (m == "pshuflw" || m == "pshufhw") {
        int h = m == "pshufhw" ? 4 : 0;
        S b;
        for (int j = 0; j < 4; j++) b += cat({D, ".u16[", num(h + j), "] = _s.u16[", num(h + ((im3 >> (2 * j)) & 3)), "]; "});
        return one({"{ xmm_t _s = ", xmm(s), "; ", D, " = _s; ", b, "}"});
    }
    static const Tab PUNPCK[] = {{"punpcklbw", "u8", 16, 0}, {"punpckhbw", "u8", 16, 8}, {"punpcklwd", "u16", 8, 0},
                                 {"punpckhwd", "u16", 8, 4}, {"punpckldq", "u32", 4, 0}, {"punpckhdq", "u32", 4, 2}};
    static const Tab SHIFTS[] = {{"psrlw", "u16", 16, 0}, {"psrld", "u32", 32, 0}, {"psrlq", "u64", 64, 0}, {"psllw", "u16", 16, 0},
                                 {"pslld", "u32", 32, 0}, {"psllq", "u64", 64, 0}, {"psraw", "i16", 16, 1}, {"psrad", "i32", 32, 1}};
    static const Tab PCMP[] = {{"pcmpeqb", "u8", 16, 0}, {"pcmpeqw", "u16", 8, 0}, {"pcmpeqd", "u32", 4, 0},
                               {"pcmpgtb", "i8", 16, 1}, {"pcmpgtw", "i16", 8, 1}, {"pcmpgtd", "i32", 4, 1}};
    auto ctype = [](V k) -> V { return k == "u8" ? "uint8_t" : k == "u16" ? "uint16_t" : k == "u32" ? "uint32_t" : "uint64_t"; };
    if (di >= 0) if (const Tab *p = find(PUNPCK, m))
        return one({two, "for (int _k = 0; _k < ", num(p->b / 2), "; _k++) { ", D, ".", p->a, "[2 * _k] = _d.", p->a, "[", num(p->c), " + _k]; ",
                    D, ".", p->a, "[2 * _k + 1] = _s.", p->a, "[", num(p->c), " + _k]; } }"});
    if (m == "unpcklps" || m == "unpckhps") {
        V a = m == "unpcklps" ? "0" : "2", b = m == "unpcklps" ? "1" : "3";
        return one({two, D, ".u32[0] = _d.u32[", a, "]; ", D, ".u32[1] = _s.u32[", a, "]; ", D, ".u32[2] = _d.u32[", b, "]; ", D, ".u32[3] = _s.u32[", b, "]; }"});
    }
    if (in(m, {"unpcklpd", "unpckhpd", "punpcklqdq", "punpckhqdq"})) {
        V h = m == "unpckhpd" || m == "punpckhqdq" ? "1" : "0";
        return one({two, D, ".u64[0] = _d.u64[", h, "]; ", D, ".u64[1] = _s.u64[", h, "]; }"});
    }
    if (di >= 0 && in(m, {"pxor", "pand", "por", "pandn"})) return bitwise(m.substr(1));
    if (m == "psrldq" || m == "pslldq") {
        if (s.v > 15) return one({D, ".u64[0] = ", D, ".u64[1] = 0;"});
        S x = cat({m == "psrldq" ? "_k + " : "_k - ", num(s.v)});
        return one({"{ xmm_t _s = ", D, "; for (int _k = 0; _k < 16; _k++) ", D, ".u8[_k] = (", x, " >= 0 && ", x, " < 16) ? _s.u8[", x, "] : 0; }"});
    }
    if (m == "pmuludq" && di >= 0)
        return one({"{ xmm_t _s = ", xmm(s), "; ", D, ".u64[0] = (uint64_t)", D, ".u32[0] * _s.u32[0]; ", D, ".u64[1] = (uint64_t)", D, ".u32[2] * _s.u32[2]; }"});
    if (di >= 0 && in(m, {"paddb", "paddw", "psubb", "psubw", "paddd", "psubd", "paddq", "psubq"})) {
        char c = m.back();
        V k = c == 'b' ? "u8" : c == 'w' ? "u16" : c == 'd' ? "u32" : "u64", n = c == 'b' ? "16" : c == 'w' ? "8" : c == 'd' ? "4" : "2";
        return one({"{ xmm_t _s = ", xmm(s), "; for (int _k = 0; _k < ", n, "; _k++) ", D, ".", k, "[_k] ", m[1] == 'a' ? "+" : "-", "= _s.", k, "[_k]; }"});
    }
    if (di >= 0) if (const Tab *p = find(SHIFTS, m)) {
        S c = s.imm() ? num(s.v & 0xFF) + "u" : lane(s, 0, "u64"), top = num(p->b - 1), b;
        if (p->c) b = cat({D, ".", p->a, "[_k] = ", D, ".", p->a, "[_k] >> (_c > ", top, " ? ", top, " : (int)_c);"});
        else b = cat({D, ".", p->a, "[_k] = _c > ", top, " ? 0 : (", ctype(p->a), ")(", D, ".", p->a, "[_k] ", starts(m, "psrl") ? ">>" : "<<", " _c);"});
        return one({"{ uint64_t _c = ", c, "; for (int _k = 0; _k < ", num(128 / p->b), "; _k++) ", b, " }"});
    }
    if (di >= 0) if (const Tab *p = find(PCMP, m)) {
        S uk = cat({"u", p->a + 1}), i8 = "(int8_t)";
        bool b8 = !strcmp(p->a, "i8");
        V k = b8 ? "u8" : p->a, pre = b8 ? "(int8_t)" : "";
        return one({"{ xmm_t _s = ", xmm(s), "; for (int _k = 0; _k < ", num(p->b), "; _k++) ", D, ".", uk, "[_k] = (", pre, D, ".", k, "[_k] ",
                    p->c ? ">" : "==", " ", pre, "_s.", k, "[_k]) ? (", ctype(uk), ")~0u : 0; }"});
    }
    if (di >= 0 && (m == "pmaxsw" || m == "pminsw"))
        return one({"{ xmm_t _s = ", xmm(s), "; for (int _k = 0; _k < 8; _k++) if (_s.i16[_k] ", m == "pmaxsw" ? ">" : "<", " ", D, ".i16[_k]) ", D, ".i16[_k] = _s.i16[_k]; }"});
    if (m == "pextrw" && si >= 0) return one({write(d, cat({"(uint32_t)", Z, ".u16[", num(im3 & 7), "]"})), ";"});
    if (m == "pinsrw" && di >= 0) return one({D, ".u16[", num(im3 & 7), "] = (uint16_t)(", read(s), ");"});
    if (m == "pmovmskb" && si >= 0)
        return one({"{ uint32_t _m = 0; for (int _k = 0; _k < 16; _k++) _m |= (uint32_t)(", Z, ".u8[_k] >> 7) << _k; ", write(d, "_m"), "; }"});
    if (m == "cvtsi2ss") return one({D, ".f32[0] = (float)(int32_t)(", read(s), ");"});
    if (m == "cvtsi2sd") return one({D, ".f64[0] = (double)(int32_t)(", read(s), ");"});
    V trunc = starts(m, "cvtt") ? "1" : "0";
    if (in(m, {"cvtss2si", "cvttss2si", "cvtsd2si", "cvttsd2si"}))
        return one({write(d, cat({"(uint32_t)sse_cvt_i32((double)", lane(s, 0, m.find("ss") != V::npos ? "f32" : "f64"), ", ", trunc, ")"})), ";"});
    if (m == "cvtss2sd") return one({D, ".f64[0] = (double)", lane(s, 0, "f32"), ";"});
    if (m == "cvtsd2ss") return one({D, ".f32[0] = (float)", lane(s, 0, "f64"), ";"});
    if (m == "cvtps2pi" || m == "cvttps2pi") {
        S lo = cat({"(uint32_t)sse_cvt_i32((double)", lane(s, 0, "f32"), ", ", trunc, ")"}), hi = cat({"(uint32_t)sse_cvt_i32((double)", lane(s, 1, "f32"), ", ", trunc, ")"});
        return one({mm_write(d, cat({"((uint64_t)", hi, " << 32 | ", lo, ")"})), ";"});
    }
    if (m == "cvtpi2ps") return one({"{ uint64_t _v = ", mm_read(s), "; ", D, ".f32[0] = (float)(int32_t)_v; ", D, ".f32[1] = (float)(int32_t)(_v >> 32); }"});
    if (m == "cvtdq2ps") return one({"{ xmm_t _s = ", xmm(s), "; for (int _k = 0; _k < 4; _k++) ", D, ".f32[_k] = (float)_s.i32[_k]; }"});
    if (m == "cvtps2dq" || m == "cvttps2dq")
        return one({"{ xmm_t _s = ", xmm(s), "; for (int _k = 0; _k < 4; _k++) ", D, ".i32[_k] = sse_cvt_i32((double)_s.f32[_k], ", trunc, "); }"});
    if (m == "cvtps2pd") return one({"{ float _a = ", lane(s, 0, "f32"), ", _b = ", lane(s, 1, "f32"), "; ", D, ".f64[0] = _a; ", D, ".f64[1] = _b; }"});
    if (m == "cvtpd2ps") return one({"{ xmm_t _s = ", xmm(s), "; ", D, ".f32[0] = (float)_s.f64[0]; ", D, ".f32[1] = (float)_s.f64[1]; ", D, ".u64[1] = 0; }"});
    if (m == "cvtdq2pd")
        return one({"{ int32_t _a = (int32_t)", lane(s, 0, "u32"), ", _b = (int32_t)", lane(s, 1, "u32"), "; ", D, ".f64[0] = _a; ", D, ".f64[1] = _b; }"});
    return one({"; /* UNIMPLEMENTED: ", m, " */"});
}

/* ---- everything else ---- */
static const char *MMX_OPS[] = {"paddw", "paddd", "paddsw", "psubw", "psubd", "psubsw", "pmulhw", "pmullw", "pmaddwd", "punpcklwd", "punpckhwd", "punpcklbw",
    "punpckhbw", "punpckldq", "punpckhdq", "packssdw", "packuswb", "pcmpeqw", "pcmpgtw", "pcmpeqd", "pcmpgtd", "paddb", "psubb", "paddsb", "psubsb",
    "paddusb", "psubusb", "paddusw", "psubusw", "pcmpeqb", "pcmpgtb", "packsswb"};
static bool prefix(u8 b) { return in(V((const char *)&b, 1), {"\x26", "\x2E", "\x36", "\x3E", "\x64", "\x65", "\x66", "\x67", "\xF0", "\xF2", "\xF3"}); }
static u8 opcode(const Insn &i) { for (int k = 0; k < i.size; k++) if (!prefix(i.bytes[k])) return i.bytes[k]; return 0; }

void Lifter::body(const Insn &i, int64_t push_prev) {
    V raw = i.mnem, m = raw;
    if (starts(m, "lock")) m = m.size() > 5 ? m.substr(5) : V(i.ops_text, strcspn(i.ops_text, " "));
    V last = m.substr(m.rfind(' ') + 1);
    if ((last == "ret" || last == "retn") && in(m.substr(0, m.find(' ')), {"rep", "repz", "repe", "bnd"})) m = last;
    const Op &p = i.op[0], &q = i.op[1];
    const int n = i.nops;
    const S &C = comment;
    if (sse(i, m)) return;
    const char c0 = m[0];

    if (c0 != 'f') {                                         /* the common ones first; the names are all different */
    if (m == "mov") { if (n == 2) line({write(p, read(q)), "; ", C}); return; }
    if (m == "movzx") { if (n == 2) line({write(p, cat({"(uint32_t)", read(q)})), "; ", C}); return; }
    if (m == "movsx") { if (n == 2) line({write(p, cat({q.size == 1 ? "(int32_t)(int8_t)" : "(int32_t)(int16_t)", read(q)})), "; ", C}); return; }
    if (m == "lea") { if (n == 2 && q.mem()) line({write(p, address(q)), "; ", C}); return; }
    if (m == "push" || m == "pop") {
        if (n != 1) return;
        bool b16 = p.isreg() && is_seg(p.reg) ? memchr(i.bytes, 0x66, i.size - 1) != nullptr : bits(p) == 16;
        if (m == "push") line({b16 ? "PUSH16(esp, " : "PUSH32(esp, ", read(p), "); ", C});
        else if (b16) line({write(p, "POP16_VAL(esp)"), "; ", C});
        else if (p.isreg()) line({reg_name(p.reg), " = POP32_VAL(esp); ", C});
        else line({"POP32(esp, ", read(p), "); ", C});
        return;
    }
    if (m == "cmp") {
        if (n == 2) {
            S a = read(p), b = read(q);
            line({"/* cmp ", a, ", ", b, " */ ", C});
            capture(a, b, bits(p));
            line({"_cf = (uint32_t)CMP_B(_flag_a, _flag_b);"});
            flags = "cmp";
        }
        captured = true;
        return;
    }
    if (m == "test") {
        if (n != 2) return;
        S a = read(p), b = read(q);
        line({"/* test ", a, ", ", b, " */ ", C});
        capture(a, b, bits(p));
        line({"_cf = 0;"});
        flags = "test";
        return;
    }
    if (m == "add" || m == "sub") {
        if (n != 2) return;
        S a = read(p), b = read(q);
        bool ad = m == "add";
        capture(a, b, bits(p));
        line({ad ? "_cf = (uint32_t)((uint32_t)(_flag_a + _flag_b) < (uint32_t)_flag_a);" : "_cf = (uint32_t)CMP_B(_flag_a, _flag_b);"});
        line({write(p, cat({a, ad ? " + " : " - ", b})), "; ", C});
        flags = ad ? "add" : "sub";
        return;
    }
    if (m == "and" || m == "or" || m == "xor") {
        if (n != 2) return;
        S a = read(p), b = read(q);
        V o = m == "and" ? " & " : m == "or" ? " | " : " ^ ";
        if (m == "xor" && p.isreg() && q.isreg() && p.reg == q.reg) {
            capture("0", "0", bits(p));
            line({write(p, "0"), "; ", C});
        } else {
            S r = cat({"(", a, o, b, ")"});
            if (m == "and") capture(a, b, bits(p)); else capture(r, r, bits(p));
            line({write(p, cat({a, o, b})), "; ", C});
        }
        line({"_cf = 0;"});
        flags = m == "and" ? "and" : m == "or" ? "or" : "xor";
        return;
    }
    if (m == "inc" || m == "dec") {
        if (n != 1) return;
        S a = read(p);
        capture(a, "1", bits(p));
        line({write(p, cat({a, m == "inc" ? " + 1" : " - 1"})), "; ", C});
        flags = m == "inc" ? "inc" : "dec";
        return;
    }
    u32 t = 0;
    if (m == "call") {
        static const u8 SYSENTER[] = {0xBA, 0x00, 0x03, 0xFE, 0x7F};
        if (i.size == 2 && i.bytes[0] == 0xFF && i.bytes[1] == 0x12 && prev && prev->size == 5 && !memcmp(prev->bytes, SYSENTER, 5)) {
            line({"edx = esp + 4; RECOMP_REGS_OUT(); recomp_syscall(0x2e); RECOMP_REGS_IN(); ", C});
            flags = nullptr;
            return;
        }
        if (i.target(t) && t) {
            if (std::binary_search(f.im.iat.begin(), f.im.iat.end(), t)) die("a call to an import's slot at " + x8(i.addr));
            if (lifted(t)) line({"RECOMP_CALL(sub_", x8(t), "); ", C});
            else line({"RECOMP_ICALL(0x", x8(t), "u); ", C, " /* not lifted */"});
        } else if (n && p.mem()) line({"RECOMP_ICALL(MEM32(", ADDR(p), ")); ", C});
        else if (n && p.isreg()) line({"RECOMP_ICALL(", read(p), "); ", C});
        else line({"RECOMP_ICALL(0); /* unresolved */ ", C});
        line({"RECOMP_FLAGS_IN();"});
        flags = nullptr;
        return;
    }
    if (m == "ret" || m == "retn") {
        if (push_jmp && !n)
            line({"{ uint32_t _rt = MEM32(esp); esp += 4; RECOMP_FLAGS_OUT(); if (_rt != RECOMP_RETADDR) RECOMP_RET_JUMP(_rt); " RET " } /* push; ret: a jump */ ", C});
        else line({"RECOMP_FLAGS_OUT(); esp += ", num(n && p.imm() ? 4 + p.v : 4), "; " RET " ", C});
        return;
    }
    if (m == "retf") return line({RET " /* far return */ ", C});
    if (m == "jmp") {
        if (i.target(t) && t) {
            if (push_prev > (int64_t)i.addr && lifted(t) && (lifted(push_prev) || label(push_prev))) {
                line({"esp += 4; RECOMP_CALL(sub_", x8(t), "); RECOMP_FLAGS_IN(); /* a call returning to 0x", x8(push_prev), " */ ", C});
                if (label(push_prev)) line({"goto L_", x8(push_prev), ";"});
                else line({"RECOMP_FLAGS_OUT(); RECOMP_ITAIL(0x", x8(push_prev), "u); " RET});
            } else if (!label(t)) line({"RECOMP_ITAIL(0x", x8(t), "u); " RET " ", C});
            else line({"goto L_", x8(t), "; ", C});
        } else if (n && p.mem()) jump(cat({"MEM32(", ADDR(p), ")"}));
        else if (n && p.isreg()) jump(read(p));
        else line({"RECOMP_ITAIL(0); " RET " /* unresolved */ ", C});
        return;
    }
    if (c0 == 'j' && cond(m.substr(1))) {
        S c = condition(m);
        if (i.target(t) && t && !label(t)) line({"if (", c, ") { RECOMP_ITAIL(0x", x8(t), "u); " RET " } ", C});
        else if (t) line({"if (", c, ") goto L_", x8(t), "; ", C});
        else line({"if (", c, ") { /* indirect jcc */ } ", C});
        return;
    }
    if (m == "nop" || starts(m, "nop")) return line({"/* nop */ ", C});
    if (m == "int3") return line({"/* int3 breakpoint */ " RET " ", C});
    if (m == "leave") return line({"esp = ebp; ebp = POP32_VAL(esp); ", C});
    if (m == "shl" || m == "sal" || m == "shr" || m == "sar") {
        if (n != 2) return;
        int k, w = bits(p);
        S a = read(p), b = count(q, k), r;
        if (m == "sar") r = cat({"(uint32_t)((int32_t)", w == 32 ? a : cat({"(int32_t)(int", num(w), "_t)(", a, ")"}), " >> ", b, ")"});
        else r = cat({a, m == "shr" ? " >> " : " << ", b});
        line({"if (", b, ") _cf = ", shift_out(a, b, k, w, m == "sar" ? 'a' : m == "shr" ? 'r' : 'l'), "; ", C});
        shift_flags(cat({"(", r, ")"}), b, w);
        if (m == "sar") line({write(p, r), ";"}); else line({write(p, r), "; ", C});
        flags = nullptr;
        return;
    }
    if (m == "shrd" || m == "shld") {
        if (n != 3) return;
        bool r = m == "shrd";
        int k, w = bits(p);
        S d = read(p), s = read(q), c = count(i.op[2], k), W = num(w);
        S live = k < 0 ? cat({"(", c, ") && (", c, ") < ", W}) : 0 < k && k < w ? "1" : "0";
        flags = nullptr;
        if (live == "0") return line({"/* ", m, " by ", c, ": undefined, dst held */ ", C});
        S e = cat({"((", live, ") ? (((", d, ") ", r ? ">>" : "<<", " (", c, ")) | ((uint32_t)(", s, ") ", r ? "<<" : ">>", " (", W, " - (", c, ")))) : (", d, "))"});
        line({"if (", live, ") _cf = ", shift_out(d, c, k, w, r ? 'r' : 'l'), "; ", C});
        shift_flags(e, live, w);
        line({write(p, e), ";"});
        return;
    }
    if (m == "imul" && n > 1) {
        const Op &a = i.op[n - 2], &b = i.op[n - 1];
        line({write(p, cat({"(uint32_t)((uint32_t)", read(a), " * (uint32_t)", read(b), ")"})), "; ", C});
        return;
    }
    if (m == "mul" || m == "imul") {
        if (!n) return;
        S a = read(p);
        bool u = m == "mul";
        int w = p.size;
        if (w == 1 && u) {
            line({"{ uint32_t _r = (uint32_t)LO8(eax) * (uint8_t)(", a, "); ", C});
            line({"  SET_LO16(eax, _r); uint32_t _ov = (_r >> 8) != 0;"});
        } else if (w == 1) {
            line({"{ int32_t _r = (int32_t)(int8_t)LO8(eax) * (int8_t)(", a, "); ", C});
            line({"  SET_LO16(eax, (uint16_t)_r); uint32_t _ov = _r != (int8_t)_r;"});
        } else if (w == 2 && u) {
            line({"{ uint32_t _r = (uint32_t)LO16(eax) * (uint16_t)(", a, "); ", C});
            line({"  SET_LO16(eax, _r); SET_LO16(edx, _r >> 16); uint32_t _ov = (_r >> 16) != 0;"});
        } else if (w == 2) {
            line({"{ int32_t _r = (int32_t)(int16_t)LO16(eax) * (int16_t)(", a, "); ", C});
            line({"  SET_LO16(eax, (uint16_t)_r); SET_LO16(edx, (uint16_t)(_r >> 16)); uint32_t _ov = _r != (int16_t)_r;"});
        } else if (u) {
            line({"{ uint64_t _r = (uint64_t)eax * (uint32_t)(", a, "); ", C});
            line({"  eax = (uint32_t)_r; edx = (uint32_t)(_r >> 32); uint32_t _ov = edx != 0;"});
        } else {
            line({"{ int64_t _r = (int64_t)(int32_t)eax * (int32_t)(", a, "); ", C});
            line({"  eax = (uint32_t)_r; edx = (uint32_t)(_r >> 32); uint32_t _ov = _r != (int32_t)_r;"});
        }
        line({"  _flag_k = FK_EFLAGS; _flag_a = _ov ? 0x801u : 0u; _flag_b = 0; _cf = _ov; }"});
        flags = nullptr;
        return;
    }
    if (m == "div" || m == "idiv") {
        if (n != 1) return;
        S a = read(p);
        bool u = m == "div";
        int w = p.size;
        if (w == 1 && u) {
            line({"{ uint32_t _n = LO16(eax), _d = (uint8_t)(", a, "); ", C});
            line({"  SET_LO16(eax, _d ? ((_n % _d) << 8) | ((_n / _d) & 0xFFu) : 0u); }"});
        } else if (w == 1) {
            line({"{ int32_t _n = (int16_t)LO16(eax), _d = (int8_t)(", a, "); ", C});
            line({"  SET_LO16(eax, _d ? (((uint32_t)(_n % _d) & 0xFFu) << 8) | ((uint32_t)(_n / _d) & 0xFFu) : 0u); }"});
        } else if (w == 2 && u) {
            line({"{ uint32_t _n = (LO16(edx) << 16) | LO16(eax), _d = (uint16_t)(", a, "); ", C});
            line({"  SET_LO16(eax, _d ? _n / _d : 0u); SET_LO16(edx, _d ? _n % _d : 0u); }"});
        } else if (w == 2) {
            line({"{ int32_t _n = (int32_t)((LO16(edx) << 16) | LO16(eax)), _d = (int16_t)(", a, "); ", C});
            line({"  int _ok = _d && !(_d == -1 && _n == INT32_MIN);"});
            line({"  SET_LO16(eax, _ok ? (uint32_t)(_n / _d) : 0u); SET_LO16(edx, _ok ? (uint32_t)(_n % _d) : 0u); }"});
        } else if (u) {
            line({"{ uint64_t _dividend = ((uint64_t)edx << 32) | eax; uint32_t _dv = (uint32_t)", a, "; ", C});
            line({"  if (_dv) { eax = (uint32_t)(_dividend / _dv); edx = (uint32_t)(_dividend % _dv); }"});
            line({"  else { eax = 0; edx = 0; } }"});
        } else {
            line({"{ int64_t _dividend = (int64_t)(((uint64_t)edx << 32) | eax); int32_t _dv = (int32_t)", a, "; ", C});
            line({"  if (_dv && !(_dv == -1 && _dividend == INT64_MIN)) { eax = (uint32_t)((int32_t)(_dividend / _dv)); edx = (uint32_t)((int32_t)(_dividend % _dv)); }"});
            line({"  else { eax = 0; edx = 0; } }"});
        }
        return;
    }
    if (starts(m, "set") && cond(m.substr(3))) { if (n == 1) line({write(p, cat({"(", condition(m), ") ? 1 : 0"})), "; ", C}); return; }
    if (starts(m, "cmov") && cond(m.substr(4))) { if (n == 2) line({"if (", condition(m), ") { ", write(p, read(q)), "; } ", C}); return; }
    if (m == "neg") {
        if (n != 1) return;
        S a = read(p);
        capture("0", a, bits(p));
        line({"_cf = (", a, ") != 0;"});
        line({write(p, cat({"(uint32_t)(0u - (uint32_t)", a, ")"})), "; ", C});
        flags = "sub";
        return;
    }
    if (m == "not") { if (n == 1) line({write(p, "~" + read(p)), "; ", C}); return; }
    if (m == "xchg") {
        if (n != 2) return;
        S a = read(p), b = read(q);
        line({"{ uint32_t _tmp = ", a, "; ", C});
        line({"  ", write(p, b), ";"});
        line({"  ", write(q, "_tmp"), "; }"});
        return;
    }
    if (m == "bswap") { if (n == 1) line({write(p, cat({"BSWAP32(", read(p), ")"})), "; ", C}); return; }
    if (m == "pushad" || m == "pushal") return line({"PUSHAD(); ", C});
    if (m == "popad" || m == "popal") return line({"POPAD(); ", C});
    if (m == "pushfd" || m == "pushf") return line({m == "pushf" ? "PUSH16" : "PUSH32", "(esp, recomp_eflags(_flag_k, _flag_a, _flag_b, _cf, _df)); ", C});
    if (m == "popfd" || m == "popf") {
        line({"{ uint32_t _fl = ", m == "popf" ? "POP16_VAL" : "POP32_VAL", "(esp); ", C});
        line({"  _flag_k = FK_EFLAGS; _flag_a = _fl; _flag_b = 0;"});
        line({"  _cf = _fl & 1u; _df = (_fl & 0x400u) ? -1 : 1; }"});
        flags = nullptr;
        return;
    }
    if (m == "rol" || m == "ror" || m == "rcl" || m == "rcr") {
        if (n != 2) return;
        int w = bits(p);
        bool c = m[1] == 'c', r = m[2] == 'r' || m == "ror";
        S mask = w == 32 ? S("0xFFFFFFFFu") : num((1 << w) - 1) + "u", top = num(w - 1), in = c ? S("_cf") : S("_rb"), step;
        if (r) step = cat({"uint32_t _rb = _rv & 1u; _rv = ((_rv >> 1) | (", in, " << ", top, ")) & ", mask, "; _cf = _rb;"});
        else step = cat({"uint32_t _rb = (_rv >> ", top, ") & 1u; _rv = ((_rv << 1) | ", in, ") & ", mask, "; _cf = _rb;"});
        line({"{ uint32_t _rv = (", read(p), ") & ", mask, ", _rn = ((", read(q), ") & 31) % ", num(c ? w + 1 : w), "u; for (uint32_t _i=0;_i<_rn;_i++){ ", step,
              " } if (_rn) { _flag_a = recomp_eflags_setcf(_flag_k, _flag_a, _flag_b, _cf, _df); _flag_b = 0; _flag_k = FK_EFLAGS; } ", write(p, "_rv"), "; } ", C});
        flags = nullptr;
        return;
    }
    if (m == "bt" || m == "bts" || m == "btr" || m == "btc") {
        if (n != 2) return;
        S a, x, w, v = cat({"_flag_a ", m == "bts" ? "|" : m == "btr" ? "& ~" : "^", " (1u << _flag_b)"});
        if (p.mem() && q.isreg()) {
            S off = read(q);
            a = cat({"MEM32(((", ADDR(p), ") + (uint32_t)(((int32_t)(", off, ") >> 5) * 4)))"});
            x = cat({"((", off, ") & 31)"}), w = cat({a, " = ", v});
        } else a = read(p), x = cat({"((", read(q), ") & 31)"}), w = write(p, v);
        line({"/* ", m, " ", a, ", ", x, " */ ", C});
        capture(a, x, 32);
        line({"_cf = (_flag_a >> _flag_b) & 1u;"});
        flags = "bt";
        if (m != "bt") line({w, "; ", C});
        return;
    }
    if (m == "adc") {
        if (n != 2) return;
        line({"{ uint32_t _aa = ", read(p), ", _ab = ", read(q), ", _ac = _cf; ", C});
        line({"  ", write(p, "_aa + _ab + _ac"), ";"});
        line({"  _flag_a = recomp_flags_adc(_aa, _ab, _ac); _flag_b = 0;"});
        line({"  _flag_k = FK_EFLAGS; _cf = _flag_a & 1u; }"});
        flags = nullptr;
        return;
    }
    if (m == "sbb") {
        if (n != 2) return;
        line({"{ uint32_t _sa = ", read(p), ", _sb = ", read(q), ", _sc = _cf; ", C});
        line({"  ", write(p, p.isreg() && q.isreg() && p.reg == q.reg ? "_sc ? 0xFFFFFFFFu : 0" : "_sa - _sb - _sc"), ";"});
        line({"  _flag_a = recomp_flags_sbb(_sa, _sb, _sc); _flag_b = 0;"});
        line({"  _flag_k = FK_EFLAGS; _cf = _flag_a & 1u; }"});
        flags = nullptr;
        return;
    }
    u8 oc = opcode(i);
    if (last.size() == 5 && in(last.substr(0, 4), {"movs", "stos", "lods"}) && oc >= 0xA4 && oc <= 0xAD && (oc < 0xA6 || oc > 0xA9)) {
        bool rep = m.find(' ') != V::npos;
        for (int k = 0; k < 4 && k < i.size; k++) rep |= i.bytes[k] == 0xF2 || i.bytes[k] == 0xF3;
        int z = last[4] == 'b' ? 1 : last[4] == 'w' ? 2 : 4;
        S E = num(z), stp = z == 1 ? S("_df") : "_df * " + E, M = cat({"MEM", num(z * 8), "("});
        if (last[0] == 'm') {
            if (rep) line({"{ uint32_t _b = ecx * ", E, "u; ", C, " recomp_rep_movs(edi, esi, ecx, ", E, "u, _df); if (_df > 0) { esi += _b; edi += _b; } else { esi -= _b; edi -= _b; } ecx = 0; }"});
            else line({M, "edi) = ", M, "esi); esi += ", stp, "; edi += ", stp, "; ", C});
        } else if (last[0] == 's') {
            auto fill = [&](const S &a) {
                return z == 1 ? cat({"memset((void*)ADDR(", a, "), LO8(eax), _n)"}) : z == 2 ? cat({"MEMSET16((void*)ADDR(", a, "), (uint16_t)LO16(eax), _n)"})
                                                                                             : cat({"MEMSET32((void*)ADDR(", a, "), eax, _n)"});
            };
            if (rep) line({"{ uint32_t _n = ecx, _b = _n * ", E, "u; ", C, " if (_df > 0) { ", fill("edi"), "; edi += _b; } else { ", fill(cat({"edi - _b + ", E, "u"})), "; edi -= _b; } ecx = 0; }"});
            else line({M, "edi) = ", z == 1 ? "LO8(eax)" : z == 2 ? "(uint16_t)LO16(eax)" : "eax", "; edi += ", stp, "; ", C});
        } else if (z == 4) line({"eax = MEM32(esi); esi += _df * 4; ", C});
        else line({z == 1 ? "SET_LO8(eax, " : "SET_LO16(eax, ", M, "esi)); esi += ", stp, "; ", C});
        return;
    }
    if (last.size() == 5 && in(last.substr(0, 4), {"cmps", "scas"}) && (oc == 0xA6 || oc == 0xA7 || oc == 0xAE || oc == 0xAF)) {
        V rep = m.size() > last.size() ? m.substr(0, m.find(' ')) : V();
        int z = last[4] == 'b' ? 1 : last[4] == 'w' ? 2 : 4;
        S M = cat({"MEM", num(z * 8), "("}), stp = z == 1 ? S("_df") : cat({"(_df * ", num(z), ")"}), load;
        if (last[0] == 'c') load = cat({"_a = ", M, "esi); _b = ", M, "edi); esi += ", stp, "; edi += ", stp, ";"});
        else load = cat({"_a = ", z == 1 ? "LO8(eax)" : z == 2 ? "LO16(eax)" : "eax", "; _b = ", M, "edi); edi += ", stp, ";"});
        V stop = in(rep, {"rep", "repe", "repz"}) ? "_a != _b" : in(rep, {"repne", "repnz"}) ? "_a == _b" : "";
        if (stop.empty()) line({"{ uint32_t _a, _b; ", load, " _flag_a = _a; _flag_b = _b; _cf = (uint32_t)CMP_B(_a, _b); } ", C}), flags = "cmp";
        else line({"if (ecx) { uint32_t _a = 0, _b = 0; while (ecx) { ", load, " ecx--; if (", stop, ") break; } _flag_a = _a; _flag_b = _b; "
                   "_cf = (uint32_t)CMP_B(_a, _b); _flag_k = FK_CMP; } ", C}), flags = nullptr;
        captured = true;
        return;
    }
    if (m == "lahf") return line({"SET_HI8(eax, (recomp_eflags(_flag_k, _flag_a, _flag_b, _cf, _df) & 0xD5u) | 2u); ", C});
    if ((m == "bsf" || m == "bsr") && n == 2) {
        line({"{ uint32_t _v = ", read(q), ", _i; if (_v) { ", m == "bsf" ? "for (_i = 0; !((_v >> _i) & 1u); _i++) ; " : "for (_i = 31; !((_v >> _i) & 1u); _i--) ; ",
              write(p, "_i"), "; } _flag_a = _flag_b = _v; } _cf = 0; ", C});
        flags = "test", captured = true;
        return;
    }
    if (m == "xadd" && n == 2) {
        S a = read(p), b = read(q);
        capture(a, b, bits(p));
        line({"_cf = (uint32_t)((uint32_t)(_flag_a + _flag_b) < (uint32_t)_flag_a);"});
        line({"{ uint32_t _old = ", a, ", _sum = ", a, " + ", b, "; ", write(q, "_old"), "; ", write(p, "_sum"), "; } ", C});
        flags = "add";
        return;
    }
    if (m == "cmpxchg" && n == 2) {
        int w = bits(p);
        V acc = w == 32 ? "eax" : w == 16 ? "LO16(eax)" : "LO8(eax)", set = w == 32 ? "eax = _d" : w == 16 ? "SET_LO16(eax, _d)" : "SET_LO8(eax, _d)";
        S d = read(p);
        capture(acc, d, w);
        line({"_cf = (uint32_t)((uint32_t)_flag_a < (uint32_t)_flag_b);"});
        line({"{ uint32_t _d = ", d, "; if (", acc, " == _d) { ", write(p, read(q)), "; } else { ", set, "; } } ", C});
        flags = "cmp";
        return;
    }
    if (m == "cmpxchg8b" && n == 1 && p.mem()) {
        line({"{ uint32_t _a = ", ADDR(p), ", _zf; uint64_t _q = MEM64(_a); if (_q == (((uint64_t)edx << 32) | eax)) { MEM64(_a) = ((uint64_t)ecx << 32) | ebx; _zf = 0x40u; } "
              "else { eax = (uint32_t)_q; edx = (uint32_t)(_q >> 32); _zf = 0; } _flag_a = (recomp_eflags(_flag_k, _flag_a, _flag_b, _cf, _df) & ~0x40u) | _zf; "
              "_flag_b = 0; _flag_k = FK_EFLAGS; } ", C});
        flags = nullptr;
        return;
    }
    if (m == "sahf") {
        line({"_flag_a = (eax >> 8) & 0xD5u; _flag_b = 0; _cf = _flag_a & 1u; _flag_k = FK_EFLAGS; ", C});
        flags = "eflags", captured = true;
        return;
    }
    if (m == "xlatb" || m == "xlat") return line({"SET_LO8(eax, MEM8(ebx + LO8(eax))); ", C});
    if (m == "int" && n && (p.v == 0x2B || p.v == 0x2E)) {
        line({"RECOMP_REGS_OUT(); recomp_syscall(", fmt("0x%02llx", p.v), "); RECOMP_REGS_IN(); ", C});
        flags = nullptr;
        return;
    }
    if (m == "int1" || (m == "int" && strcmp(i.ops_text, "3") && strcmp(i.ops_text, "0x3")))
        return line({"RECOMP_TRAP(", m == "int1" ? "0x80000004u" : "0xC0000005u", ", 0x", x8(i.addr), "u); ", C});
    if (m == "cdq") return line({"edx = ((int32_t)eax < 0) ? 0xFFFFFFFFu : 0; ", C});
    if (m == "cwde") return line({"eax = (uint32_t)(int32_t)(int16_t)LO16(eax); ", C});
    if (m == "cwd") return line({"edx = ((int16_t)LO16(eax) < 0) ? 0xFFFFu : 0; ", C});
    if (m == "cbw") return line({"SET_LO16(eax, (uint16_t)(int16_t)(int8_t)LO8(eax)); ", C});
    if (m == "cld") return line({"_df = 1; ", C});
    if (m == "std") return line({"_df = -1; ", C});
    if (m == "clc" || m == "stc" || m == "cmc") {
        line({"{ ", m == "cmc" ? "_cf = !(recomp_eflags(_flag_k, _flag_a, _flag_b, _cf, _df) & 1u);" : m == "clc" ? "_cf = 0;" : "_cf = 1;",
              " _flag_a = recomp_eflags_setcf(_flag_k, _flag_a, _flag_b, _cf, _df); _flag_b = 0; _flag_k = FK_EFLAGS; } ", C});
        flags = nullptr;
        return;
    }
    if (m == "enter") { if (n >= 2) line({"PUSH32(esp, ebp); ebp = esp; esp -= ", read(p), "; ", C}); return; }
    if (m == "cpuid") return line({"CPUID(eax, ebx, ecx, edx); ", C});
    if (m == "rdtsc") return line({"{ uint64_t _t = __rdtsc(); eax = (uint32_t)_t; edx = (uint32_t)(_t >> 32); } ", C});
    if (m == "jecxz" || m == "jcxz") { if (n && p.imm()) line({"if (", m == "jecxz" ? "ecx" : "LO16(ecx)", " == 0) ", branch_to(p.v), " ", C}); return; }
    if (m == "loop" || m == "loope" || m == "loopne") {
        if (!n || !p.imm()) return;
        if (m == "loop") line({"if (--ecx != 0) ", branch_to(p.v), " ", C});
        else line({"{ int _zc = (", condition(m == "loope" ? "je" : "jne"), "); if (--ecx != 0 && _zc) ", branch_to(p.v), " } ", C});
        return;
    }
    if (m == "les" || m == "lds" || m == "lss") {
        if (n >= 2 && q.mem()) line({write(p, cat({"MEM32(", ADDR(q), ")"})), "; _seg_", m.substr(1), " = MEM16(", ADDR(q), " + 4); ", C});
        return;
    }
    if (m == "out" || m == "outsb" || m == "outsd" || m == "in") return line({"/* ", m, ": no port I/O under Win32 */ ", C});
    if (m == "wait") return line({"/* fwait */ ", C});
    if (m == "pand" || m == "pandn" || m == "por" || m == "pxor")
        return line({mm_write(p, cat({m == "pandn" ? "(~" : "(", mm_read(p), m == "por" ? " | " : m == "pxor" ? " ^ " : " & ", mm_read(q), ")"})), "; ", C});
    if (c0 == 'p') for (auto o : MMX_OPS) if (m == o) return line({mm_write(p, cat({"mmx_", m, "(", mm_read(p), ", ", mm_read(q), ")"})), "; ", C});
    if (in(m, {"psllq", "psrlq", "psllw", "psrlw", "psraw", "pslld", "psrld", "psrad"})) {
        S c;
        if (q.imm()) c = num(q.v & 0xFF);
        else if (mi(q) >= 0) { S r = cat({"_mm[", num(mi(q)), "]"}); c = cat({"(", r, " > 63 ? 64 : (uint32_t)", r, ")"}); }
        else c = cat({"(uint32_t)(", read(q), ")"});
        return line({mm_write(p, cat({"mmx_", m, "(", mm_read(p), ", ", c, ")"})), "; ", C});
    }
    if (m == "movq" || m == "movntq") return line({mm_write(p, mm_read(q)), "; ", C});
    if (m == "sfence" || m == "mfence" || starts(m, "prefetch")) return line({"/* ", m, " */ ", C});
    if (m == "lfence") return line({"/* lfence */ ", C});
    if (m == "movd") {
        if (mi(p) >= 0) line({"_mm[", num(mi(p)), "] = (uint64_t)(uint32_t)(", read(q), "); ", C});
        else line({write(p, cat({"(uint32_t)", mm_read(q)})), "; ", C});
        return;
    }
    if (m == "emms") return line({"/* emms */ ", C});
    } else {                                                 /* x87 */
    auto A = [&] { return ADDR(p); };
    if (m == "fld") {
        if (!n) return;
        if (!p.mem()) line({"fp_push(", st(sti(p)), "); ", C});
        else if (p.size == 4) line({"fp_push(*(float*)&MEM32(", A(), ")); ", C});
        else if (p.size == 8) line({"fp_push(*(double*)ADDR(", A(), ")); ", C});
        else line({"fp_push(fp_ld80((const uint8_t*)ADDR(", A(), "))); ", C});
        return;
    }
    if (m == "fild") {
        if (!n || !p.mem()) return;
        if (p.size == 2) line({"fp_push((double)(int16_t)MEM16(", A(), ")); ", C});
        else if (p.size == 4) line({"fp_push((double)(int32_t)MEM32(", A(), ")); ", C});
        else line({"fp_push_i64((int64_t)MEM64(", A(), ")); ", C});
        return;
    }
    if (m == "fstp" || m == "fst") {
        if (!n) return;
        bool pop = m == "fstp";
        if (!p.mem()) {
            S k = num(sti(p));
            line({"{ _ST(", k, ") = _ST(0); _STI(", k, ") = _STI(0); ", pop ? "fp_pop(); } " : "} ", C});
        } else if (p.size == 4) line({"{ float _v = (float)", pop ? "fp_pop()" : "_ST(0)", "; *(float*)ADDR(", A(), ") = _v; } ", C});
        else if (p.size == 8) {
            if (pop) line({"{ double _v = fp_pop(); *(double*)ADDR(", A(), ") = _v; } ", C});
            else line({"*(double*)ADDR(", A(), ") = _ST(0); ", C});
        } else if (pop) line({"fp_st80((uint8_t*)ADDR(", A(), "), fp_pop()); ", C});
        return;
    }
    if (m == "fistp" || m == "fist") {
        if (!n || !p.mem()) return;
        bool pop = m == "fistp";
        V s = pop ? "fp_pop()" : "_ST(0)";
        if (p.size == 2) line({"MEM16(", A(), ") = (int16_t)fp_to_int(", s, "); ", C});
        else if (p.size == 4) line({"MEM32(", A(), ") = (uint32_t)(int32_t)fp_to_int(", s, "); ", C});
        else line({"{ int64_t _q = fp_st0_to_i64(_ST(0), _STI(0), _fpu_cw);", pop ? " (void)fp_pop();" : "", " MEM64(", A(), ") = (uint64_t)_q; } ", C});
        return;
    }
    if (m == "fadd" || m == "fsub" || m == "fmul" || m == "fdiv") {
        V o = m == "fadd" ? " += " : m == "fsub" ? " -= " : m == "fmul" ? " *= " : " /= ";
        if (n) line({fpu_dst(i), o, fpu_src(i), "; ", C}); else line({"_ST(0)", o, "_ST(1); ", C});
        return;
    }
    if (m == "fsubr" || m == "fdivr") { if (n) line({fpu_dst(i), " = ", fpu_src(i), m == "fsubr" ? " - " : " / ", fpu_dst(i), "; ", C}); return; }
    if (in(m, {"faddp", "fmulp", "fsubp", "fsubrp", "fdivp", "fdivrp"})) {
        S d = fpu_popdst(i), e = m == "faddp" ? d + " += _v" : m == "fmulp" ? d + " *= _v" : m == "fsubp" ? d + " -= _v" : m == "fsubrp" ? cat({d, " = _v - ", d})
            : m == "fdivp" ? cat({d, " = ", d, " / _v"}) : cat({d, " = _v / ", d});
        return line({"{ double _v = fp_pop(); ", e, "; } ", C});
    }
    if (m == "fchs") return line({"_ST(0) = -_ST(0); ", C});
    if (m == "fabs") return line({"_ST(0) = fabs(_ST(0)); ", C});
    if (in(m, {"fimul", "fiadd", "fisub", "fisubr", "fidiv", "fidivr"})) {
        if (!n || !p.mem()) return;
        S s = cat({p.size == 2 ? "(double)(int16_t)MEM16(" : "(double)(int32_t)MEM32(", A(), ")"});
        if (m == "fisubr") line({"_ST(0) = ", s, " - _ST(0); ", C});
        else if (m == "fidivr") line({"_ST(0) = ", s, " / _ST(0); ", C});
        else line({"_ST(0) = _ST(0) ", m == "fimul" ? "*" : m == "fiadd" ? "+" : m == "fisub" ? "-" : "/", " ", s, "; ", C});
        return;
    }
    if (m == "fsqrt") return line({"_ST(0) = sqrt(_ST(0)); ", C});
    if (m == "fxch") return line({"fp_xch(", n ? num(sti(i.op[n - 1])) : S("1"), "); ", C});
    static const char *FCMOV[][2] = {{"fcmovb", "jb"}, {"fcmovnb", "jae"}, {"fcmove", "je"}, {"fcmovne", "jne"}, {"fcmovbe", "jbe"}, {"fcmovnbe", "ja"}, {"fcmovu", "jp"}, {"fcmovnu", "jnp"}};
    for (auto &x : FCMOV) if (m == x[0]) return line({"if (", condition(x[1]), ") _ST(0) = ", st(n ? sti(i.op[n - 1]) : 1), "; ", C});
    if (m == "fincstp") return line({"(void)fp_pop(); ", C});
    if (m == "fdecstp" || m == "fldz") return line({"fp_push(0.0); ", C});
    if (m == "ffree" || m == "ffreep") return line({"/* ", m, " (no-op in fixed-window FPU stack) */ ", C});
    if (m == "fcompp" || m == "fucompp") {
        line({"_fpu_cmp = FPU_CMP(_ST(0), _ST(1)); ", C});
        return line({"fp_pop(); fp_pop();"});
    }
    if (in(m, {"fcomi", "fucomi", "fcompi", "fucompi", "fcomip", "fucomip"})) {
        line({"_flag_a = SSE_COMI(_ST(0), ", fpu_src(i), "); _flag_b = 0; _cf = _flag_a & 1u; ", C});
        if (m != "fcomi" && m != "fucomi") line({"fp_pop();"});
        flags = "eflags", captured = true;
        return;
    }
    if (in(m, {"fcom", "fcomp", "fucom", "fucomp"})) {
        line({"_fpu_cmp = FPU_CMP(_ST(0), ", fpu_src(i), "); ", C});
        if (m == "fcomp" || m == "fucomp") line({"fp_pop();"});
        return;
    }
    if (m == "fnstsw" || m == "fstsw") {
        V sw = "((_fpu_cmp >= 0x10000) ? (uint32_t)(_fpu_cmp & 0x4700) : _fpu_cmp == 2 ? 0x4500u : _fpu_cmp < 0 ? 0x0100u : _fpu_cmp == 0 ? 0x4000u : 0x0000u)";
        if (n && p.mem()) line({"MEM16(", A(), ") = (uint16_t)", sw, "; ", C});
        else line({"eax = (eax & 0xFFFF0000u) | ", sw, "; ", C});
        return;
    }
    if (m == "fxam")
        return line({"{ double _v = _ST(0); uint32_t _c = isnan(_v) ? 0x0100u : isinf(_v) ? 0x0500u : _v == 0.0 ? 0x4000u : (fabs(_v) < 2.2250738585072014e-308) ? 0x4400u : 0x0400u; "
                     "if (signbit(_v)) _c |= 0x0200u; _fpu_cmp = (int)(0x10000u | _c); } ", C});
    if (m == "ftst") return line({"_fpu_cmp = FPU_CMP(_ST(0), 0.0); ", C});
    if (m == "fldl2e") return line({"fp_push(1.4426950408889634); /* log2(e) */ ", C});
    if (m == "fldl2t") return line({"fp_push(3.321928094887362); /* log2(10) */ ", C});
    if (m == "fldln2") return line({"fp_push(0.6931471805599453); /* ln(2) */ ", C});
    if (m == "fldlg2") return line({"fp_push(0.30102999566398120); /* log10(2) */ ", C});
    if (m == "fyl2x") return line({"{ double _x = fp_pop(); _ST(0) *= log(_x) / 0.6931471805599453; } ", C});
    if (m == "fyl2xp1") return line({"{ double _x = fp_pop(); _ST(0) *= log(_x + 1.0) / 0.6931471805599453; } ", C});
    if (m == "f2xm1") return line({"_ST(0) = pow(2.0, _ST(0)) - 1.0; ", C});
#define BIG "if (fabs(_ST(0)) >= 9223372036854775808.0 && !isinf(_ST(0))) _fpu_cmp = 0x10400; else { "
    if (m == "fptan") return line({BIG "_ST(0) = tan(_ST(0)); fp_push(1.0); _fpu_cmp = 1; } ", C});
    if (m == "fsin") return line({BIG "_ST(0) = sin(_ST(0)); _fpu_cmp = 1; } ", C});
    if (m == "fcos") return line({BIG "_ST(0) = cos(_ST(0)); _fpu_cmp = 1; } ", C});
    if (m == "fsincos")
        return line({"{ double _a = _ST(0); if (fabs(_a) >= 9223372036854775808.0 && !isinf(_a)) _fpu_cmp = 0x10400; else { _ST(0) = sin(_a); fp_push(cos(_a)); _fpu_cmp = 1; } } ", C});
    if (m == "fpatan") return line({"{ double _x = fp_pop(); _ST(0) = atan2(_ST(0), _x); } ", C});
    if (m == "fprem" || m == "fprem1") return line({"_ST(0) = fmod(_ST(0), _ST(1)); _fpu_cmp = 1; ", C});
    if (m == "fscale") return line({"_ST(0) *= pow(2.0, (double)(int)_ST(1)); ", C});
    if (m == "fnclex" || m == "fclex") return line({"/* fclex: no exception state modelled */ ", C});
    if (m == "fnsave" || m == "fsave" || m == "frstor") return line({"/* ", m, ": FPU state is not a memory image here */ ", C});
    if (m == "fbld") return line({"fp_push_i64(fp_bcd_ld((const uint8_t*)ADDR(", A(), "))); ", C});
    if (m == "fbstp") return line({"{ int64_t _q = fp_st0_to_i64(_ST(0), _STI(0), _fpu_cw); (void)fp_pop(); fp_bcd_st((uint8_t*)ADDR(", A(), "), _q); } ", C});
    if (m == "fxtract") return line({"{ int _e; double _f = frexp(_ST(0), &_e); _ST(0) = _f == 0.0 ? -INFINITY : (double)(_e - 1); fp_push(_f * 2.0); } ", C});
    if (m == "fld1") return line({"fp_push(1.0); ", C});
    if (m == "fldpi") return line({"fp_push(3.14159265358979323846); ", C});
    if (m == "frndint") return line({"_ST(0) = fp_round_cw(_ST(0), _fpu_cw); /* frndint */ ", C});
    if (m == "fwait") return line({"/* fwait */ ", C});
    if (m == "fnstcw" || m == "fstcw") { if (n && p.mem()) line({"MEM16(", A(), ") = _fpu_cw; ", C}); return; }
    if (m == "fldcw") { if (n && p.mem()) line({"_fpu_cw = MEM16(", A(), "); ", C}); return; }
    if (m == "fninit" || m == "finit") return line({"_fpu_cw = 0x037F; ", C});
    }
    if (m == "lfs" || m == "lgs") {
        if (n >= 2 && q.mem()) line({write(p, cat({"MEM32(", ADDR(q), ")"})), "; _seg_", m.substr(1), " = MEM16(", ADDR(q), " + 4); ", C});
        return;
    }
    line({"; /* UNIMPLEMENTED: ", raw, " ", i.ops_text, " */ ", C});
}

void Lifter::instruction(const Insn &i, bool first) {
    if (first) push_jmp = false;
    int64_t pushed = first ? -1 : push_imm;
    captured = false, insn_width = 32;
    comment.clear();
    char at[16];
    snprintf(at, sizeof at, "%08X", i.addr);
    ((((comment += "/* 0x") += at) += ": ") += i.mnem) += ' ';
    (comment += i.ops_text) += " */";
    body(i, pushed);
    prev = &i;
    V m = i.mnem;
    push_imm = m == "push" && i.nops && i.op[0].imm() ? i.op[0].v : -1;
    push_jmp = m == "push" || (push_jmp && (m == "mov" || m == "movzx") &&
        !(i.nops && i.op[0].isreg() && (i.op[0].reg == X86_REG_ESP || i.op[0].reg == X86_REG_SP || i.op[0].reg == X86_REG_EBP)));
    if (captured && flags) {
        if (insn_width < 32) line({"_flag_k = FK_NARROW(", flag_kind(flags), ", ", num(32 - insn_width), ");"});
        else line({"_flag_k = ", flag_kind(flags), ";"});
    }
}

void Lifter::function(const Function &g, S &o) {
    labels.clear();
    out = &o, fn = &g, prev = nullptr, width = 32, push_imm = -1, push_jmp = false, flags = nullptr;
    S at = x8(g.addr);
    add({"void sub_", at, "(void) {\n"
         "    int _fpu_cmp = 0;\n"
         "    uint32_t _cf = 0;  /* carry flag */\n"
         "    int _df = 1;  /* direction flag (1=forward, -1=backward) */\n"
         "    uint32_t _flag_a = 0, _flag_b = 0;  /* flag-operand snapshots */\n"
         "    uint32_t _flag_k = FK_NONE;  /* which instruction wrote them */\n"
         "    /* _ST(8)/_fp_top/_fpu_cw are GLOBAL (shared x87 stack) */\n"
         "    RECOMP_ENTER(0x", at, "u);\n"
         "    RECOMP_REGS_LOCALS\n\n"});
    if (g.blocks[0].start != g.addr && label(g.addr)) add({"    goto L_", at, ";\n\n"});
    auto branch = [](const Insn *i, u32 &t) {
        if ((*i->mnem != 'j' && strncmp(i->mnem, "loop", 4)) || strncmp(i->ops_text, "0x", 2)) return false;
        t = (u32)strtoull(i->ops_text, nullptr, 16);
        return true;
    };
    std::vector<u32> targeted;
    u32 t;
    for (auto &b : g.blocks) if (branch(b.last, t)) targeted.push_back(t);   /* a branch ends its block */
    std::sort(targeted.begin(), targeted.end());
    u32 prev_end = 0;
    bool jcc = false;
    for (auto &b : g.blocks) {
        if (!(jcc && prev_end == b.start && !std::binary_search(targeted.begin(), targeted.end(), b.start))) flags = nullptr;
        jcc = *b.last->mnem == 'j' && strcmp(b.last->mnem, "jmp");
        prev_end = b.last->next();
        labels.push_back(o.size());
        add({"L_", x8(b.start), ":\n"});
        emitted = 0;
        for (const Insn *i = d.get(b.start);; i = d.get(i->next())) {
            if (i == b.last && branch(i, t) && t <= i->addr && label(t)) *out += "    RECOMP_BACKEDGE();\n";
            instruction(*i, i->addr == b.start || label(i->addr));
            if (i == b.last) break;
        }
        if (!emitted) *out += "    ;\n";
        *out += '\n';
    }
    *out += "    RECOMP_REGS_OUT();\n}\n";
}
