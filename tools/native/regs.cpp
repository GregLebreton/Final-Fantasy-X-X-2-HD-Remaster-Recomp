/* The same for the registers as flags.cpp does for the flags: which of eax ecx edx ebx esi edi ebp a function may read
 * before it writes them, which it may change, and which its callers read after it returns. Calls, tail calls and returns
 * then hand over only those (esp always). Indirect calls hand over everything; so does everything that is entered by
 * address, hooked or exported. Runs after drop_dead_flags (it relies on texts without comments). */
#include "flags.h"
#include <algorithm>

typedef std::string S;
typedef std::string_view V;
enum : u8 { ALLR = 0x7F };
enum Kind : u8 { PLAIN, CALL, ICALL, TAIL, ITAIL, RET, END, GO, WORST };
struct Ev { u8 kind, gen, kill; u32 to, at, len; };

static bool starts(V s, V p) { return s.substr(0, p.size()) == p; }
static bool idc(char c) { return isalnum((u8)c) || c == '_'; }
static V trim(V s) { while (!s.empty() && isspace((u8)s.back())) s.remove_suffix(1); while (!s.empty() && isspace((u8)s.front())) s.remove_prefix(1); return s; }
static u32 hex(V s) { u32 v = 0; for (int k = 0; k < 8 && k < (int)s.size(); k++) { char c = s[k]; v = v << 4 | (u32)(c <= '9' ? c - '0' : (c & 15) + 9); } return v; }
static u8 reg(V s) {                                         /* the register s starts with; esp is not one of them */
    if (s.size() < 3 || s[0] != 'e' || (s.size() > 3 && idc(s[3]))) return 0;
    static const char N[] = "axcxdxbxsidibp";
    for (int k = 0; k < 7; k++) if (s[1] == N[2 * k] && s[2] == N[2 * k + 1]) return (u8)(1 << k);
    return 0;
}
static u8 names(V s) {
    u8 m = 0;
    for (size_t k = 0; (k = s.find('e', k)) != V::npos; k++) if (!k || !idc(s[k - 1])) m |= reg(s.substr(k));
    return m;
}

namespace {
struct Fun {
    FlagFn *t;
    std::vector<Ev> ev;
    std::vector<u32> first;
    std::vector<u8> live;
    int entry = 0, cls = 0;
    bool dirty = true;
    u8 own = 0;                                              /* what its own text may change */
};
struct Work {
    std::vector<Fun> fn;
    std::vector<std::vector<int>> callers, members;
    std::unordered_map<u32, int> at;
    std::vector<std::atomic<u8>> in, ret, mod;               /* by function; ret by group */
    bool poison = false;

    void line(Fun &f, V full, u32 at_, int &deep) {
        const V l = trim(full);
        if (l.empty()) return;
        auto put = [&](Kind k, u32 to = 0, u8 gen = 0, u8 kill = 0, u32 a = 0, u32 n = 0) { f.ev.push_back({(u8)k, gen, kill, to, a, n}); };
        const int was = deep;
        for (char c : l) deep += c == '{' ? 1 : c == '}' ? -1 : 0;
        const bool open = was || deep;                       /* inside braces that span lines: it may not run */
        f.own |= names(l);
        const u8 k0 = reg(l);
        const bool set = !open && k0 && starts(l.substr(3), " = ");
        const u8 gen = names(set ? l.substr(6) : l);
        const bool sure = !open && !starts(l, "if (") && !starts(l, "default:") && !starts(l, "case ") && l.find("switch") == V::npos;
        put(PLAIN, 0, gen, set ? k0 : 0);
        const u32 off = at_ + (u32)(l.data() - full.data());
        const size_t evs = f.ev.size();
        size_t k = 0;
        for (const char *w : {"PUSHAD", "POPAD", "recomp_syscall"}) if (l.find(w) != V::npos) put(WORST);
        while (k < l.size()) {
            size_t r = l.find("RECOMP_", k), g = l.find("goto L_", k), m = std::min(r, g);
            if (m == V::npos) break;
            V s = l.substr(m);
            if (m == g) { put(GO, hex(s.substr(7))); k = m + 15; continue; }
            size_t n = 7;
            while (n < s.size() && idc(s[n])) n++;
            const V w = s.substr(7, n - 7);
            const u32 a = off + (u32)m;
            const bool tail = w == "ITAIL" || w == "ITAIL_N";
            if ((w == "CALL" || w == "CALL_N") && starts(s.substr(n), "(sub_") && s.size() > n + 13 && s[n + 13] == ')') put(CALL, hex(s.substr(n + 5)), 0, 0, a, (u32)n + 14);
            else if (w == "ICALL") put(ICALL);
            else if (tail && starts(s.substr(n), "(0x") && s.size() > n + 12 && s[n + 11] == 'u' && s[n + 12] == ')') {
                put(TAIL, hex(s.substr(n + 3)), 0, 0, a, (u32)n + 13);
                k = l.find("return;", m);                    /* after it only the report of a missing target */
                if (k == V::npos) put(WORST), k = l.size();
                continue;
            } else if (w == "ITAIL") put(ITAIL);
            else if (w == "REGS_OUT" && starts(s, "RECOMP_REGS_OUT(); return; }")) put(RET, 0, 0, 0, a, 18);
            else if (w == "REGS_OUT") put(PLAIN, 0, ALLR);
            else if (w != "BACKEDGE" && w != "RETADDR" && w != "FLAGS_IN" && w != "FLAGS_OUT" && w != "PF" && w != "RET_N" && w != "BAD") put(WORST);
            k = m + n;
        }
        if (f.ev.size() > evs) {
            bool more = false;
            for (size_t i = evs; i < f.ev.size(); i++) more |= f.ev[i].kind != GO;
            if (more && names(l)) put(PLAIN, 0, names(l));   /* on one line: before or after, so both */
        }
        if (sure && (l.find("return;") != V::npos || starts(l, "goto L_"))) put(END);
    }
    void parse(Fun &f) {
        const FlagFn &t = *f.t;
        const V x = t.text;
        for (size_t b = 0; b < t.labels.size(); b++) {
            f.first.push_back((u32)f.ev.size());
            size_t p = t.labels[b], e = b + 1 < t.labels.size() ? t.labels[b + 1] : x.size() - 2;    /* the closing brace */
            p = x.find('\n', p) + 1;
            int deep = 0;
            while (p < e) {
                size_t q = std::min(x.find('\n', p), e);
                line(f, x.substr(p, q - p), (u32)p, deep);
                p = q + 1;
            }
            if (deep) f.ev.push_back({WORST, 0, 0, 0, 0, 0});
        }
        f.first.push_back((u32)f.ev.size());
        f.live.assign(t.labels.size(), 0);
        for (auto &v : f.ev) if (v.kind == GO) {
            size_t b = std::lower_bound(t.starts.begin(), t.starts.end(), v.to) - t.starts.begin();
            if (b == t.starts.size() || t.starts[b] != v.to) v.kind = WORST; else v.to = (u32)b;
        }
        if (!t.labels.empty()) {
            V head = x.substr(0, t.labels[0]);
            size_t g = head.rfind("\n    goto L_");
            if (g != V::npos) {
                size_t b = std::lower_bound(t.starts.begin(), t.starts.end(), hex(head.substr(g + 12))) - t.starts.begin();
                f.entry = b < t.starts.size() ? (int)b : -1;
            }
        } else f.entry = -1;
    }
    int find(u32 va) const { auto c = at.find(va); return c == at.end() ? -1 : c->second; }
    u8 step(const Fun &f, const Ev &v, u8 s) const {
        int c;
        switch (v.kind) {
        case PLAIN: return (u8)((s & ~v.kill) | v.gen);
        case CALL: return (c = find(v.to)) < 0 ? ALLR : (u8)((s & ~mod[c]) | in[c]);
        case TAIL: return (c = find(v.to)) < 0 ? ALLR : (u8)(s | in[c]);
        case RET: return (u8)(s | ret[f.cls]);
        case END: return 0;
        case GO: return s | f.live[v.to];
        default: return ALLR;
        }
    }
    void note(int cls, u8 m, std::atomic<bool> &more) {
        if (m & ~ret[cls].fetch_or(m)) { more = true; for (int k : members[cls]) __atomic_store_n(&fn[k].dirty, true, __ATOMIC_SEQ_CST); }
    }
    void solve(int k, std::atomic<bool> &more) {
        Fun &f = fn[k];
        __atomic_store_n(&f.dirty, false, __ATOMIC_SEQ_CST);
        for (bool ch = true; ch;) {
            ch = false;
            for (size_t b = f.live.size(); b--;) {
                u8 s = b + 1 < f.live.size() ? f.live[b + 1] : 0;
                for (size_t i = f.first[b + 1]; i-- > f.first[b];) {
                    const Ev &v = f.ev[i];
                    int c;
                    if (v.kind == CALL && (c = find(v.to)) >= 0) note(fn[c].cls, s & mod[c], more);
                    if (v.kind == TAIL && (c = find(v.to)) >= 0) note(fn[c].cls, ret[f.cls], more);
                    s = step(f, v, s);
                }
                if (s & ~f.live[b]) f.live[b] |= s, ch = true;
            }
        }
        const u8 s = f.live.empty() || f.entry < 0 ? (u8)ALLR : f.live[f.entry];
        if (s & ~in[k].fetch_or(s)) { more = true; for (int c : callers[k]) __atomic_store_n(&fn[c].dirty, true, __ATOMIC_SEQ_CST); }
    }
    void rewrite(Fun &f, RegStats &st) {
        struct Cut { u32 at, len; S with; };
        std::vector<Cut> cut;
        const S &x = f.t->text;
        auto n = [](u8 m) { return std::to_string((int)m); };
        for (size_t b = 0; b < f.live.size(); b++) {
            u8 s = b + 1 < f.live.size() ? f.live[b + 1] : 0;
            for (size_t i = f.first[b + 1]; i-- > f.first[b];) {
                const Ev &v = f.ev[i];
                const int c = v.kind == CALL || v.kind == TAIL ? find(v.to) : -1;
                if (c >= 0) {
                    const V was = V(x).substr(v.at, v.len);
                    const S to(was.substr(was.find('(') + 1, was.size() - was.find('(') - 2)), fl = was[was.find('(') - 1] == 'N' ? "" : "F";
                    /* what the caller needs back must have gone in, unless the callee writes it on every path: then it is not in `in` */
                    const u8 out = in[c], back = s & mod[c], lost = mod[c] & ~s;
                    if (v.kind == CALL) cut.push_back({v.at, v.len, "RECOMP_CALL_M" + fl + "(" + to + ", " + n(out) + ", " + n(back) + (poison ? ", " + n(lost) : S()) + ")"}), st.calls++, st.in += __builtin_popcount(back);
                    else cut.push_back({v.at, v.len, "RECOMP_JUMP_M" + fl + "(sub_" + to.substr(2, 8) + ", " + n(out) + ")"}), st.tails++;   /* its address is known: no search for it */
                    st.out += __builtin_popcount(out);
                }
                if (v.kind == RET) cut.push_back({v.at, v.len, "RECOMP_REGS_RET(" + n(ret[f.cls]) + ");"}), st.rets++, st.back += __builtin_popcount(ret[f.cls]);
                s = step(f, v, s);
            }
        }
        std::sort(cut.begin(), cut.end(), [](const Cut &a, const Cut &b) { return a.at < b.at; });
        S o;
        o.reserve(x.size() + 8 * cut.size());
        size_t p = 0, c = 0;
        auto to = [&](size_t e) { while (c < cut.size() && cut[c].at < e) o.append(x, p, cut[c].at - p).append(cut[c].with), p = cut[c].at + cut[c].len, c++; o.append(x, p, e - p); p = e; };
        for (auto &l : f.t->labels) to(l), l = o.size();
        to(x.size());
        f.t->text = std::move(o);
    }
};
}

RegStats hand_over_less(const Image &im, std::vector<std::vector<FlagFn>> &files, const std::vector<u32> &extra, int threads, bool poison) {
    Work w;
    w.poison = poison;
    for (auto &x : files) for (auto &t : x) { w.at[t.va] = (int)w.fn.size(); w.fn.emplace_back(); w.fn.back().t = &t; }
    const size_t n = w.fn.size();
    parallel(threads, n, [&](size_t k, int) { w.parse(w.fn[k]); }, 64);
    std::vector<int> up(n);
    for (size_t k = 0; k < n; k++) up[k] = (int)k;
    auto root = [&](int k) { while (up[k] != k) k = up[k] = up[up[k]]; return k; };
    std::unordered_map<u32, int> owner;
    w.callers.resize(n), w.members.resize(n);
    w.in = std::vector<std::atomic<u8>>(n), w.ret = std::vector<std::atomic<u8>>(n), w.mod = std::vector<std::atomic<u8>>(n);
    std::vector<int> todo;
    for (size_t k = 0; k < n; k++) {
        Fun &f = w.fn[k];
        u8 m = f.own;
        if (f.t->hooked || f.live.empty()) m = ALLR;
        for (size_t b = 0; b + 1 < f.first.size(); b++)
            for (u32 i = f.first[b]; i < f.first[b + 1]; i++) {
                const Ev &v = f.ev[i];
                if (v.kind == RET) { auto o = owner.try_emplace(f.t->starts[b], (int)k); if (!o.second) up[root((int)k)] = root(o.first->second); }
                if (v.kind == ICALL || v.kind == ITAIL || v.kind == WORST) m = ALLR;
                if (v.kind == CALL || v.kind == TAIL) {
                    int c = w.find(v.to);
                    if (c < 0) m = ALLR;
                    else if (w.callers[c].empty() || w.callers[c].back() != (int)k) w.callers[c].push_back((int)k);
                }
            }
        w.mod[k] = m;
        if (m) todo.push_back((int)k);
    }
    while (!todo.empty()) {                                  /* what a function changes, its callers change too */
        const int k = todo.back();
        todo.pop_back();
        for (int c : w.callers[k]) if (w.mod[k] & ~w.mod[c]) w.mod[c] |= w.mod[k], todo.push_back(c);
    }
    for (size_t k = 0; k < n; k++) w.fn[k].cls = root((int)k), w.members[w.fn[k].cls].push_back((int)k);
    auto open = [&](u32 va) { int c = w.find(va); if (c >= 0) w.ret[w.fn[c].cls] = ALLR; };
    for (u32 v : extra) open(v);
    for (u32 v : im.exports) open(im.base + v);
    open(im.base + im.entry);
    for (size_t k = 0; k + 4 <= im.data.size(); k++) open(Image::get32(im.data.data() + k));
    for (size_t k = 0; k < n; k++) if (w.fn[k].t->hooked) w.in[k] = ALLR, w.ret[w.fn[k].cls] = ALLR;
    for (std::atomic<bool> more{true}; more;) {
        more = false;
        parallel(threads, n, [&](size_t k, int) { if (__atomic_load_n(&w.fn[k].dirty, __ATOMIC_SEQ_CST)) w.solve((int)k, more); }, 64);
        for (size_t k = 0; k < n && !more; k++) more = w.fn[k].dirty;
    }
    for (size_t k = 0; k < n; k++) w.fn[k].t->open = w.ret[w.fn[k].cls] == ALLR;
    std::vector<RegStats> st(threads);
    parallel(threads, n, [&](size_t k, int t) { w.rewrite(w.fn[k], st[t]); }, 64);
    RegStats r;
    for (auto &s : st) r.calls += s.calls, r.tails += s.tails, r.rets += s.rets, r.out += s.out, r.in += s.in, r.back += s.back;
    return r;
}
