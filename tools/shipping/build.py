"""Güvenilir bir CrowEngine projesinden yerel, statik oyuncu derler."""
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tempfile

from .content import files_in, inspect_player, regular, require, verify_pak
from .steampipe import prepare, stage, valid_id

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'build' / 'shipping'


def run(*command):
    subprocess.run([str(p) for p in command], cwd=ROOT, check=True)


def validate_name(name):
    require(isinstance(name, str) and name and name == name.strip(' .') and len(name.encode('utf-8')) <= 128 and
            not re.search(r'[\x00-\x1f\x7f/\\:*?"<>|;&$#]', name) and
            not re.fullmatch(r'(con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\..*)?', name, re.I),
            f"Taşınabilir bir dosya adı seçin: {name!r}")
    return name


def windows_cmake():
    """Use the installed C++ workload, including its bundled CMake when available."""
    program_files = os.environ.get('ProgramFiles(x86)') or os.environ.get('ProgramFiles')
    where = Path(program_files) / 'Microsoft Visual Studio/Installer/vswhere.exe' if program_files else None
    cmake = shutil.which('cmake')
    generator = []
    if where and where.is_file():
        tools = subprocess.check_output([str(where), '-latest', '-products', '*', '-requires',
                                         'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
                                         '-utf8', '-format', 'json'])
        found = json.loads(tools.decode('utf-8-sig'))
        require(found, 'Visual Studio veya Build Tools içinde C++ masaüstü araçlarını kurun.')
        instance = found[0]
        major = instance.get('installationVersion', '').split('.')[0]
        year = {'16': '2019', '17': '2022', '18': '2026'}.get(major)
        if year:
            generator = ['-G', f'Visual Studio {major} {year}']
        home = Path(instance['installationPath'])
        bundled = home / 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
        if bundled.is_file():
            cmake = str(bundled)
    require(cmake, 'CMake bulunamadı. Visual Studio Installer içinden C++ CMake araçlarını kurun.')
    return cmake, generator + ['-A', 'x64']


def build(args):
    # Kurulu araç uygulama paketine yazamaz. Her çalıştırma için bağımsız,
    # geçici bir derleme ağacı kullanılır. Kaynak derlemede mevcut önbelleği koru.
    if (ROOT / 'lib').is_dir() and (ROOT.parent / 'sdk/script_sdk.txt').is_file():
        require(args.editor, 'Kurulu yayın aracı için editör yolu gerekli')
        with tempfile.TemporaryDirectory(prefix='crow-publisher-') as work:
            return build_player(args, Path(work), packaged=True)
    return build_player(args, WORK, packaged=False)


def build_player(args, work, packaged):
    require(sys.platform in ('darwin', 'win32'), 'Derleme macOS veya Windows gerektirir')
    mac = sys.platform == 'darwin'
    target = 'macos' if mac else 'windows'
    project = args.project.resolve(strict=True)
    regular(project / 'project.json')
    if (project / 'Scripts').exists():
        # CMake GLOB dosya listesinden önce tüm alt yol bağlantılarını da reddet.
        for script in files_in(project / 'Scripts'):
            require(not any(c in str(script) for c in ';$'), f"Geçersiz script yolu: {script}")
    require(1 <= args.jobs <= 128, 'Paralel derleme sayısı geçersiz')
    require(';' not in str(project) and '$' not in str(project), 'Proje yolu CMake için geçersiz')
    require(args.arch == 'universal' or mac, 'Mimari seçimi yalnız macOS için')
    cmake = 'cmake'
    options = [cmake, '--preset', 'mac-dist' if mac else 'windows-vs2022',
               '-DBUILD_TESTING=OFF', '-DCROWENGINE_BUILD_BENCH=OFF']
    if packaged:
        if mac:
            generator = ['-G', 'Unix Makefiles', '-DCMAKE_OSX_DEPLOYMENT_TARGET=12.0']
        else:
            cmake, generator = windows_cmake()
        options = [cmake, '-S', ROOT, '-DCMAKE_BUILD_TYPE=Release', *generator]
    flags = ['--config', 'Release', '--parallel', str(args.jobs)]
    sdk = ''
    require(not args.upload_config or args.steam_depot, '--upload-config için --steam-depot gerekli')
    if args.steam_depot is not None:
        valid_id(args.steam_depot)
        valid_id(args.app_id)
    if args.steam_sdk:
        valid_id(args.app_id)
        sdk = str(args.steam_sdk.resolve(strict=True))
        require(';' not in sdk and '$' not in sdk, 'SDK yolu CMake için geçersiz')
        regular(Path(sdk) / 'public/steam/steam_api.h')
    elif args.app_id is not None:
        require(args.steam_depot, '--app-id için --steam-sdk veya --steam-depot gerekli')
    if args.name is not None:
        validate_name(args.name)
    with stage(args.out) as result:
        if mac and not packaged:
            run('zsh', 'tools/build_deps_mac.sh', '--shipping')
            options.append(f'-DCMAKE_PREFIX_PATH={ROOT / "build/deps-shipping-mac/prefix"}')
        if args.editor:
            editor = args.editor.resolve(strict=True)
        else:
            tool = work / 'editor'
            native = [f'-DCMAKE_OSX_ARCHITECTURES={platform.machine()}'] if mac else []
            run(*options, '-B', tool, '-DCROWENGINE_IPO=OFF', *native)
            run(cmake, '--build', tool, '--target', 'CrowEngine', *flags)
            editor = tool / ('CrowEngine.app/Contents/MacOS/CrowEngine' if mac else 'Release/CrowEngine.exe')

        # Her deneme yeni bir paket üretir. Önceki CMake nesne dosyaları
        # saklanır, yalnız değişen scriptler ve içerik özetinin sahibi bağlanır.
        work.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=work, prefix='cook-') as tmp:
            content = Path(tmp) / 'content'
            scene = ['--scene', args.scene] if args.scene else []
            run(editor, '--cook', project, content, *scene)
            meta = json.loads((content / 'release.json').read_text(encoding='utf-8'))
            require(meta.get('format') == 2 and isinstance(meta.get('root'), str), 'Sürüm belgesi geçersiz')
            verify_pak(content / 'game.pak', meta['root'])
            name = validate_name(args.name if args.name is not None else meta['name'])
            key = hashlib.sha256(json.dumps([str(project), name, args.arch, target, sdk, args.app_id]).encode()).hexdigest()[:16]
            binary = work / key
            if mac:
                arch = 'arm64;x86_64' if args.arch == 'universal' else args.arch
                options.append(f'-DCMAKE_OSX_ARCHITECTURES={arch}')
            if not packaged:
                options.append('-DCROWENGINE_SHIPPING=ON')
            run(*options, '-B', binary,
                f'-DCROWENGINE_STEAM_SDK={sdk}', f'-DCROWENGINE_STEAM_APP_ID={args.app_id if sdk else ""}',
                f'-DCROWENGINE_GAME_PROJECT={project}', f'-DCROWENGINE_GAME_CONTENT={content}',
                f'-DCROWENGINE_GAME_NAME={name}')
            run(cmake, '--build', binary, '--target', 'CrowEngineShipping', *flags)
            game = result / 'Game' if args.steam_depot else result
            run(cmake, '--install', binary, '--config', 'Release', '--component', 'Game', '--prefix', game)
            player = name + ('.app' if mac else '.exe')
            launch, _ = inspect_player(target, game / player, app_id=args.app_id)
            executable = game / launch
            if mac:
                actual = subprocess.check_output(['lipo', '-archs', str(executable)], text=True).split()
                require(set(actual) == set(arch.split(';')), f"Beklenmeyen mimari: {actual}")
            if not mac or platform.machine() in arch.split(';'):
                run(executable, '--verify-content')
            if args.steam_depot:
                prepare(result / 'SteamPipe', args.app_id, {target: (args.steam_depot, game / player)},
                        preview=not args.upload_config)
    return args.out.absolute() / game.relative_to(result) / player
