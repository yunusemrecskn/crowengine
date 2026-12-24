"""Steam hazırlığı için yerel, ağ ve Steam hesabı gerektirmeyen sınamalar."""
import hashlib
import json
import os
from pathlib import Path
import plistlib
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from ship_game import parse_args
from shipping.build import build, validate_name, windows_cmake
from shipping.content import ReleaseError, digest, inspect_player, verify_pak
from shipping.steampipe import prepare, scripts, verify


def make_pak(path, names=None):
    items = [('game_boot.json', b'{"scene":"Scenes/level.json"}'), ('Scenes/level.json', b'{}'),
             ('fonts/bos.txt', b'')] if names is None else names
    payload = b'MEPAK002'
    index = struct.pack('<I', len(items))
    for name, data in items:
        key = name.encode()
        index += struct.pack('<H', len(key)) + key
        index += struct.pack('<QQ32s', len(payload), len(data), hashlib.sha256(data).digest())
        payload += data
    path.write_bytes(payload + index + struct.pack('<Q8s', len(payload), b'MEPAKEND'))
    return hashlib.sha256(index).hexdigest().encode()


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.out = self.base / 'depo'
        self.exe = self.base / 'windows' / 'Örnek Oyun.exe'
        self.exe.parent.mkdir()
        self.pak = self.exe.parent / 'game.pak'
        self.exe.write_bytes(b'MZ' + make_pak(self.pak))
        self.inputs = {'windows': ('12001', self.exe)}

    def test_sources_in_hidden_parent(self):
        game = self.base / '.worktrees' / 'game'
        files = ['Player.cpp', 'Actors/Npc.CC', 'Level.CxX', '.old.cpp', 'Actors/.cache/x.cpp', 'Notes.c']
        for name in files:
            path = game / 'Scripts' / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        helper = Path(__file__).resolve().parents[1] / 'cmake' / 'ShippingScripts.cmake'
        (game / 'CMakeLists.txt').write_text(
            'cmake_minimum_required(VERSION 3.20)\nproject(Check NONE)\n'
            f'include("{helper.as_posix()}")\n'
            'crowengine_shipping_sources("${CMAKE_CURRENT_SOURCE_DIR}/Scripts" selected)\n'
            'file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/selected" "${selected}")\n', encoding='utf-8')
        dest = self.base / 'cmake'
        subprocess.run(['cmake', '-S', str(game), '-B', str(dest)], check=True)
        listed = (dest / 'selected').read_text(encoding='utf-8').split(';')
        self.assertEqual({Path(p).resolve() for p in listed}, {(game / 'Scripts' / f).resolve() for f in files[:3]})

    def test_dual_depot(self):
        app = self.base / 'Örnek Oyun.app'
        contents = app / 'Contents'
        (contents / 'Resources').mkdir(parents=True)
        (contents / 'MacOS').mkdir()
        exe = contents / 'MacOS' / 'Oyun'
        exe.write_bytes(b'\xcf\xfa\xed\xfe' + make_pak(contents / 'Resources/game.pak'))
        exe.chmod(0o755)
        (contents / 'Info.plist').write_bytes(plistlib.dumps(dict(CFBundleExecutable='Oyun')))
        self.inputs['macos'] = ('12002', app)
        # Sahte test çalıştırıcısı imzasızdır. Gerçek .app üzerinde ayrıca codesign sınanır.
        with patch('shipping.content.subprocess.run'):
            meta = prepare(self.out, '12000', self.inputs)
            self.assertTrue(meta['preview'])
            self.assertEqual(verify(self.out), meta)
        script = (self.out / 'scripts/app_build_12000.vdf').read_text()
        self.assertIn('"Preview" "1"', script)
        self.assertNotIn('SetLive', script)
        self.assertNotIn('password', script)
        self.assertIn('depot_build_12002.vdf', script)
        for key, (number, file) in self.inputs.items():
            self.assertTrue((self.out / 'content' / key / file.name).exists())
            depot = (self.out / 'scripts' / ('depot_build_' + number + '.vdf')).read_text()
            self.assertIn(f'"LocalPath" "{key}/*"', depot)
            self.assertIn('"Recursive" "1"', depot)
        self.assertFalse((self.out / 'content/manifest.json').exists())

    def test_preview_can_only_change_explicitly(self):
        meta = prepare(self.out, '12000', self.inputs, preview=False)
        self.assertFalse(meta['preview'])
        vdf = self.out / 'scripts/app_build_12000.vdf'
        self.assertIn('"Preview" "0"', vdf.read_text())
        self.assertNotIn('SetLive', vdf.read_text())
        with self.assertRaises(ReleaseError):
            prepare(self.out, '12000', self.inputs)
        self.assertEqual(verify(self.out), meta)

    def test_editor_cli_contract(self):
        args = parse_args(['build', str(self.base), '--out', str(self.out), '--name=Oyun Dünyası',
                           '--app-id=1001', '--steam-depot=2010', '--scene=Ana Sahne.json'])
        self.assertFalse(args.upload_config)
        self.assertEqual((args.app_id, args.steam_depot, args.steam_sdk), ('1001', '2010', None))
        self.assertEqual(args.scene, 'Ana Sahne.json')
        (self.base / 'project.json').write_text('{}')
        for bad in (['--app-id=7'], ['--upload-config'], ['--steam-depot=10'],
                    ['--app-id=0', '--steam-depot=10'], ['--app-id=7', '--steam-depot=4294967296']):
            args = parse_args(['build', str(self.base), '--out', str(self.out), *bad])
            with patch('shipping.build.sys.platform', 'darwin'), patch('shipping.build.run') as run:
                with self.assertRaises(ReleaseError):
                    build(args)
                run.assert_not_called()
                self.assertFalse(self.out.exists())

    def test_packaged_windows_toolchain(self):
        where = self.base / 'Microsoft Visual Studio/Installer/vswhere.exe'
        where.parent.mkdir(parents=True)
        where.touch()
        cmake = self.base / 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
        cmake.parent.mkdir(parents=True)
        cmake.touch()
        with patch.dict(os.environ, {'ProgramFiles(x86)': str(self.base)}), \
                patch('shipping.build.shutil.which', return_value=None), \
                patch('shipping.build.subprocess.check_output') as query:
            for major, year in [(16, 2019), (17, 2022), (18, 2026)]:
                query.return_value = json.dumps([{'installationVersion': f'{major}.3.1',
                                                  'installationPath': str(self.base)}]).encode('utf-8-sig')
                executable, flags = windows_cmake()
                self.assertEqual(executable, str(cmake))
                self.assertEqual(flags, ['-G', f'Visual Studio {major} {year}', '-A', 'x64'])
            query.return_value = b'[]'
            with self.assertRaises(ReleaseError):
                windows_cmake()

    def test_id_and_name_validation(self):
        for bad in ('0', '-1', '01', '2 ', '١', '10\n', 'abc', '4294967296', '123" "SetLive" "x'):
            with self.assertRaises(ReleaseError, msg=bad):
                scripts(bad, {'windows': {'id': '42'}}, True)
        with self.assertRaises(ReleaseError):
            scripts('10', {'macos': {'id': '42'}, 'windows': {'id': '42'}}, True)
        for name in ('../x', 'a\\x', 'a;lib', 'x$<abc>', '..', 'aux', 'CON.txt', 'foo.', '.bad', 'bad\n'):
            with self.assertRaises(ReleaseError, msg=name):
                validate_name(name)
        self.assertEqual(validate_name('İki Dünya'), 'İki Dünya')

    def test_foreign_files_rejected(self):
        for name in ('steam_appid.txt', 'secrets.json', 'game.pdb', 'source.cpp', 'GameScripts.dll',
                     'CrowEngineCore.dll', 'random.dll', 'gizli.pem', 'test.dylib', '.env', 'release.json'):
            item = self.exe.parent / name
            item.write_text('test')
            with self.assertRaises(ReleaseError, msg=name):
                prepare(self.out, '12000', self.inputs)
            self.assertFalse(self.out.exists())
            item.unlink()

    def test_links_rejected(self):
        link = self.exe.parent / 'SDL2.dll'
        try:
            link.symlink_to(self.exe)
        except OSError:
            self.skipTest('Sembolik bağlantı izni yok')
        with self.assertRaises(ReleaseError):
            prepare(self.out, '12000', self.inputs)

    def test_pack_and_executable_match(self):
        before = self.exe.read_bytes()
        for bad in (b'MZ', before + b'--debug-port', before + b'/Users/developer/project'):
            self.exe.write_bytes(bad)
            with self.assertRaises(ReleaseError):
                inspect_player('windows', self.exe)
        self.exe.write_bytes(before)
        original = self.pak.read_bytes()
        for i in (0, 9, -17, -11, -1):
            damaged = bytearray(original)
            damaged[i] ^= 1
            self.pak.write_bytes(damaged)
            with self.assertRaises(ReleaseError):
                inspect_player('windows', self.exe)

    def test_malformed_index_with_valid_digest(self):
        items = [('game_boot.json', b'{"scene":"level.json"}'), ('level.json', b'{}')]
        for name in ('level.json', '../test', 'abs:x', 'x\\y', '/root', 'x//y', 'x/./y', 'x\0x'):
            wanted = make_pak(self.pak, items + [(name, b'opaque')])
            with self.assertRaises(ReleaseError, msg=name):
                verify_pak(self.pak, wanted.decode('ascii'))

    def test_changes_to_content_and_scripts(self):
        prepare(self.out, '12000', self.inputs)
        content = self.out / 'content/windows/game.pak'
        original = content.read_bytes()
        content.unlink()
        with self.assertRaises(ReleaseError):
            verify(self.out)
        content.write_bytes(original + b'added')
        with self.assertRaises(ReleaseError):
            verify(self.out)
        content.write_bytes(original)
        extra = content.with_name('new.txt')
        extra.touch()
        with self.assertRaises(ReleaseError):
            verify(self.out)
        extra.unlink()
        verify(self.out)
        # Özet listesi değiştirilse bile VDF yapısı yeniden üretilerek karşılaştırılır.
        vdf = self.out / 'scripts/app_build_12000.vdf'
        vdf.write_text(vdf.read_text().replace('"Preview" "1"', '"Preview" "0"'))
        file = self.out / 'manifest.json'
        meta = json.loads(file.read_text(encoding='utf-8'))
        meta['sha256']['scripts/' + vdf.name] = digest(vdf)
        file.write_text(json.dumps(meta))
        with self.assertRaises(ReleaseError):
            verify(self.out)


if __name__ == '__main__':
    unittest.main()
