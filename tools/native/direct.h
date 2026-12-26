/* The C the converter writes, straight to LLVM IR: only the statements it uses, through LLVM's C API. A function with
 * anything else in it is left to clang (Direct::rest). Helpers come from prelude.c, compiled once by clang. */
#pragma once
#include <string>
extern "C" { typedef struct X *P; }
struct DirectStats { int done = 0, left = 0; size_t bytes = 0, left_bytes = 0; };
/* `module`: the prelude, parsed into `cx`; the functions of `text` go into it. Returns what clang still has to compile, or "". */
std::string direct(P cx, P module, const std::string &text, DirectStats &st, std::string *why, bool lean = false);
