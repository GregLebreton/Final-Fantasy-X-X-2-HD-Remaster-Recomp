"""Tests for tools/release.py on the real copies found on this PC, and on broken ones made from them.

  python tools/release_test.py [-v]

Each broken copy is a folder in build/release_test of hard links to a real copy (no space, and
the real files are only read), with the files under test replaced by new ones; removed after.
Needs a complete copy of every listed release on the drive this project is on.
"""
import contextlib
import io
import os
import shutil
import struct
import subprocess
import sys
import unittest

import release

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.join(HERE, 'build', 'release_test')
FOUND = {s: f for s, f, _ in release.find_copies()}


def clone(src, name):
    """Hard links to every file the games need."""
    dst = os.path.join(ROOT, name)
    rev = next(iter(release.load()[0].values()))
    for f in list(release.EXES.values()) + list(rev['files']):
        to = os.path.join(dst, f)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        os.link(os.path.join(src, f), to)
    return dst


def replace(folder, name, data):
    """A new file in place of the link: the real copy's file is not touched."""
    p = os.path.join(folder, name)
    os.remove(p)
    with open(p, 'wb') as f:
        f.write(data)


def read(folder, name):
    with open(os.path.join(folder, name), 'rb') as f:
        return f.read()


@unittest.skipUnless({'steam', 'gog'} <= set(FOUND), 'needs a Steam and a GOG copy')
class Releases(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        shutil.rmtree(ROOT, ignore_errors=True)

    def setUp(self):
        self.dir = clone(FOUND['steam'], self._testMethodName)

    def tearDown(self):
        shutil.rmtree(self.dir)
        with contextlib.suppress(OSError):
            os.rmdir(ROOT)

    def refused(self, *words, game='ffx', **kw):
        with self.assertRaises(release.ReleaseError) as e:
            release.check(self.dir, game, **kw)
        for w in words:
            self.assertIn(w, str(e.exception))
        return str(e.exception)

    def test_real_copies(self):
        for store, folder in FOUND.items():
            for game in release.GAMES:
                c = release.check(folder, game)
                self.assertEqual((c.release['store'], c.revision['revision']), (store, '2026-09-10'))

    def test_clone_is_good(self):
        self.assertEqual(release.check(self.dir).release['store'], 'steam')

    def test_missing_files(self):
        os.remove(os.path.join(self.dir, 'iggy_w32.dll'))
        os.remove(os.path.join(self.dir, 'magicFiles/FFX/magic_0001.dll' if os.path.exists(os.path.join(self.dir, 'magicFiles/FFX/magic_0001.dll'))
                               else 'magicFiles/FFX/' + os.listdir(os.path.join(self.dir, 'magicFiles/FFX'))[0]))
        self.refused('Missing: 2 files', 'iggy_w32.dll', 'Verify integrity')

    def test_missing_exe(self):
        os.remove(os.path.join(self.dir, 'FFX.exe'))
        self.refused('Missing: 1 file', 'FFX.exe')
        self.assertEqual(release.check(self.dir, 'ffx2').release['store'], 'steam')   # the other game is fine

    def test_only_one_game_needed(self):
        os.remove(os.path.join(self.dir, 'data/FFX2_Data.vbf'))
        release.check(self.dir, 'ffx')
        self.refused('FFX2_Data.vbf', game='both')

    def test_wrong_folder(self):
        with self.assertRaisesRegex(release.ReleaseError, 'not in'):
            release.check(HERE)
        with self.assertRaisesRegex(release.ReleaseError, 'no folder'):
            release.check(os.path.join(HERE, 'nowhere'))

    def test_changed_code(self):
        d = bytearray(read(self.dir, 'FFX.exe'))
        d[0x5000] ^= 1
        replace(self.dir, 'FFX.exe', d)
        self.refused('Changed from the original', 'FFX.exe', 'Mods')

    def test_changed_library(self):
        d = bytearray(read(self.dir, 'fmodex.dll'))
        d[-1] ^= 1
        replace(self.dir, 'fmodex.dll', d)
        self.refused('Changed from the original', 'fmodex.dll')

    def test_blank_download(self):
        for f in ('FFX.exe', 'msvcr110.dll'):
            replace(self.dir, f, bytes(os.path.getsize(os.path.join(self.dir, f))))
        self.refused('Incomplete', 'FFX.exe', 'msvcr110.dll')

    def test_half_written_exe(self):
        d = read(self.dir, 'FFX.exe')
        replace(self.dir, 'FFX.exe', d[:len(d) // 2] + bytes(len(d) - len(d) // 2))
        self.assertNotIn('Changed', self.refused('Incomplete', 'FFX.exe'))
        replace(self.dir, 'FFX.exe', d[:len(d) // 2])
        self.assertNotIn('Changed', self.refused('Incomplete', 'cut short'))

    def test_archive(self):
        # a small stand-in: the real ones are 20 GB
        name = 'data/test.vbf'
        path = os.path.join(self.dir, name)
        good = b'SRYK' + struct.pack('<I', 5000) + os.urandom(8 << 20)

        def put(data):
            with open(path, 'wb') as f:
                f.write(data)
            return release._shared(self.dir, name, want, full)
        full, want = False, {}
        with open(path, 'wb') as f:
            f.write(good)
        want = {'size': len(good), 'sha256': release.sha(good), 'header': release.vbf_header(path),
                'zero_samples': release.sample_zeros(path, len(good))}
        self.assertIsNone(put(good))
        half = len(good) // 2
        self.assertEqual(put(good[:half] + bytes(len(good) - half))[0], 'incomplete')    # a running download
        self.assertEqual(put(bytes(len(good)))[0], 'incomplete')
        self.assertEqual(put(good[:half])[0], 'incomplete')
        self.assertEqual(put(good + b'x')[0], 'modified')
        self.assertEqual(put(good[:100] + b'\0\1' + good[102:])[0], 'modified')           # its list of files
        late = good[:-9] + bytes([good[-9] ^ 1]) + good[-8:]
        self.assertIsNone(put(late))            # inside a file: only --full reads that far
        full = True
        self.assertEqual(put(late)[0], 'modified')
        self.assertIsNone(put(good))

    def test_mixed(self):
        os.remove(os.path.join(self.dir, 'FFX-2.exe'))
        os.link(os.path.join(FOUND['gog'], 'FFX-2.exe'), os.path.join(self.dir, 'FFX-2.exe'))
        self.refused('mixed', 'Steam build', 'GOG build', game='both')
        release.check(self.dir, 'ffx2')     # one game alone is a good set of files

    def test_other_version(self):
        d = bytearray(read(self.dir, 'FFX.exe'))
        pe = struct.unpack_from('<I', d, 60)[0]
        struct.pack_into('<I', d, pe + 8, 0x573D8FE6)
        replace(self.dir, 'FFX.exe', d)
        self.assertNotIn('Verify', self.refused('A different version of the game', '0x573D8FE6', 'Steam build', 'GOG build'))

    def test_new_packaging(self):
        replace(self.dir, 'FFX.exe', read(self.dir, 'FFX.exe') + b'signature')
        self.refused('Same game code', 'release.py record')

    def test_not_a_program(self):
        replace(self.dir, 'FFX.exe', b'hello' * 1000)
        self.refused('not a 32-bit Windows program')

    def test_command_line(self):
        def run(*a, **env):
            return subprocess.run([sys.executable, os.path.join(HERE, 'tools', 'release.py'), *a],
                                  capture_output=True, text=True, env={**os.environ, **env})
        for store, folder in FOUND.items():
            r = run('path', store, '--game', 'ffx')
            self.assertEqual((r.returncode, r.stdout.strip()), (0, folder))
            r = run('path', '--game', 'ffx', GAME_DIR=folder)
            self.assertEqual((r.returncode, r.stdout.strip()), (0, folder))
        os.remove(os.path.join(self.dir, 'fmodex.dll'))
        r = run('path', self.dir)
        self.assertEqual((r.returncode, r.stdout), (1, ''))
        self.assertIn('fmodex.dll', r.stderr)

    def test_falls_back_to_the_other_copy(self):
        os.remove(os.path.join(self.dir, 'FFX.exe'))
        real = release.find_copies
        release.find_copies = lambda: [('steam', self.dir, 'Steam has not finished installing or updating it'), ('gog', FOUND['gog'], '')]
        try:
            log = io.StringIO()
            self.assertEqual(release.choose(game='ffx', log=log).release['store'], 'gog')
            self.assertIn('has not finished', log.getvalue())
            with self.assertRaises(release.ReleaseError):
                release.choose('steam', 'ffx')       # asked for by name: no silent switch
        finally:
            release.find_copies = real


if __name__ == '__main__':
    os.environ.pop('GAME_DIR', None)
    unittest.main()
