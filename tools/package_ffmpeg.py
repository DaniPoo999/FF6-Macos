"""Package and verify the movie converter, replaceable music decoder plus its corresponding source."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[1]


def packaged_files():
    spec = json.loads((ROOT / 'config/ffmpeg.json').read_text())
    names = {'Contents/Helpers/ffmpeg', 'Contents/Frameworks/ff6-hca.dylib'}
    names.update('Contents/Resources/FFmpeg/' + name for name in
                 ('ffmpeg-' + spec['version'] + '.tar.xz', 'COPYING.LGPLv2.1',
                  'LICENSE.md', 'README.txt', 'hca_decoder.cpp', 'hca_decoder.hpp', 'build_ffmpeg.py', 'ffmpeg.json', 'build-info.json'))
    return names


def check_packaged_ffmpeg(builder):
    source = builder / 'Contents/Resources/FFmpeg'
    helper = builder / 'Contents/Helpers/ffmpeg'
    spec = json.loads((ROOT / 'config/ffmpeg.json').read_text())
    info = json.loads((source / 'build-info.json').read_text())
    decoder = builder / 'Contents/Frameworks/ff6-hca.dylib'
    if decoder.is_symlink() or hashlib.sha256(decoder.read_bytes()).hexdigest() != info['decoder_sha256']:
        raise ValueError('Packaged decoder mismatch')
    for origin in [ROOT / 'src/hca_decoder.cpp', ROOT / 'include/ff6/hca_decoder.hpp']:
        copy = source / origin.name
        if (copy.is_symlink() or copy.read_bytes() != origin.read_bytes() or
                hashlib.sha256(copy.read_bytes()).hexdigest() != info['bridge'][origin.name]):
            raise ValueError('HCA bridge differs from build inputs')
    subprocess.run(['/usr/bin/codesign', '--verify', '--strict', str(decoder)], check=True)
    links = subprocess.check_output(['/usr/bin/otool', '-L', str(decoder)], text=True)
    for line in links.splitlines()[1:]:
        dep = line.strip().split(' (', 1)[0]
        if dep != '@rpath/ff6-hca.dylib' and not dep.startswith(('/usr/lib/', '/System/Library/')):
            raise ValueError('Unexpected HCA runtime dependency: ' + dep)
    archive = source / ('ffmpeg-' + spec['version'] + '.tar.xz')
    for path, digest in [(archive, spec['sha256']), (helper, info['helper_sha256']),
                         (source / 'build_ffmpeg.py', info['script_sha256']),
                         (source / 'ffmpeg.json', info['spec_sha256'])]:
        if path.is_symlink() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError('Packaged FFmpeg input mismatch: ' + path.name)
    if (source / 'ffmpeg.json').read_bytes() != (ROOT / 'config/ffmpeg.json').read_bytes():
        raise ValueError('Packaged FFmpeg pin differs from source')
    if (source / 'build_ffmpeg.py').read_bytes() != (ROOT / 'tools/build_ffmpeg.py').read_bytes():
        raise ValueError('Packaged FFmpeg rebuild script differs from source')
    if (info['version'] != spec['version'] or info['source_sha256'] != spec['sha256'] or
            info['source_changes'] or not {'--disable-gpl', '--disable-nonfree',
            '--disable-version3', '--disable-autodetect'}.issubset(info['configure']) or
            any(x in info['configure'] for x in ('--enable-gpl', '--enable-nonfree', '--enable-version3'))):
        raise ValueError('Unexpected FFmpeg build configuration')
    with tarfile.open(archive, 'r:xz') as original:
        for name in ('COPYING.LGPLv2.1', 'LICENSE.md'):
            if original.extractfile('ffmpeg-' + spec['version'] + '/' + name).read() != (source / name).read_bytes():
                raise ValueError('Packaged FFmpeg license notice changed')
    subprocess.run(['/usr/bin/codesign', '--verify', '--strict', str(helper)], check=True)


def package_ffmpeg(builder, directory):
    spec = json.loads((ROOT / 'config/ffmpeg.json').read_text())
    info = json.loads((directory / 'build-info.json').read_text())
    sources = 'ffmpeg-' + spec['version'] + '.tar.xz'
    expected = {sources: spec['sha256'], 'ffmpeg': info['helper_sha256'],
                'build_ffmpeg.py': info['script_sha256'], 'ffmpeg.json': info['spec_sha256']}
    if info['version'] != spec['version'] or info['source_sha256'] != spec['sha256'] or info['source_changes']:
        raise ValueError('FFmpeg source/build metadata mismatch')
    for name, digest in expected.items():
        path = directory / name
        if path.is_symlink() or not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError('FFmpeg redistribution input changed: ' + name)
    for name, local in [('build_ffmpeg.py', ROOT / 'tools/build_ffmpeg.py'),
                        ('ffmpeg.json', ROOT / 'config/ffmpeg.json')]:
        if (directory / name).read_bytes() != local.read_bytes():
            raise ValueError('FFmpeg build recipe is stale; rebuild the converter')
    frameworks = builder / 'Contents/Frameworks'
    frameworks.mkdir(parents=True, exist_ok=True)
    shutil.copy2(directory / 'ff6-hca.dylib', frameworks / 'ff6-hca.dylib')
    helpers = builder / 'Contents/Helpers'
    helpers.mkdir(parents=True, exist_ok=True)
    shutil.copy2(directory / 'ffmpeg', helpers / 'ffmpeg')
    resources = builder / 'Contents/Resources/FFmpeg'
    if resources.exists():
        shutil.rmtree(resources)
    resources.mkdir(parents=True)
    for name in (sources, 'COPYING.LGPLv2.1', 'LICENSE.md', 'README.txt', 'hca_decoder.cpp', 'hca_decoder.hpp',
                 'build_ffmpeg.py', 'ffmpeg.json', 'build-info.json'):
        shutil.copy2(directory / name, resources / name)
    check_packaged_ffmpeg(builder)
