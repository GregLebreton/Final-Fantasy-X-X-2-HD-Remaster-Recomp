/* regcheck <dump>...: checks what regs.cpp left out, without its code. Reads the functions `convert share -d` wrote and
 * goes forwards where regs.cpp went backwards: which registers may hold a value that was not handed over. It must never be read.
 *   enter: the registers a caller does not hand over are stale; stale spreads until a full write; a read of a stale one is an error
 *   call:  what it hands over must not be stale; after it, a register the callee may change and the caller does not take back is stale
 *   return: what it hands back must not be stale; every caller may take back only what every return of the callee hands back,
 *           or what the callee can not change; functions entered by address or hooked take and give all seven */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
typedef unsigned u32;
static const char *R[7] = {"eax", "ecx", "edx", "ebx", "esi", "edi", "ebp"};
struct Op { int kind; u32 a, m1, m2; };                      /* 0 read m1, 1 write m1, 2 call a (out m1, back m2), 3 jump a (out), 4 return m1, 5 goto a, 6 stop, 7 indirect call, 8 unknown */
struct Fn { char how; std::string name; std::vector<Op> ops; std::unordered_map<u32, int> label; u32 in = 127, touch = 0, give = 127; bool rets = false; u32 start; std::vector<u32> to; };
static std::map<std::string, Fn> all;
static bool word(char c) { return isalnum((unsigned char)c) || c == '_'; }
static u32 used(const std::string &s, size_t from = 0) {
    u32 m = 0;
    for (int r = 0; r < 7; r++) for (size_t k = from; (k = s.find(R[r], k)) != std::string::npos; k += 3) if ((!k || !word(s[k - 1])) && !word(s[k + 3])) m |= 1u << r;
    return m;
}
static long bad;
static void fail(const Fn &f, const char *what, u32 m, u32 to = 0) { if (bad++ < 12) printf("%s: %s, registers %02X, %08X\n", f.name.c_str(), what, m, to); }
int main(int c, char **v) {
    long calls = 0, jumps = 0, rets = 0, reads = 0, fns = 0, open = 0;
    for (int i = 1; i < c; i++) {
        all.clear();
        FILE *h = fopen(v[i], "rb"); std::string l; Fn *f = 0; int deep = 0; bool body = false;
        if (!h) { printf("cannot read %s\n", v[i]); return 1; }
        auto line = [&] {
            size_t b = l.find_first_not_of(" \t"); if (b == std::string::npos) return; std::string s = l.substr(b);
            if (s[0] == '@') { f = &all[s.substr(3, 8)]; f->how = s[1]; f->name = s.substr(3, 8); f->start = strtoul(s.c_str() + 3, 0, 16); body = false, deep = 0; return; }
            if (!f) return;
            if (!s.compare(0, 2, "L_") && s.back() == ':') { f->label[strtoul(s.c_str() + 2, 0, 16)] = (int)f->ops.size(); body = true, deep = 0; return; }
            if (!body) { if (!s.compare(0, 7, "goto L_")) f->start = strtoul(s.c_str() + 7, 0, 16); return; }
            int was = deep; for (char q : s) deep += q == '{' ? 1 : q == '}' ? -1 : 0;
            if (deep < 0) { f->ops.push_back({6, 0, 0, 0}); f = 0; return; }            /* the function's own brace */
            int r0 = -1; for (int r = 0; r < 7; r++) if (!s.compare(0, 3, R[r]) && !s.compare(3, 3, " = ")) r0 = r;
            if (was || deep) r0 = -1;
            u32 u = used(s, r0 < 0 ? 0 : 6); f->touch |= u | (r0 < 0 ? 0 : 1u << r0);
            if (u) f->ops.push_back({0, 0, u, 0});
            if (s.find("PUSHAD") != std::string::npos || s.find("POPAD") != std::string::npos || s.find("recomp_syscall") != std::string::npos || s.find("RECOMP_TRAP") != std::string::npos || s.find("RET_JUMP") != std::string::npos) f->ops.push_back({8, 0, 0, 0});
            bool cond = !s.compare(0, 4, "if (") || !s.compare(0, 5, "case ") || !s.compare(0, 8, "default:") || s.find("switch") != std::string::npos || was || deep, end = false;
            for (size_t k = 0; k < s.size(); k++) {
                if ((s[k] != 'R' && s[k] != 'g') || (k && word(s[k - 1]))) continue;
                const char *p = s.c_str() + k; char w[24]; u32 a, m1 = 0, m2 = 0; int n = 0;
                if (sscanf(p, "RECOMP_CALL_%23[MF](sub_%8X, %u, %u)%n", w, &a, &m1, &m2, &n) == 4 && n) f->ops.push_back({2, a, m1, m2}), f->to.push_back(a);
                else if (sscanf(p, "RECOMP_JUMP_%23[MF](sub_%8X, %u)%n", w, &a, &m1, &n) == 3 && n) f->ops.push_back({3, a, m1, 0}), f->to.push_back(a), end = true;
                else if (sscanf(p, "RECOMP_REGS_RET(%u)%n", &m1, &n) == 1 && n) { if (!end) f->ops.push_back({4, 0, m1, 0}), f->give &= m1, f->rets = true; end = true; }
                else if (!strncmp(p, "RECOMP_CALL", 11) || !strncmp(p, "RECOMP_ICALL", 12)) f->ops.push_back({7, 0, 0, 0});
                else if (!strncmp(p, "RECOMP_ITAIL", 12)) f->ops.push_back({8, 0, 0, 0}), end = true;
                else if (!strncmp(p, "RECOMP_REGS_OUT", 15)) { if (!end) f->ops.push_back({0, 0, 127, 0}); }
                else if (!strncmp(p, "goto L_", 7)) f->ops.push_back({5, (u32)strtoul(p + 7, 0, 16), 0, 0}), end = true;
            }
            if (r0 >= 0) f->ops.push_back({1, 0, 1u << r0, 0});
            if (end && !cond) f->ops.push_back({6, 0, 0, 0});
        };
        { std::string t; char b[1 << 16]; for (size_t n; (n = fread(b, 1, sizeof b, h)) > 0;) t.append(b, n); for (size_t p = 0, e; p < t.size(); p = e + 1) { e = t.find(10, p); if (e == std::string::npos) e = t.size(); l.assign(t, p, e - p); line(); } }
        fclose(h);
        std::unordered_map<u32, Fn *> at; for (auto &x : all) at[strtoul(x.first.c_str(), 0, 16)] = &x.second;
        for (auto &x : all) { Fn &g = x.second; fns++; open += g.how != 'c'; if (g.how == 'h') g.touch = 127; for (auto &o : g.ops) { if (o.kind >= 7) g.touch = 127; if ((o.kind == 2 || o.kind == 3) && !at.count(o.a)) fail(g, "calls a function that is not there", 0, o.a), g.touch = 127; } }
        for (bool more = true; more;) { more = false; for (auto &x : all) for (u32 t : x.second.to) if (at.count(t) && at[t]->touch & ~x.second.touch) x.second.touch |= at[t]->touch, more = true; }
        /* a jump hands back what its target does */
        for (bool more = true; more;) { more = false; for (auto &x : all) for (auto &o : x.second.ops) if (o.kind == 3 && at.count(o.a)) { u32 g = at[o.a]->give | (127 & ~at[o.a]->touch & o.m1); if (x.second.give & ~g) x.second.give &= g, more = true; } }
        for (auto &x : all) { if (x.second.how == 'h') x.second.in = 127; for (auto &o : x.second.ops) if ((o.kind == 2 || o.kind == 3) && at.count(o.a)) { Fn &g = *at[o.a]; if (g.how == 'h' && o.m1 != 127) fail(x.second, "does not hand a hooked function everything", o.m1, o.a); g.in &= o.m1; } }
        for (auto &x : all) {
            Fn &g = x.second;
            if (g.how != 'c' && g.give != 127) fail(g, "entered by address, but does not hand back everything", g.give);
            std::vector<int> seen(g.ops.size() + 1, -1); std::vector<std::pair<int, u32>> todo;
            if (g.label.empty()) continue;
            auto go = [&](int k, u32 s) { if (k < (int)seen.size() && (seen[k] < 0 || s & ~(u32)seen[k])) { seen[k] = (seen[k] < 0 ? 0 : seen[k]) | s; todo.push_back({k, (u32)seen[k]}); } };
            if (!g.label.count(g.start)) { fail(g, "no block at its start", 0, g.start); continue; }
            go(g.label[g.start], 127 & ~g.in);
            while (!todo.empty()) {
                int k = todo.back().first; u32 s = (u32)seen[k]; todo.pop_back(); if (k >= (int)g.ops.size()) continue;
                const Op &o = g.ops[k]; Fn *t = (o.kind == 2 || o.kind == 3) && at.count(o.a) ? at[o.a] : 0;
                switch (o.kind) {
                case 0: if (s & o.m1) fail(g, "reads what it was not handed", s & o.m1); go(k + 1, s); break;
                case 1: go(k + 1, s & ~o.m1); break;
                case 2: if (s & o.m1) fail(g, "hands over a stale value", s & o.m1, o.a);
                        if (t && o.m2 & ~t->give) fail(g, "takes back what is not handed back", o.m2 & ~t->give, o.a);
                        go(k + 1, t ? (s & ~o.m2) | (t->touch & ~o.m2) : 127); break;
                case 3: if (s & o.m1) fail(g, "jumps on with a stale value", s & o.m1, o.a); break;
                case 4: if (s & o.m1) fail(g, "hands back a stale value", s & o.m1); break;
                case 5: if (g.label.count(o.a)) go(g.label[o.a], s); else fail(g, "goes to a block that is not there", 0, o.a); go(k + 1, s); break;
                case 6: break;
                case 7: if (s) fail(g, "calls by address with a stale value", s); go(k + 1, 0); break;
                case 8: if (s) fail(g, "unknown control flow with a stale value", s); go(k + 1, 0); break;
                }
            }
            for (auto &o : g.ops) calls += o.kind == 2, jumps += o.kind == 3, rets += o.kind == 4, reads += o.kind == 0;
        }
    }
    printf("%ld functions (%ld entered by address or hooked), %ld calls, %ld jumps, %ld returns, %ld reading lines: %ld errors\n", fns, open, calls, jumps, rets, reads, bad);
    return bad != 0;
}
