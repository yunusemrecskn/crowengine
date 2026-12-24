"""Dağıtılacak oyuncuyu çalıştırmadan dizini, dosyaları ve özetleri doğrular."""
import hashlib
import json
import mmap
import os
from pathlib import Path
import plistlib
import re
import stat
import struct
import subprocess
import sys
import unicodedata


class ReleaseError(ValueError):
    pass


def require(ok, message):
    if not ok:
        raise ReleaseError(message)


def digest(file):
    value = hashlib.sha256()
    with file.open('rb') as stream:
        for part in iter(lambda: stream.read(1024 * 1024), b''):
            value.update(part)
    return value.hexdigest()


def regular(path):
    flags = path.lstat()
    require(not stat.S_ISLNK(flags.st_mode) and
            not (getattr(flags, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT),
            f"Bağlantı kabul edilmez: {path}")
    require(stat.S_ISREG(flags.st_mode) or stat.S_ISDIR(flags.st_mode), f"Özel dosya: {path}")


def files_in(root):
    regular(root)
    require(root.is_dir(), f"Klasör yok: {root}")
    seen = set()
    def walk(path):
        for file in sorted(path.iterdir()):
            regular(file)
            key = unicodedata.normalize('NFC', file.relative_to(root).as_posix()).casefold()
            require(key not in seen, f"Taşınamayan yinelenen ad: {key}")
            seen.add(key)
            require(not re.search(r'[\x00-\x1f:\\*?"<>|]', file.name) and
                    not file.name.endswith((' ', '.')), f"Geçersiz dosya adı: {file}")
            if file.is_dir():
                yield from walk(file)
            else:
                yield file
    yield from walk(root)


def verify_pak(path, expected=None):
    """C++ yazıcıdan bağımsız MEPAK002 denetimi. Bellek kullanımı varlık boyuna bağlı değil."""
    regular(path)
    with path.open('rb') as stream:
        require(stream.read(8) == b'MEPAK002' and path.stat().st_size >= 28, 'MEPAK002 bekleniyor')
        end = stream.seek(-16, os.SEEK_END)
        offset, magic = struct.unpack('<Q8s', stream.read(16))
        require(magic == b'MEPAKEND' and 8 <= offset and 4 <= end - offset <= 64 * 1024**2,
                'Paket dizini geçersiz')
        stream.seek(offset)
        index = stream.read(end - offset)
        root = hashlib.sha256(index).hexdigest()
        require(expected is None or root == expected, 'Dizin özeti derlemeyle eşleşmiyor')
        count, = struct.unpack_from('<I', index)
        require(1 <= count <= 500000 and count * 51 + 4 <= len(index), 'Girdi sayısı geçersiz')
        names = set()
        cursor, next_byte = 4, 8
        boot = None
        stream.seek(8)
        for _ in range(count):
            require(cursor + 2 <= len(index), 'Dizin kaydı yarım')
            length, = struct.unpack_from('<H', index, cursor)
            cursor += 2
            require(1 <= length <= 4096 and cursor + length + 48 <= len(index), 'Yol uzunluğu geçersiz')
            name = index[cursor:cursor + length].decode('utf-8')
            require(name not in names and not re.search(r'[\x00-\x1f\x7f:\\\\]', name)
                    and all(p not in ('', '.', '..') for p in name.split('/')), f"Geçersiz paket yolu: {name}")
            names.add(name)
            cursor += length
            pos, length, wanted = struct.unpack_from('<QQ32s', index, cursor)
            cursor += 48
            require(pos == next_byte and pos + length <= offset and length <= 1024**3,
                    f"Bozuk paket aralığı: {name}")
            next_byte += length
            if name == 'game_boot.json':
                require(length <= 1024**2, 'Açılış ayarı çok büyük')
                boot = stream.read(length)
                got = hashlib.sha256(boot)
            else:
                got = hashlib.sha256()
                while length:
                    chunk = stream.read(min(1024**2, length))
                    require(chunk, f"Eksik varlık: {name}")
                    got.update(chunk)
                    length -= len(chunk)
            require(got.digest() == wanted, f"Varlık doğrulanamadı: {name}")
        require(cursor == len(index) and next_byte == offset and boot, 'Paket eksik veya fazla veri içeriyor')
        config = json.loads(boot)
        require(isinstance(config, dict) and isinstance(config.get('scene'), str) and
                config['scene'] in names, 'Başlangıç sahnesi pakette yok')
        return root


_DLL = re.compile(r'(?:SDL2|glew32|box2d|vulkan-1|steam_api64|vcruntime140(?:_1|_threads)?|'
                  r'msvcp140(?:_1|_2|_atomic_wait|_codecvt_ids)?|concrt140|vcomp140)\.dll', re.I)
_FORBIDDEN = (b'CROWENGINE_GAME_PAK', b'CROWENGINE_START_SCENE', b'CROWENGINE_SCREENSHOT',
              b'--debug-port', b'--project', b'GameScripts.dylib', b'GameScripts.dll',
              b'/Users/', b'\\Users\\', b'CROWENGINE_DEV_SOURCE_DIR', b'EditorApp::')


def inspect_player(backend, player, *, app_id=None):
    """Yalnız statik yayın biçimi. Önceden derlenmiş yabancı oyuncular çalıştırılmaz."""
    regular(player)
    if backend == 'macos':
        require(player.suffix == '.app', 'macOS için .app gerekli')
        root = player
        files = list(files_in(root))
        info = root / 'Contents/Info.plist'
        require(info.stat().st_size <= 1024**2, 'Info.plist çok büyük')
        with info.open('rb') as stream:
            name = plistlib.load(stream).get('CFBundleExecutable')
        require(isinstance(name, str) and name and name == Path(name).name and name not in ('.', '..'),
                'Info.plist çalıştırıcı adı geçersiz')
        exe = root / 'Contents/MacOS' / name
        require(exe in files and (sys.platform == 'win32' or exe.stat().st_mode & stat.S_IXUSR),
                f"Çalıştırma iznini kontrol edin: {exe}")
        resources = root / 'Contents/Resources'
        steam = root / 'Contents/MacOS/libsteam_api.dylib'
        allowed = {exe, info, root / 'Contents/PkgInfo', root / 'Contents/_CodeSignature/CodeResources',
                   resources / 'AppIcon.icns', steam}
        launch = player.name + '/' + exe.relative_to(player).as_posix()
    else:
        require(backend == 'windows' and player.suffix.lower() == '.exe', 'Windows için .exe gerekli')
        root = player.parent
        files = list(files_in(root))
        resources, exe, launch = root, player, player.name
        steam = root / 'steam_api64.dll'
        allowed = {exe}
        allowed.update(f for f in files if f.parent == root and _DLL.fullmatch(f.name))
    pak = resources / 'game.pak'
    allowed.add(pak)
    for file in files:
        license_text = (file.parent == resources / 'LICENSES' and
                        (file.name == 'THIRD_PARTY.txt' or file.name.endswith('-LICENSE.txt')))
        require(file in allowed or license_text, f"Dağıtım listesi dışında dosya: {file}")
    content_root = verify_pak(pak)
    require(exe.stat().st_size > 0, 'Oyuncu boş')
    with exe.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as binary:
        require(binary.find(content_root.encode('ascii')) >= 0, 'Çalıştırıcı ve paket farklı derlemelere ait')
        ids = set(re.findall(rb'CROW_STEAM_APPID=([0-9]+)\x00', binary))
        require(bool(ids) == steam.is_file(), 'Steam API kütüphanesi ve çalıştırıcı uyuşmuyor')
        if ids:
            require(app_id and ids == {app_id.encode('ascii')}, 'Steam AppID çalıştırıcı ile uyuşmuyor')
        for item in _FORBIDDEN:
            require(binary.find(item) < 0, f"Oyuncuda geliştirme izi bulundu: {item.decode('ascii')}")
    if backend == 'macos' and sys.platform == 'darwin':
        subprocess.run(['/usr/bin/codesign', '--verify', '--strict', '--deep', str(player)], check=True)
    return launch, files
