[← Final Fantasy VI for macOS](../README.md) · [Player guide](PLAYER.md)

# Build from source

The port runs its own C++20 game logic and uses SDL3 for input, audio and display.
To play without compiling the Builder, use the [installation guide](PLAYER.md#installation).

Developer builds require an Apple Silicon Mac, Git, **CMake 3.25+**, **Python
3.9+**, full Xcode and Apple Metal **32023.928 (metalfe-32023.928.1)**.
We verified this release with **Xcode 27.3 (27C47)** and Apple Clang
**21.0.0 (clang-2100.5.3.3)**. The converter check also recognizes the
previous Xcode 27.2 build. Other toolchains may produce different hashes.
Keep the identity checks enabled.

The build is byte-exact. Packaging compares your game and helpers with the
frozen upstream build. A failed check usually means your machine differs,
not that the source is broken. See [When a check fails](#when-a-check-fails).

```sh
git clone https://github.com/DaniPoo999/FF6-Macos.git
cd FF6-Macos
git checkout v0.6.66   # the release tag you want to build
./build.sh --rom "/absolute/path/to/Final Fantasy III (USA) (Rev 1).sfc"
open "build/FFVI Builder.app"
```

Build the tag that matches a published release. Its frozen hashes match that
release. To package a release archive as well, set up the
[Moogle icon](#verify-and-package-a-builder-release) before you build.

The first build downloads hash-pinned **SDL 3.4.16** and **FFmpeg 9.0.2** source.
For movie enhancement the first build also retrieves the macOS 0.6.66
Builder ZIP. It reads only the five compiled Core ML files into the ignored
`.local/FMV4x.mlmodelc` folder. Each is verified against a pinned SHA-256
before use. To skip that download, copy `Contents/Resources/FMV4x.mlmodelc`
from a verified 0.6.66 Builder into `.local/` before building. With direct
CMake builds, set `FF6_MOVIE_MODEL` to that directory. No movie files or
generated game are taken from the ZIP.

`tools/build_movie_model.py` documents the conversion from the separately
trained CT4F checkpoint using NumPy, coremltools 9.0 and Xcode. The original
training data and checkpoint are not in this repository. Normal builds
use the verified compiled filter because recompilation can change metadata.

The source build produces a standalone movie converter and a replaceable HCA decoder.
Only games built with Pixel Remaster music include the decoder.
The ROM is needed to generate
private compilation inputs. Packaging strips these from the game template
and includes validated restoration recipes. The downloaded Builder restores them
from each user's ROM. No disassembly repository or private development cache is
required to compile. Generated files remain in ignored `build/` or `.local/`.

<details>
<summary>Installing the pinned Metal component</summary>

Use Xcode 27.3's Metal Toolchain component (Apple Metal 32023.928). Install it
from Xcode’s Components settings or run the following command.

```sh
xcodebuild -downloadComponent metalToolchain
```

The build verifies the compiler version, source hash and compiled shader hash.
If multiple Metal components are installed, set `FF6_METAL_COMPILER` to the
matching component's `usr/bin/metal` executable. Set `DEVELOPER_DIR` to your
full Xcode's `Contents/Developer` directory if necessary. Apple toolchains are
not included in this repository.

</details>

## Verify and package a Builder release

Source builds use the procedural crystal icon by default. Published releases
use the Moogle icon. To reproduce the release package, copy the compiled icon
from a verified 0.6.43 or later download into the ignored artwork folder once.
You can also set `FF6_BUILDER_ICON_ARTWORK` to an absolute path to the
reviewed ICNS file or the original design PNG.

```sh
mkdir -p .local/artwork
cp "/path/to/FFVI Builder.app/Contents/Resources/BuilderIcon.icns" .local/artwork/
```

Packaging verifies each icon against its own digest and content checks.
The release archive check requires the Moogle design in the signed app
and again after unzipping.

```sh
./build.sh --release --rom "/absolute/path/to/Final Fantasy III (USA) (Rev 1).sfc"
```

This checks the source boundary, packages only the Builder, unpacks the archive,
runs it with networking denied and an empty command PATH, checks signatures and
compares every generated app file against the expected hashes. A bounded content
scan also checks the Builder. The temporary game is deleted afterward.
The archive and `SHA256SUMS` appear in `build/releases/`. Verification logs stay
private in `.local/release-verification/`.

To include a brief game launch check, run the following command.

```sh
python3 tools/release_builder.py --builder "build/FFVI Builder.app" \
  --rom "/absolute/path/to/Final Fantasy III (USA) (Rev 1).sfc" --smoke
```

These checks cover packaging and startup. Full gameplay and clean-machine
compatibility require separate testing. Before committing, stage the intended source and run
`python3 tools/check_repository.py --staged`. Never force-add ignored content.

## When a check fails

Start with a clean build after any Xcode or macOS update: `rm -rf build`,
then run `build.sh` again. Older cached pieces can survive an update.

| Message | Likely cause | Fix |
| --- | --- | --- |
| `Game binary is … bytes; the frozen build is …` | A different toolchain, or a local source change | Use the Xcode and Metal versions above and build a release tag |
| `Generated native block differs from reviewed compiler output` | Same as above | Same as above |
| `Artifact match review is stale: Contents/Helpers/ffmpeg` | An FFmpeg helper built before an Xcode or macOS update | Delete `build/ffmpeg/ffmpeg` and build again |
| `Release requires the reviewed Moogle Builder icon` | The Moogle icon isn't set up | Copy it into `.local/artwork/` as shown above |

## Source and licenses

**No ROM is included. Never upload or distribute any generated app, extracted
content or ROM-derived icons through this repository or its releases.** Only the
source and the ROM-free Builder are published. The Moogle Builder icon comes from separate artwork.
The game's Terra icon is generated locally from your ROM.

Comparative widescreen research was informed by [jeff-strutb/ff6](https://github.com/jeff-strutb/ff6) and [nativeshvc](https://github.com/jeff-strutb/nativeshvc). This port implements the presentation changes in its own native C++ renderer and loads artwork from the user-supplied game data.

Original graphics, text, names, scripts, music, samples and gameplay data are
derived from the supplied ROM. The repository contains native implementations,
extraction algorithms and functional metadata such as offsets and hashes.

The movie converter and HCA decoder use FFmpeg under LGPL-2.1-or-later.
The Builder includes the matching FFmpeg source archive, decoder bridge
source, license and rebuild instructions. Choose **FFmpeg Source and License…**
in the app menu to find them. The build disables GPL, nonfree and external
codec components.

Keep [LICENSE](../LICENSE), [THIRD_PARTY.md](../THIRD_PARTY.md) and
[DEPENDENCY_NOTICES.txt](../DEPENDENCY_NOTICES.txt). Source is provided under
GPL-3.0. Dependencies retain their own licenses. These notices grant no rights
to original game material. The historical attribution file mentions private
research documents and comparison harnesses that are not part of this source
distribution. Reconstructed routines' independent authorship has not been
established comprehensively. The content checks do not provide legal clearance.

The primary game-behavior reference was our separate **FFIII-decomp** assembly
reconstruction project, which reproduces the USA Rev 1 ROM byte-for-byte and
provides ROM-verified assembly, symbols and routine reports. The reconstruction
combines locally disassembled routines and our own research, source integration,
extraction, compression and validation work with assembly from
[everything8215/ff6](https://github.com/everything8215/ff6) at
`813013276c952fdd27edcf7b8b86f17291542cbf`. Attribution and license notices for
incorporated upstream source are retained.

The Gaussian-kernel adaptation retains
the [Ares](https://github.com/ares-emulator/ares) ISC notice (reference revision
`9408cb43d4948fc3ea6e152a307a34348df3fe04`). Mesen and other emulators were research
references, not bundled runtime dependencies.
