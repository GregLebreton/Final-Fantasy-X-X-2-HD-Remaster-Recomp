/* One function's instructions as C: lift32.py's and lift32_sse.py's text, word for word. */
#pragma once
#include "find.h"

struct Lifter {
    const Finder &f;
    Decoder &d;
    explicit Lifter(Finder &f) : f(f), d(f.d) {}
    void function(const Function &fn, std::string &out);     /* appends `void sub_X(void) {...}\n` */
    std::vector<size_t> labels;                              /* where the last function's blocks begin in out */

private:
    typedef std::initializer_list<std::string_view> Parts;
    std::string *out;
    const Function *fn;
    int emitted, width, insn_width;
    bool captured, push_jmp;
    int64_t push_imm;                                        /* the immediate just pushed, -1: none */
    const char *flags;                                       /* which operation set them, null: not known */
    const Insn *prev;
    std::string comment;

    bool label(int64_t a) const;
    bool lifted(int64_t a) const { return a >= 0 && a <= 0xFFFFFFFFll && f.fns.count((u32)a); }
    void line(Parts p);
    void add(Parts p) { for (auto x : p) out->append(x); }
    void instruction(const Insn &i, bool first);
    void body(const Insn &i, int64_t push_prev);
    bool sse(const Insn &i, std::string_view m);
    void jump(const std::string &to);
    std::string branch_to(int64_t t) const;
    std::string address(const Op &o) const;
    std::string read(const Op &o) const;
    std::string write(const Op &o, std::string_view v) const;
    std::string mm_read(const Op &o) const;
    std::string mm_write(const Op &o, std::string_view v) const;
    std::string xmm(const Op &o) const;
    std::string lane(const Op &o, int k, const char *kind) const;
    std::string fpu_src(const Insn &i) const;
    std::string condition(std::string_view jcc) const;
    std::string count(const Op &o, int &n) const;
    void capture(std::string_view a, std::string_view b, int w);
    void shift_flags(const std::string &res, const std::string &c, int w);
};
