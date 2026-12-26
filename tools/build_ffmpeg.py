#!/usr/bin/env python3
"""Build the LGPL FFmpeg helper, replaceable HCA decoder and its complete redistribution inputs.

Developer tool only. The shipped Builder requires no compiler, network or Python.
No FFmpeg source modifications, third-party codecs, game files or keys are used.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
OPTIONS = [
    '--disable-autodetect', '--disable-everything', '--disable-programs',
    '--enable-ffmpeg', '--disable-doc', '--disable-debug', '--disable-network',
    '--disable-shared', '--enable-static', '--disable-gpl', '--disable-nonfree',
    '--disable-version3', '--disable-avdevice', '--disable-swscale', '--disable-x86asm',
    '--enable-decoder=hca,mdec,adpcm_xa', '--enable-encoder=alac,mjpeg',
    '--enable-demuxer=hca,str',
    '--enable-muxer=caf,mov', '--enable-protocol=file',
    '--enable-filter=atrim,asetpts,aformat,aresample,anull,null',
]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build_environment(parent):
    # FFmpeg's makefiles use V, Q and M for verbosity and command prefixes.
    # Keep macOS tool selection and basic process paths, without importing
    # the caller's make variables, compiler flags or library search paths.
    allowed = {'PATH', 'HOME', 'USER', 'LOGNAME', 'TMPDIR', 'TMP', 'TEMP',
               'DEVELOPER_DIR', 'SDKROOT', 'TOOLCHAINS', 'LANG', 'LC_ALL'}
    return {key: value for key, value in parent.items() if key in allowed}


def checked_archive(path, spec):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 32 * 1024 * 1024:
        raise ValueError('Missing or oversized FFmpeg source archive')
    if sha(path) != spec['sha256']:
        raise ValueError('FFmpeg source archive SHA-256 mismatch')


def unpack(archive, destination, version):
    """Python 3.9-compatible safe extraction; reject links and special files."""
    prefix = 'ffmpeg-' + version
    with tarfile.open(archive, 'r:xz') as source:
        members = source.getmembers()
        if sum(m.size for m in members) > 512 * 1024 * 1024:
            raise ValueError('FFmpeg sources exceed extraction limit')
        seen = set()
        for m in members:
            p = Path(m.name)
            if (p.is_absolute() or '..' in p.parts or not p.parts or
                    p.parts[0] != prefix or m.name in seen or
                    not (m.isfile() or m.isdir())):
                raise ValueError('Unsafe FFmpeg source member')
            seen.add(m.name)
        for m in members:
            p = destination / m.name
            if m.isdir():
                p.mkdir(parents=True, exist_ok=True)
            else:
                p.parent.mkdir(parents=True, exist_ok=True)
                with source.extractfile(m) as src, p.open('xb') as out:
                    shutil.copyfileobj(src, out)
                p.chmod(0o755 if m.mode & 0o111 else 0o644)
    return destination / prefix


def check_helper(helper):
    license_text = subprocess.check_output([str(helper), '-L'], stderr=subprocess.STDOUT).decode()
    if 'GNU Lesser General Public' not in license_text or 'version 2.1' not in license_text:
        raise ValueError('FFmpeg helper is not the expected LGPL build')
    # otool echoes its input in the redistributed metadata. Keep it relative
    # so the builder's temporary directory and account name stay private.
    dependencies = subprocess.check_output(['/usr/bin/otool', '-L', helper.name],
                                           cwd=helper.parent).decode()
    for line in dependencies.splitlines()[1:]:
        name = line.strip().split(' (', 1)[0]
        if not name.startswith(('/usr/lib/', '/System/Library/')):
            raise ValueError('Non-system FFmpeg runtime dependency: ' + name)
    # FFmpeg's configure name is 'str', while the published input name is 'psxstr'.
    # A missing entry in a comma-separated configure list can silently be ignored.
    for category, names in [('-demuxers', {'hca', 'psxstr'}), ('-muxers', {'caf', 'mov'}),
                            ('-decoders', {'hca', 'adpcm_xa', 'mdec'}), ('-encoders', {'alac', 'mjpeg'})]:
        listing = subprocess.check_output([str(helper), '-hide_banner', category], text=True)
        missing = names - {line.split()[1] for line in listing.splitlines() if len(line.split()) >= 2}
        if missing:
            raise ValueError(f'Incomplete FFmpeg {category} support: {sorted(missing)}')
    return dependencies


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--spec', type=Path, default=ROOT / 'config/ffmpeg.json')
    parser.add_argument('--source-archive', type=Path)
    parser.add_argument('--arch', choices=('arm64', 'x86_64'), required=True)
    parser.add_argument('--deployment-target', default='13.0')
    args = parser.parse_args()
    spec = json.loads(args.spec.read_text())
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    archive = output / ('ffmpeg-' + spec['version'] + '.tar.xz')
    if args.source_archive:
        checked_archive(args.source_archive, spec)
        if args.source_archive.resolve() != archive:
            shutil.copyfile(args.source_archive, archive)
    elif not archive.exists():
        with tempfile.NamedTemporaryFile(dir=output, delete=False) as pending:
            temp = Path(pending.name)
            try:
                with urllib.request.urlopen(spec['url'], timeout=60) as response:
                    total = 0
                    while block := response.read(1024 * 1024):
                        total += len(block)
                        if total > 32 * 1024 * 1024:
                            raise ValueError('FFmpeg download exceeds limit')
                        pending.write(block)
                pending.flush()
                checked_archive(temp, spec)
                os.replace(temp, archive)
            finally:
                temp.unlink(missing_ok=True)
    checked_archive(archive, spec)
    # Apple's shim supplies the selected SDK; directly invoking the toolchain's
    # clang can omit its sysroot on a machine without /usr/include.
    compiler = '/usr/bin/clang'
    flags = '-arch ' + args.arch + ' -mmacosx-version-min=' + args.deployment_target
    options = OPTIONS + ['--arch=' + args.arch, '--cc=' + compiler,
                         '--extra-cflags=' + flags, '--extra-ldflags=' + flags]
    helper = output / 'ffmpeg'
    with tempfile.TemporaryDirectory(prefix='ffmpeg-build-', dir=output) as temp:
        work = Path(temp)
        source = unpack(archive, work, spec['version'])
        build = work / 'objects'
        build.mkdir()
        environment = build_environment(os.environ)
        with (output / 'build.log').open('w') as log:
            try:
                subprocess.run([str(source / 'configure')] + options, cwd=build,
                               env=environment, stdout=log, stderr=subprocess.STDOUT, check=True)
            finally:
                if (build / 'ffbuild/config.log').exists():
                    shutil.copyfile(build / 'ffbuild/config.log', output / 'configure.log')
            subprocess.run(['/usr/bin/make', '-j4', 'ffmpeg'], cwd=build,
                           env=environment, stdout=log, stderr=subprocess.STDOUT, check=True)
        # Ship the same pinned, unmodified codec implementation separately
        # from the host. Export only the bridge, with no external codec deps.
        library = output / 'ff6-hca.dylib'
        bridge = Path(__file__).resolve().parent
        for name, local in [('hca_decoder.cpp', ROOT / 'src/hca_decoder.cpp'),
                            ('hca_decoder.hpp', ROOT / 'include/ff6/hca_decoder.hpp')]:
            src = bridge / name if (bridge / name).is_file() else local
            if src.resolve() != (output / name).resolve():
                shutil.copyfile(src, output / name)
        subprocess.run(['/usr/bin/clang++', *flags.split(), '-O2', '-std=c++20', '-dynamiclib',
                        # FFmpeg's VERSION file shadows libc++ <version> on case-insensitive macOS.
                        # Search the system C++ headers first; FFmpeg's private headers remain available.
                        '-idirafter', str(build), '-idirafter', str(source), str(output / 'hca_decoder.cpp'),
                        'libavcodec/libavcodec.a', 'libswresample/libswresample.a', 'libavutil/libavutil.a',
                        '-Wl,-dead_strip', '-Wl,-exported_symbol,_ff6_hca_v1',
                        '-Wl,-install_name,@rpath/ff6-hca.dylib',
                        '-framework', 'CoreFoundation', '-framework', 'CoreMedia',
                        '-framework', 'CoreVideo', '-o', str(library)], cwd=build, env=environment, check=True)
        subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', str(library)], check=True)
        dependencies = check_helper(build / 'ffmpeg')
        shutil.copyfile(build / 'ffmpeg', helper)
        helper.chmod(0o755)
        subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', str(helper)], check=True)
        for name in ('COPYING.LGPLv2.1', 'LICENSE.md'):
            shutil.copyfile(source / name, output / name)
    shutil.copyfile(__file__, output / 'build_ffmpeg.py')
    shutil.copyfile(args.spec, output / 'ffmpeg.json')
    info = dict(schema=1, version=spec['version'], source_sha256=spec['sha256'],
                decoder_sha256=sha(library),
                bridge={name: sha(output / name) for name in ('hca_decoder.cpp', 'hca_decoder.hpp')},
                helper_sha256=sha(helper), script_sha256=sha(Path(__file__)),
                spec_sha256=sha(args.spec), arch=args.arch, deployment_target=args.deployment_target,
                configure=options, source_changes=[], dependencies=dependencies,
                compiler=subprocess.check_output([compiler, '--version'], text=True))
    (output / 'build-info.json').write_text(json.dumps(info, indent=2) + '\n')
    (output / 'README.txt').write_text(
        'FFmpeg ' + spec['version'] + ' — LGPL version 2.1 or later\n\n'
        'Copyright the FFmpeg developers and contributors. https://ffmpeg.org/\n'
        'The standalone helper converts optional movies during local building.\n'
        'It is not linked into the Builder or copied into the generated games.\n'
        'Pixel Remaster music uses ff6-hca.dylib, a separate replaceable library.\n'
        'The Builder and music-enabled games load it from Contents/Frameworks.\n'
        'The bridge sources hca_decoder.cpp and hca_decoder.hpp are under LGPL 2.1 or later.\n'
        'No game media or keys are included. FFmpeg is distributed WITHOUT WARRANTY.\n\n'
        'The complete, unmodified corresponding sources are included in ' + archive.name + '.\n'
        'Individual notices and licenses are retained in that archive. See COPYING.LGPLv2.1.\n'
        'The helper uses no GPL, nonfree or external codec libraries.\n'
        'build-info.json records the actual compiler, configure arguments and hashes.\n\n'
        'Rebuild on macOS with Xcode command-line tools and Python 3.9+:\n'
        'python3 build_ffmpeg.py --spec ffmpeg.json --source-archive ' + archive.name +
        ' --arch ' + args.arch + ' --deployment-target ' + args.deployment_target +
        ' --output /absolute/path/to/empty-output\n\n'
        'You may modify and rebuild FFmpeg under its license. To use your modified\n'
        'helper, replace FFVI Builder.app/Contents/Helpers/ffmpeg and ad-hoc re-sign\n'
        'the helper and Builder. Replace and re-sign the library and app the same way.\n')
    print('Built standalone LGPL FFmpeg with complete corresponding source:', helper)


if __name__ == '__main__':
    main()
