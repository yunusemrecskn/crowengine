"""SteamPipe için doğrulanabilir yerel hazırlık. SteamCMD çalıştırmaz."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import tempfile

from .content import digest, files_in, inspect_player, regular, require


@contextmanager
def stage(output):
    """Boş ya da dolu hiçbir eski çıktıyı ezme. Yarım klasörü yayımlama."""
    output = Path(output).absolute()
    require(not os.path.lexists(output), f"Hedef zaten var: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent, prefix='.crow-release-') as work:
        folder = Path(work) / 'result'
        folder.mkdir()
        yield folder
        require(not os.path.lexists(output), f"Hedef zaten var: {output}")
        folder.rename(output)


def valid_id(value):
    require(isinstance(value, str) and re.fullmatch('[1-9][0-9]{0,9}', value) and int(value) <= 4294967295,
            'AppID ve DepotID pozitif 32 bit ondalık sayı olmalı')
    return value


def scripts(app, depots, preview):
    valid_id(app)
    require(type(preview) is bool, 'Preview alanı geçersiz')
    require(isinstance(depots, dict) and depots and set(depots) <= {'macos', 'windows'}, 'Platform eksik')
    result, mapping = {}, []
    for platform, spec in sorted(depots.items()):
        require(isinstance(spec, dict), 'Depo tanımı geçersiz')
        depot = valid_id(spec.get('id'))
        filename = f'depot_build_{depot}.vdf'
        require(filename not in result, 'Her platformun DepotID değeri ayrı olmalı')
        mapping.append(f'        "{depot}" "{filename}"')
        result[filename] = f'''"DepotBuild"
{{
    "DepotID" "{depot}"
    "FileMapping"
    {{
        "LocalPath" "{platform}/*"
        "DepotPath" "."
        "Recursive" "1"
    }}
}}
'''
    references = '\n'.join(mapping)
    result[f'app_build_{app}.vdf'] = f'''"AppBuild"
{{
    "AppID" "{app}"
    "Desc" "CrowEngine {app}"
    "Preview" "{int(preview)}"
    "ContentRoot" "../content"
    "BuildOutput" "../output"
    "Depots"
    {{
{references}
    }}
}}
'''
    return result


def checksums(root):
    return {file.relative_to(root).as_posix(): digest(file) for base in ('content', 'scripts')
            for file in files_in(root / base)}


def verify(root):
    root = Path(root).absolute()
    regular(root)
    manifest = root / 'manifest.json'
    regular(manifest)
    require(manifest.stat().st_size < 4 * 1024**2, 'Manifest çok büyük')
    meta = json.loads(manifest.read_text(encoding='utf-8'))
    require(isinstance(meta, dict) and meta.get('format') == 1, 'Geçersiz SteamPipe manifesti')
    depots = meta.get('depots')
    expected = scripts(meta.get('appID'), depots, meta.get('preview'))
    for name in ('scripts', 'content', 'output'):
        regular(root / name)
        require((root / name).is_dir(), f"Beklenen klasör yok: {name}")
    require({p.name for p in (root / 'scripts').iterdir()} == set(expected), 'Beklenmeyen VDF listesi')
    require({p.name for p in (root / 'content').iterdir()} == set(depots), 'Beklenmeyen platform listesi')
    require(checksums(root) == meta.get('sha256'), 'Dosya eklenmiş, silinmiş veya değiştirilmiş')
    for name, text in expected.items():
        require((root / 'scripts' / name).read_bytes() == text.encode('utf-8'), f"VDF eşleşmiyor: {name}")
    for platform, spec in depots.items():
        base = root / 'content' / platform
        player = spec.get('player')
        require(isinstance(player, str) and player and player not in ('.', '..') and
                not any(c in player for c in '/\\:'), 'Geçersiz oyuncu yolu')
        launch, files = inspect_player(platform, base / player, app_id=meta['appID'])
        require(launch == spec.get('launch') and set(files_in(base)) == set(files),
                f"Depo içeriği veya başlangıç komutu geçersiz: {platform}")
    return meta


def prepare(output, app, inputs, preview=True):
    """Paket dizinleri ve VDF dosyaları dışında hiçbir dosya depolara eşlenmez."""
    depots = {platform: {'id': depot} for platform, (depot, _) in inputs.items()}
    instructions = scripts(app, depots, preview)
    with stage(output) as folder:
        for name in ('scripts', 'content', 'output'):
            (folder / name).mkdir()
        for name, text in instructions.items():
            (folder / 'scripts' / name).write_bytes(text.encode('utf-8'))
        for platform, (_, player) in inputs.items():
            player = Path(player).absolute()
            launch, files = inspect_player(platform, player, app_id=app)
            depots[platform].update(player=player.name, launch=launch)
            for file in files:
                dest = folder / 'content' / platform / file.relative_to(player.parent)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(file, dest, follow_symlinks=False)
        meta = dict(format=1, appID=app, preview=preview, depots=depots, sha256=checksums(folder))
        (folder / 'manifest.json').write_text(json.dumps(meta, ensure_ascii=False, indent=2, sort_keys=True) + '\n',
                                              encoding='utf-8')
        verify(folder)
    return meta
