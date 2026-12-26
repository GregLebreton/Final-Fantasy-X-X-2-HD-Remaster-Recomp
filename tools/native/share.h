/* The same code compiled once: tools/share_fast.py (functions that overlap) and tools/share_across.py
 * (functions that differ only in addresses, also between modules), in memory and with the same output. */
#pragma once
#include "lift.h"
#include "flags.h"
#include <condition_variable>
#include <unordered_set>

struct Piece {                             /* what share_across.py's functions() yields */
    std::string name, text;
    std::vector<u32> entries;              /* the functions that enter a merged body */
};

struct Param {
    char kind;                             /* f: a function, u / i: an address, unsigned / int */
    bool lifted;
    u32 v;
    bool operator==(const Param &o) const { return kind == o.kind && lifted == o.lifted && v == o.v; }
};

struct ModuleSpec {
    std::string prefix, path;              /* the dispatch table's name: "" (the exe), dll_x_, magic_x_ */
    u32 base = 0;
    std::vector<u32> seeds, hooks;
};

struct Sharer {
    std::string group;                     /* the output folder's name: part of the bodies' names */
    const std::unordered_set<u32> &hot;
    int jobs;
    bool tag;                              /* mark rarely run code minsize */
    bool x87 = false;                      /* hot functions that call nothing keep their x87 values in registers */
    size_t leaves = 0;
    bool lean = false;                     /* leave out what flags.h proves unread; the output is no longer the Python tools' */
    bool poison = false;
    bool regs = false;                     /* and hand over fewer registers (regs.cpp) */
    std::vector<u32> known;                /* addresses the runtime names: anyone may call them */
    RegStats rs;
    std::string dump;
    size_t lines = 0, dropped = 0, calls = 0, calls_n = 0, rets = 0, rets_n = 0;
    Sharer(const std::string &g, const std::unordered_set<u32> &hot, int jobs, bool tag) : group(g), hot(hot), jobs(jobs), tag(tag) {}

    void module(const ModuleSpec &m, size_t turn, int threads);   /* any order; they are joined by turn */
    void write(const std::string &dir);

private:
    struct Inst { std::string name; u32 base; std::vector<Param> pars; std::vector<u32> entries; };
    struct Shape { std::string text; std::vector<Inst> all; };
    struct Item { std::string name, text; std::vector<u32> entries; Shape *shape; };
    std::unordered_map<std::string_view, std::unique_ptr<Shape>> shapes;
    std::vector<Shape *> order;
    std::vector<Item> items;
    std::vector<std::string> dispatch;
    std::mutex lock;
    std::condition_variable moved;
    size_t next = 0;
};
