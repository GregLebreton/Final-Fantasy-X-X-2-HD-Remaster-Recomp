#include "share.h"
#include "flags.h"
#include <algorithm>
#include <cstdlib>

typedef std::string S;
typedef std::string_view V;
static const size_t SMALL = 260, CAP = 1 << 20, LEAST = 300;

static S h8(u32 v) { char b[12]; snprintf(b, sizeof b, "%08X", v); return b; }
static S hx(u32 v) { char b[12]; snprintf(b, sizeof b, "%X", v); return b; }
static bool word(char c) { return isalnum((u8)c) || c == '_'; }
static bool hexd(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'); }
static bool starts(V s, V p) { return s.substr(0, p.size()) == p; }
static V trim(V s) {
    while (!s.empty() && isspace((u8)s.back())) s.remove_suffix(1);
    while (!s.empty() && isspace((u8)s.front())) s.remove_prefix(1);
    return s;
}
static S replaced(V s, V a, V b) {
    S o;
    for (size_t k; (k = s.find(a)) != V::npos; s.remove_prefix(k + a.size())) o.append(s.substr(0, k)).append(b);
    return o.append(s);
}
static bool hex8(const char *p, const char *end, u32 &v) {
    if (end - p < 8) return false;
    v = 0;
    for (int k = 0; k < 8; k++) {
        if (!hexd(p[k])) return false;
        v = v << 4 | (u32)(p[k] <= '9' ? p[k] - '0' : p[k] - 'A' + 10);
    }
    return true;
}
/* appends s without its comments */
static void strip(V s, S &o) {
    for (;;) {
        size_t k = s.find("/*");
        if (k == V::npos) break;
        size_t e = s.find("*/", k + 2);
        if (e == V::npos) break;
        o.append(s.substr(0, k));
        s.remove_prefix(e + 2);
    }
    o.append(s);
}

/* ---- share_fast.py ---- */
struct Fn {
    u32 va;
    bool hooked;
    S text;
    std::vector<std::pair<u32, V>> blocks;                   /* in order of address */
    u32 after(size_t i) const { return i + 1 < blocks.size() ? blocks[i + 1].first : 0; }
};
struct Body {
    struct B { V text; u32 next; };
    std::unordered_map<u32, B> blocks;
    std::vector<Fn *> fns;
    size_t size = 0;
};

/* compact.py's stops(): the block never runs on into the next one */
static bool stops(V b) {
    size_t nl = b.rfind('\n');
    S one;
    strip(nl == V::npos ? b : b.substr(nl + 1), one);
    V l = trim(one);
    if (l == "} }") {
        size_t p = b.rfind('\n', nl - 1);
        return starts(trim(b.substr(p + 1, nl - p - 1)), "default: RECOMP_ITAIL(_jt); { RECOMP_REGS_OUT(); return; }");
    }
    u32 v;
    if (starts(l, "goto L_")) return l.size() == 16 && l[15] == ';' && hex8(l.data() + 7, l.data() + 15, v);
    if (starts(l, "RECOMP_FLAGS_OUT(); ")) l.remove_prefix(20);
    if (starts(l, "RECOMP_RET_N(); ")) l.remove_prefix(16);
    if (starts(l, "esp += ")) {
        size_t k = 7;
        while (k < l.size() && isdigit((u8)l[k])) k++;
        if (k > 7 && starts(l.substr(k), "; ")) l.remove_prefix(k + 2);
    }
    if (starts(l, "RECOMP_ITAIL") || starts(l, "RECOMP_JUMP_M")) {
        size_t k = l.find(';');
        if (k != V::npos && l[k - 1] == ')' && starts(l.substr(k), "; ")) l.remove_prefix(k + 2);
    }
    if (starts(l, "{ RECOMP_REGS_RET(")) return l.size() < 45 && l.substr(l.find(')') + 1) == "; return; }";
    return l == "{ RECOMP_REGS_OUT(); return; }";
}

static bool takes(const Body &b, const Fn &f) {
    size_t add = 0;
    for (size_t i = 0; i < f.blocks.size(); i++) {
        auto o = b.blocks.find(f.blocks[i].first);
        if (o == b.blocks.end()) add += f.blocks[i].second.size();
        else if (o->second.text != f.blocks[i].second || (o->second.next != f.after(i) && !stops(o->second.text))) return false;
    }
    return b.size + add <= CAP;
}

static const char HEAD[] = "    int _fpu_cmp = 0;\n    uint32_t _cf = 0;  /* carry flag */\n    int _df = 1;  /* direction flag (1=forward, -1=backward) */\n"
    "    uint32_t _flag_a = 0, _flag_b = 0;  /* flag-operand snapshots */\n    uint32_t _flag_k = FK_NONE;  /* which instruction wrote them */\n"
    "    /* _ST(8)/_fp_top/_fpu_cw are GLOBAL (shared x87 stack) */\n    RECOMP_ENTER(@);\n    RECOMP_REGS_LOCALS";

/* the merged body of b; its first function's address names it */
static Piece merged(Body &b) {
    u32 first = ~0u;
    std::vector<u32> vas, keys;
    for (Fn *f : b.fns) first = std::min(first, f->va), vas.push_back(f->va);
    Piece p;
    p.name = "share_" + h8(first);
    p.entries = vas;
    std::sort(vas.begin(), vas.end());
    S &o = p.text;
    o.reserve(b.size + 1000 + 40 * vas.size());
    o = "static void " + p.name + "(void) {\n" + replaced(HEAD, "@", p.name + "_at") + "\n    switch (" + p.name + "_at) {\n";
    for (u32 v : vas) o += "    case 0x" + h8(v) + "u: goto L_" + h8(v) + ";\n";
    o += "    default: __builtin_unreachable();\n    }\n\n";
    for (auto &x : b.blocks) keys.push_back(x.first);
    std::sort(keys.begin(), keys.end());
    for (size_t i = 0; i < keys.size(); i++) {
        auto &x = b.blocks[keys[i]];
        o += x.text;
        if (x.next != (i + 1 < keys.size() ? keys[i + 1] : 0) && !stops(x.text))
            o += x.next ? "\n    goto L_" + h8(x.next) + "; /* on */" : S("\n    { RECOMP_REGS_OUT(); return; } /* on */");
        o += "\n\n";
    }
    o += "    RECOMP_REGS_OUT();\n}\n";
    return p;
}
/* A hot function that does x87 arithmetic and calls nothing: what it pushes stays in C locals (host registers), as with
 * RECOMP_X87_LOCAL, instead of the ring in memory. With no call in it nobody can look at the ring before it returns,
 * and the return hands over what is left. What it popped is not written: nothing reads a freed slot. */
static const char LEAF_TOP[] =
    "#define LX_LOCALS double _xs[8]; int64_t _xsi[8]; int _xk = 0;\n"
    "#define LX_FLUSH() ({ for (int _xj = 0; _xj < _xk; _xj++) fp_push_ring(_xs[_xj], _xsi[_xj]); _xk = 0; })\n"
    "#define LX_OUT() (LX_FLUSH(), RECOMP_REGS_OUT())\n"
    "#define LX_RET(m) (LX_FLUSH(), RECOMP_REGS_RET(m))\n"
    "#define LX_ST(i) (*((_xk - 1 - (i)) >= 0 ? &_xs[_xk - 1 - (i)] : &g_stp[(i) - _xk]))\n"
    "#define LX_STI(i) (*((_xk - 1 - (i)) >= 0 ? &_xsi[_xk - 1 - (i)] : &g_sti64p[(i) - _xk]))\n"
    "#define lx_push(v) do { double _pv_ = (v); if (_xk >= 8) LX_FLUSH(); _xs[_xk] = _pv_, _xsi[_xk] = 0, _xk++; } while (0)\n"
    "#define lx_pop() (_xk > 0 ? _xs[--_xk] : fp_pop_ring())\n"
    "#define lx_push_i64(v) do { int64_t _pv = (int64_t)(v); lx_push((double)_pv); LX_STI(0) = _pv; } while (0)\n"
    "#define lx_xch(i) do { double _t = LX_ST(0); LX_ST(0) = LX_ST(i); LX_ST(i) = _t; int64_t _ti = LX_STI(0); LX_STI(0) = LX_STI(i); LX_STI(i) = _ti; } while (0)\n";
static bool leaf_x87(S &t) {
    const size_t at = t.find('{');
    if (at == S::npos || t.find("RECOMP_REGS_LOCALS", at) == S::npos) return false;
    for (const char *w : {"sub_", "share_", "ffx_hook_", "CALL", "TAIL", "recomp_syscall", "TRAP", "recomp_trap", "g_st", "_st[", "RECOMP_EH", "RECOMP_SEH"})
        if (t.find(w, at) != S::npos) return false;
    if (t.find("fp_push", at) == S::npos && t.find("_ST(", at) == S::npos) return false;
    static const std::pair<V, V> W[] = {{"fp_push", "lx_push"}, {"fp_push_i64", "lx_push_i64"}, {"fp_pop", "lx_pop"}, {"fp_xch", "lx_xch"}, {"_ST", "LX_ST"}, {"_STI", "LX_STI"},
        {"RECOMP_REGS_LOCALS", "RECOMP_REGS_LOCALS LX_LOCALS"}, {"RECOMP_REGS_OUT", "LX_OUT"}, {"RECOMP_REGS_RET", "LX_RET"}};
    S o(t, 0, at);
    for (size_t i = at; i < t.size();) {
        if (!word(t[i])) { o += t[i++]; continue; }
        size_t j = i;
        while (j < t.size() && word(t[j])) j++;
        V w(t.data() + i, j - i);
        for (auto &r : W) if (w == r.first) { w = r.second; break; }
        o.append(w), i = j;
    }
    t.swap(o);
    return true;
}

/* one file of 1,000 functions */
static size_t overlap(std::vector<Fn> &fns, const std::unordered_set<u32> &hot, std::vector<Piece> &out) {
    size_t last = 0;                                         /* past the piece with the file's last function */
    std::vector<Fn *> by;
    for (auto &f : fns) if (!f.blocks.empty() && !f.hooked && !hot.count(f.va) && f.text.size() > SMALL) by.push_back(&f);
    std::sort(by.begin(), by.end(), [](Fn *a, Fn *b) { return a->blocks.size() != b->blocks.size() ? a->blocks.size() > b->blocks.size() : a->va < b->va; });
    std::unordered_map<u32, std::vector<Body *>> at;
    std::vector<std::unique_ptr<Body>> bodies;
    std::unordered_map<u32, Body *> in;
    for (Fn *f : by) {
        std::vector<std::pair<Body *, int>> near;            /* how many blocks each has in common, as first met */
        std::unordered_map<Body *, size_t> seen;
        for (auto &k : f->blocks) {
            auto a = at.find(k.first);
            if (a == at.end()) continue;
            for (Body *b : a->second) {
                auto s = seen.try_emplace(b, near.size());
                if (s.second) near.push_back({b, 1}); else near[s.first->second].second++;
            }
        }
        std::stable_sort(near.begin(), near.end(), [](auto &a, auto &b) { return a.second > b.second; });
        Body *b = nullptr;
        for (size_t i = 0; i < near.size() && i < 8 && !b; i++) if (takes(*near[i].first, *f)) b = near[i].first;
        if (!b) bodies.push_back(std::make_unique<Body>()), b = bodies.back().get();
        for (size_t i = 0; i < f->blocks.size(); i++)
            if (b->blocks.try_emplace(f->blocks[i].first, Body::B{f->blocks[i].second, f->after(i)}).second)
                b->size += f->blocks[i].second.size(), at[f->blocks[i].first].push_back(b);
        b->fns.push_back(f);
        in[f->va] = b;
    }
    std::unordered_map<Body *, size_t> where;
    for (auto &f : fns) {
        auto b = in.find(f.va);
        if (b == in.end() || b->second->fns.size() < 2) { out.push_back({"sub_" + h8(f.va) + (f.hooked ? "_lifted" : ""), std::move(f.text), {}}); last = out.size(); continue; }
        u32 first = ~0u;
        for (Fn *x : b->second->fns) first = std::min(first, x->va);
        if (first == f.va) out.push_back(merged(*b->second)), where[b->second] = out.size();
        last = where[b->second];
    }
    return last;
}

/* ---- share_across.py ---- */
static S templated(const S &text, const S &name, u32 lo, u32 hi, std::vector<Param> &pars) {
    S at8 = name.substr(name.size() - 8), body;
    u32 base = 0;
    hex8(at8.data(), at8.data() + 8, base);
    strip(V(text).substr(text.find('{') + 1), body);
    S o;
    o.reserve(body.size());
    S own = name + "_at", enter = "RECOMP_ENTER(0x" + at8 + "u)";
    auto par = [&](char kind, bool lifted, u32 v) {
        Param p{kind, lifted, v};
        size_t i = 0;
        while (i < pars.size() && !(pars[i] == p)) i++;
        if (i == pars.size()) pars.push_back(p);
        ((o += '@') += kind) += std::to_string(i);
        o += '@';
    };
    V rest = body;
    while (!rest.empty()) {
        size_t nl = rest.find('\n');
        V l = rest.substr(0, nl);
        rest.remove_prefix(nl == V::npos ? rest.size() : nl + 1);
        while (!l.empty() && isspace((u8)l.back())) l.remove_suffix(1);
        if (l.empty()) continue;
        if (!o.empty()) o += '\n';
        const char *b = l.data(), *e = b + l.size(), *p = b, *from = b;
        u32 v;
        auto copy = [&](const char *to) { o.append(from, to); };
        while (p < e) {
            char c = *p;
            if (!(c == '-' || c == '0' || c == 'c' || c == 'L' || c == 's' || c == 'R') || (c != '-' && p > b && word(p[-1]))) { p++; continue; }
            V r(p, e - p);
            if (c == '-' || c == '0') {
                const char *q = p + (c == '-');
                if (!(e - q >= 10 && q[0] == '0' && q[1] == 'x' && hex8(q + 2, e, v))) { p++; continue; }
                q += 10;
                bool u = q < e && *q == 'u' && !(q + 1 < e && isxdigit((u8)q[1]));
                if (!u && q < e && isxdigit((u8)*q)) { p++; continue; }
                q += u;
                u32 w = c == '-' ? 0u - v : v;
                bool wide = u || v >= 1u << 31;
                if (w >= lo && w < hi && !(c == '-' && wide)) copy(p), par(wide ? 'u' : 'i', false, w), from = q;
                p = q;
            } else if (c == 'c' && starts(r, "case 0x") && hex8(p + 7, e, v) && p + 15 < e && p[15] == 'u') {
                copy(p), o += "case 0x" + hx(v - base) + "u", p = from = p + 16;
            } else if (c == 'L' && starts(r, "L_") && hex8(p + 2, e, v) && !(p + 10 < e && word(p[10]))) {
                copy(p), o += "L_" + hx(v - base), p = from = p + 10;
            } else if (c == 's' && starts(r, "switch (_jt)")) {
                copy(p), o += "switch (_jt - @base@)", p = from = p + 12;
            } else if (c == 's' && starts(r, own)) {
                copy(p), o += "@at@", p = from = p + own.size();
            } else if (c == 's' && starts(r, "switch (") && starts(r.substr(8), own) && starts(r.substr(8 + own.size()), ")")) {
                copy(p), o += "switch (@at@ - @base@)", p = from = p + 9 + own.size();
            } else if (c == 's' && starts(r, "sub_") && hex8(p + 4, e, v)) {
                bool lifted = starts(r.substr(12), "_lifted");
                const char *q = p + 12 + (lifted ? 7 : 0);
                if (q < e && word(*q)) { p++; continue; }
                copy(p), par('f', lifted, v), p = from = q;
            } else if (c == 'R' && starts(r, enter)) {
                copy(p), o += "RECOMP_ENTER(@at@)", p = from = p + enter.size();
            } else p++;
        }
        copy(e);
    }
    return o;
}

void Sharer::module(const ModuleSpec &m, size_t turn, int threads) {
    Image im;
    im.load(m.path, m.base);
    Decoder d(im, threads);
    Finder f(im, d, threads);
    f.run(m.seeds);
    const size_t N = f.order.size(), PER = 1000, files = (N + PER - 1) / PER;
    for (u32 h : m.hooks) if (!f.fns.count(h)) die("not found to wrap: " + h8(h));
    std::unordered_set<u32> hooks(m.hooks.begin(), m.hooks.end());
    const u32 lo = f.order.front() & 0xFFFF0000, hi = f.order.back() + 0x400000;
    std::vector<std::vector<FlagFn>> lifted(files);
    std::unordered_set<u32> closed;
    parallel(threads, files, [&](size_t k, int) {
        Lifter l(f);
        for (size_t i = k * PER; i < std::min(N, (k + 1) * PER); i++) {
            FlagFn x;
            x.va = f.order[i], x.hooked = hooks.count(x.va);
            const Function &q = *f.fns.at(x.va);
            l.function(q, x.text);
            x.text.shrink_to_fit();
            x.labels = l.labels;
            for (size_t j = 0; j < l.labels.size(); j++) x.starts.push_back(q.blocks[j].start);
            lifted[k].push_back(std::move(x));
        }
    }, 1);
    if (lean) {
        std::vector<u32> extra = m.seeds;
        extra.insert(extra.end(), m.hooks.begin(), m.hooks.end());
        extra.insert(extra.end(), known.begin(), known.end());
        FlagStats r = drop_dead_flags(im, lifted, extra, threads, poison);
        RegStats q;
        if (regs) {
            q = hand_over_less(im, lifted, extra, threads, poison);
            for (auto &x : lifted) for (auto &t : x) if (!t.open) closed.insert(t.va);
            if (!dump.empty()) {                             /* for tools/native/regcheck.cpp: every function before sharing */
                S o;
                for (auto &x : lifted) for (auto &t : x) o += S(t.hooked ? "@h " : t.open ? "@o " : "@c ") + h8(t.va) + "\n" + t.text;
                FILE *h = fopen((dump + "/" + (m.prefix.empty() ? "exe" : m.prefix) + ".txt").c_str(), "wb");
                if (!h || fwrite(o.data(), 1, o.size(), h) != o.size() || fclose(h)) die("cannot write to " + dump);
            }
        }
        std::lock_guard<std::mutex> g(lock);
        rs.calls += q.calls, rs.tails += q.tails, rs.rets += q.rets, rs.out += q.out, rs.in += q.in, rs.back += q.back;
        lines += r.lines, dropped += r.dropped, calls += r.calls, calls_n += r.calls_n, rets += r.rets, rets_n += r.rets_n;
    }
    std::vector<std::vector<Piece>> pieces(files);
    parallel(threads, files, [&](size_t k, int) {
        std::vector<Fn> fns;
        fns.reserve(PER);                                    /* blocks point into the texts */
        for (FlagFn &l : lifted[k]) {
            Fn x;
            x.va = l.va, x.hooked = l.hooked, x.text = std::move(l.text);
            fns.push_back(std::move(x));
            Fn &g = fns.back();
            if (g.hooked) { g.text.insert(17, "_lifted"); continue; }
            size_t end = g.text.size() - (sizeof "    RECOMP_REGS_OUT();\n}\n" - 1);
            bool own = false;
            for (size_t j = 0; j < l.labels.size(); j++) {
                size_t a = l.labels[j], b = j + 1 < l.labels.size() ? l.labels[j + 1] : end;
                while (isspace((u8)g.text[b - 1])) b--;
                own |= l.starts[j] == g.va;
                g.blocks.push_back({l.starts[j], V(g.text.data() + a, b - a)});
            }
            if (!own) g.blocks.clear();
        }
        size_t wrap = overlap(fns, hot, pieces[k]);          /* tools/lift.py puts the wrappers there */
        for (size_t i = k * PER; i < std::min(N, (k + 1) * PER); i++)
            if (hooks.count(f.order[i])) {
                S n = h8(f.order[i]);
                pieces[k].insert(pieces[k].begin() + wrap++, {"sub_" + n, "void sub_" + n + "(void) { if (ffx_hook_" + n + ") ffx_hook_" + n + "(sub_" + n + "_lifted); else sub_" + n + "_lifted(); }\n", {}});
            }
    }, 1);
    struct T { S text; std::vector<Param> pars; };
    std::vector<std::vector<T>> t(files);
    parallel(threads, files, [&](size_t k, int) {
        t[k].resize(pieces[k].size());
        for (size_t i = 0; i < pieces[k].size(); i++) {
            Piece &p = pieces[k][i];
            u32 va = 0;
            if (p.name.back() == 'd' || p.text.find("\n    ") == S::npos) continue;          /* _lifted; a hook's line */
            hex8(p.name.data() + p.name.size() - 8, p.name.data() + p.name.size(), va);
            if (hot.count(va)) continue;
            t[k][i].text = templated(p.text, p.name, lo, hi, t[k][i].pars);
            if (t[k][i].text.size() < LEAST) t[k][i].text.clear();
        }
    }, 1);
    S table, decl;
    for (u32 a : f.order) {
        S n = h8(a);
        const bool shut = regs && poison && closed.count(a);  /* a test: say so when it is entered by address after all */
        decl += "void sub_" + n + "(void);\n", table += "    { 0x" + n + "u, " + (shut ? "shut_" : "sub_") + n + " },\n";
        if (shut) decl += "static void shut_" + n + "(void) { recomp_shut(0x" + n + "u); sub_" + n + "(); }\n";
    }
    S pre = m.prefix.empty() ? "recomp_" : m.prefix;
    table = decl + "/* Auto-generated dispatch table - DO NOT EDIT */\n\n\nconst recomp_dispatch_entry_t " + pre + "dispatch_table[] = {\n" + table +
            "};\n\nconst uint32_t " + pre + "dispatch_count = " + std::to_string(N) + ";\n";

    std::unique_lock<std::mutex> g(lock);
    moved.wait(g, [&] { return next == turn; });
    for (size_t k = 0; k < files; k++)
        for (size_t i = 0; i < pieces[k].size(); i++) {
            Piece &p = pieces[k][i];
            T &x = t[k][i];
            Shape *s = nullptr;
            if (!x.text.empty()) {
                auto q = shapes.find(x.text);
                if (q == shapes.end()) {
                    auto n = std::make_unique<Shape>();
                    n->text = std::move(x.text);
                    s = n.get();
                    order.push_back(s);
                    shapes.emplace(V(s->text), std::move(n));
                } else s = q->second.get(), p.text.clear(), p.text.shrink_to_fit();
                u32 base = 0;
                hex8(p.name.data() + p.name.size() - 8, p.name.data() + p.name.size(), base);
                s->all.push_back({p.name, base, std::move(x.pars), p.entries});
            }
            items.push_back({std::move(p.name), std::move(p.text), std::move(p.entries), s});
        }
    dispatch.push_back(std::move(table));
    next++;
    moved.notify_all();
}

/* fill() and entry() of share_across.py */
static S sub(const Param &p) { return "sub_" + h8(p.v) + (p.lifted ? "_lifted" : ""); }
static void fill(const S &t, const S &n, bool small, const std::vector<S> &say, size_t nf, size_t nk, S &o) {
    std::vector<S> named;
    for (auto &s : say) if (starts(s, "sub_")) named.push_back(s);
    std::sort(named.begin(), named.end());
    named.erase(std::unique(named.begin(), named.end()), named.end());
    for (auto &s : named) o += "void " + s + "(void);\n";
    if (small) o += "__attribute__((minsize)) ";
    o += "void share_t" + n + "(void) {\n    const uint32_t _at = g_share.at, _base = g_share.base;\n";
    if (nf) o += "    const recomp_func_t *const _f = (const recomp_func_t *)g_share.t;\n";
    if (nk) o += "    const uint32_t *const _k = (const uint32_t *)((const recomp_func_t *)g_share.t + " + std::to_string(nf) + ");\n";
    for (size_t p = 0;;) {
        size_t a = t.find('@', p);
        if (a == S::npos) { o.append(t, p, S::npos); break; }
        o.append(t, p, a - p);
        size_t b = t.find('@', a + 1);
        if (t[a + 1] == 'a') o += "_at"; else if (t[a + 1] == 'b') o += "_base"; else o += say[strtoul(&t[a + 2], nullptr, 10)];
        p = b + 1;
    }
    o += '\n';
}

static void save(const S &path, V top, const std::vector<S *> &parts) {
    FILE *f = fopen(path.c_str(), "wb");
    bool ok = f && fwrite(top.data(), 1, top.size(), f) == top.size();
    for (S *p : parts) ok = ok && fwrite(p->data(), 1, p->size(), f) == p->size();
    if (!ok || fclose(f)) die("cannot write " + path);
}
static std::vector<std::vector<S *>> chunks(std::vector<S> &v, size_t SPLIT) {
    std::vector<std::vector<S *>> out;
    size_t size = 0;
    for (S &s : v) {
        if (out.empty() || (size && size + s.size() > SPLIT)) out.emplace_back(), size = 0;
        out.back().push_back(&s), size += s.size();
    }
    return out;
}

void Sharer::write(const S &dir) {
    static const S TOP = "#define RECOMP_GENERATED_CODE\n#include \"recomp_types.h\"\n#include <math.h>\n#include <string.h>\n"
        "typedef struct { uint32_t at, base; const void *t; } share_pass_t;\n"
        "extern __attribute__((visibility(\"hidden\"))) share_pass_t g_share;   /* one guest thread runs at a time */\n";
    const bool spells = dispatch.size() > 32;                /* all optimized fully: no list covers them */
    std::vector<Shape *> many;
    for (Shape *s : order) if (s->all.size() > 1) many.push_back(s);
    std::vector<S> bodies(many.size()), rest(items.size()), often, enter;
    std::unordered_map<Shape *, std::vector<S>> lines;       /* each instance's table and entries, in turn */
    for (Shape *s : many) lines[s].resize(s->all.size());
    parallel(jobs, many.size(), [&](size_t i, int) {
        Shape &s = *many[i];
        S n = "_" + group + "_" + std::to_string(i);
        std::vector<S> say;
        std::vector<size_t> tf, tk;
        for (size_t p = 0; p < s.all[0].pars.size(); p++) {
            const Param &a = s.all[0].pars[p];
            bool same = true;
            for (auto &x : s.all) {
                const Param &b = x.pars[p];
                same &= a.kind == 'f' ? a == b : a.v - s.all[0].base == b.v - x.base;
            }
            if (a.kind == 'f') {
                if (same) say.push_back(sub(a)); else say.push_back("_f[" + std::to_string(tf.size()) + "]"), tf.push_back(p);
                continue;
            }
            S e;
            if (same) e = "(_base + 0x" + hx(a.v - s.all[0].base) + "u)"; else e = "_k[" + std::to_string(tk.size()) + "]", tk.push_back(p);
            say.push_back(a.kind == 'u' ? e : "(int32_t)" + e);
        }
        fill(s.text, n, tag && !spells, say, tf.size(), tk.size(), bodies[i]);
        for (size_t j = 0; j < s.all.size(); j++) {
            Inst &x = s.all[j];
            S &o = lines.at(&s)[j], t = "0";
            if (!tf.empty() || !tk.empty()) {
                t = "&t_" + x.name;
                o = "static const struct { ";
                if (!tf.empty()) o += "recomp_func_t f[" + std::to_string(tf.size()) + "]; ";
                if (!tk.empty()) o += "uint32_t k[" + std::to_string(tk.size()) + "]; ";
                o += "} t_" + x.name + " __attribute__((aligned(8))) = { ";
                for (size_t k = 0; k < tf.size(); k++) o += (k ? ", " : "{") + sub(x.pars[tf[k]]);
                if (!tf.empty()) o += tk.empty() ? "}" : "}, ";
                for (size_t k = 0; k < tk.size(); k++) o += S(k ? ", " : "{") + "0x" + h8(x.pars[tk[k]].v) + "u";
                if (!tk.empty()) o += "}";
                o += " };\n";
            }
            std::vector<u32> self{x.base};
            for (u32 e : x.entries.empty() ? self : x.entries)
                o += "void sub_" + h8(e) + "(void) { g_share = (share_pass_t){ 0x" + h8(e) + "u, 0x" + h8(x.base) + "u, " + t + " }; __attribute__((musttail)) return share_t" + n + "(); }\n";
        }
    });
    std::unordered_map<Shape *, size_t> used;
    for (size_t i = 0; i < items.size(); i++) {
        Item &x = items[i];
        if (x.shape && x.shape->all.size() > 1) { (tag ? (enter.emplace_back(), enter.back()) : rest[i]) = std::move(lines.at(x.shape)[used[x.shape]++]); continue; }
        S &o = rest[i];
        if (!x.entries.empty()) o = "static uint32_t " + x.name + "_at;\n";
        u32 va = 0;
        size_t cut = x.name.back() == 'd' ? 7 : 0;           /* _lifted */
        hex8(x.name.data() + x.name.size() - 8 - cut, x.name.data() + x.name.size() - cut, va);
        bool much = tag && !spells && starts(x.name, "sub_") && hot.count(va);
        if (tag && !much && !spells) o += "__attribute__((minsize)) ";
        if (much && x87 && leaf_x87(x.text)) leaves++;
        o += x.text;
        for (u32 e : x.entries) o += "void sub_" + h8(e) + "(void) { " + x.name + "_at = 0x" + h8(e) + "u; __attribute__((musttail)) return " + x.name + "(); }\n";
        S().swap(x.text);
        if (much) often.push_back(std::move(o)), o.clear();  /* to files of their own: they are optimized fully */
    }
    rest.erase(std::remove(rest.begin(), rest.end(), S()), rest.end());
    char nm[24];
    const size_t cut = lean ? 1 << 20 : 4 << 20;            /* small enough to spread evenly over the cores */
    auto b = chunks(bodies, cut), r = chunks(rest, cut), h = chunks(often, cut), e = chunks(enter, cut);
    const size_t rests = r.size(), hots = rests + h.size();
    r.insert(r.end(), h.begin(), h.end());
    r.insert(r.end(), e.begin(), e.end());
    for (size_t i = 0; i < b.size(); i++) {
        snprintf(nm, sizeof nm, "/tpl_%02zu.c", i);
        save(dir + nm, i ? TOP : TOP + "__attribute__((weak)) share_pass_t g_share;\n", b[i]);
    }
    parallel(jobs, r.size(), [&](size_t i, int) {
        std::vector<S> names, hooks;
        for (S *s : r[i]) {
            V v = *s;
            u32 h;
            for (size_t k = 0; (k = v.find('_', k)) != V::npos; k++) {           /* sub_, share_t, ffx_hook_ */
                const char *p = v.data() + k + 1, *e = v.data() + v.size();
                if (k >= 3 && !memcmp(p - 4, "sub", 3) && (k == 3 || !word(p[-5])) && hex8(p, e, h)) {
                    bool l = V(p + 8, e - p - 8).substr(0, 7) == "_lifted";
                    const char *q = p + 8 + (l ? 7 : 0);
                    if (q == e || !word(*q)) names.emplace_back(p - 4, q);
                } else if (k >= 12 && !memcmp(p - 13, "return share_t", 14)) {
                    const char *q = p;
                    while (q < e && word(*q)) q++;
                    if (q < e && *q == '(') names.emplace_back(p - 6, q);
                } else if (k >= 8 && !memcmp(p - 9, "ffx_hook_", 9) && hex8(p, e, h) && !word(p[8])) hooks.emplace_back(p - 9, p + 8);
            }
        }
        S top = TOP;
        if (x87 && i >= rests && i < hots) top += LEAF_TOP;
        for (auto *l : {&names, &hooks}) {
            std::sort(l->begin(), l->end());
            l->erase(std::unique(l->begin(), l->end()), l->end());
            for (S &x : *l) top += l == &names ? "void " + x + "(void);\n" : "extern void (*" + x + ")(void (*)(void));\n";
        }
        char n[24];
        snprintf(n, sizeof n, i < rests ? "/rest_%02zu.c" : i < hots ? "/hot_%02zu.c" : "/ent_%02zu.c", i < rests ? i : i < hots ? i - rests : i - hots);
        save(dir + n, top, r[i]);
    }, 1);
    std::vector<S *> all;
    for (S &s : dispatch) all.push_back(&s);
    save(dir + "/dispatch.c", "#include \"recomp_types.h\"\n", all);
    save(dir + "/recomp_funcs.h", "", {});
    size_t n = 0;
    for (Shape *s : many) n += s->all.size();
    printf("%zu modules, %zu functions: %zu enter %zu bodies, %zu left as they were\n", dispatch.size(), items.size(), n, many.size(), items.size() - n);
}
