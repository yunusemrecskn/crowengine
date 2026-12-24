#!/usr/bin/env python3
"""Kaynak projeden statik yayın sürümü ve SteamPipe yapılandırması."""
import argparse
import os
from pathlib import Path
import plistlib
import struct
import subprocess
import sys

# Editör Python'u -I ile çalıştırır. İçe aktarımlar yalnız kurulu
# yayın aracının yanından yapılır, açık proje veya PYTHONPATH'ten gelmez.
if sys.flags.isolated:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

from shipping.build import build
from shipping.content import require
from shipping.steampipe import prepare, verify


def parse_args(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    local = commands.add_parser('build', help='Güvenilir projeyi bu platform için derle')
    local.add_argument('project', type=Path)
    local.add_argument('--out', type=Path, required=True, help='Yeni oyun klasörü')
    local.add_argument('--name', help='Dosya adı, uzantısız')
    local.add_argument('--scene', help='Başlangıç sahnesi, projeye göreli')
    local.add_argument('--editor', type=Path, help='Önceden derlenmiş CrowEngine çalıştırıcısı')
    local.add_argument('--jobs', type=int, default=min(os.cpu_count() or 4, 8))
    local.add_argument('--arch', choices=['universal', 'arm64', 'x86_64'], default='universal')
    local.add_argument('--steam-sdk', type=Path, help='Steamworks sdk klasörü, isteğe bağlı')
    local.add_argument('--app-id', help='Steamworks veya SteamPipe için kendi AppID değeriniz')
    local.add_argument('--steam-depot', help='Bu sistemin DepotID değeri. Game ve SteamPipe birlikte hazırlanır.')
    local.add_argument('--upload-config', action='store_true', help='Yerel Preview=0 VDF oluşturur, yükleme yapmaz.')
    steam = commands.add_parser('steam', help='Yerel SteamPipe klasörü hazırla, yükleme yapma')
    steam.add_argument('--out', type=Path, required=True, help='Yeni SteamPipe klasörü')
    steam.add_argument('--app-id', required=True)
    steam.add_argument('--mac', type=Path, help='Statik .app')
    steam.add_argument('--mac-depot')
    steam.add_argument('--windows', type=Path, help='Statik .exe')
    steam.add_argument('--windows-depot')
    steam.add_argument('--upload-config', action='store_true',
                       help='Preview=0 VDF üretir. SteamCMD çalıştırılmaz, dal değiştirilmez.')
    check = commands.add_parser('verify', help='SteamPipe içeriğini, özetleri ve VDF dosyalarını denetle')
    check.add_argument('directory', type=Path)
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    try:
        if args.action == 'build':
            print('Oyun hazır', build(args))
            return 0
        if args.action == 'steam':
            inputs = {}
            for platform, depot, player in [('macos', args.mac_depot, args.mac),
                                             ('windows', args.windows_depot, args.windows)]:
                require(bool(depot) == bool(player), f'{platform} için oyun ve depo kimliğini birlikte verin')
                if player:
                    inputs[platform] = depot, player
            folder = args.out
            meta = prepare(folder, args.app_id, inputs, preview=not args.upload_config)
        else:
            folder = args.directory
            meta = verify(folder)
        print('Yerel denetim başarılı', folder / 'scripts' / ('app_build_' + meta['appID'] + '.vdf'))
        print('Preview', int(meta['preview']), '· SteamCMD çalıştırılmadı')
        for platform, info in meta['depots'].items():
            print(platform, '·', info['launch'])
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError, struct.error, plistlib.InvalidFileException) as error:
        print(f'Hata: {error}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
