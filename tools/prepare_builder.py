#!/usr/bin/env python3
"""Developer-only packaging: the resulting builder invokes no Python or build tools."""
from pathlib import Path
import json
from itertools import chain
import plistlib
import shutil
import subprocess
import sys
from package_ffmpeg import package_ffmpeg
import movie_model
from native_template import (check_artifact_probe_matches, check_extraction_group_matches,
                             check_restoration_format_matches, template_indirect_matches,
                             load_artifact_probe_reviews, template_rebase_matches, template_unwind_matches,
                             material_probes, normalize_link_identity, read_materials, strip_image, write_map)
from native_fields import symbol_offsets
from dependency_notices import checked_notices, NOTICE_NAME

ROOT = Path(__file__).resolve().parents[1]
link_identity = json.loads((ROOT / 'config/native_link_identity.json').read_text())
if (set(link_identity) != {'schema', 'scope', 'images'} or link_identity['schema'] != 1 or
        set(link_identity['images']) != {'ff6-game'}):
    raise ValueError('Invalid frozen native link identities')
builder, game, sdl_license, crt_library, builder_icon, private_materials, ffmpeg_directory, model = map(Path, sys.argv[1:])
# SDL's own license does not cover every bundled third-party component. Keep
# their complete notices alongside the signed game.
supplemental_notices = checked_notices(sdl_license.parent)
recipe, materials, representations, specs, profiles = read_materials(ROOT / 'config/rom_materials.json', private_materials)
probes = material_probes(materials, representations, specs)
probe_reviews = load_artifact_probe_reviews(ROOT / 'config/artifact_probe_reviews.json', ROOT, specs,
                                            builder_icon.read_bytes())
resources = builder / 'Contents/Resources'
resources.mkdir(parents=True, exist_ok=True)
(resources / NOTICE_NAME).write_bytes(supplemental_notices)
shutil.copy2(builder_icon, resources / 'BuilderIcon.icns')
package_ffmpeg(builder, ffmpeg_directory)
movie_model.package(model, resources)
# CMake can reuse a previously packaged bundle. Drop the obsolete nested
# app before signing so incremental builds have the same contents as clean ones.
legacy = resources / 'InspectorTemplate.app'
if legacy.exists():
    shutil.rmtree(legacy)
(resources / 'ff6-inspector.ff6restore').unlink(missing_ok=True)
template = resources / 'GameTemplate.app'
if template.exists():
    shutil.rmtree(template)
binary = 'ff6-game'
executable = template / 'Contents/MacOS' / binary
executable.parent.mkdir(parents=True)
contents = template / 'Contents/Resources'
contents.mkdir()
shutil.copy2(game, executable)
shutil.copy2(crt_library, contents / 'crt.metallib')
release = plistlib.loads((builder / 'Contents/Info.plist').read_bytes())
plist = dict(CFBundleExecutable=binary, CFBundleIdentifier='org.ff6native.game',
             CFBundleName='Final Fantasy VI', CFBundleDisplayName='Final Fantasy VI',
             CFBundlePackageType='APPL', CFBundleShortVersionString=release['CFBundleShortVersionString'],
             CFBundleVersion=release['CFBundleVersion'],
             LSMinimumSystemVersion='13.0', NSHighResolutionCapable=True,
             LSApplicationCategoryType='public.app-category.games', LSSupportsGameMode=True,
             NSPrincipalClass='NSApplication', SDL_FILESYSTEM_BASE_DIR_TYPE='resource')
(template / 'Contents/Info.plist').write_bytes(plistlib.dumps(plist, sort_keys=True))
for dest in (resources, contents):
    shutil.copy2(ROOT / 'THIRD_PARTY.md', dest / 'THIRD_PARTY.md')
    shutil.copy2(sdl_license, dest / 'SDL-LICENSE.txt')
    if (ROOT / 'LICENSE').exists():
        shutil.copy2(ROOT / 'LICENSE', dest / 'LICENSE')
# First establish the complete app's native signature layout, then strip
# content and re-sign the incomplete template. Restoration maps stay outside
# the template so they never become part of the generated game bundle.
subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', str(template)], check=True)
# Canonicalize platform build metadata only after the entire runtime prefix
# matches the frozen native result. This does not accept changed code/data.
executable.write_bytes(normalize_link_identity(executable.read_bytes(), link_identity['images'][binary]))


def linker_matches(data):
    symbols = symbol_offsets(executable, data)
    return (template_indirect_matches(data, specs, materials, symbols) |
            template_rebase_matches(data, specs, materials) |
            template_unwind_matches(data, specs, materials, symbols))


linker = linker_matches(executable.read_bytes())
stripped = strip_image(executable, materials, representations, specs, profiles)
subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', str(template)], check=True)
map_path = resources / (binary + '.ff6restore')
generated_map = write_map(map_path, executable, recipe, stripped)
seen = set()
for path in chain(resources.rglob('*'), (builder / 'Contents/Helpers').rglob('*'),
                  (builder / 'Contents/Frameworks').rglob('*')):
    if path.is_file():
        content = path.read_bytes()
        name = path.relative_to(builder).as_posix()
        if path == executable and linker_matches(content) != linker:
            raise ValueError('Game template linker matches changed during stripping')
        matches = []
        for material, value in probes:
            cursor = 0
            while (at := content.find(value, cursor)) >= 0:
                if path != executable or (material, at) not in linker:
                    matches.append(dict(material=specs[material]['id'], offset=at, length=len(value)))
                cursor = at + 1
        if path == map_path:
            check_restoration_format_matches(content, matches, generated_map)
            if matches:
                print('Reviewed restoration format-word matches:', name, matches)
        else:
            check_artifact_probe_matches(name, content, matches, probe_reviews)
        seen.add(name)
if set(probe_reviews) - seen:
    raise ValueError('Reviewed artifact absent from Builder')
executable = builder / 'Contents/MacOS/FFVI Builder'
content = executable.read_bytes()
matches = []
for material, value in probes:
    cursor = 0
    while (at := content.find(value, cursor)) >= 0:
        matches.append(dict(material=specs[material]['id'], offset=at, length=len(value)))
        cursor = at + 1
check_extraction_group_matches(content, matches, specs, symbol_offsets(executable, content))
if matches:
    print('Reviewed extraction group-count matches:', matches)
subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', str(builder)], check=True)
subprocess.run(['/usr/bin/codesign', '--verify', '--deep', '--strict', str(builder)], check=True)
print('Signed the ROM-dependent game template and verified materials and dependencies.')
