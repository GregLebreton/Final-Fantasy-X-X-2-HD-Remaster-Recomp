#include "find.h"
#include <algorithm>
#include <unordered_set>

static const u32 WINDOW = 8192;

static void uniq(std::vector<u32> &v) { std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); }

/* length of the MASM filler at p, or 0 */
static int filler(const u8 *p, int64_t left) {
    static const struct { int n; u8 b[7]; } F[] = {{7, {0x8D, 0xA4, 0x24, 0, 0, 0, 0}}, {6, {0x8D, 0x9B, 0, 0, 0, 0}}, {4, {0x8D, 0x64, 0x24, 0}}, {3, {0x8D, 0x49, 0}}};
    for (auto &f : F) if (left >= f.n && !memcmp(p, f.b, f.n)) return f.n;
    return 0;
}

u32 Finder::past_padding(u32 va) const {
    if (!(va & 15)) return va;
    u32 nxt = (va + 15) & ~15u;
    const u8 *pad, *b;
    int64_t len = nxt - va + 8, end = nxt - va, p = 0;
    if (im.read(va, len, &pad) != len) return va;
    bool lea = false;
    if ((int64_t)va - 7 >= im.base) {
        int64_t k = im.read(va - 7, 7, &b);
        for (int s = 7; k > 0 && s >= 3; s--) if (k >= s && filler(b + k - s, s) == s) lea = true;
    }
    bool masm = lea;
    while (p < end) {
        if (pad[p] == 0x90 || pad[p] == 0xCC) { p++, lea = false; continue; }
        if (int n = filler(pad + p, len - p)) { p += n, lea = masm = true; continue; }
        if (lea && len - p >= 2 && pad[p] == 0x8B && pad[p + 1] == 0xFF) { p += 2, lea = false; continue; }
        return va;
    }
    if (p != end || pad[end] == 0x90 || pad[end] == 0xCC || filler(pad + end, len - end)) return va;
    if (masm && !(pad[end] == 0x55 && pad[end + 1] == 0x8B && pad[end + 2] == 0xEC)) return va;
    return nxt;
}

/* probes_as_function_body */
bool Finder::body_like(u32 va, int t) {
    int c = im.sec_of(va);
    if (c < 0) return false;
    u32 slo = im.codes[c].lo, send = im.codes[c].hi;
    int64_t size = std::min<int64_t>(4096, send - va);
    const u8 *p;
    int64_t len = im.read(va, size, &p);
    if (len <= 0) return false;
    if (va % 4 == 0 && len >= 12) {
        bool all = true;
        for (int k = 0; k < 12; k += 4) { u32 v = Image::get32(p + k); all &= v >= slo && v < send; }
        if (all) return false;
    }
    auto text = [](u8 b) { return b >= 0x20 && b < 0x7F; };
    int64_t n = 0;
    while (n < len && text(p[n])) n++;
    bool pushes = len >= 2 && p[0] >= 0x50 && p[0] <= 0x57 && p[1] >= 0x50 && p[1] <= 0x57;
    if (n >= 4 && n < len && !p[n] && !pushes) return false;
    n = 0;
    while (2 * n + 1 < len && text(p[2 * n]) && !p[2 * n + 1]) n++;
    if (n >= 4 && 2 * n + 1 < len && !p[2 * n] && !p[2 * n + 1]) return false;
    u32 end = va;
    int zeros = 0;
    while (const Insn *i = d.at(end, (uint64_t)va + len, t)) {
        if (i->kind & (K_RET | K_JMP)) return true;
        if (i->kind & K_NOTCODE) return false;
        zeros = i->size == 2 && !i->bytes[0] && !i->bytes[1] ? zeros + 1 : 0;
        if (zeros >= 4) return false;
        end = i->next();
    }
    if ((int64_t)end < (int64_t)va + size - 15) return false;
    return (uint64_t)va + size < send;
}

/* `sections`: an entry is code when a code section holds it; else when the text range does */
std::vector<u32> Finder::table_entries(u32 table, bool sections, int limit) const {
    std::vector<u32> out;
    int misses = 0;
    for (int k = 0; k < limit; k++) {
        const u8 *p;
        if (im.read(table + (u32)k * 4, 4, &p) < 4) break;
        u32 t = Image::get32(p);
        if (sections ? im.is_code(t) : im.in_text(t)) { out.push_back(t), misses = 0; continue; }
        misses++;
        if (misses >= (out.empty() ? 4 : 2)) break;
    }
    return out;
}

/* _TABLE_JMP: `dword ptr [reg*4 + table]` or `dword ptr cs:[reg + table]` at the end of the text */
bool Finder::table_jump(const Insn *i, u32 &table) const {
    const char *s = strstr(i->ops_text, "dword ptr ");
    if (!s) return false;
    s += 10;
    bool cs = !strncmp(s, "cs:[", 4);
    if (cs) s += 4; else if (*s == '[') s++; else return false;
    const char *r = s;
    while (isalnum((u8)*s) || *s == '_') s++;
    if (s == r) return false;
    if (!cs) { if (strncmp(s, "*4", 2)) return false; s += 2; }
    if (s[0] != ' ' || (s[1] != '+' && s[1] != '-') || strncmp(s + 2, " 0x", 3)) return false;
    char *e;
    u32 v = (u32)strtoull(s + 5, &e, 16);
    if (e == s + 5 || strcmp(e, "]")) return false;
    table = s[1] == '-' ? 0u - v : v;
    return true;
}

/* disassemble_function */
std::unique_ptr<Function> Finder::trace(u32 start, int t) {
    if (!im.is_code(start)) return nullptr;
    auto fn = std::make_unique<Function>();
    fn->addr = start;
    std::vector<u32> work{start}, leaders{start};
    std::unordered_set<u32> visited;
    auto go = [&](u32 a) { leaders.push_back(a); if (!visited.count(a)) work.push_back(a); };
    auto near = [&](u32 a) { return llabs((int64_t)a - start) < 0x100000; };
    auto window = [&](u32 a) { const u8 *p; int64_t n = im.read(a, WINDOW, &p); return (uint64_t)a + (n > 0 ? n : 0); };
    while (!work.empty()) {
        u32 a = work.back(), g;
        work.pop_back();
        if (!im.is_code(a) || !visited.insert(a).second) continue;
        uint64_t end = window(a);
        const Insn *i, *last = nullptr;
        bool stop = false;
        for (u32 at = a; !stop && (i = d.at(at, end, t)); at = i->next()) {
            last = i;
            if (i->kind & K_CALL) {
                if (i->target(g) && g && im.is_code(g)) fn->calls.push_back(g);
            } else if (i->kind & K_JCC) {
                if (i->target(g) && g && im.is_code(g) && near(g)) go(g);
                go(i->next());
                stop = true;
            } else if (i->kind & K_JMP) {
                if (i->target(g)) {
                    if (g && im.is_code(g) && near(g)) go(g);
                } else if (i->nops && i->op[0].mem() && i->op[0].scale == 4 && i->op[0].index)
                    for (u32 e : table_entries((u32)i->op[0].v, true)) fn->arms.push_back(e), go(e);
                stop = true;
            } else if (i->kind & (K_RET | K_INT3)) stop = true;
        }
        if (!stop && last && !visited.count(last->next())) go(last->next());
    }
    uniq(leaders), uniq(fn->calls), uniq(fn->arms);
    u32 fend = 0;
    for (size_t k = 0; k < leaders.size(); k++) {
        u32 a = leaders[k];
        if (!im.is_code(a)) continue;
        uint64_t end = window(a);
        size_t nx = k + 1;
        const Insn *i, *last = nullptr;
        for (u32 at = a; (i = d.at(at, end, t)); at = i->next()) {
            while (nx < leaders.size() && leaders[nx] < at) nx++;
            if (at != a && nx < leaders.size() && leaders[nx] == at) break;
            last = i;
            if (i->kind & (K_RET | K_JCC | K_JMP | K_INT3)) break;
        }
        if (last) fn->blocks.push_back({a, last->next(), last}), fend = std::max(fend, last->next());
    }
    fn->size = fend - start;
    if (fn->blocks.empty()) return nullptr;
    return fn;
}

/* The part of _add_func before the body is decoded. */
bool Finder::admit(u32 a, std::vector<u32> &queue) {
    if (!im.iat.empty() && a >= im.iat.front() && a < im.iat.back() + 4) return false;
    u32 real = past_padding(a);
    if (real != a) {
        if (!f(queued, real)) set(queued, real), queue.push_back(real);
        return false;
    }
    const u8 *p;
    return !(im.read(a, 4, &p) == 4 && !Image::get32(p));
}

Function *Finder::merge(u32 a, std::unique_ptr<Function> fn, bool alias) {
    if (!fn) return nullptr;
    fn->alias = alias;
    for (auto &b : fn->blocks)
        for (const Insn *i = d.get(b.start);; i = d.get(i->next())) {
            u32 o = i->addr - lo;
            if (!covered[o]) covered[o] = 1, owner[o] = a;
            for (u32 k = i->addr + 1; k < i->next(); k++) if (im.in_text(k)) interior[k - lo] = 1;
            if (i == b.last) break;
        }
    Function *r = fn.get();
    fns[a] = std::move(fn);
    return r;
}

/* find_data_code_pointers */
std::vector<u32> Finder::data_pointers() {
    std::unordered_set<u32> loads, found;
    for (auto &s : im.secs) {
        const u8 *p;
        int64_t n;
        if (!s.code() || (n = im.read(im.base + s.rva, s.rsize, &p)) <= 0) continue;
        for (int64_t o = 0; o < n;) {
            int len = 0;
            if (o + 1 < n && p[o] == 0xFF && (p[o + 1] == 0x15 || p[o + 1] == 0x25)) len = 2;
            else if (o + 1 < n && p[o] == 0x8B && (p[o + 1] & 0xC7) == 5) len = 2;
            else if (p[o] == 0xA1) len = 1;
            if (!len) { o++; continue; }
            o += len;
            if (o + 4 <= n) loads.insert(Image::get32(p + o));
        }
    }
    for (auto &s : im.secs) {
        u32 at0 = im.base + s.rva;
        const u8 *p;
        int64_t n = im.read(at0, s.rsize, &p);
        if (n <= 0) continue;
        auto ptr = [&](int64_t o) { return o >= 0 && o <= n - 4 && im.in_text(Image::get32(p + o)); };
        auto msgmap = [&](int64_t o) {
            if (o < 20 || !ptr(o)) return false;
            u32 v[5];
            memcpy(v, p + o - 20, 20);
            return v[0] < 0x10000 && (v[1] < 0x10000 || v[1] >= 0xFFFF0000) && v[2] < 0x10000 && v[3] < 0x10000 && (v[4] < 0x100 || v[0] == 0xC000);
        };
        bool code = s.code();
        for (int64_t off = 0; off < n - 3; off++) {
            u32 va = Image::get32(p + off);
            if (!im.in_text(va)) continue;
            bool run3 = false;
            if (code) {
                u32 at = at0 + (u32)off;
                run3 = (ptr(off - 4) && ptr(off + 4)) || (ptr(off - 8) && ptr(off - 4)) || (ptr(off + 4) && ptr(off + 8));
                if (off % 4 || at < im.code_start || at + 4 > im.code_end) continue;
                if (!run3 && (interior[at - lo] || interior[at + 1 - lo] || interior[at + 2 - lo] || interior[at + 3 - lo])) continue;
                auto zeros = [&] {
                    if (off + 28 > n) return false;
                    for (int k = 4; k < 28; k++) if (p[off + k]) return false;
                    return true;
                };
                if (!(ptr(off - 4) || ptr(off + 4) || loads.count(at) || (msgmap(off) && (msgmap(off - 24) || msgmap(off + 24) || zeros())))) continue;
            }
            bool table = code && run3;
            if (f(queued, va) || found.count(va)) continue;
            bool cov = f(covered, va);
            if (table) set(table_target, va);
            if (table && cov) { found.insert(va); continue; }
            if (cov) {
                const u8 *b;
                if (va % 16 == 0 && im.read(va - 1, 1, &b) == 1 && (*b == 0x90 || *b == 0xCC)) found.insert(va);
                else for (int64_t o : {off - 4, off + 4}) {
                    if (!ptr(o)) continue;
                    u32 v = Image::get32(p + o);
                    if (f(covered, v) || f(queued, v) || found.count(v)) { found.insert(va); break; }
                }
                continue;
            }
            if (f(interior, va) && !table) continue;
            if (body_like(va, 0)) found.insert(va);
        }
    }
    std::vector<u32> out(found.begin(), found.end());
    std::sort(out.begin(), out.end());
    return out;
}

/* body_instructions of drop_mid_instruction_entries: the addresses a plain walk from a decodes */
void Finder::walk(u32 a, int t, std::vector<u32> &out) {
    std::vector<u32> pending{a};
    std::unordered_set<u32> seen;
    int n = 0;
    while (!pending.empty() && n < 8192) {
        u32 va = pending.back();
        pending.pop_back();
        bool on = true;
        while (on && n < 8192) {
            if (!seen.insert(va).second) break;
            const u8 *p;
            int64_t len = im.code_end > va ? im.read(va, std::min<int64_t>(0x2000, im.code_end - va), &p) : 0;
            if (len <= 0) break;
            uint64_t end = (uint64_t)va + len;
            bool advanced = false;
            while (const Insn *i = d.at(va, end, t)) {
                advanced = true;
                n++;
                va = i->next();
                out.push_back(i->addr);
                const char *m = i->last();
                if (!strcmp(m, "ret") || !strcmp(m, "retn") || !strcmp(m, "retf") || !strcmp(m, "iret") || !strcmp(m, "iretd")) { on = false; break; }
                if (*m == 'j') {
                    bool jmp = !strcmp(m, "jmp"), imm = !strncmp(i->ops_text, "0x", 2);
                    u32 tb;
                    auto add = [&](u32 g) { if (g >= a && g < im.code_end && g - a < 0x10000 && !seen.count(g)) pending.push_back(g); };
                    if (jmp && !imm && table_jump(i, tb)) for (u32 g : table_entries(tb, false)) add(g);
                    if (imm) add((u32)strtoull(i->ops_text, nullptr, 16));
                    if (jmp) { on = false; break; }
                }
                if (seen.count(va)) break;
            }
            if (!advanced) break;
        }
    }
}

void Finder::drop_torn(const std::vector<u32> &seeds, const std::vector<u8> &weak) {
    std::vector<u32> all;
    for (auto &x : fns) all.push_back(x.first);
    std::sort(all.begin(), all.end());
    std::vector<std::vector<u32>> body(all.size());
    parallel(jobs, all.size(), [&](size_t i, int t) { walk(all[i], t, body[i]); });
    std::vector<u8> alive(n), fixed(n), keep(n), evict(n), first(n);
    std::vector<std::pair<u32, u32>> calls;                  /* target, caller */
    for (u32 a : all) {
        set(alive, a);
        const u8 *p;
        if (a % 16 == 0 && im.code_start < a && a < im.code_end && im.read(a - 1, 1, &p) == 1 && *p == 0xCC) set(fixed, a);
        if (f(table_target, a)) set(fixed, a);
        for (u32 c : fns[a]->calls) calls.push_back({c, a});
    }
    for (u32 s : seeds) if (f(alive, s)) set(fixed, s);
    std::vector<u8> marks(n);
    for (int round = 0; round < 4; round++) {
        keep = fixed;
        for (auto &c : calls) if (f(alive, c.second)) set(keep, c.first);
        std::fill(evict.begin(), evict.end(), 0);
        for (size_t i = 0; i < all.size(); i++) {
            u32 a = all[i];
            if (!f(alive, a) || !f(weak, a) || f(keep, a) || !fns[a]->size) continue;
            for (u32 v : body[i]) {
                u32 e = d.get(v)->next();
                for (u32 k = v + 1; k < e; k++) if (f(keep, k) && f(alive, k)) { set(evict, a); goto next; }
            }
        next:;
        }
        auto inside = [&](bool too) {
            std::fill(marks.begin(), marks.end(), 0);
            for (size_t i = 0; i < all.size(); i++) {
                u32 a = all[i];
                if (!f(alive, a) || !fns[a]->size || f(evict, a) || (too && f(first, a))) continue;
                for (u32 v : body[i]) for (u32 k = v + 1, e = d.get(v)->next(); k < e; k++) if (im.in_text(k)) marks[k - lo] = 1;
            }
        };
        inside(false);
        std::fill(first.begin(), first.end(), 0);
        for (u32 a : all) if (f(alive, a) && im.in_text(a) && f(marks, a) && !f(keep, a)) set(first, a);
        inside(true);
        std::vector<u32> bogus;
        for (u32 a : all) if (f(alive, a) && (f(evict, a) || (f(first, a) && f(marks, a)))) bogus.push_back(a);
        if (bogus.empty()) break;
        for (u32 a : bogus) alive[a - lo] = 0;
    }
    for (u32 a : all) if (!f(alive, a)) fns.erase(a);
}

/* clamp_extents, close_dispatch_targets */
void Finder::close_targets() {
    std::vector<u32> starts;
    for (auto &x : fns) if (!x.second->alias) starts.push_back(x.first);
    std::sort(starts.begin(), starts.end());
    auto next_of = [&](const std::vector<u32> &v, u32 a) { auto i = std::upper_bound(v.begin(), v.end(), a); return i == v.end() ? im.code_end : *i; };
    for (auto &x : fns) {
        Function &fn = *x.second;
        u32 limit = next_of(starts, fn.addr);
        if (fn.size && (uint64_t)fn.addr + fn.size > limit) fn.size = limit > fn.addr ? limit - fn.addr : 0;
    }
    std::vector<std::pair<u32, u32>> all;                    /* address, size */
    std::vector<u8> known(n);
    for (auto &x : fns) all.push_back({x.first, x.second->size}), set(known, x.first);
    std::vector<std::pair<u32, u32>> added;
    for (int round = 0; round < 3; round++) {
        std::vector<std::vector<u32>> want(jobs);
        parallel(jobs, all.size(), [&](size_t k, int t) {
            u32 a = all[k].first;
            const u8 *p;
            int64_t len = all[k].second ? im.read(a, all[k].second, &p) : 0;
            if (len <= 0) return;
            uint64_t end = (uint64_t)a + len, fend = (uint64_t)a + all[k].second;
            auto add = [&](u32 g) { if (!(g >= a && g < fend) && !f(known, g) && im.in_text(g) && !f(interior, g)) want[t].push_back(g); };
            u32 tb;
            for (u32 v = a; const Insn *i = d.at(v, end, t); v = i->next()) {
                if (!(i->kind & (K_CALL | K_JMP | K_JCC))) {
                    const char *m = i->last();               /* `bnd jmp`, `repne call`: the kind is of the bare name */
                    if (m == i->mnem || (strcmp(m, "jmp") && strcmp(m, "call") && *m != 'j' && strncmp(m, "loop", 4))) continue;
                }
                if (i->kind & K_JMP && table_jump(i, tb)) for (u32 g : table_entries(tb, false)) add(g);
                for (int o = 0; o < i->nops; o++) if (i->op[o].imm()) add((u32)i->op[o].v);
            }
        });
        std::vector<u32> w;
        for (auto &x : want) w.insert(w.end(), x.begin(), x.end());
        uniq(w);
        if (w.empty()) break;
        std::vector<u32> at;
        for (auto &x : all) at.push_back(x.first);
        std::sort(at.begin(), at.end());
        for (u32 g : w) all.push_back({g, next_of(at, g) - g}), set(known, g), added.push_back({g, all.back().second});
    }
    std::sort(added.begin(), added.end());
    std::vector<u32> none;
    for (auto &x : added)
        if (admit(x.first, none))
            if (Function *fn = merge(x.first, trace(x.first, 0), true)) fn->size = x.second;
}

void Finder::run(const std::vector<u32> &extra) {
    lo = d.lo, n = d.hi - d.lo;
    covered.assign(n, 0), interior.assign(n, 0), queued.assign(n, 0), table_target.assign(n, 0), owner.assign(n, 0);
    std::vector<u8> alias(n), weak(n), isseed(n);
    const u8 *p;
    int64_t len = im.read(im.code_start, im.code_end - im.code_start, &p);
    std::vector<u32> cand, seeds{im.base + im.entry};
    for (u32 e : im.exports) if (e) seeds.push_back(im.base + e);
    seeds.insert(seeds.end(), extra.begin(), extra.end());
    std::vector<std::pair<u32, u32>> tables;
    for (int64_t o = 0; o < len - 5;) {                      /* find_branch_targets */
        if (p[o] != 0xE8 && p[o] != 0xE9) { o++; continue; }
        u32 g = im.code_start + (u32)o + 5 + Image::get32(p + o + 1);
        if (im.is_code(g)) cand.push_back(g);
        o += 5;
    }
    for (int64_t o = 0; o + 3 <= len; o++)                   /* prologue_starts */
        if (p[o] == 0x55 && p[o + 1] == 0x8B && p[o + 2] == 0xEC)
            cand.push_back(im.code_start + (u32)o - (o >= 2 && p[o - 2] == 0x8B && p[o - 1] == 0xFF ? 2 : 0));
    for (int64_t o = 0; o < len;) {                          /* thunk_tables */
        if (p[o] != 0xE9) { o++; continue; }
        int64_t j = o;
        while (j + 5 <= len && p[j] == 0xE9) {
            int64_t g = (int64_t)im.code_start + j + 5 + (int32_t)Image::get32(p + j + 1);
            if (g < im.code_start || g >= (int64_t)im.code_start + len) break;
            j += 5;
        }
        if ((j - o) / 5 < 16) { o++; continue; }
        tables.push_back({im.code_start + (u32)o, im.code_start + (u32)j});
        for (int64_t k = o; k < j; k += 5) seeds.push_back(im.code_start + (u32)k);
        o = j;
    }
    uniq(seeds);
    for (u32 s : seeds) set(isseed, s);
    cand.insert(cand.end(), seeds.begin(), seeds.end());
    uniq(cand);
    std::vector<u32> queue;
    for (u32 c : cand) if (im.in_text(c)) queue.push_back(c), set(queued, c);

    std::vector<u32> own(n, 0);                              /* which function's harvest last owned the address */
    u32 stamp = 0;
    for (bool scanned = false;; scanned = true) {
        while (!queue.empty()) {
            std::vector<u32> now;
            now.swap(queue);
            std::sort(now.begin(), now.end());
            std::vector<std::unique_ptr<Function>> got(now.size());
            std::vector<u8> ok(now.size());
            for (size_t i = 0; i < now.size(); i++) ok[i] = !fns.count(now[i]) && (!i || now[i] != now[i - 1]) && admit(now[i], queue);
            parallel(jobs, now.size(), [&](size_t i, int t) { if (ok[i]) got[i] = trace(now[i], t); });
            std::vector<Function *> fresh;
            for (size_t i = 0; i < now.size(); i++)
                if (Function *fn = merge(now[i], std::move(got[i]), f(alias, now[i]))) fresh.push_back(fn);
            for (Function *fn : fresh)
                for (auto &b : fn->blocks)
                    for (const Insn *i = d.get(b.start);; i = d.get(i->next())) {
                        u32 g;
                        if (i->kind & (K_JMP | K_CALL) && i->target(g) && !f(queued, g) && im.is_code(g)) {
                            bool skip = false;
                            if (f(covered, g)) {
                                skip = fns.count(g) || owner[g - lo] == fn->addr;
                                if (!skip) set(alias, g);
                            }
                            if (!skip) set(queued, g), queue.push_back(g);
                        }
                        if (i == b.last) break;
                    }
            for (Function *fn : fresh) {                     /* addresses in immediates */
                stamp++;
                u32 olo = ~0u, ohi = 0;
                for (auto &b : fn->blocks)
                    for (const Insn *i = d.get(b.start);; i = d.get(i->next())) {
                        own[i->addr - lo] = stamp, olo = std::min(olo, i->addr), ohi = std::max(ohi, i->addr);
                        if (i == b.last) break;
                    }
                for (auto &b : fn->blocks)
                    for (const Insn *i = d.get(b.start);; i = d.get(i->next())) {
                        if (!(i->kind & (K_CALL | K_JCC | K_JMP)))
                            for (int o = 0; o < i->nops; o++) {
                                if (!i->op[o].imm()) continue;
                                u32 g = (u32)i->op[o].v;
                                if (f(queued, g) || !im.is_code(g) || fns.count(g)) continue;
                                if (olo < g && g < ohi && own[g - lo] != stamp && !strcmp(i->mnem, "mov") && i->op[0].isreg()) {
                                    bool after = false, in = true;
                                    for (u32 k = 1; k < 16 && !after && im.code_start <= g - k; k++) {
                                        if (k > 1) in = in && f(interior, g - k + 1);
                                        after = in && f(covered, g - k) && own[g - k - lo] != stamp;
                                    }
                                    if (!after) continue;
                                }
                                if (!body_like(g, 0)) continue;
                                if (f(covered, g)) set(alias, g);
                                set(queued, g), set(weak, g), queue.push_back(g);
                            }
                        if (i == b.last) break;
                    }
            }
        }
        if (scanned) break;
        queue = data_pointers();
        if (queue.empty()) break;
        for (u32 g : queue) set(queued, g), set(weak, g);
    }
    for (auto &t : tables) for (u32 a = t.first; a < t.second; a++) if ((a - t.first) % 5) fns.erase(a);

    std::vector<u8> called(n);
    for (auto &x : fns) for (u32 c : x.second->calls) set(called, c);
    drop_torn(seeds, weak);
    for (auto i = fns.begin(); i != fns.end();) {
        const u8 *b;
        bool pad = !f(called, i->first) && !f(isseed, i->first) && im.read(i->first, 1, &b) == 1 && *b == 0xCC;
        i = pad ? fns.erase(i) : std::next(i);
    }

    /* interior_starts */
    std::vector<u8> arm(n), inner(n);
    std::vector<Function *> all;
    for (auto &x : fns) {
        all.push_back(x.second.get());
        if (!x.second->alias && !f(called, x.first) && !f(isseed, x.first)) set(arm, x.first);
    }
    std::vector<std::vector<u32>> hit(jobs);
    parallel(jobs, all.size(), [&](size_t k, int t) {
        Function &fn = *all[k];
        std::vector<const Insn *> ins;
        for (auto &b : fn.blocks)
            for (const Insn *i = d.get(b.start);; i = d.get(i->next())) { ins.push_back(i); if (i == b.last) break; }
        std::sort(ins.begin(), ins.end(), [](const Insn *a, const Insn *b) { return a->addr < b->addr; });
        for (u32 a : fn.arms) if (a != fn.addr && f(arm, a)) hit[t].push_back(a);
        for (size_t i = 0; i < ins.size(); i++) {
            u32 a = ins[i]->addr;
            if (i && a != fn.addr && f(arm, a) && !f(weak, a) && ins[i - 1]->next() == a &&
                !(ins[i - 1]->kind & (K_RET | K_JCC | K_JMP | K_CALL | K_INT3))) hit[t].push_back(a);
            if (ins[i]->kind & K_JCC && !strncmp(ins[i]->ops_text, "0x", 2)) {
                u32 g = (u32)strtoull(ins[i]->ops_text, nullptr, 16);
                if (g != fn.addr && f(arm, g) && !f(weak, g)) hit[t].push_back(g);
            }
        }
    });
    for (auto &h : hit) for (u32 a : h) set(inner, a);
    for (int64_t o = 0; o + 6 <= len;) {                     /* eh_entries */
        if (p[o] != 0xB8 || p[o + 5] != 0xE9) { o++; continue; }
        u32 fi = Image::get32(p + o + 1), at = im.code_start + (u32)o, magic = im.dword(fi);
        o += 6;
        if (magic < 0x19930520 || magic > 0x19930522) continue;
        std::vector<u32> acts{at};
        u32 states = im.dword(fi + 4), unwind = im.dword(fi + 8), tries = im.dword(fi + 12), tr = im.dword(fi + 16);
        for (u32 k = 0; k < std::min(states, 4096u); k++) acts.push_back(im.dword(unwind + 8 * k + 4));
        for (u32 k = 0; k < std::min(tries, 256u); k++) {
            u32 nc = im.dword(tr + 20 * k + 12), c = im.dword(tr + 20 * k + 16);
            for (u32 j = 0; j < std::min(nc, 64u); j++) acts.push_back(im.dword(c + 16 * j + 12));
        }
        for (u32 a : acts) if (im.in_text(a) && !f(isseed, a) && fns.count(a)) set(inner, a);
    }
    for (Function *fn : all) if (f(inner, fn->addr)) fn->alias = true;
    close_targets();
    for (auto &x : fns) order.push_back(x.first);
    std::sort(order.begin(), order.end());
}
