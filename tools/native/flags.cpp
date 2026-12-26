#include "flags.h"
#include <algorithm>
#include <cstring>

typedef std::string S;
typedef std::string_view V;
/* A state: bits 0-3 the function's own copies (_flag_a, _flag_b, _flag_k, _cf) that may be read later, bits 4-7 the shared ones. */
enum : u8 { ALL = 15, G = 0xF0 };
enum Kind : u8 { PLAIN, IN, OUT, CALL, ICALL, TAIL, ITAIL, RET, END, GO, WORST };
struct Ev { u8 kind, gen, kill; bool drop; u32 to; u32 at, len; };   /* in the text's order; drop: a line that only writes flags */

static bool starts(V s, V p) { return s.substr(0, p.size()) == p; }
static bool idc(char c) { return isalnum((u8)c) || c == '_'; }
static u8 flag_at(V s, size_t k, size_t &n) {
    if (k && idc(s[k - 1])) return 0;
    V r = s.substr(k);
    u8 b = 0;
    if (starts(r, "_flag_") && r.size() > 6) n = 7, b = r[6] == 'a' ? 1 : r[6] == 'b' ? 2 : r[6] == 'k' ? 4 : 0;
    else if (starts(r, "_cf")) n = 3, b = 8;
    return b && !(r.size() > n && idc(r[n])) ? b : 0;
}
static u8 reads(V s) {
    u8 m = 0;
    for (size_t k = 0, n; (k = s.find('_', k)) != V::npos; k++) m |= flag_at(s, k, n);
    return m;
}
static u32 hex(V s) { u32 v = 0; for (int k = 0; k < 8 && k < (int)s.size(); k++) { char c = s[k]; v = v << 4 | (u32)(c <= '9' ? c - '0' : (c & 15) + 9); } return v; }
static V trim(V s) { while (!s.empty() && isspace((u8)s.back())) s.remove_suffix(1); while (!s.empty() && isspace((u8)s.front())) s.remove_prefix(1); return s; }
/* the statement `x = y`, x a flag: its bit, and what y reads */
static u8 writes(V st, u8 &rd) {
    size_t n = 0;
    u8 b = flag_at(st, 0, n);
    if (!b || !starts(st.substr(n), " = ")) return 0;
    rd = reads(st.substr(n + 3));
    return b;
}
/* a list of `flag = value;`: gen and kill, or false */
static bool flag_list(V s, u8 &gen, u8 &kill) {
    u8 g[4], k[4];
    int c = 0;
    for (s = trim(s); !s.empty(); s = trim(s)) {
        size_t e = s.find(';');
        if (e == V::npos || c == 4) return false;
        u8 r = 0, w = writes(trim(s.substr(0, e)), r);
        if (!w) return false;
        g[c] = r, k[c++] = w, s.remove_prefix(e + 1);
    }
    gen = kill = 0;
    while (c--) gen = (gen & ~k[c]) | g[c], kill |= k[c];
    return kill != 0;
}

struct Fun {
    FlagFn *t;
    std::vector<Ev> ev;
    std::vector<u32> first;                /* a block's first event */
    std::vector<u8> live;                  /* at a block's start */
    std::vector<int> calls;                /* functions it calls or jumps to */
    int entry = 0, cls = 0;
    bool dirty = true;
};

struct Work {
    std::vector<Fun> fn;
    std::vector<std::vector<int>> callers, members;
    std::unordered_map<u32, int> at;
    std::vector<std::atomic<u8>> in, ret;  /* by function; by group of functions that share a return */
    bool poison = false;                   /* a test: wrong values wherever something is left out */

    void line(Fun &f, V full, u32 at_) {
        V l = trim(full);
        if (l.empty()) return;
        auto put = [&](Kind k, u32 to = 0, u8 gen = 0, u8 kill = 0, bool drop = false, u32 a = 0, u32 n = 0) {
            f.ev.push_back({(u8)k, gen, kill, drop, to, n ? a : at_, n ? n : (u32)full.size()});
        };
        u8 gen, kill;
        const bool mem = l.find("MEM") != V::npos;          /* reads of game memory stay as they are */
        if (l[0] == '_' && flag_list(l, gen, kill)) return put(PLAIN, 0, gen, kill, !mem);
        if (starts(l, "if (")) {
            size_t k = 4;
            int deep = 1;
            for (; k < l.size() && deep; k++) deep += l[k] == '(' ? 1 : l[k] == ')' ? -1 : 0;
            V cond = l.substr(4, k - 5), then = trim(l.substr(k));
            if (then.size() > 2 && then[0] == '{' && then.back() == '}') then = trim(then.substr(1, then.size() - 2));
            if (flag_list(then, gen, kill)) {
                bool always = cond.size() > 1 && cond.back() == 'u' && cond[0] >= '1' && cond[0] <= '9';
                for (size_t q = 1; always && q + 1 < cond.size(); q++) always = isdigit((u8)cond[q]);
                return put(PLAIN, 0, gen | reads(cond), always ? kill : 0, !mem, 0, 0), (void)(f.ev.back().to = kill);
            }
        }
        const bool sure = !starts(l, "if (") && !starts(l, "default:") && !starts(l, "case ") && l.find("switch") == V::npos;
        const u32 off = at_ + (u32)(l.data() - full.data());
        size_t k = 0;
        u8 rd = reads(l);
        if (rd) put(PLAIN, 0, rd, 0);
        while (k < l.size()) {
            size_t r = l.find("RECOMP_", k), g = l.find("goto L_", k), m = std::min(r, g);
            if (m == V::npos) break;
            V s = l.substr(m);
            if (m == g) { put(GO, hex(s.substr(7))); k = m + 15; continue; }
            size_t n = 7;
            while (n < s.size() && idc(s[n])) n++;
            V w = s.substr(7, n - 7);
            const u32 a = off + (u32)m;
            if (w == "FLAGS_IN") put(IN, 0, 0, 0, trim(l) == "RECOMP_FLAGS_IN();");
            else if (w == "FLAGS_OUT") {
                /* `ret`: or the save before a computed jump, which saves again itself */
                if (starts(l, "RECOMP_FLAGS_OUT(); esp += ") && l.find("ITAIL") == V::npos && l.find("_rt") == V::npos) put(RET, 0, 0, 0, false, a, 20);
                else put(OUT);
            } else if (w == "CALL" && starts(s.substr(n), "(sub_")) put(CALL, hex(s.substr(n + 5)), 0, 0, false, a, (u32)n);
            else if (w == "ICALL") put(ICALL);
            else if (w == "ITAIL" && starts(s.substr(n), "(0x") && s.size() > n + 12 && s[n + 11] == 'u') put(TAIL, hex(s.substr(n + 3)), 0, 0, false, a, (u32)n);
            else if (w == "ITAIL" || w == "RET_JUMP") put(ITAIL);
            else if (w != "REGS_OUT" && w != "BACKEDGE" && w != "RETADDR") put(WORST);
            k = m + n;
        }
        if (sure && (l.find("return;") != V::npos || starts(l, "goto L_"))) put(END);   /* nothing after it runs */
    }
    void parse(Fun &f) {
        const FlagFn &t = *f.t;
        const V x = t.text;
        std::vector<u32> go;
        for (size_t b = 0; b < t.labels.size(); b++) {
            f.first.push_back((u32)f.ev.size());
            size_t p = t.labels[b], e = b + 1 < t.labels.size() ? t.labels[b + 1] : x.size();
            p = x.find('\n', p) + 1;                         /* the label's own line */
            while (p < e) {
                size_t q = std::min(x.find('\n', p), e);
                line(f, x.substr(p, q - p), (u32)p);
                p = q + 1;
            }
        }
        f.first.push_back((u32)f.ev.size());
        f.live.assign(t.labels.size(), 0);
        for (auto &v : f.ev) if (v.kind == GO) {
            size_t b = std::lower_bound(t.starts.begin(), t.starts.end(), v.to) - t.starts.begin();
            if (b == t.starts.size() || t.starts[b] != v.to) v.kind = WORST; else v.to = (u32)b;
        }
        if (!t.labels.empty()) {                             /* a jump to where it starts, before the first block */
            V head = x.substr(0, t.labels[0]);
            size_t g = head.rfind("\n    goto L_");
            if (g != V::npos) {
                size_t b = std::lower_bound(t.starts.begin(), t.starts.end(), hex(head.substr(g + 12))) - t.starts.begin();
                f.entry = b < t.starts.size() ? (int)b : -1;
            }
        }
    }
    u8 step(const Fun &f, const Ev &v, u8 s) const {
        switch (v.kind) {
        case PLAIN: return (s & ~v.kill) | v.gen;
        case IN: return (u8)((s & G) | (s & ALL) << 4);
        case OUT: return (u8)((s & ALL) | s >> 4);
        case RET: return (u8)((s & ALL) | ret[f.cls]);
        case END: return 0;
        case GO: return s | f.live[v.to];
        case CALL: { auto c = at.find(v.to); return (s & ALL) | (c == at.end() ? ALL : in[c->second].load()); }
        case TAIL: { auto c = at.find(v.to); return s | (c == at.end() ? ALL : in[c->second].load()); }
        case ICALL: return s | ALL;
        case ITAIL: return s | ALL;
        default: return 0xFF;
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
                    if (v.kind == CALL && s & G) { auto c = at.find(v.to); if (c != at.end()) note(fn[c->second].cls, s >> 4, more); }
                    if (v.kind == TAIL) { auto c = at.find(v.to); if (c != at.end()) note(fn[c->second].cls, ret[f.cls], more); }
                    s = step(f, v, s);
                }
                if (s & ~f.live[b]) f.live[b] |= s, ch = true;
            }
        }
        u8 s = f.live.empty() || f.entry < 0 ? 0xFF : f.live[f.entry];
        s = (s | s >> 4) & ALL;
        if (s & ~in[k].fetch_or(s)) { more = true; for (int c : callers[k]) __atomic_store_n(&fn[c].dirty, true, __ATOMIC_SEQ_CST); }
    }
    void rewrite(Fun &f, FlagStats &st) {
        struct Cut { u32 at, len; S with; };
        auto bad = [&](u8 m) { return poison ? "    RECOMP_BAD(" + std::to_string(m) + ");\n" : S(); };
        std::vector<Cut> cut;
        for (size_t b = 0; b < f.live.size(); b++) {
            u8 s = b + 1 < f.live.size() ? f.live[b + 1] : 0;
            for (size_t i = f.first[b + 1]; i-- > f.first[b];) {
                const Ev &v = f.ev[i];
                auto none = [&] { auto c = at.find(v.to); return c != at.end() && !in[c->second]; };
                if (v.kind == PLAIN && v.drop && !(s & (v.kill | v.to))) { cut.push_back({v.at, v.len + 1, bad(v.kill | v.to)}); st.dropped++; continue; }
                if (v.kind == IN && v.drop && !(s & ALL)) { cut.push_back({v.at, v.len + 1, bad(ALL)}); st.dropped++; }
                if (v.kind == CALL) { st.calls++; if (none()) cut.push_back({v.at, v.len, "RECOMP_CALL_N"}), st.calls_n++; }
                if (v.kind == TAIL) { st.tails++; if (none()) cut.push_back({v.at, v.len, "RECOMP_ITAIL_N"}), st.tails_n++; }
                if (v.kind == RET) { st.rets++; if (!ret[f.cls]) cut.push_back({v.at, v.len, poison ? "RECOMP_RET_N(); " : ""}), st.rets_n++; }
                s = step(f, v, s);
            }
        }
        std::sort(cut.begin(), cut.end(), [](const Cut &a, const Cut &b) { return a.at < b.at; });
        S o;
        o.reserve(f.t->text.size());
        size_t p = 0, c = 0;
        const S &x = f.t->text;
        auto to = [&](size_t e) { while (c < cut.size() && cut[c].at < e) o.append(x, p, cut[c].at - p).append(cut[c].with), p = cut[c].at + cut[c].len, c++; o.append(x, p, e - p); p = e; };
        for (auto &l : f.t->labels) to(l), l = o.size();
        to(x.size());
        f.t->text = std::move(o);
    }
};

/* without comments, trailing blanks and empty lines inside blocks */
static void clean(FlagFn &t) {
    S o;
    o.reserve(t.text.size());
    V x = t.text;
    size_t b = 0;
    for (size_t p = 0; p < x.size();) {
        while (b < t.labels.size() && t.labels[b] <= p) t.labels[b++] = o.size();
        size_t q = std::min(x.find('\n', p), x.size()), a = o.size();
        V l = x.substr(p, q - p);
        for (size_t k; (k = l.find("/*")) != V::npos;) {
            size_t e = l.find("*/", k + 2);
            if (e == V::npos) break;
            o.append(l.substr(0, k)), l.remove_prefix(e + 2);
        }
        o.append(l);
        while (o.size() > a && isspace((u8)o.back())) o.pop_back();
        if (o.size() > a) o += '\n';
        p = q + 1;
    }
    t.text = std::move(o);
}

FlagStats drop_dead_flags(const Image &im, std::vector<std::vector<FlagFn>> &files, const std::vector<u32> &extra, int threads, bool poison) {
    Work w;
    w.poison = poison;
    for (auto &x : files) for (auto &t : x) { w.at[t.va] = (int)w.fn.size(); w.fn.emplace_back(); w.fn.back().t = &t; }
    const size_t n = w.fn.size();
    parallel(threads, n, [&](size_t k, int) { clean(*w.fn[k].t); w.parse(w.fn[k]); }, 64);
    /* functions that hold the same `ret` get one answer, so their blocks stay the same text */
    std::vector<int> up(n);
    for (size_t k = 0; k < n; k++) up[k] = (int)k;
    auto root = [&](int k) { while (up[k] != k) k = up[k] = up[up[k]]; return k; };
    std::unordered_map<u32, int> owner;
    w.callers.resize(n), w.members.resize(n);
    for (size_t k = 0; k < n; k++) {
        Fun &f = w.fn[k];
        for (size_t b = 0; b + 1 < f.first.size(); b++)
            for (u32 i = f.first[b]; i < f.first[b + 1]; i++) {
                if (f.ev[i].kind == RET) { auto o = owner.try_emplace(f.t->starts[b], (int)k); if (!o.second) up[root((int)k)] = root(o.first->second); }
                if (f.ev[i].kind == CALL || f.ev[i].kind == TAIL) { auto c = w.at.find(f.ev[i].to); if (c != w.at.end() && (w.callers[c->second].empty() || w.callers[c->second].back() != (int)k)) w.callers[c->second].push_back((int)k); }
            }
    }
    w.in = std::vector<std::atomic<u8>>(n), w.ret = std::vector<std::atomic<u8>>(n);
    for (size_t k = 0; k < n; k++) w.fn[k].cls = root((int)k), w.members[w.fn[k].cls].push_back((int)k);
    /* entered by address: whoever calls them is not known */
    auto open = [&](u32 va) { auto c = w.at.find(va); if (c != w.at.end()) w.ret[w.fn[c->second].cls] = ALL; };
    for (u32 v : extra) open(v);
    for (u32 v : im.exports) open(im.base + v);
    open(im.base + im.entry);
    u32 lo = ~0u, hi = 0;
    for (auto &f : w.fn) lo = std::min(lo, f.t->va), hi = std::max(hi, f.t->va);
    for (size_t k = 0; k + 4 <= im.data.size(); k++) { u32 v = Image::get32(im.data.data() + k); if (v >= lo && v <= hi) open(v); }
    for (size_t k = 0; k < n; k++) if (w.fn[k].t->hooked) w.in[k] = ALL, w.ret[w.fn[k].cls] = ALL;
    for (std::atomic<bool> more{true}; more;) {
        more = false;
        parallel(threads, n, [&](size_t k, int) { if (__atomic_load_n(&w.fn[k].dirty, __ATOMIC_SEQ_CST)) w.solve((int)k, more); }, 64);
        for (size_t k = 0; k < n && !more; k++) more = w.fn[k].dirty;
    }
    std::vector<FlagStats> st(threads);
    parallel(threads, n, [&](size_t k, int t) { st[t].lines += std::count(w.fn[k].t->text.begin(), w.fn[k].t->text.end(), '\n'); w.rewrite(w.fn[k], st[t]); }, 64);
    FlagStats r;
    for (auto &s : st) r.lines += s.lines, r.dropped += s.dropped, r.calls += s.calls, r.calls_n += s.calls_n, r.rets += s.rets, r.rets_n += s.rets_n, r.tails += s.tails, r.tails_n += s.tails_n;
    return r;
}
