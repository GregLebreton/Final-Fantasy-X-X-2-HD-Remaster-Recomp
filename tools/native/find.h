/* The functions of an image: disasm32.py's find_functions, with the same result. */
#pragma once
#include "x86.h"
#include <string_view>
#include <unordered_map>

struct Block { u32 start, end; const Insn *last; };          /* instructions follow each other from start to end */

struct Function {
    u32 addr = 0, size = 0;
    bool alias = false;
    std::vector<Block> blocks;                               /* by address */
    std::vector<u32> calls, arms;                            /* call targets; jump table targets. Sorted */
};

struct Finder {
    const Image &im;
    Decoder &d;
    int jobs;
    std::unordered_map<u32, std::unique_ptr<Function>> fns;  /* the result */
    std::vector<u32> order;                                  /* its addresses, sorted */

    Finder(const Image &im, Decoder &d, int jobs) : im(im), d(d), jobs(jobs) {}
    void run(const std::vector<u32> &extra_seeds);

private:
    u32 lo = 0, n = 0;                                       /* the flags below: one byte an address from lo */
    std::vector<u8> covered, interior, queued, table_target;
    std::vector<u32> owner;
    bool f(const std::vector<u8> &v, u32 va) const { return va - lo < n && v[va - lo]; }
    void set(std::vector<u8> &v, u32 va) { if (va - lo < n) v[va - lo] = 1; }

    u32 past_padding(u32 va) const;
    bool body_like(u32 va, int t);
    std::unique_ptr<Function> trace(u32 va, int t);
    std::vector<u32> table_entries(u32 table, bool sections, int limit = 256) const;
    bool table_jump(const Insn *i, u32 &table) const;
    bool admit(u32 a, std::vector<u32> &queue) ;
    Function *merge(u32 a, std::unique_ptr<Function> f, bool alias);
    std::vector<u32> data_pointers();
    void drop_torn(const std::vector<u32> &seeds, const std::vector<u8> &weak);
    void close_targets();
    void walk(u32 a, int t, std::vector<u32> &out);
};
