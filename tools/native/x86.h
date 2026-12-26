/* The instructions of one 32-bit PE, each decoded once (capstone), and the PE itself.
 * Follows build/pcrecomp/tools: pe/pe_analyze.py and disasm/disasm32.py. */
#pragma once
#include <capstone/capstone.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

typedef uint32_t u32;
typedef uint8_t u8;

[[noreturn]] inline void die(const std::string &s) { fprintf(stderr, "%s\n", s.c_str()); exit(1); }

/* Runs f(i, thread) for 0..n-1 on `jobs` threads, in small steps. */
template <class F> void parallel(int jobs, size_t n, F f, size_t step = 16) {
    std::atomic<size_t> at{0};
    auto work = [&](int t) {
        for (;;) {
            size_t a = at.fetch_add(step);
            if (a >= n) return;
            for (size_t i = a; i < n && i < a + step; i++) f(i, t);
        }
    };
    std::vector<std::thread> ts;
    for (int t = 1; t < jobs; t++) ts.emplace_back(work, t);
    work(0);
    for (auto &t : ts) t.join();
}

struct Section {
    std::string name;
    u32 rva, vsize, raw, rsize, flags;
    bool code() const;
    u32 end() const;          /* pe_analyze.py's va_end, as an RVA */
};

struct Op {
    u8 type, size, scale;     /* type: x86_op_type */
    uint16_t reg, seg, base, index;
    int64_t v;                /* immediate, or displacement */
    bool imm() const { return type == X86_OP_IMM; }
    bool mem() const { return type == X86_OP_MEM; }
    bool isreg() const { return type == X86_OP_REG; }
};

enum : u8 { K_CALL = 1, K_RET = 2, K_JCC = 4, K_JMP = 8, K_INT3 = 16, K_NOTCODE = 32 };

struct Insn {
    u32 addr;
    u8 size, nops, kind;
    u8 bytes[15];
    char mnem[24];
    const char *ops_text;
    Op op[4];
    u32 next() const { return addr + size; }
    bool jump() const { return kind & (K_JCC | K_JMP); }
    /* the immediate a branch names; false for an indirect one */
    bool target(u32 &t) const {
        if (!nops || op[0].type != X86_OP_IMM) return false;
        t = (u32)op[0].v;
        return true;
    }
    const char *last() const { const char *p = strrchr(mnem, ' '); return p ? p + 1 : mnem; }
};

struct Arena {
    std::vector<std::unique_ptr<char[]>> all;
    size_t left = 0;
    char *at = nullptr;
    void *take(size_t n) {
        n = (n + 7) & ~(size_t)7;
        if (n > left) {
            left = n > (1 << 20) ? n : 1 << 20;
            all.emplace_back(at = new char[left]);
        }
        char *p = at;
        at += n, left -= n;
        return p;
    }
};

struct Image {
    std::vector<u8> data;
    u32 base = 0, entry = 0, code_start = 0, code_end = 0;
    std::vector<Section> secs;
    std::vector<u32> exports;
    std::vector<u32> iat;                 /* slots, sorted */

    void load(const std::string &path, u32 at = 0);       /* at: moved to there by its relocations (pcrecomp's rebase.py) */
    /* file bytes at va (disasm32.py read_bytes): how many of `n` there are, -1 if va is nowhere */
    int64_t read(u32 va, int64_t n, const u8 **p) const;
    u32 dword(u32 va) const { const u8 *p; return read(va, 4, &p) == 4 ? get32(p) : 0; }
    static u32 get32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
    bool is_code(u32 va) const { return sec_of(va) >= 0; }
    int sec_of(u32 va) const {
        for (size_t i = 0; i < codes.size(); i++) if (va >= codes[i].lo && va < codes[i].hi) return (int)i;
        return -1;
    }
    struct Code { u32 lo, hi; int64_t adj; };
    std::vector<Code> codes;
    bool in_text(u32 va) const { return va >= code_start && va < code_end; }
};

/* One decoder a thread; the instructions are shared. */
struct Decoder {
    const Image &im;
    u32 lo, hi;                           /* addresses the table holds */
    std::vector<std::atomic<Insn *>> table;
    std::vector<csh> cs;
    std::vector<cs_insn *> tmp;
    std::vector<Arena> mem;
    Insn bad;

    Decoder(const Image &im, int jobs);
    ~Decoder();
    /* The instruction at va that ends by `end`, or null: what capstone finds in the bytes [va, end). */
    const Insn *at(u32 va, uint64_t end, int t) {
        if (va < lo || va >= hi) return nullptr;
        Insn *i = table[va - lo].load(std::memory_order_acquire);
        if (!i) i = decode(va, t);
        return i == &bad || (uint64_t)va + i->size > end ? nullptr : i;
    }
    const Insn *get(u32 va) const { return table[va - lo].load(std::memory_order_acquire); }
    Insn *decode(u32 va, int t);
};
