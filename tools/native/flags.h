/* Which x86 flags are ever read: across all functions of a module, both ways (into calls and back out of returns).
 * What nothing can read is taken out of the text: flag results, saves before calls and returns, reloads after calls. */
#pragma once
#include "find.h"

struct FlagFn {                            /* one lifted function's text; labels[i] is where the block at starts[i] begins */
    u32 va;
    bool hooked;
    std::string text;
    std::vector<size_t> labels;
    std::vector<u32> starts;
    bool open = false;                     /* regs.cpp: may be entered by address, so it hands everything back */
};
struct FlagStats { size_t lines = 0, dropped = 0, calls = 0, calls_n = 0, rets = 0, rets_n = 0, tails = 0, tails_n = 0; };

/* Rewrites every text (comments go too) and its labels. poison: a test build, RECOMP_BAD(mask) and RECOMP_RET_N() where something was left out. `extra`: functions that may be entered from outside or by address. */
FlagStats drop_dead_flags(const Image &im, std::vector<std::vector<FlagFn>> &files, const std::vector<u32> &extra, int threads, bool poison);

/* regs.cpp, after it: calls, tail calls and returns hand over only the registers the other side can need (esp always).
 * RECOMP_CALL_M/_MF(function, out, back), RECOMP_JUMP_M/_MF(function, out), RECOMP_REGS_RET(out); F: the flags too. */
struct RegStats { size_t calls = 0, tails = 0, rets = 0, out = 0, in = 0, back = 0; };
RegStats hand_over_less(const Image &im, std::vector<std::vector<FlagFn>> &files, const std::vector<u32> &extra, int threads, bool poison);
