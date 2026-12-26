#include "direct.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
typedef std::string S; typedef std::string_view V; typedef unsigned u32; typedef unsigned long long u64;
extern "C" {
P LLVMInt1TypeInContext(P); P LLVMIntTypeInContext(P, unsigned); P LLVMFloatTypeInContext(P); P LLVMDoubleTypeInContext(P); P LLVMVoidTypeInContext(P); P LLVMPointerTypeInContext(P, unsigned);
P LLVMFunctionType(P, P *, unsigned, int); P LLVMVectorType(P, unsigned); P LLVMAddFunction(P, const char *, P); P LLVMGetNamedFunction(P, const char *); P LLVMGetNamedGlobal(P, const char *); P LLVMAddGlobal(P, P, const char *);
P LLVMAppendBasicBlockInContext(P, P, const char *); P LLVMCreateBuilderInContext(P); void LLVMPositionBuilderAtEnd(P, P); void LLVMPositionBuilderBefore(P, P); P LLVMGetInsertBlock(P); P LLVMGetBasicBlockTerminator(P); void LLVMDisposeBuilder(P);
P LLVMBuildAlloca(P, P, const char *); P LLVMBuildLoad2(P, P, P, const char *); P LLVMBuildStore(P, P, P); void LLVMSetVolatile(P, int); void LLVMSetAlignment(P, unsigned);
P LLVMBuildBinOp(P, int, P, P, const char *); P LLVMBuildCast(P, int, P, P, const char *); P LLVMBuildICmp(P, int, P, P, const char *); P LLVMBuildFCmp(P, int, P, P, const char *); P LLVMBuildFNeg(P, P, const char *);
P LLVMBuildBr(P, P); P LLVMBuildCondBr(P, P, P, P); P LLVMBuildSwitch(P, P, P, unsigned); void LLVMAddCase(P, P, P); P LLVMBuildRetVoid(P); P LLVMBuildUnreachable(P); P LLVMBuildPhi(P, P, const char *); void LLVMAddIncoming(P, P *, P *, unsigned);
P LLVMBuildCall2(P, P, P, P *, unsigned, const char *); void LLVMSetTailCallKind(P, int); P LLVMBuildSelect(P, P, P, P, const char *); P LLVMBuildGEP2(P, P, P, P *, unsigned, const char *);
P LLVMConstInt(P, u64, int); P LLVMConstReal(P, double); P LLVMConstArray2(P, P *, u64); P LLVMConstStructInContext(P, P *, unsigned, int); P LLVMTypeOf(P); void LLVMSetGlobalConstant(P, int); P LLVMConstNull(P); P LLVMConstInBoundsGEP2(P, P, P *, unsigned); P LLVMIsAUnaryOperator(P); int LLVMGetInstructionOpcode(P); P LLVMIsAInstruction(P); P LLVMIsAConstantInt(P);
P LLVMGlobalGetValueType(P); void LLVMSetLinkage(P, int); int LLVMGetLinkage(P); void LLVMSetVisibility(P, int); void LLVMSetInitializer(P, P); void LLVMDeleteFunction(P); void LLVMDeleteGlobal(P); P LLVMGetFirstBasicBlock(P); void LLVMDeleteBasicBlock(P);
P LLVMGetNextBasicBlock(P); P LLVMGetFirstInstruction(P); P LLVMGetFirstFunction(P); P LLVMGetNextFunction(P); P LLVMGetFirstUse(P); void LLVMReplaceAllUsesWith(P, P); P LLVMGetUndef(P);
unsigned LLVMGetAttributeCountAtIndex(P, unsigned); void LLVMGetAttributesAtIndex(P, unsigned, P *); void LLVMAddAttributeAtIndex(P, unsigned, P); void LLVMAddCallSiteAttribute(P, unsigned, P); unsigned LLVMCountParamTypes(P); void LLVMGetParamTypes(P, P *); P LLVMGetReturnType(P); int LLVMGetTypeKind(P); unsigned LLVMGetIntTypeWidth(P);
const char *LLVMGetValueName2(P, size_t *); int LLVMIsDeclaration(P);
}
enum { Add = 8, FAdd = 9, Sub = 10, FSub = 11, Mul = 12, FMul = 13, UDiv = 14, SDiv = 15, FDiv = 16, URem = 17, SRem = 18, Shl = 20, LShr = 21, AShr = 22, And = 23, Or = 24, Xor = 25 };
enum { Trunc = 30, ZExt = 31, SExt = 32, FPToUI = 33, FPToSI = 34, UIToFP = 35, SIToFP = 36, FPTrunc = 37, FPExt = 38, PtrToInt = 39, IntToPtr = 40 };
enum { EQ = 32, NE, UGT, UGE, ULT, ULE, SGT, SGE, SLT, SLE };
enum { OEQ = 1, OGT, OGE, OLT, OLE, ONE_, UNE = 14 };
static bool op_is(P v, int o) { return LLVMIsAInstruction(v) && LLVMGetInstructionOpcode(v) == o; }
static bool LLVMIsAFMul(P v) { return op_is(v, 13); }
static bool LLVMIsAFNeg(P v) { return op_is(v, 66); }
struct No { const char *why; };                              /* not ours: clang's */
#include "direct_consts.inc"

struct T { char k = 'i'; u32 bits = 32; bool sg = false; bool vol = false; char ek = 0; u32 eb = 0; bool es = false; };   /* i f v b(ool) x(mm) p(ointer to ek eb es) */
struct Val { P v = 0; T t; bool lv = false; };
struct Tok { char k; V s; u64 n; double d; T t; };           /* n(umber) f(loat) i(dentifier) o(perator) e(nd) */
static T I(u32 b, bool s) { T t; t.bits = b, t.sg = s; return t; }
static T F(u32 b) { T t; t.k = 'f', t.bits = b; return t; }
static T K(char k) { T t; t.k = k; return t; }

struct Gen {
    P cx, m, b = 0, fn = 0, i1, i8, i16, i32, i64, f32, f64, vd, ptr, vv, xm, rf, rft, entry, tmpl[2];
    std::vector<Tok> tk; size_t p = 0;
    std::vector<std::pair<V, Val>> vars;
    std::unordered_map<V, P> labels; std::unordered_set<V> placed;
    std::unordered_map<V, int> macro;
    std::vector<P> made;                                     /* globals this function added */
    bool lean = false;                                       /* rarely run code: the registers live in g_rf, not in locals */
    P me = 0;                                                /* the function's own address, where it is a number */
    struct Slot { P a, v; T t; bool dirty, plain; }; std::vector<Slot> slots;   /* places whose value is known within this block */
    Slot *known(P a) { if (lean) for (auto &q : slots) if (q.a == a) return q.plain ? 0 : &q; return 0; }
    void flush() { for (auto &q : slots) if (q.dirty) raw_store(q.v, q.a, q.t), q.dirty = false; }
    void forget() { for (auto &q : slots) q.v = 0; }
    void settle() { if (lean) flush(), forget(); }           /* before a call or a branch */
    void lose() { for (auto &q : slots) { if (q.dirty) no("value lost"); q.v = 0; } }
    struct Sw { P inst, def; T t; }; std::vector<Sw> sw;

    Gen(P cx, P m) : cx(cx), m(m) {
        i1 = LLVMInt1TypeInContext(cx), i8 = LLVMIntTypeInContext(cx, 8), i16 = LLVMIntTypeInContext(cx, 16), i32 = LLVMIntTypeInContext(cx, 32), i64 = LLVMIntTypeInContext(cx, 64);
        f32 = LLVMFloatTypeInContext(cx), f64 = LLVMDoubleTypeInContext(cx), vd = LLVMVoidTypeInContext(cx), ptr = LLVMPointerTypeInContext(cx, 0), vv = LLVMFunctionType(vd, 0, 0, 0), xm = LLVMVectorType(i64, 2);
        b = LLVMCreateBuilderInContext(cx);
        rf = LLVMGetNamedGlobal(m, "g_rf"), rft = LLVMGlobalGetValueType(rf);
        tmpl[0] = LLVMGetNamedFunction(m, "w_tmpl"), tmpl[1] = LLVMGetNamedFunction(m, "w_tmpl_min");
    }
    ~Gen() { LLVMDisposeBuilder(b); }
    [[noreturn]] static void no(const char *w) { throw No{w}; }

    /* ---- words ---- */
    void words(V s) {
        tk.clear(), p = 0;
        for (size_t i = 0; i < s.size();) {
            char c = s[i];
            if (isspace((unsigned char)c)) { i++; continue; }
            if (c == '/' && s[i + 1] == '*') { size_t e = s.find("*/", i + 2); if (e == V::npos) no("comment"); i = e + 2; continue; }
            if (c == '#' || c == '"' || c == '\'') no("text or #");
            size_t a = i; Tok t{}; 
            if (isdigit((unsigned char)c)) {
                const bool hex = c == '0' && i + 1 < s.size() && (s[i + 1] | 32) == 'x'; bool fl = false;
                if (hex) i += 2;
                while (i < s.size()) { char q = s[i]; if (hex ? isxdigit((unsigned char)q) : isdigit((unsigned char)q)) i++; else if (!hex && (q == '.' || (q | 32) == 'e' || ((q == '+' || q == '-') && (s[i - 1] | 32) == 'e'))) fl = true, i++; else break; }
                const S num(s.substr(a, i - a)); 
                if (fl) { t.k = 'f', t.d = strtod(num.c_str(), 0), t.t = F(64); if (i < s.size() && (s[i] | 32) == 'f') t.t = F(32), t.d = strtof(num.c_str(), 0), i++; }
                else {
                    t.k = 'n', t.n = strtoull(num.c_str(), 0, 0); bool u = false; int l = 0;
                    while (i < s.size() && ((s[i] | 32) == 'u' || (s[i] | 32) == 'l')) (s[i] | 32) == 'u' ? (void)(u = true) : (void)l++, i++;
                    if (!l && t.n <= 0x7FFFFFFF) t.t = I(32, !u); else if (!l && t.n <= 0xFFFFFFFF && (u || hex)) t.t = I(32, false); else t.t = I(64, !u && t.n <= 0x7FFFFFFFFFFFFFFF);
                }
                if (i < s.size() && (isalnum((unsigned char)s[i]) || s[i] == '_')) no("number");
            } else if (isalpha((unsigned char)c) || c == '_') { while (i < s.size() && (isalnum((unsigned char)s[i]) || s[i] == '_')) i++; t.k = 'i'; }
            else {
                static const char *O[] = {"<<=", ">>=", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "&=", "|=", "^=", "%=", "++", "--", "->"};
                i++; for (auto o : O) if (s.compare(a, strlen(o), o) == 0) { i = a + strlen(o); break; }
                t.k = 'o';
            }
            t.s = s.substr(a, i - a); tk.push_back(t);
        }
        Tok e{}; e.k = 'e'; tk.push_back(e);
    }
    bool is(V s) const { return tk[p].k != 'e' && tk[p].k != 'n' && tk[p].s == s; }
    bool eat(V s) { if (is(s)) { p++; return true; } return false; }
    void need(V s) { if (!eat(s)) no("syntax"); }

    /* ---- values ---- */
    static T fnptr() { T t; t.k = 'p', t.bits = 64, t.ek = 'p', t.eb = 64; return t; }
    P ty(const T &t) { switch (t.k) { case 'i': return t.bits == 8 ? i8 : t.bits == 16 ? i16 : t.bits == 32 ? i32 : i64; case 'f': return t.bits == 32 ? f32 : f64; case 'b': return i1; case 'p': return ptr; case 'x': return xm; } no("type"); }
    static u32 size(const T &t) { return t.k == 'x' ? 16 : t.k == 'p' ? 8 : t.bits / 8; }
    P c32(u32 v) { return LLVMConstInt(i32, v, 0); }
    static T elem(const T &t) { T e; e.k = t.ek, e.bits = t.eb, e.sg = t.es, e.vol = t.vol; return e; }
    static T to(const T &e) { T t; t.k = 'p', t.bits = 64, t.ek = e.k, t.eb = e.bits, t.es = e.sg, t.vol = e.vol; if (e.k == 'p') no("pointer to pointer"); return t; }
    P load(P a, const T &t) { Slot *q = known(a); if (!q) return raw_load(a, t); if (!q->v) q->v = raw_load(a, t); return q->v; }
    void store(P v, P a, const T &t) { Slot *q = known(a); if (!q) return raw_store(v, a, t); q->v = v, q->dirty = true; }
    P raw_load(P a, const T &t) { P v = LLVMBuildLoad2(b, ty(t), a, ""); LLVMSetAlignment(v, t.k == 'x' ? 8 : size(t)); if (t.vol) LLVMSetVolatile(v, 1); return v; }
    void raw_store(P v, P a, const T &t) { P s = LLVMBuildStore(b, v, a); LLVMSetAlignment(s, t.k == 'x' ? 8 : size(t)); if (t.vol) LLVMSetVolatile(s, 1); }
    Val rv(Val x) { if (!x.lv) return x; x.v = load(x.v, x.t), x.lv = false, x.t.vol = x.t.k == 'p' && x.t.vol; return x; }
    P cast(int op, P v, P t) { return LLVMBuildCast(b, op, v, t, ""); }
    P conv(Val x, const T &t) {
        x = rv(x); const T &f = x.t;
        if (t.k == 'v') return x.v;
        if (t.k == 'x' || f.k == 'x') { if (t.k != f.k) no("xmm conversion"); return x.v; }
        if (t.k == 'b') return truth(x);
        if (f.k == 'b') { if (t.k == 'i') return cast(ZExt, x.v, ty(t)); return cast(SIToFP, cast(ZExt, x.v, i32), ty(t)); }
        if (t.k == 'p') { if (f.k == 'p') return x.v; if (f.k == 'i' && f.bits == 64) return cast(IntToPtr, x.v, ptr); no("pointer from this"); }
        if (f.k == 'p') { if (t.k == 'i' && t.bits == 64) return cast(PtrToInt, x.v, i64); no("pointer to this"); }
        if (f.k == 'i' && t.k == 'i') return f.bits == t.bits ? x.v : cast(f.bits > t.bits ? Trunc : f.sg ? SExt : ZExt, x.v, ty(t));
        if (f.k == 'i') return cast(f.sg ? SIToFP : UIToFP, x.v, ty(t));
        if (t.k == 'i') return cast(t.sg ? FPToSI : FPToUI, x.v, ty(t));
        return f.bits == t.bits ? x.v : cast(f.bits > t.bits ? FPTrunc : FPExt, x.v, ty(t));
    }
    P u32v(Val x) { return conv(x, I(32, false)); }
    P truth(Val x) {
        x = rv(x);
        if (x.t.k == 'b') return x.v;
        if (x.t.k == 'f') return LLVMBuildFCmp(b, UNE, x.v, LLVMConstReal(ty(x.t), 0), "");
        if (x.t.k == 'i' || x.t.k == 'p') return LLVMBuildICmp(b, NE, x.v, LLVMConstNull(ty(x.t)), "");
        no("condition");
    }
    static T prom(const T &t) { if (t.k == 'b' || (t.k == 'i' && t.bits < 32)) return I(32, true); T r = t; r.vol = false; return r; }
    static T common(const T &a, const T &c) {
        if (a.k == 'f' || c.k == 'f') return F(a.k == 'f' && c.k == 'f' ? std::max(a.bits, c.bits) : a.k == 'f' ? a.bits : c.bits);
        T x = prom(a), y = prom(c); if (x.k != 'i' || y.k != 'i') no("operands");
        if (x.bits != y.bits) return x.bits > y.bits ? x : y;
        return I(x.bits, x.sg && y.sg);
    }
    Val make(P v, const T &t) { Val x; x.v = v, x.t = t; return x; }
    Val lval(P a, const T &t) { Val x; x.v = a, x.t = t, x.lv = true; return x; }
    Val bin(V o, Val x, Val y) {
        x = rv(x), y = rv(y); const char c = o[0];
        if (o == "<<" || o == ">>") { T t = prom(x.t); if (t.k != 'i') no("shift"); P a = conv(x, t); T n = prom(y.t); if (n.k != 'i') no("shift"); P k = conv(y, I(t.bits, false)); return make(LLVMBuildBinOp(b, c == '<' ? Shl : t.sg ? AShr : LShr, a, k, ""), t); }
        if (x.t.k == 'p' || y.t.k == 'p') {
            if ((c == '+' || c == '-') && x.t.k == 'p' && (y.t.k == 'i')) { P k = conv(y, I(64, true)); if (c == '-') k = LLVMBuildBinOp(b, Sub, LLVMConstNull(i64), k, ""); return make(LLVMBuildGEP2(b, ty(elem(x.t)), x.v, &k, 1, ""), x.t); }
            no("pointer arithmetic");
        }
        const bool cmp = o == "<" || o == ">" || o == "<=" || o == ">=" || o == "==" || o == "!=";
        T t = common(x.t, y.t); P l = conv(x, t), r = conv(y, t);
        if (cmp) {
            const int k = o == "==" ? 0 : o == "!=" ? 1 : o == ">" ? 2 : o == ">=" ? 3 : o == "<" ? 4 : 5;
            static const int Fc[] = {OEQ, UNE, OGT, OGE, OLT, OLE};
            if (t.k == 'f') return make(LLVMBuildFCmp(b, Fc[k], l, r, ""), K('b'));
            return make(LLVMBuildICmp(b, k < 2 ? EQ + k : (t.sg ? SGT : UGT) + k - 2, l, r, ""), K('b'));
        }
        int op;
        if (t.k == 'f') {
            if ((c == '+' || c == '-') && (LLVMIsAFMul(l) || LLVMIsAFMul(r) || LLVMIsAFNeg(l) || LLVMIsAFNeg(r))) no("a multiply and add clang would join");
            op = c == '+' ? FAdd : c == '-' ? FSub : c == '*' ? FMul : c == '/' ? FDiv : 0;
        } else op = c == '+' ? Add : c == '-' ? Sub : c == '*' ? Mul : c == '/' ? (t.sg ? SDiv : UDiv) : c == '%' ? (t.sg ? SRem : URem) : c == '&' ? And : c == '|' ? Or : c == '^' ? Xor : 0;
        if (!op) no("operator");
        return make(LLVMBuildBinOp(b, op, l, r, ""), t);
    }
    Val put(Val l, Val r) { if (!l.lv) no("not a place"); T t = l.t; P v = conv(r, t); store(v, l.v, t); t.vol = false; return make(v, t); }

    /* ---- the game's things ---- */
    Val *find(V n) { for (size_t i = vars.size(); i--;) if (vars[i].first == n) return &vars[i].second; return 0; }
    Val var(V n) { Val *v = find(n); if (!v) no("name"); return *v; }
    P field(u32 k) { P x[] = {c32(0), c32(k)}; return LLVMConstInBoundsGEP2(rft, rf, x, 2); }
    P shared(int k) { P g = LLVMGetNamedGlobal(m, "g_share"), x[] = {c32(0), c32((u32)k)}; return LLVMConstInBoundsGEP2(LLVMGlobalGetValueType(g), g, x, 2); }
    P addr(Val a) { P v = cast(ZExt, u32v(a), i64); return LLVMBuildBinOp(b, Add, v, LLVMConstInt(i64, MEM_BASE, 0), ""); }
    Val mem(Val a, T t) { t.vol = true; return lval(cast(IntToPtr, addr(a), ptr), t); }
    static constexpr const char *R[8] = {"eax", "ecx", "edx", "ebx", "esp", "esi", "edi", "ebp"}, *Fl[4] = {"_flag_k", "_flag_a", "_flag_b", "_cf"};
    T u() { return I(32, false); }
    /* need: bits eax 1 ecx 2 edx 4 ebx 8 esi 16 edi 32 ebp 64 (regs.cpp); esp always */
    void regs(bool out, u32 need = 127) { if (lean) { flush(); if (!out) forget(); return; } for (u32 k = 0; k < 8; k++) { if (k != 4 && !(need >> (k > 4 ? k - 1 : k) & 1)) continue; P l = var(R[k]).v; if (out) store(load(l, u()), field(k), u()); else store(load(field(k), u()), l, u()); } }
    void flags(bool out) { for (u32 k = 0; k < 4; k++) { P l = var(Fl[k]).v; if (out) store(load(l, u()), field(8 + k), u()); else store(load(field(8 + k), u()), l, u()); } }
    void push(Val x) { P v = u32v(x), e = var("esp").v; P n = LLVMBuildBinOp(b, Sub, load(e, u()), c32(4), ""); store(n, e, u()); Val a = mem(make(n, u()), u()); store(v, a.v, a.t); }
    Val pop() { P e = var("esp").v, o = load(e, u()); Val a = rv(mem(make(o, u()), u())); store(LLVMBuildBinOp(b, Add, load(e, u()), c32(4), ""), e, u()); return a; }
    P callv(P f, const char *n = "") { P c = LLVMBuildCall2(b, vv, f, 0, 0, n); LLVMAddCallSiteAttribute(c, ~0u, nounwind()); return c; }
    P nw = 0;
    P nounwind() { if (!nw) { P a[64]; P f = LLVMGetNamedFunction(m, "w_tmpl"); unsigned n = LLVMGetAttributeCountAtIndex(f, ~0u); if (n > 64) no("attributes"); LLVMGetAttributesAtIndex(f, ~0u, a); extern unsigned nounwind_kind; for (unsigned i = 0; i < n; i++) if (kind(a[i]) == nounwind_kind) nw = a[i]; if (!nw) no("nounwind"); } return nw; }
    static unsigned kind(P a);
    P sub(V n) { const S s(n); P f = LLVMGetNamedFunction(m, s.c_str()); if (!f) f = LLVMAddFunction(m, s.c_str(), vv); return f; }
    P block() { return LLVMAppendBasicBlockInContext(cx, fn, ""); }
    void at(P bb) { if (lean) { if (open()) flush(); lose(); } LLVMPositionBuilderAtEnd(b, bb); }
    void go(P c, P y, P n) { settle(), LLVMBuildCondBr(b, c, y, n); }
    bool open() { return !LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(b)); }
    void br(P bb) { if (open()) settle(), LLVMBuildBr(b, bb); }
    P sti(Val i, bool shadow) { P g = LLVMGetNamedGlobal(m, shadow ? "g_sti64p" : "g_stp"); T pt = to(shadow ? I(64, true) : F(64)); P q = load(g, pt), k = conv(i, I(64, true)); return LLVMBuildGEP2(b, shadow ? i64 : f64, q, &k, 1, ""); }
    Val st(Val i) { return lval(sti(i, false), F(64)); }
    Val help(const char *n, std::vector<Val> a, T r) {
        P f = LLVMGetNamedFunction(m, n); if (!f) no("helper missing");
        P ft = LLVMGlobalGetValueType(f), pt[8], av[8]; unsigned c = LLVMCountParamTypes(ft); if (c > 8 || c != a.size()) no("arguments"); LLVMGetParamTypes(ft, pt);
        for (unsigned i = 0; i < c; i++) { const int k = LLVMGetTypeKind(pt[i]); T t = k == 2 ? F(32) : k == 3 ? F(64) : k == 8 ? I(LLVMGetIntTypeWidth(pt[i]), false) : k == 12 ? K('p') : (no("argument"), T()); av[i] = conv(a[i], t); }
        P v = LLVMBuildCall2(b, ft, f, av, c, ""); LLVMAddCallSiteAttribute(v, ~0u, nounwind()); return make(v, r);
    }
    void call(P f, bool fl, u32 o = 127, u32 i = 127) { P cur = now(); push(make(c32(RETADDR), u())); if (fl) flags(true); regs(true, o); callv(f); regs(false, i); store(cur, field(12), u()); }
    P now() { return lean && me ? me : load(field(12), u()); }
    void miss(P va, const char *w) { flags(true), regs(true); help(w, {make(va, u())}, K('v')); }
    void icall(Val x) {
        if (lean) { P va = u32v(x), cur = now(); flags(true), regs(true); help("w_icall", {make(va, u())}, K('v')); regs(false); store(cur, field(12), u()); return; }
        P va = u32v(x); help("w_trace", {make(va, u())}, K('v')); P f = help("recomp_resolve", {make(va, u())}, K('p')).v, yes = block(), nob = block(), end = block();
        go(LLVMBuildICmp(b, NE, f, LLVMConstNull(ptr), ""), yes, nob);
        at(yes); { P cur = load(field(12), u()); push(make(c32(RETADDR), u())); flags(true), regs(true); callv(f); regs(false); store(cur, field(12), u()); } br(end);
        at(nob); miss(va, "w_icall_miss"); store(c32(0), var("eax").v, u()); br(end);
        at(end);
    }
    void tail(P f) { settle(); P c = callv(f); LLVMSetTailCallKind(c, 2); LLVMBuildRetVoid(b); }
    void itail(Val x, bool fl) {
        if (lean && is(";") && tk[p + 1].s == "{" && (tk[p + 2].s == "RECOMP_REGS_OUT" || tk[p + 2].s == "RECOMP_REGS_RET")) {   /* a return follows, so a miss can return from there */
            P va = u32v(x); if (fl) flags(true); regs(true); store(va, LLVMGetNamedGlobal(m, "w_va"), u()); tail(LLVMGetNamedFunction(m, fl ? "w_itail" : "w_itail_n")); at(block()); return;
        }
        P va = u32v(x); help("w_trace", {make(va, u())}, K('v')); P f = help("recomp_resolve", {make(va, u())}, K('p')).v, yes = block(), nob = block(), end = block();
        go(LLVMBuildICmp(b, NE, f, LLVMConstNull(ptr), ""), yes, nob);
        at(yes); if (fl) flags(true); regs(true); tail(f);
        at(nob); miss(va, fl ? "w_itail_miss" : "w_itail_miss_n"); br(end); at(end);
    }
    void backedge() { P h = truth(help("w_backedge", {}, I(32, true))), yes = block(), end = block(); go(h, yes, end); at(yes); regs(true); help("w_yield", {}, K('v')); regs(false); br(end); at(end); }

    std::vector<Val> args() { std::vector<Val> a; need("("); if (!eat(")")) { do a.push_back(rv(assign())); while (eat(",")); need(")"); } return a; }
    Val arg1() { need("("); Val x = assign(); need(")"); return x; }
    bool type(T &t) {                                        /* a type's name, with its stars */
        size_t q = p; bool vol = false;
        while (is("const") || is("volatile")) vol |= is("volatile"), p++;
        if (tk[p].k != 'i') { p = q; return false; }
        const V s = tk[p].s; T r;
        if (s == "uint32_t") r = I(32, false); else if (s == "int32_t" || s == "int") r = I(32, true); else if (s == "uint8_t") r = I(8, false); else if (s == "int8_t") r = I(8, true);
        else if (s == "uint16_t") r = I(16, false); else if (s == "int16_t") r = I(16, true); else if (s == "uint64_t" || s == "uintptr_t") r = I(64, false); else if (s == "int64_t") r = I(64, true);
        else if (s == "float") r = F(32); else if (s == "double") r = F(64); else if (s == "void") r = K('v'); else if (s == "xmm_t") r = K('x'); else { p = q; return false; }
        p++; while (is("const") || is("volatile")) vol |= is("volatile"), p++;
        r.vol = vol; while (eat("*")) r = to(r);
        t = r; return true;
    }
    Val cmp(int op, bool sg) { need("("); Val x = make(u32v(assign()), I(32, sg)); need(","); Val y = make(u32v(assign()), I(32, sg)); need(")"); return make(LLVMBuildICmp(b, op, x.v, y.v, ""), K('b')); }
    P anded() { need("("); P x = u32v(assign()); need(","); P y = u32v(assign()); need(")"); return LLVMBuildBinOp(b, And, x, y, ""); }
    Val name() {
        const V s = tk[p++].s;
        if (!is("(")) {
            if (Val *v = find(s)) return *v;
            if (s == "_fpu_cw") return lval(LLVMGetNamedGlobal(m, "g_fpu_cw"), I(16, false));
            if (s == "FS_BASE") return lval(LLVMGetNamedGlobal(m, "g_fs_base"), u());
            if (s == "GS_BASE") return lval(LLVMGetNamedGlobal(m, "g_gs_base"), u());
            if (s == "RECOMP_RETADDR") return make(c32(RETADDR), u());
            if (s == "INT64_MIN") return make(LLVMConstInt(i64, 1ull << 63, 0), I(64, true));
            if (s == "g_mxcsr") return lval(LLVMGetNamedGlobal(m, "g_mxcsr"), u());
            if (s == "_mm") return make(LLVMGetNamedGlobal(m, "g_mm"), to(I(64, false)));
            if (s.substr(0, 5) == "_seg_") { P g = LLVMGetNamedGlobal(m, ("g" + S(s)).c_str()); if (!g) no("segment"); return lval(g, I(16, false)); }
            if (s == "g_share") { need("."); const V f = tk[p++].s; const int k = f == "at" ? 0 : f == "base" ? 1 : f == "t" ? 2 : -1; if (k < 0) no("g_share"); T t = u(); if (k == 2) t = to(K('v')); return lval(shared(k), t); }
            if (s == "_xmm") { Val x = make(LLVMGetNamedGlobal(m, "g_xmm"), to(K('x'))); return x; }
            for (auto &c : CONSTS) if (s == c.n) return make(c32((u32)c.v), I(32, true));
            if (s.substr(0, 6) == "share_" && s.size() > 9 && s.substr(s.size() - 3) == "_at") {
                const S n(s); P g = LLVMGetNamedGlobal(m, n.c_str()); if (!g) no("share variable"); return lval(g, u());
            }
            static thread_local S said; said = "name " + S(s); no(said.c_str());
        }
        auto E32 = [&](u32 bits) { Val x = arg1(); return mem(x, I(bits, false)); };
        const T U8 = I(8, false), U16 = I(16, false);
        if (s == "MEM32") return E32(32);
        if (s == "MEM8") return E32(8);
        if (s == "MEM16") return E32(16);
        if (s == "MEM64") return E32(64);
        if (s == "MEMF") { Val x = arg1(); return mem(x, F(32)); }
        if (s == "ADDR") return make(addr(arg1()), I(64, false));
        if (s == "LO8") return make(cast(Trunc, u32v(arg1()), i8), U8);
        if (s == "HI8") return make(cast(Trunc, LLVMBuildBinOp(b, LShr, u32v(arg1()), c32(8), ""), i8), U8);
        if (s == "LO16") return make(cast(Trunc, u32v(arg1()), i16), U16);
        if (s == "SET_LO8" || s == "SET_HI8" || s == "SET_LO16") {
            need("("); Val d = assign(); if (!d.lv || d.t.k != 'i' || d.t.bits != 32) no("SET_"); need(","); P v = cast(ZExt, conv(assign(), s == "SET_LO16" ? U16 : U8), i32); need(")");
            if (s == "SET_HI8") v = LLVMBuildBinOp(b, Shl, v, c32(8), "");
            P o = LLVMBuildBinOp(b, And, load(d.v, d.t), c32(s == "SET_LO8" ? 0xFFFFFF00u : s == "SET_HI8" ? 0xFFFF00FFu : 0xFFFF0000u), "");
            v = LLVMBuildBinOp(b, Or, o, v, ""); store(v, d.v, d.t); return make(v, u());
        }
        if (s.size() < 8 && s.substr(0, 4) == "CMP_") {
            const V c = s.substr(4);
            static const struct { const char *n; int op; } C[] = {{"EQ", EQ}, {"NE", NE}, {"B", ULT}, {"BE", ULE}, {"A", UGT}, {"AE", UGE}, {"L", SLT}, {"LE", SLE}, {"G", SGT}, {"GE", SGE}};
            for (auto &q : C) if (c == q.n) return cmp(q.op, q.op >= SGT);
            if (c == "S" || c == "NS") { need("("); P x = u32v(assign()); need(","); P y = u32v(assign()); need(")"); P d = LLVMBuildBinOp(b, Sub, x, y, ""); return make(LLVMBuildICmp(b, c == "S" ? SLT : SGE, d, c32(0), ""), K('b')); }
            if (c == "O" || c == "P" || c == "NO" || c == "NP") { args_skip(); return make(c32(c[0] == 'N'), I(32, true)); }
            no("CMP");
        }
        if (s.size() < 8 && s.substr(0, 5) == "TEST_") {
            const V c = s.substr(5); P v = anded();
            if (c == "Z" || c == "NZ") return make(LLVMBuildICmp(b, c == "Z" ? EQ : NE, v, c32(0), ""), K('b'));
            if (c == "S" || c == "NS") return make(LLVMBuildICmp(b, c == "S" ? SLT : SGE, v, c32(0), ""), K('b'));
            if (c == "G" || c == "LE") return make(LLVMBuildICmp(b, c == "G" ? SGT : SLE, v, c32(0), ""), K('b'));
            no("TEST");
        }
        if (s == "FK_NARROW") { need("("); P k = u32v(assign()); need(","); P n = u32v(assign()); need(")"); return make(LLVMBuildBinOp(b, Or, k, LLVMBuildBinOp(b, Shl, n, c32(8), ""), ""), u()); }
        if (s == "RECOMP_PF") { need("("); P r = u32v(assign()); need(","); P n = u32v(assign()); need(")"); return help("recomp_parity8", {make(cast(Trunc, LLVMBuildBinOp(b, LShr, r, n, ""), i8), U8)}, I(32, true)); }
        if (s == "BT_CF") { need("("); P x = u32v(assign()); need(","); P n = u32v(assign()); need(")"); return make(LLVMBuildBinOp(b, And, LLVMBuildBinOp(b, LShr, x, LLVMBuildBinOp(b, And, n, c32(31), ""), ""), c32(1), ""), u()); }
        if (s == "_ST") return st(arg1());
        if (s == "_STI") { Val i = arg1(); return lval(sti(i, true), I(64, true)); }
        if (s == "fp_push") { Val x = arg1(); return help("fp_push_ring", {x, make(LLVMConstInt(i64, 0, 0), I(64, true))}, K('v')); }
        if (s == "fp_pop") { args(); return help("fp_pop_ring", {}, F(64)); }
        if (s == "fp_push_i64") { P v = conv(arg1(), I(64, true)); help("fp_push_ring", {make(cast(SIToFP, v, f64), F(64)), make(LLVMConstInt(i64, 0, 0), I(64, true))}, K('v')); store(v, sti(make(c32(0), u()), true), I(64, true)); return make(0, K('v')); }
        if (s == "fp_xch") {
            Val i = arg1(), z = make(c32(0), u()); if (!LLVMIsAConstantInt(i.v)) no("fp_xch");
            for (int k = 0; k < 2; k++) { T t = k ? I(64, true) : F(64); P a = sti(z, k), c = sti(i, k), x = load(a, t), y = load(c, t); store(y, a, t), store(x, c, t); }
            return make(0, K('v'));
        }
        if (s == "fp_to_int") { Val x = arg1(); return help("fp_round_cw", {x, lval(LLVMGetNamedGlobal(m, "g_fpu_cw"), U16)}, F(64)); }
        if (s == "FPU_CMP" || s == "SSE_COMI") {
            need("("); Val x = rv(assign()); need(","); Val y = rv(assign()); need(")"); if (x.t.k != 'f' || y.t.k != 'f') no("compare");
            T t = common(x.t, y.t); P l = conv(x, t), r = conv(y, t); const bool f = s[0] == 'F'; const u32 c[] = {f ? ~0u : 1u, f ? 1u : 0u, f ? 0u : 0x40u, f ? 2u : 0x45u};
            P v = LLVMBuildSelect(b, LLVMBuildFCmp(b, OEQ, l, r, ""), c32(c[2]), c32(c[3]), ""); v = LLVMBuildSelect(b, LLVMBuildFCmp(b, OGT, l, r, ""), c32(c[1]), v, "");
            return make(LLVMBuildSelect(b, LLVMBuildFCmp(b, OLT, l, r, ""), c32(c[0]), v, ""), I(32, f));
        }
        if (s == "PUSH32") { need("("); if (!eat("esp")) no("PUSH32"); need(","); Val x = assign(); need(")"); push(x); return make(0, K('v')); }
        if (s == "POP32_VAL") { need("("); if (!eat("esp")) no("POP32"); need(")"); return pop(); }
        if (s == "POP32") { need("("); if (!eat("esp")) no("POP32"); need(","); Val v = pop(), d = assign(); need(")"); put(d, v); return make(0, K('v')); }
        if (s == "RECOMP_CALL" || s == "RECOMP_CALL_N" || s == "RECOMP_CALL_M" || s == "RECOMP_CALL_MF" || s == "RECOMP_JUMP_M" || s == "RECOMP_JUMP_MF") {
            const bool m_ = s.find("_M") != V::npos, jump = s[7] == 'J', fl = m_ ? s.back() == 'F' : s.size() == 11; P f; need("(");
            if (is("_f")) { Val x = rv(unary()); if (x.t.k != 'p') no("call"); f = x.v; } else { const V n = tk[p++].s; if (n.substr(0, 4) != "sub_") no("call"); f = sub(n); }
            auto mask = [&]() -> u32 { need(","); if (tk[p].k != 'n' || tk[p].n > 127) no("registers"); return (u32)tk[p++].n; };
            const u32 o = m_ ? mask() : 127, i = m_ && !jump ? mask() : 127; need(")");
            if (jump) { if (fl) flags(true); regs(true, o); tail(f); at(block()); } else call(f, fl, o, i);
            return make(0, K('v'));
        }
        if (s == "RECOMP_REGS_RET") { need("("); if (tk[p].k != 'n' || tk[p].n > 127) no("registers"); const u32 o = (u32)tk[p++].n; need(")"); regs(true, o); return make(0, K('v')); }
        if (s == "RECOMP_ICALL") { icall(arg1()); return make(0, K('v')); }
        if (s == "RECOMP_ITAIL" || s == "RECOMP_ITAIL_N") { itail(arg1(), s.size() == 12); return make(0, K('v')); }
        if (s == "RECOMP_REGS_OUT") { args(); regs(true); return make(0, K('v')); }
        if (s == "RECOMP_FLAGS_OUT") { args(); flags(true); return make(0, K('v')); }
        if (s == "RECOMP_FLAGS_IN") { args(); flags(false); return make(0, K('v')); }
        if (s == "RECOMP_BACKEDGE") { args(); backedge(); return make(0, K('v')); }
        if (s == "PUSHAD") { args(); Val e = rv(var("esp")); for (auto q : {"eax", "ecx", "edx", "ebx"}) push(var(q)); push(e); for (auto q : {"ebp", "esi", "edi"}) push(var(q)); return make(0, K('v')); }
        if (s == "POPAD") { args(); for (auto q : {"edi", "esi", "ebp", "", "ebx", "edx", "ecx", "eax"}) { if (*q) { Val x = pop(); store(x.v, var(q).v, u()); } else put(var("esp"), bin("+", var("esp"), make(c32(4), u()))); } return make(0, K('v')); }
        if (s == "BSWAP32") { P v = u32v(arg1()); auto part = [&](int op, u32 n, u32 mask, bool first) { P x = v; if (first) x = LLVMBuildBinOp(b, And, x, c32(mask), ""); x = LLVMBuildBinOp(b, op, x, c32(n), ""); return first ? x : LLVMBuildBinOp(b, And, x, c32(mask), ""); };
            P x = LLVMBuildBinOp(b, Or, part(Shl, 24, 0xFF, true), part(Shl, 8, 0xFF00, true), ""); x = LLVMBuildBinOp(b, Or, x, part(LShr, 8, 0xFF00, false), ""); return make(LLVMBuildBinOp(b, Or, x, part(LShr, 24, 0xFF, false), ""), u()); }
        if (s == "xmm_ld") { P a = cast(IntToPtr, addr(arg1()), ptr), v = LLVMBuildLoad2(b, xm, a, ""); LLVMSetAlignment(v, 1); return make(v, K('x')); }
        if (s == "xmm_st") { need("("); P a = cast(IntToPtr, addr(assign()), ptr); need(","); Val x = rv(assign()); need(")"); if (x.t.k != 'x') no("xmm_st"); LLVMSetAlignment(LLVMBuildStore(b, x.v, a), 1); return make(0, K('v')); }
        if (s == "RECOMP_TRAP") { auto a = args(); if (a.size() != 2) no("trap"); P h = truth(help("w_has_trap", {}, I(32, true))), yes = block(), end = block(); go(h, yes, end); at(yes); flags(true), regs(true); help("w_trap", a, K('v')); regs(false); br(end); at(end); return make(0, K('v')); }
        if (s == "RECOMP_ENTER") { P v = u32v(arg1()); if (LLVMIsAConstantInt(v)) me = v; store(v, field(12), u()); flags(false); return make(0, K('v')); }
        static const struct { const char *n, *f; T r; } H[] = {
            {"recomp_cond", "recomp_cond", I(32, true)}, {"recomp_cond_cf", "recomp_cond_cf", I(32, true)}, {"recomp_flags_pack", "recomp_flags_pack", I(32, false)}, {"recomp_flags_adc", "recomp_flags_adc", I(32, false)},
            {"recomp_flags_sbb", "recomp_flags_sbb", I(32, false)}, {"recomp_eflags", "recomp_eflags", I(32, false)}, {"recomp_eflags_setcf", "recomp_eflags_setcf", I(32, false)}, {"recomp_carry", "recomp_carry", I(32, false)}, {"recomp_rep_movs", "recomp_rep_movs", K('v')},
            {"fp_st0_to_i64", "fp_st0_to_i64", I(64, true)}, {"fp_round_cw", "fp_round_cw", F(64)}, {"sse_f32", "sse_f32", F(32)}, {"sse_u32", "sse_u32", I(32, false)}, {"sse_f64", "sse_f64", F(64)}, {"sse_u64", "sse_u64", I(64, false)}, {"sse_cvt_i32", "sse_cvt_i32", I(32, true)},
            {"sse_minf", "sse_minf", F(32)}, {"sse_maxf", "sse_maxf", F(32)}, {"sse_mind", "sse_mind", F(64)}, {"sse_maxd", "sse_maxd", F(64)}, {"sse_cmp_pred", "sse_cmp_pred", I(32, false)},
            {"fp_ld80", "fp_ld80", F(64)}, {"fp_st80", "fp_st80", K('v')}, {"MEMSET32", "w_memset32", K('v')}, {"MEMSET16", "w_memset16", K('v')}, {"isinf", "w_isinf", I(32, true)}, {"isnan", "w_isnan", I(32, true)}, {"signbit", "w_signbit", I(32, true)}, {"fabs", "w_fabs", F(64)}, {"sqrt", "w_sqrt", F(64)}, {"sqrtf", "w_sqrtf", F(32)}, {"sin", "w_sin", F(64)}, {"cos", "w_cos", F(64)}, {"tan", "w_tan", F(64)}, {"atan2", "w_atan2", F(64)}, {"log", "w_log", F(64)}, {"pow", "w_pow", F(64)}, {"fmod", "w_fmod", F(64)}};
        for (auto &h : H) if (s == h.n) return help(h.f, args(), h.r);
        static thread_local S said; said = "function " + S(s); no(said.c_str());
    }
    static u64 no2() { no("numbers"); }
    void args_skip() { need("("); for (int d = 1; d; p++) { if (tk[p].k == 'e') no("syntax"); d += is("(") ? 1 : is(")") ? -1 : 0; } }

    /* ---- expressions ---- */
    Val primary() {
        const Tok &t = tk[p];
        if (t.k == 'n') { p++; return make(LLVMConstInt(ty(t.t), t.n, 0), t.t); }
        if (t.k == 'f') { p++; return make(LLVMConstReal(ty(t.t), t.d), t.t); }
        Val x;
        if (eat("(")) { if (is("{")) no("statement expression"); x = expr(); need(")"); }
        else if (t.k == 'i') x = name();
        else no("syntax");
        for (;;) {
            if (eat("[")) { Val i = rv(expr()); need("]"); x = rv(x); if (x.t.k != 'p') no("index"); T e = elem(x.t); P k = conv(i, I(64, true)); x = lval(LLVMBuildGEP2(b, ty(e), x.v, &k, 1, ""), e); }
            else if (eat(".")) {
                if (!x.lv || x.t.k != 'x') no("member"); const V f = tk[p++].s; if (f.size() < 2) no("member");
                const u32 n = (u32)atoi(S(f.substr(1)).c_str()); if ((n != 8 && n != 16 && n != 32 && n != 64) || (f[0] != 'u' && f[0] != 'i' && f[0] != 'f')) no("member");
                x = make(x.v, to(f[0] == 'f' ? F(n) : I(n, f[0] == 'i')));
            } else if (is("++") || is("--")) { const V o = is("++") ? "+" : "-"; p++; Val old = rv(x); put(x, bin(o, old, make(c32(1), I(32, true)))); x = old; }
            else return x;
        }
    }
    Val unary() {
        if (is("++") || is("--")) { const V o = is("++") ? "+" : "-"; p++; Val x = unary(); return put(x, bin(o, x, make(c32(1), I(32, true)))); }
        if (eat("-")) { Val x = rv(unary()); T t = prom(x.t); P v = conv(x, t); return make(t.k == 'f' ? LLVMBuildFNeg(b, v, "") : LLVMBuildBinOp(b, Sub, LLVMConstNull(ty(t)), v, ""), t); }
        if (eat("+")) { Val x = rv(unary()); T t = prom(x.t); return make(conv(x, t), t); }
        if (eat("~")) { Val x = rv(unary()); T t = prom(x.t); if (t.k != 'i') no("~"); return make(LLVMBuildBinOp(b, Xor, conv(x, t), LLVMConstInt(ty(t), ~0ull, 1), ""), t); }
        if (eat("!")) { P v = truth(unary()); return make(LLVMBuildBinOp(b, Xor, v, LLVMConstInt(i1, 1, 0), ""), K('b')); }
        if (eat("&")) { Val x = unary(); if (!x.lv) no("&"); if (Slot *q = known(x.v)) flush(), q->v = 0, q->plain = true; return make(x.v, to(x.t)); }
        if (eat("*")) { Val x = rv(unary()); if (x.t.k != 'p' || x.t.ek == 'v') no("*"); return lval(x.v, elem(x.t)); }
        if (is("(")) {
            const size_t q = p; p++; T t;
            if (type(t)) { need(")"); Val x = unary(); if (t.k != 'p') t.vol = false; return make(conv(x, t), t); }
            p = q;
        }
        return primary();
    }
    static int prec(V o) { return o == "*" || o == "/" || o == "%" ? 10 : o == "+" || o == "-" ? 9 : o == "<<" || o == ">>" ? 8 : o == "<" || o == ">" || o == "<=" || o == ">=" ? 7 : o == "==" || o == "!=" ? 6 : o == "&" ? 5 : o == "^" ? 4 : o == "|" ? 3 : o == "&&" ? 2 : o == "||" ? 1 : 0; }
    Val binary(int lo) {
        Val x = unary();
        for (int q; tk[p].k == 'o' && (q = prec(tk[p].s)) && q >= lo;) {
            const V o = tk[p++].s;
            if (q <= 2) {
                P l = truth(x), from = LLVMGetInsertBlock(b), rhs = block(), end = block(); q == 2 ? go(l, rhs, end) : go(l, end, rhs);
                at(rhs); P r = truth(binary(q + 1)), rb = LLVMGetInsertBlock(b); br(end); at(end); P f = LLVMBuildPhi(b, i1, ""), v[] = {LLVMConstInt(i1, q == 1, 0), r}, bs[] = {from, rb}; LLVMAddIncoming(f, v, bs, 2); x = make(f, K('b'));
            } else { x = rv(x); x = bin(o, x, binary(q + 1)); }
        }
        return x;
    }
    Val cond() {
        Val c = binary(1); if (!eat("?")) return c;
        P t = truth(c), yes = block(), nob = block(), end = block(); go(t, yes, nob);
        at(yes); Val x = rv(expr()); need(":"); P y0 = LLVMGetInsertBlock(b);
        at(nob); Val y = rv(cond()); P n0 = LLVMGetInsertBlock(b);
        T r = x.t.k == 'p' || x.t.k == 'x' || x.t.k == 'v' ? (no("? :"), x.t) : common(x.t, y.t);
        at(y0); P xv = conv(x, r); br(end); at(n0); P yv = conv(y, r); br(end); at(end);
        P f = LLVMBuildPhi(b, ty(r), ""), v[] = {xv, yv}, bs[] = {y0, n0}; LLVMAddIncoming(f, v, bs, 2); return make(f, r);
    }
    Val assign() {
        Val l = cond(); if (tk[p].k != 'o') return l;
        const V o = tk[p].s;
        if (o == "=") { p++; return put(l, assign()); }
        if (o.size() >= 2 && o.back() == '=' && prec(o.substr(0, o.size() - 1)) > 2 && o != "<=" && o != ">=" && o != "==" && o != "!=") { p++; Val r = rv(assign()); if (!l.lv) no("not a place"); return put(l, bin(o.substr(0, o.size() - 1), rv(l), r)); }
        return l;
    }
    Val expr() { Val x = assign(); while (eat(",")) x = assign(); return x; }

    /* ---- statements ---- */
    P label(V n) { P &l = labels[n]; if (!l) l = block(); return l; }
    P slot(const T &t) { P here = LLVMGetInsertBlock(b), f = LLVMGetFirstInstruction(entry); f ? LLVMPositionBuilderBefore(b, f) : LLVMPositionBuilderAtEnd(b, entry); P a = LLVMBuildAlloca(b, ty(t), ""); LLVMPositionBuilderAtEnd(b, here); if (lean && t.k != 'x') slots.push_back({a, 0, t, false, false}); return a; }
    void dead() { if (!open()) at(block()); }
    void stmt() {
        dead();
        if (eat(";")) return;
        if (eat("{")) { const size_t n = vars.size(); while (!eat("}")) { if (tk[p].k == 'e') no("syntax"); stmt(); } vars.resize(n); return; }
        if (tk[p].k == 'i') {
            const V s = tk[p].s;
            if (s.substr(0, 2) == "L_" && tk[p + 1].s == ":") { p += 2; if (!placed.insert(s).second) no("label twice"); P l = label(s); br(l); at(l); return; }
            if (s == "goto") { p++; P l = label(tk[p++].s); need(";"); br(l); return; }
            if (s == "return") { p++; need(";"); settle(), LLVMBuildRetVoid(b); return; }
            if (s == "if") {
                p++; need("("); P c = truth(expr()); need(")"); P yes = block(), end = block(); go(c, yes, end); at(yes); stmt();
                if (eat("else")) { P e2 = block(); br(e2); at(end); stmt(); br(e2); at(e2); } else { br(end); at(end); } return;
            }
            if (s == "for") {
                p++; need("("); const size_t n = vars.size(); T t;
                if (!eat(";")) { if (type(t)) decl(t); else expr(), need(";"); }
                P test = block(), body = block(), end = block(); br(test); at(test); P c = is(";") ? LLVMConstInt(i1, 1, 0) : truth(expr()); need(";"); go(c, body, end);
                const size_t step = p; for (int d = 1; d;) { if (tk[p].k == 'e') no("syntax"); d += is("(") ? 1 : is(")") ? -1 : 0; p++; }
                at(body); stmt(); const size_t after = p; dead(); if (tk[step].s != ")") { p = step; expr(); need(")"); } br(test); p = after; at(end); vars.resize(n); return;
            }
            if (s == "while") { p++; need("("); P test = block(), body = block(), end = block(); br(test); at(test); P c = truth(expr()); need(")"); go(c, body, end); at(body); stmt(); br(test); at(end); return; }
            if (s == "break" || s == "do" || s == "continue" || s == "typedef" || s == "extern") no("statement");
            if (s == "switch") {
                p++; need("("); Val v = rv(expr()); need(")"); need("{"); T t = prom(v.t); if (t.k != 'i') no("switch"); P d = block(), end = block(), x = conv(v, t), i = (settle(), LLVMBuildSwitch(b, x, d, 16)); sw.push_back({i, d, t}); at(block()); bool def = false;
                while (!eat("}")) {
                    if (tk[p].k == 'e') no("syntax");
                    if (eat("case")) { if (tk[p].k != 'n') no("case"); P c = block(); LLVMAddCase(i, LLVMConstInt(ty(t), tk[p++].n, 0), c); need(":"); br(c); at(c); }
                    else if (eat("default")) { need(":"); def = true; br(d); at(d); }
                    else stmt();
                }
                br(end); if (!def) { at(d); br(end); } at(end); sw.pop_back(); return;
            }
            if (s == "RECOMP_REGS_LOCALS") { p++; if (lean) for (u32 k = 0; k < 8; k++) { slots.push_back({field(k), 0, u(), false, false}); vars.push_back({R[k], lval(field(k), u())}); }
                else { for (auto r : R) vars.push_back({r, lval(slot(u()), u())}); regs(false); }
                return; }
            if (s == "__builtin_unreachable") { p++; args(); need(";"); settle(), LLVMBuildUnreachable(b); return; }
            if (s == "__attribute__") {
                p++; need("("); need("("); if (!eat("musttail")) no("attribute"); need(")"); need(")"); need("return"); const V f = tk[p++].s; need("("); need(")"); need(";");
                P t = f.substr(0, 4) == "sub_" || f.substr(0, 8) == "share_t_" ? sub(f) : LLVMGetNamedFunction(m, S(f).c_str()); if (!t) no("share"); tail(t); return;
            }
            if (s == "const" && tk[p + 1].s == "recomp_func_t" && tk[p + 2].s == "*" && tk[p + 3].s == "const" && tk[p + 4].s == "_f") {   /* a shared body's functions */
                while (!is(";")) { if (tk[p].k == 'e') no("syntax"); p++; } p++; vars.push_back({"_f", make(load(shared(2), to(K('v'))), fnptr())}); return;
            }
            if (s == "const" && tk[p + 1].s == "uint32_t" && tk[p + 2].s == "*" && tk[p + 3].s == "const" && tk[p + 4].s == "_k") {        /* its numbers, after them */
                u64 n = ~0ull; while (!is(";")) { if (tk[p].k == 'e') no("syntax"); if (tk[p].k == 'n') n = n == ~0ull ? tk[p].n : no2(); p++; } p++; if (n == ~0ull) n = 0;
                P k = LLVMConstInt(i64, n, 0); T t = to(u()); vars.push_back({"_k", make(LLVMBuildGEP2(b, ptr, load(shared(2), to(K('v'))), &k, 1, ""), t)}); return;
            }
            if (s == "g_share" && tk[p + 1].s == "=") {
                static const char *W[] = {"g_share", "=", "(", "share_pass_t", ")", "{"}; for (auto w : W) need(w);
                Val a = assign(); need(","); Val c = assign(); need(","); P t = LLVMConstNull(ptr); if (eat("&")) { t = LLVMGetNamedGlobal(m, S(tk[p++].s).c_str()); if (!t) no("table"); } else if (tk[p].k == 'n' && !tk[p].n) p++; else no("table"); need("}"); need(";");
                store(u32v(a), shared(0), u()), store(u32v(c), shared(1), u()), store(t, shared(2), to(K('v'))); return;
            }
            T t; if (type(t)) { decl(t); return; }
        }
        expr(); need(";");
    }
    void decl(T t) { do { const V n = tk[p].s; if (tk[p++].k != 'i') no("declaration"); T v = t; v.vol = v.k == 'p' && v.vol; if (is("[")) no("array"); Val x = lval(slot(v), v); if (eat("=")) put(x, assign()); vars.push_back({n, x}); } while (eat(",")); need(";"); }

    /* static const struct { recomp_func_t f[2]; uint32_t k[1]; } t_X __attribute__((aligned(8))) = { {sub_A, sub_B}, {1u} }; */
    bool table(V l) {
        try {
            words(l); while (!is("}")) { if (tk[p].k == 'e') no("table"); p++; } p++; const S n(tk[p++].s); while (!is("=")) { if (tk[p].k == 'e') no("table"); p++; } p++; need("{"); std::vector<P> parts;
            while (!eat("}")) { need("{"); std::vector<P> v; bool f = false; while (!eat("}")) { if (tk[p].k == 'n') v.push_back(c32((u32)tk[p++].n)); else if (tk[p].k == 'i' && tk[p].s.substr(0, 4) == "sub_") f = true, v.push_back(sub(tk[p++].s)); else no("table"); eat(","); } if (v.empty()) no("table"); parts.push_back(LLVMConstArray2(f ? ptr : i32, v.data(), v.size())); eat(","); }
            P c = LLVMConstStructInContext(cx, parts.data(), (unsigned)parts.size(), 0), g = LLVMAddGlobal(m, LLVMTypeOf(c), n.c_str()); LLVMSetInitializer(g, c), LLVMSetLinkage(g, 8), LLVMSetGlobalConstant(g, 1), LLVMSetAlignment(g, 8); return true;
        } catch (const No &) { return false; }
    }

    /* `body`: between the outer braces */
    bool function(V name_, V body, bool min, bool internal, const char **why) {
        const S n(name_); P f = LLVMGetNamedFunction(m, n.c_str()); const bool had = f != 0;
        if (!f) f = LLVMAddFunction(m, n.c_str(), vv);
        try {
            words(body); fn = f; vars.clear(), labels.clear(), placed.clear(), sw.clear(); entry = block(); P first = block(); slots.clear(), me = 0; LLVMPositionBuilderAtEnd(b, first);
            while (tk[p].k != 'e') stmt();
            if (open()) settle(), LLVMBuildRetVoid(b);
            for (auto &l : labels) if (!placed.count(l.first)) no("label missing");
            settle(), LLVMPositionBuilderAtEnd(b, entry); LLVMBuildBr(b, first);
        } catch (const No &e) {
            *why = e.why; LLVMDeleteBasicBlock_all(f);
            if (!had && !LLVMGetFirstUse(f)) LLVMDeleteFunction(f);
            return false;
        }
        P a[64]; P t = tmpl[min]; unsigned c = LLVMGetAttributeCountAtIndex(t, ~0u); LLVMGetAttributesAtIndex(t, ~0u, a); for (unsigned i = 0; i < c; i++) LLVMAddAttributeAtIndex(f, ~0u, a[i]);
        internal ? LLVMSetLinkage(f, 8) : LLVMSetVisibility(f, 1);
        return true;
    }
    static void LLVMDeleteBasicBlock_all(P f);
};
extern "C" { unsigned LLVMGetEnumAttributeKindForName(const char *, size_t); unsigned LLVMGetEnumAttributeKind(P); int LLVMIsEnumAttribute(P); P LLVMGetLastInstruction(P); void LLVMInstructionEraseFromParent(P); }
unsigned nounwind_kind = LLVMGetEnumAttributeKindForName("nounwind", 8);
unsigned Gen::kind(P a) { return LLVMIsEnumAttribute(a) ? LLVMGetEnumAttributeKind(a) : 0; }
void Gen::LLVMDeleteBasicBlock_all(P f) {
    for (P k = LLVMGetFirstBasicBlock(f); k; k = LLVMGetNextBasicBlock(k))
        for (P i; (i = LLVMGetLastInstruction(k));) { P t = LLVMTypeOf(i); if (LLVMGetTypeKind(t) != 0 && LLVMGetFirstUse(i)) LLVMReplaceAllUsesWith(i, LLVMGetUndef(t)); LLVMInstructionEraseFromParent(i); }
    for (P k; (k = LLVMGetFirstBasicBlock(f));) LLVMDeleteBasicBlock(k);
}

std::string direct(P cx, P m, const S &text, DirectStats &st, S *why, bool lean) {
    Gen g(cx, m); g.lean = lean; S head, rest; std::map<S, int> reasons;
    std::vector<V> tables; struct Def { V name, body, whole; bool min, internal; }; std::vector<Def> defs, thin; std::unordered_set<S> failed;
    const V x = text;
    for (size_t p = 0; p < x.size();) {
        size_t e = x.find('\n', p); if (e == V::npos) e = x.size(); V l = x.substr(p, e - p);
        const size_t o = l.find("(void) {"); size_t end = e + 1;
        if (o != V::npos && l.size() && l[0] != ' ' && l[0] != '#') {
            const size_t n0 = l.rfind(' ', o) + 1; Def d; d.name = l.substr(n0, o - n0), d.min = l.find("minsize") != V::npos, d.internal = l.find("static ") != V::npos && l.find("static ") < o;
            const bool thin_ = l.back() == '}';
            if (thin_) d.body = l.substr(o + 8, l.size() - o - 9), d.whole = l;
            else { size_t q = x.find("\n}\n", e); if (q == V::npos) { rest = text; break; } d.body = x.substr(e, q + 1 - e), end = q + 3, d.whole = x.substr(p, end - 1 - p); }
            (thin_ ? thin : defs).push_back(d);
        } else {
            const V TB = "static const struct { ";
            if (l.substr(0, TB.size()) == TB && l.size() > 20 && l.find("} t_") != V::npos) { if (g.table(l)) { tables.push_back(l); p = end; continue; } }
            head.append(l), head += '\n';
            if (l.substr(0, 22) == "static uint32_t share_" && l.back() == ';') { const S n(l.substr(16, l.find_first_of(" ;=", 16) - 16)); P v = LLVMAddGlobal(m, g.i32, n.c_str()); LLVMSetInitializer(v, LLVMConstNull(g.i32)); LLVMSetLinkage(v, 8); }
        }
        p = end;
    }
    if (!rest.empty()) { *why = "layout"; return rest; }
    auto one = [&](const Def &d) {
        if (getenv("TRACE")) fprintf(stderr, "%.*s\n", (int)d.name.size(), d.name.data());
        const char *w = ""; bool ok = true;
        for (size_t k = 0; ok && !failed.empty() && d.whole.size() < 4000 && (k = d.whole.find("share_", k)) != V::npos; k += 6) if (failed.count(S(d.whole.substr(k, 14)))) ok = false, w = "goes with another";
        if (ok) ok = g.function(d.name, d.body, d.min, d.internal, &w);
        if (ok) st.done++, st.bytes += d.whole.size();
        else { st.left++, st.left_bytes += d.whole.size(), reasons[w] += (int)d.whole.size(); if (d.name.substr(0, 6) == "share_") failed.insert(S(d.name)); rest.append(d.whole), rest += '\n'; }
    };
    for (auto &d : defs) if (d.internal) { P f = LLVMGetNamedFunction(m, S(d.name).c_str()); if (!f) LLVMAddFunction(m, S(d.name).c_str(), g.vv); }
    for (auto &d : defs) one(d);
    for (auto &d : thin) one(d);
    if (P k = LLVMGetNamedGlobal(m, "w_keep")) LLVMDeleteGlobal(k);
    for (auto n : {"w_tmpl", "w_tmpl_min"}) LLVMDeleteFunction(LLVMGetNamedFunction(m, n));
    for (auto &f : failed) { P k = LLVMGetNamedFunction(m, f.c_str()); if (k && LLVMIsDeclaration(k) && !LLVMGetFirstUse(k)) LLVMDeleteFunction(k); P v = LLVMGetNamedGlobal(m, (f + "_at").c_str()); if (v && !LLVMGetFirstUse(v)) LLVMDeleteGlobal(v); }
    if (why) { why->clear(); for (auto &r : reasons) *why += r.first + " " + std::to_string(r.second) + "; "; }
    if (rest.empty()) return rest;
    for (V l : tables) { size_t a = l.find("} t_") + 2, e = l.find(' ', a); if (rest.find(S(l.substr(a, e - a)) + " ") != S::npos) head.append(l), head += '\n'; }
    return head + rest;
}
