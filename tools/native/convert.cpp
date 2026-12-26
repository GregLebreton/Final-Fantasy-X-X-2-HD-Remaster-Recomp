/* The converter: a 32-bit PE to C, as `python -m tools <pe> --all` of pcrecomp writes it, on many threads.
 *
 *   convert <pe> <output folder> [-j threads] [-s seeds.txt] [-h hooked address]...
 *
 *   convert share <output folder> [-j threads] [-H hot.txt] [-t] -m <prefix> <base> <pe> [-s seeds] [-h address]... [-m ...]...
 *
 * converts modules together and compiles the same code once (share.h); -t marks rarely run code minsize; base 0: as linked.
 *
 * Writes recomp_NNNN.c, recomp_funcs.h and recomp_dispatch.c; the hooked functions get tools/lift.py's wrapper. */
#include "share.h"
#include <algorithm>
#include <chrono>

static void save(const std::string &path, const std::string &text) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f || fwrite(text.data(), 1, text.size(), f) != text.size() || fclose(f)) die("cannot write " + path);
}

static std::vector<u32> addresses(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) die(std::string("cannot read ") + path);
    std::vector<u32> v;
    char l[256], *e;
    while (fgets(l, sizeof l, f)) { u32 a = (u32)strtoul(l, &e, 16); if (e != l) v.push_back(a); }
    fclose(f);
    return v;
}

static int share(int argc, char **argv) {
    auto t0 = std::chrono::steady_clock::now();
    auto since = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    std::string dir = argv[2];
    int jobs = std::max(1u, std::thread::hardware_concurrency());
    bool tag = false, lean = false, poison = false, regs = false, x87 = false;
    std::vector<u32> known;
    std::string dump;
    std::unordered_set<u32> hot;
    std::vector<ModuleSpec> mods;
    for (int i = 3; i < argc; i++) {
        std::string a = argv[i];
        int left = argc - i - 1;
        if (a == "-t") tag = true;
        else if (a == "-f") lean = true;
        else if (a == "-x") x87 = true;
        else if (a == "-p") lean = poison = true;
        else if (a == "-d" && left) dump = argv[++i];
        else if (a == "-r") lean = regs = true;
        else if (a == "-k" && left) known = addresses(argv[++i]);   /* what the runtime calls: tools/native/known.py */
        else if (a == "-j" && left) jobs = std::max(1, atoi(argv[++i]));
        else if (a == "-H" && left) for (u32 v : addresses(argv[++i])) hot.insert(v);
        else if (a == "-m" && left >= 3) {
            ModuleSpec m;
            m.prefix = argv[++i], m.base = (u32)strtoul(argv[++i], nullptr, 16), m.path = argv[++i];
            mods.push_back(m);
        } else if (a == "-s" && left && !mods.empty()) mods.back().seeds = addresses(argv[++i]);
        else if (a == "-h" && left && !mods.empty()) mods.back().hooks.push_back((u32)strtoul(argv[++i], nullptr, 16));
        else die("unknown option " + a);
    }
    if (mods.empty()) die("no modules");
    if (lean && known.empty()) die("-f, -p and -r need -k <the functions the runtime calls>");
    while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
    Sharer s(dir.substr(dir.rfind('/') + 1), hot, jobs, tag);
    s.x87 = x87, s.lean = lean, s.poison = poison, s.regs = regs, s.known = known, s.dump = dump;
    if (mods.size() > 32) parallel(jobs, mods.size(), [&](size_t i, int) { s.module(mods[i], i, 1); }, 1);
    else for (size_t i = 0; i < mods.size(); i++) s.module(mods[i], i, jobs);
    double done = since();
    s.write(dir);
    if (x87) printf("x87: %zu hot functions keep their values in registers\n", s.leaves);
    if (lean) printf("flags: %zu of %zu lines left out, %zu of %zu calls and %zu of %zu returns save none\n", s.dropped, s.lines, s.calls_n, s.calls, s.rets_n, s.rets);
    if (regs) printf("registers: handed over of 7: calls %.2f out, %.2f back (%zu); returns %.2f (%zu)\n", double(s.rs.out) / (s.rs.calls + s.rs.tails), double(s.rs.in) / s.rs.calls, s.rs.calls, double(s.rs.back) / s.rs.rets, s.rs.rets);
    printf("converted in %.2f s, all in %.2f s\n", done, since());
    fflush(stdout);
    _Exit(0);                                                /* no need to give the memory back piece by piece */
}

/* `@file` stands for the options in it, one a line: 844 spells do not fit a command line */
static void expand(int &argc, char **&argv) {
    static std::vector<std::string> text;
    static std::vector<char *> ptr;
    for (int i = 0; i < argc; i++) {
        if (argv[i][0] != '@') { text.push_back(argv[i]); continue; }
        FILE *f = fopen(argv[i] + 1, "rb");
        if (!f) die(std::string("cannot read ") + (argv[i] + 1));
        std::string l;
        for (int c; (c = fgetc(f)) != EOF;) if (c == '\n') text.push_back(l), l.clear(); else l += (char)c;
        if (!l.empty()) text.push_back(l);
        fclose(f);
    }
    for (auto &t : text) ptr.push_back(&t[0]);
    argc = (int)ptr.size(), argv = ptr.data();
}

int main(int argc, char **argv) {
    expand(argc, argv);
    if (argc > 3 && !strcmp(argv[1], "share")) return share(argc, argv);
    std::string pe, dir;
    std::vector<u32> seeds, hooks;
    int jobs = std::max(1u, std::thread::hardware_concurrency());
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a.size() == 2 && a[0] == '-') {
            if (++i == argc) die("no value after " + a);
            if (a == "-j") jobs = std::max(1, atoi(argv[i]));
            else if (a == "-h") hooks.push_back((u32)strtoul(argv[i], nullptr, 16));
            else if (a == "-s") seeds = addresses(argv[i]);
            else die("unknown option " + a);
        } else if (pe.empty()) pe = a; else dir = a;
    }
    if (dir.empty()) die("convert <pe> <output folder> [-j threads] [-s seeds.txt] [-h hooked address]...");
    auto t0 = std::chrono::steady_clock::now();
    auto since = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    Image im;
    im.load(pe);
    Decoder d(im, jobs);
    Finder f(im, d, jobs);
    f.run(seeds);
    double found = since();
    const size_t N = f.order.size(), SPLIT = 1000, files = (N + SPLIT - 1) / SPLIT;
    std::vector<std::string> names(N);
    parallel(jobs, N, [&](size_t i, int) { char b[16]; snprintf(b, sizeof b, "%08X", f.order[i]); names[i] = b; });
    std::sort(hooks.begin(), hooks.end());
    for (u32 h : hooks) if (!f.fns.count(h)) die("not found to wrap: " + std::to_string(h));
    parallel(jobs, files, [&](size_t k, int) {
        Lifter l(f);
        size_t a = k * SPLIT, b = std::min(N, a + SPLIT);
        std::string o = "/* Auto-generated by XWA recompiler - DO NOT EDIT */\n/* Functions " + std::to_string(a) + " to " + std::to_string(b - 1) +
            " */\n/* Address range: 0x" + names[a] + " - 0x" + names[b - 1] + " */\n\n#define RECOMP_GENERATED_CODE\n#include \"recomp_types.h\"\n#include <math.h>\n#include <string.h>\n\n", tail;
        for (size_t i = a; i < b; i++) {
            size_t at = o.size();
            l.function(*f.fns.at(f.order[i]), o);
            o += '\n';
            if (std::binary_search(hooks.begin(), hooks.end(), f.order[i])) {
                const std::string &n = names[i];
                o.insert(at + 5 + 4 + 8, "_lifted");         /* void sub_XXXXXXXX */
                tail += "\n/* ffx hook wrapper */\nextern void (*ffx_hook_" + n + ")(void (*lifted)(void));\nvoid sub_" + n + "(void) { if (ffx_hook_" + n +
                        ") ffx_hook_" + n + "(sub_" + n + "_lifted); else sub_" + n + "_lifted(); }\n";
            }
        }
        char n[32];
        snprintf(n, sizeof n, "/recomp_%04zu.c", k);
        save(dir + n, o + tail);
    }, 1);
    std::string h = "/* Auto-generated function declarations - DO NOT EDIT */\n#pragma once\n\n#include <stdint.h>\n\n/* " + std::to_string(N) + " recompiled functions */\n\n";
    std::string t = "/* Auto-generated dispatch table - DO NOT EDIT */\n\n#include \"recomp_types.h\"\n#include \"recomp_funcs.h\"\n\nconst recomp_dispatch_entry_t recomp_dispatch_table[] = {\n";
    for (auto &n : names) h += "void sub_" + n + "(void);  /* 0x" + n + " */\n", t += "    { 0x" + n + "u, sub_" + n + " },\n";
    save(dir + "/recomp_funcs.h", h);
    save(dir + "/recomp_dispatch.c", t + "};\n\nconst uint32_t recomp_dispatch_count = " + std::to_string(N) + ";\n");
    printf("%zu functions in %zu files: found in %.2f s, all in %.2f s\n", N, files, found, since());
}
