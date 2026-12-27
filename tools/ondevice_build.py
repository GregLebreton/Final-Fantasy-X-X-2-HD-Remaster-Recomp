"""Make a game's library from the user's own game files, on the device itself.

The public APK holds no game code. It holds this script, the converter (pcrecomp and tools/), a
compiler and the project's own runtime; the app runs this with them (OnDeviceBuild.java). The steps
are those of the PC build (tools/lift.py, lift_magic.py, x87local.py, compile_check.py and
build_android.py), with tools/compact.py after each conversion so that clang fits in the memory.

Usage: python ondevice_build.py --game ffx --files <game folder> --work <folder> --out <lib.so>
          --tc <unpacked toolchain> --clang <program> --lld <program> --libs <folder of libSDL2.so>
          [--jobs N] [--stamp text]

--work keeps what is finished, so a build that was stopped goes on where it was: a converted module
has `converted` in its folder, a C file is removed once its object is complete, and objects appear
under their name only when whole. Another --stamp (new tools, other game files) starts afresh.

Two ways lead to the library. The fast one (tools/native: convert and pool) converts everything
together, compiles code that games share once, and works without running clang for each file. When it
fails, the original one below does the whole job instead (pcrecomp's converter and clang), and is kept
to from then on for these tools and files (`SLOW` in --work). --way picks one, for tests.

Prints `@ <done, 0 to 1000> <what it is doing>` for the app, other lines for the log. Exit codes:
0 built, 1 failed (the last line says why).
"""
import argparse
import concurrent.futures as cf
import glob
import heapq
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

ap = argparse.ArgumentParser()
for name in ('game', 'files', 'work', 'out', 'tc', 'clang', 'lld', 'libs'):
    ap.add_argument('--' + name, required=True)
ap.add_argument('--jobs', type=int, default=0)
ap.add_argument('--stamp', default='')
ap.add_argument('--watch', action='store_true', help='stop when standard input closes: the app that started this is gone')
ap.add_argument('--no-archive', action='store_true', help='the .vbf is not in --files: the app checked it where it is (the build never uses it)')
ap.add_argument('--convert-only', action='store_true', help='stop before compiling (to compare the C)')
ap.add_argument('--convert', default='', help='the fast converter; without it and --pool the original way is used')
ap.add_argument('--pool', default='', help='the fast compiler')
ap.add_argument('--way', choices=('auto', 'fast', 'slow'), default='auto')
A = ap.parse_args()

GEN = os.path.join(A.work, 'gen')
OBJ = os.path.join(A.work, 'obj')
FAST = os.path.join(A.work, 'fast')
os.environ['GEN_DIR'] = GEN                      # for lift.py, lift_magic.py and x87local.py
os.environ['X87_LOCAL'] = '0'                    # as every build of the game (tools/buildflags.py)
sys.argv = sys.argv[:1]                          # they read their own arguments when imported
sys.path.insert(0, os.path.join(HERE, 'tools'))
import buildflags  # noqa: E402
import compact     # noqa: E402
import lift        # noqa: E402
import lift_magic  # noqa: E402
import release     # noqa: E402

PCRECOMP = os.path.join(A.tc, 'pcrecomp')
START = time.time()
# About how much C each module comes to (MB, after compact.py), for the progress shown before it is known.
EXPECT = {'ffx': 398, 'ffx2': 483, 'dll': 238, 'magic_ffx': 451, 'magic_ffx2': 363}


class BuildError(Exception):
    pass


def log(*a):
    print(f'[{time.time() - START:6.0f}s]', *a, flush=True)


class Tasks:
    """A few threads taking the most urgent task; each task runs a program, so threads do."""
    def __init__(self, n):
        self.heap, self.n, self.busy, self.seq = [], n, 0, 0
        self.cv = threading.Condition()
        self.error = None
        self.running = set()

    def add(self, order, fn, *args):
        with self.cv:
            self.seq += 1
            heapq.heappush(self.heap, (order, self.seq, fn, args))
            self.cv.notify()

    def watch(self, cmd, what, line, **kw):
        """Runs a program, giving each line of its output to `line` as it comes. Returns its exit code."""
        with self.cv:
            if self.error:
                raise BuildError('stopped')
            p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)
            self.running.add(p)
        for l in p.stdout:
            line(l.decode('utf-8', 'replace').rstrip())
        p.wait()
        with self.cv:
            self.running.discard(p)
        if self.error:
            raise BuildError('stopped')
        return p.returncode

    def _work(self):
        while True:
            with self.cv:
                while not self.heap and self.busy and not self.error:
                    self.cv.wait()
                if self.error or not self.heap:
                    self.cv.notify_all()
                    return
                _, _, fn, args = heapq.heappop(self.heap)
                self.busy += 1
            try:
                fn(*args)
            except BaseException as e:              # noqa: BLE001  (the first error ends the build)
                self.stop(e if isinstance(e, (BuildError, OSError)) else f'{type(e).__name__}: {e}')
            with self.cv:
                self.busy -= 1
                self.cv.notify_all()

    def run(self):
        ts = [threading.Thread(target=self._work) for _ in range(self.n)]
        for t in ts:
            t.start()
        for t in ts:
            t.join()
        if self.error:
            raise self.error

    def stop(self, why):
        with self.cv:
            self.error = self.error or (why if isinstance(why, Exception) else BuildError(why))
            for p in self.running:
                p.kill()
            self.cv.notify_all()

    def call(self, cmd, what, **kw):
        """Runs a program and returns its output; it is killed when another task fails."""
        with self.cv:
            if self.error:
                raise BuildError('stopped')
            p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)
            self.running.add(p)
        out = p.communicate()[0].decode('utf-8', 'replace')
        with self.cv:
            self.running.discard(p)
        if p.returncode and self.error:
            raise BuildError('stopped')              # killed because another task failed
        if p.returncode:
            log(f'{what} failed ({p.returncode})\n{out[-4000:]}')
            last = [l for l in out.splitlines() if 'error' in l.lower()] or out.splitlines()[-1:] or ['']
            why = 'the system stopped it, probably to free memory' if p.returncode == -signal.SIGKILL else last[0][:300]
            raise BuildError(f'{what} failed: {why}')
        return out


class Progress:
    def __init__(self, modules):
        self.lock = threading.Lock()
        self.lifts, self.lifted = sum(m.cost for m in modules), 0.0
        self.expect = {}
        for m in modules:
            self.expect.setdefault(m.kind, EXPECT[m.kind] * 1e6)
        self.found, self.done, self.shown = {}, 0, -1
        self.files = self.compiled = 0

    def lift_done(self, m, size, files, before, before_n):
        """A module's C: all of its size, its files, and what an earlier run had compiled."""
        with self.lock:
            self.lifted += m.cost
            self.found[m.name] = (m.kind, size)
            self.files += files
            self.done += before
            self.compiled += before_n
        self.show()

    def file_done(self, size):
        with self.lock:
            self.done += size
            self.compiled += 1
        self.show()

    def show(self, text=None, at=None):
        with self.lock:
            if at is None:
                got = {}
                for kind, size in self.found.values():
                    got[kind] = got.get(kind, 0) + size
                all_in = self.lifted >= self.lifts - 1e-6
                total = sum(got.get(k, 0) if all_in else max(e, got.get(k, 0)) for k, e in self.expect.items())
                at = 20 + 230 * self.lifted / max(self.lifts, 1e-6) + 700 * min(1, self.done / max(total, 1))
                if not all_in:
                    text = 'Converting your copy of the game'
                else:
                    text = f'Compiling: {self.compiled} of {self.files} parts'
            at = max(int(at), self.shown)
            self.shown = at
            print(f'@ {at} {text}', flush=True)


class Module:
    """One lifted exe or DLL: its folder under gen/, its objects' folder, and its compile flags."""
    def __init__(self, name, kind, cost, convert, table=None):
        self.name, self.kind, self.cost, self.convert = name, kind, cost, convert
        self.gen = os.path.join(GEN, name)
        self.c = os.path.join(self.gen, 'c')
        self.obj = os.path.join(OBJ, name.replace('/', '_'))
        self.mark = os.path.join(self.gen, 'converted')
        self.flags = ['-I', self.c, '-include', 'recomp_funcs.h']
        if table:
            self.flags += [f'-Drecomp_dispatch_table={table}_dispatch_table', f'-Drecomp_dispatch_count={table}_dispatch_count']


def memory_free():
    try:
        for l in open('/proc/meminfo'):
            if l.startswith('MemAvailable'):
                return int(l.split()[1]) << 10
    except OSError:
        pass
    return 4 << 30


class Fast:
    """The fast way: `convert share` for the game with its DLLs and for its spells, then `pool`."""
    HINT = re.compile(r'^@ (\d+) of (\d+)$')

    def __init__(self, tasks, copy, exe, hooks, lay, magic):
        self.tasks, self.copy, self.exe, self.hooks, self.lay, self.magic = tasks, copy, exe, hooks, lay, magic
        self.obj, self.mark = os.path.join(FAST, 'o'), os.path.join(FAST, 'compiled')

    def objects(self):
        return sorted(glob.glob(os.path.join(self.obj, '*.o')))

    def convert(self):
        """The C of everything, in two folders whose names the compiler's rules go by."""
        rev = os.path.join(HERE, 'tools', 'seeds', self.copy.revision['revision'])
        main = [x for n, base in sorted(lift.DLLS) for x in ('-m', f'dll_{n[:-4].lower()}_', f'{base:X}', os.path.join(self.copy.folder, n))]
        main += ['-m', '', '0', self.exe, '-s', os.path.join(rev, f'{A.game}.txt')] + [x for h in self.hooks for x in ('-h', f'{h:08X}')]
        spells = [x for f, base, _ in self.lay for x in ('-m', os.path.basename(f)[:-4].lower() + '_', f'{base:X}', f)]
        for i, (name, mods) in enumerate((('main', main), ('magic', spells))):
            print(f'@ {20 + 20 * i} Converting your copy of the game', flush=True)
            out, args = os.path.join(FAST, name), os.path.join(FAST, name + '.args')
            shutil.rmtree(out, ignore_errors=True)
            os.makedirs(out)
            with open(args, 'w', encoding='utf-8', newline='\n') as f:
                f.write('\n'.join(mods))
            t = time.time()
            text = self.tasks.call([A.convert, 'share', out, '-H', os.path.join(rev, f'hot_{A.game}.txt'), '-t', '-f', '-x',
                                    '-k', os.path.join(rev, f'known_{A.game}.txt'), '-j', str(os.cpu_count() or 4), '@' + args], f'converting ({name})')
            log(f'{name}: {time.time() - t:.1f} s; ' + ' '.join(text.split('\n')[-2:]).strip())
        with open(os.path.join(FAST, 'converted'), 'w'):
            pass

    def x87(self):
        """FFX's float routines (tools/x87local.py), out of a conversion of the exe alone. Made from the game, so made here."""
        out = os.path.join(GEN, A.game)
        if A.game != 'ffx' or os.path.exists(os.path.join(out, 'x87local.inc')):
            return
        c = os.path.join(out, 'c')
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(c)
        sys.path.insert(0, os.path.join(PCRECOMP, 'tools', 'pe'))
        from pe_analyze import analyze_pe, build_iat_map
        iat = {'0x%08X' % va: {'dll': d, 'name': n} for va, (d, n) in build_iat_map(analyze_pe(self.exe)).items()}
        with open(os.path.join(out, 'pe.json'), 'w', encoding='utf-8') as f:
            json.dump({'iat_map': iat}, f)
        lift.note_release(out, self.copy)
        self.tasks.call([A.convert, self.exe, c, '-j', str(os.cpu_count() or 4), '-s', lift.seeds_path(self.copy.revision['revision'], A.game)]
                        + [x for h in self.hooks for x in ('-h', f'{h:08X}')], 'converting (float routines)')
        self.tasks.call([sys.executable, os.path.join(HERE, 'tools', 'x87local.py'), A.game], 'x87local.py')
        shutil.rmtree(c)

    def compile(self):
        pre = os.path.join(FAST, 'pre')
        os.makedirs(pre, exist_ok=True)
        os.makedirs(self.obj, exist_ok=True)
        with open(os.path.join(pre, 'recomp_funcs.h'), 'w'):
            pass
        flags = [f for f in base_flags()]
        flags[flags.index('-I'):flags.index('-I')] = ['-I', os.path.join(HERE, 'inc', 'lean')]
        flags += ['-include', 'recomp_funcs.h', '-x', 'c', '-Xclang', '-disable-llvm-passes', '-emit-llvm']
        native, resp, bc = os.path.join(HERE, 'native'), os.path.join(FAST, 'cflags'), os.path.join(FAST, 'prelude.bc')
        with open(resp, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join('"' + x + '"' for x in flags))
        self.tasks.call([A.clang, '@' + resp, '-I' + pre, '-c', os.path.join(native, 'prelude.c'), '-o', bc], 'compiling prelude.c', cwd=FAST)
        files = sorted(glob.glob(os.path.join(FAST, 'main', '*.c'))) + sorted(glob.glob(os.path.join(FAST, 'magic', '*.c')))
        env = dict(os.environ, CLANG=A.clang, CFLAGS_FILE=resp, DIRECT=bc, LEAN='1', HOT='1', FAST='1', VERIFY='1', PROGRESS='1',
                   LLVM_ARGS='-enable-misched=0 -enable-post-misched=0')
        jobs = max(1, min(os.cpu_count() or 4, (memory_free() - (3 << 30)) // (600 << 20)))
        last = []

        def line(l):
            m = self.HINT.match(l)
            if m:
                share = int(m[1]) / max(1, int(m[2]))
                print(f'@ {60 + int(890 * share)} Compiling: {int(100 * share)}%', flush=True)
            else:
                last.append(l)
                del last[:-40]
        while True:
            log(f'compiling {len(files)} files, {jobs} at once, {memory_free() >> 20} MB of memory free')
            rc = self.tasks.watch([A.pool, self.obj, str(jobs), os.path.join(native, 'passes.txt'), '-', 'size'] + files, 'compiling', line, env=env, cwd=FAST)
            if rc != -signal.SIGKILL or jobs == 1:
                break
            jobs = max(1, jobs // 2)                 # the system took its memory back: go on with fewer
        for l in last:
            log(l)
        if rc:
            raise BuildError(f'compiling failed ({rc})')
        want = len(files)
        have = len(glob.glob(os.path.join(self.obj, '*.done')))
        if have != want:
            raise BuildError(f'{have} of {want} parts were compiled')

    def run(self):
        if os.path.exists(self.mark):
            return
        if not os.path.exists(os.path.join(FAST, 'converted')):
            shutil.rmtree(FAST, ignore_errors=True)
            os.makedirs(FAST)
            self.convert()
        self.compile()
        print('@ 950 Putting the game together', flush=True)
        self.x87()
        with open(self.mark, 'w'):
            pass


def base_flags():
    tc, inc = A.tc, os.path.join(HERE, 'inc')
    return ['--target=aarch64-linux-android30', '-resource-dir', os.path.join(tc, 'clang'), '-nostdlibinc',
            '-isystem', os.path.join(tc, 'sysroot', 'usr', 'include'),
            '-isystem', os.path.join(tc, 'sysroot', 'usr', 'include', 'aarch64-linux-android'),
            '-fPIC', '-fno-strict-aliasing', '-fwrapv', '-w', '-O2',
            '-I', os.path.join(inc, 'compat'), '-I', os.path.join(inc, 'recomp32'), '-I', os.path.join(inc, 'win32hle')] + buildflags.MEM_FLAGS


def main():
    print('@ 0 Checking your game files', flush=True)
    jobs = A.jobs or max(1, (os.cpu_count() or 4) - 2)
    try:
        copy = release.check(A.files, A.game, archives=not A.no_archive)
    except release.ReleaseError as e:
        raise BuildError(str(e))
    log(f'{copy.name}, {jobs} at once')
    seeds, hooks = lift.revision_data(copy, A.game)
    if copy.revision['revision'] != json.load(open(os.path.join(HERE, 'built.json')))['revision']:
        raise BuildError(f'{copy.name}: this app does not support this version of the game yet.')

    exe = os.path.join(copy.folder, release.EXES[A.game])
    # The same for every release of one code revision, so changing between them converts nothing again.
    stamp = '\n'.join([A.stamp, A.game, copy.revision['revision'], ' '.join(buildflags.MEM_FLAGS)])
    path = os.path.join(A.work, 'STAMP')
    if not os.path.exists(path) or open(path, encoding='utf-8').read() != stamp:
        for d in (GEN, OBJ, FAST):
            shutil.rmtree(d, ignore_errors=True)
        if os.path.exists(os.path.join(A.work, 'SLOW')):
            os.remove(os.path.join(A.work, 'SLOW'))
        os.makedirs(A.work, exist_ok=True)
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(stamp)
    os.makedirs(OBJ, exist_ok=True)
    reb = os.path.join(A.work, 'rebased')
    os.makedirs(reb, exist_ok=True)

    tasks = Tasks(jobs)
    signal.signal(signal.SIGTERM, lambda *_: threading.Thread(target=tasks.stop, args=('stopped',)).start())
    if A.watch:
        threading.Thread(target=lambda: (os.read(0, 1), tasks.stop('stopped')), daemon=True).start()

    def tool(what, src, m, *more):
        tasks.call([sys.executable, '-m', 'tools', src, '--all', '--output', m.c, '--pe-json', os.path.join(m.gen, 'pe.json'),
                    '--functions-json', os.path.join(m.gen, 'functions.json'), '--stubs', os.path.join(m.gen, 'import_stubs.c'), *more],
                   what, cwd=PCRECOMP)

    def rebased(src, base, m):
        import rebase                                   # pcrecomp's (tools/pe)
        data, _, _ = rebase.rebase(src, base)
        out = os.path.join(reb, os.path.basename(src))
        with open(out, 'wb') as f:
            f.write(data)
        tool(f'converting {os.path.basename(src)}', out, m)
        os.remove(out)

    def convert_exe(m):
        tool(f'converting {os.path.basename(exe)}', exe, m, *[a for va in seeds for a in ('--seed', f'{va:x}')])
        if hooks:
            lift.wrap(m.c, hooks)
        lift.note_release(m.gen, copy)
        if A.game == 'ffx':                             # made from the game's code, so made here
            tasks.call([sys.executable, os.path.join(HERE, 'tools', 'x87local.py'), A.game], 'x87local.py')

    sys.path.insert(0, os.path.join(PCRECOMP, 'tools', 'pe'))
    modules = [Module(A.game, A.game, 60, convert_exe)]
    for n, base in lift.DLLS:
        d = n[:-4].lower()
        modules.append(Module(f'dll/{d}', 'dll', 10, lambda m, n=n, base=base: rebased(os.path.join(copy.folder, n), base, m), f'dll_{d}'))
    lay = lift_magic.layout(sorted(glob.glob(os.path.join(copy.folder, 'magicFiles', lift_magic.SUBS[A.game], 'magic_*.dll'))))
    magic = f'magic_{A.game}'
    os.makedirs(os.path.join(GEN, magic), exist_ok=True)
    lift_magic.write_table(os.path.join(GEN, magic), A.game, lay)
    for f, base, _ in lay:
        n = os.path.basename(f)[:-4].lower()
        modules.append(Module(f'{magic}/{n}', magic, 0.15, lambda m, f=f, base=base: rebased(f, base, m), n))

    common = base_flags()
    slow = os.path.join(A.work, 'SLOW')
    fast = None
    if A.way != 'slow' and A.convert and A.pool and not A.convert_only and not os.path.exists(slow):
        fast = Fast(tasks, copy, exe, hooks, lay, magic)
        try:
            fast.run()
        except Exception as e:                          # noqa: BLE001  (whatever it is, the original way may still work)
            full = shutil.disk_usage(A.work).free < 300 << 20
            if tasks.error or full or A.way == 'fast':
                raise tasks.error or (OSError(28, 'no space') if full else e)
            log(f'the fast way did not work ({type(e).__name__}: {e}); building the original way')
            fast = None
            shutil.rmtree(FAST, ignore_errors=True)
            shutil.rmtree(os.path.join(GEN, A.game), ignore_errors=True)
            with open(slow, 'w') as f:
                f.write(str(e))
    prog = Progress(modules)

    def compile_c(src, obj, flags):
        part = obj + '.part'
        tasks.call([A.clang] + common + flags + ['-c', src, '-o', part], f'compiling {os.path.basename(src)}', cwd=A.work)
        os.replace(part, obj)

    def compile_file(m, name, size):
        src = os.path.join(m.c, name)
        compile_c(src, os.path.join(m.obj, name[:-2] + '.o'), m.flags)
        os.remove(src)
        prog.file_done(size)

    def convert(m):
        if not os.path.exists(m.mark):
            t = time.time()
            shutil.rmtree(m.gen, ignore_errors=True)
            shutil.rmtree(m.obj, ignore_errors=True)
            os.makedirs(m.c)
            m.convert(m)
            compact.compact(m.c, log=lambda s: None)
            sizes = {n: os.path.getsize(os.path.join(m.c, n)) for n in os.listdir(m.c) if n.endswith('.c')}
            with open(m.mark + '.part', 'w', encoding='utf-8') as f:
                json.dump(sizes, f)
            os.replace(m.mark + '.part', m.mark)
            if not m.name.startswith('magic'):
                log(f'{m.name} converted in {time.time() - t:.0f} s: {sum(sizes.values()) >> 20} MB of C in {len(sizes)} files')
        sizes = json.load(open(m.mark, encoding='utf-8'))
        os.makedirs(m.obj, exist_ok=True)
        todo = [n for n in sizes if not os.path.exists(os.path.join(m.obj, n[:-2] + '.o'))]
        gone = [n for n in todo if not os.path.exists(os.path.join(m.c, n))]
        if gone:
            os.remove(m.mark)
            raise BuildError(f'{m.name}: {gone[0]} is lost; start the build again.')
        prog.lift_done(m, sum(sizes.values()), len(sizes), sum(s for n, s in sizes.items() if n not in todo), len(sizes) - len(todo))
        if not A.convert_only:
            for n in todo:
                tasks.add((1, -sizes[n]), compile_file, m, n, sizes[n])

    # the one runtime file compiled here: it includes ../../gen/ffx/x87local.inc, made from FFX.exe
    x87src = os.path.join(A.work, 'runtime', 'host', 'ffx_x87local.c')
    os.makedirs(os.path.dirname(x87src), exist_ok=True)
    shutil.copyfile(os.path.join(HERE, 'runtime', 'host', 'ffx_x87local.c'), x87src)

    # the exe first: it alone takes most of the converting time; then the rest, biggest first
    if not fast:
        for m in modules:
            tasks.add((0, -m.cost), convert, m)
        prog.show()
        tasks.run()
    log('converted' if A.convert_only else 'compiled')
    if A.convert_only:
        return

    extra = [os.path.join(OBJ, 'magic_table.o'), os.path.join(OBJ, 'ffx_x87local.o')]
    host_inc = ['-I', os.path.join(HERE, 'runtime', 'host'), '-I', os.path.join(HERE, 'inc', 'tables')]
    built = json.load(open(os.path.join(HERE, 'built.json')))
    compile_c(os.path.join(GEN, magic, 'magic_table.c'), extra[0], host_inc)
    compile_c(x87src, extra[1], host_inc + ['-D_GNU_SOURCE', '-DHLE_NO_METAL', f'-DFFX_ADDR_HEADER="addr/{built["revision"]}.h"'])

    prog.show('Putting the game together', 955)
    if fast:
        objs = fast.objects()
        want = len(objs)
    else:
        objs = [o for m in modules for o in sorted(glob.glob(os.path.join(m.obj, '*.o')))]
        want = sum(len(json.load(open(m.mark, encoding='utf-8'))) for m in modules)
    if len(objs) != want:
        raise BuildError(f'{len(objs)} of {want} parts were compiled; start the build again.')
    rt = sorted(glob.glob(os.path.join(HERE, 'rt', '*.o')))
    rsp = os.path.join(A.work, 'link.rsp')
    with open(rsp, 'w', encoding='utf-8', newline='\n') as f:
        for o in objs + extra + rt:
            f.write('"' + o.replace('\\', '/') + '"\n')
    sysl, crt = os.path.join(A.tc, 'sysroot', 'lib'), os.path.join(A.tc, 'clang', 'lib', 'linux')
    part = A.out + '.part'
    os.makedirs(os.path.dirname(A.out), exist_ok=True)
    b = os.path.join(crt, 'libclang_rt.builtins-aarch64-android.a')
    # one thread: with several, lld 21.1.8 on the Thor crashes or writes a wrong library in about 1 of 8 links
    tasks.call([A.lld, '-flavor', 'gnu', '--threads=1', '-EL', '--fix-cortex-a53-843419', '-z', 'now', '-z', 'relro', '-z', 'max-page-size=16384',
                '--use-android-relr-tags', '--pack-dyn-relocs=relr', '--hash-style=gnu', '--eh-frame-hdr', '-m', 'aarch64linux',
                '-shared', '-Bsymbolic', '--no-undefined', '--strip-debug', '-soname', f'lib{A.game}.so', '-o', part,
                os.path.join(sysl, 'crtbegin_so.o'), '@' + rsp, os.path.join(HERE, 'libvpx.a'), '-L' + A.libs, '-L' + sysl,
                '-lSDL2', '-llog', '-landroid', '-lm', b, os.path.join(crt, 'aarch64', 'libunwind.a'), '-ldl', '-lc', b,
                os.path.join(sysl, 'crtend_so.o')], 'linking', cwd=A.work)
    os.replace(part, A.out)
    # what a new runtime needs to link again stays: the objects, `converted` and x87local.inc
    for d in ('main', 'magic', 'pre'):
        shutil.rmtree(os.path.join(FAST, d), ignore_errors=True)
    for f in glob.glob(os.path.join(FAST, 'o', '*.c')):
        os.remove(f)
    for m in modules:
        shutil.rmtree(m.c, ignore_errors=True)
        for n in ('pe.json', 'functions.json', 'import_stubs.c'):
            if os.path.exists(os.path.join(m.gen, n)):
                os.remove(os.path.join(m.gen, n))
    log(f'{os.path.basename(A.out)}: {os.path.getsize(A.out) >> 20} MB, all in {time.time() - START:.0f} s')
    print('@ 1000 Done', flush=True)


if __name__ == '__main__':
    rc = 1
    try:
        main()
        rc = 0
    except BuildError as e:
        print(f'FAILED {e}')
    except OSError as e:
        print('FAILED ' + ('the device is out of free space.' if e.errno == 28 else str(e)))
    except Exception as e:  # noqa: BLE001
        import traceback
        traceback.print_exc(file=sys.stdout)
        print(f'FAILED {type(e).__name__}: {e}')
    sys.stdout.flush()
    os._exit(rc)            # not sys.exit: the thread that waits on standard input is still there
