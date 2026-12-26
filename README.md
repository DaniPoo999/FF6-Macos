# Final Fantasy VI — native macOS port

A native C++20 port of the SNES game for **Apple Silicon and macOS 13 or later**,
using SDL3 for input, audio and display. It runs native game logic rather than a
SNES emulator. This is an unofficial fan project, not affiliated with Square Enix.

**Version 0.6.26 is a prerelease.** Bugs and audiovisual differences remain.
Keep backups of your saves.

**New in 0.6.26**

- Adaptive widescreen extends more spells, summons and techniques into the side margins. Scrolling backgrounds and waves now follow the attack direction in pincer, side and back attacks.
- Overlapping effects keep their layers and colors beside and below battle windows.
- Improved Smoothness shows battle menu selections sooner and keeps the cursor, spell costs and scrolling lists together when you pause or change direction.

Rebuild your game with this Builder to get the improvements. Battle timing and controls are unchanged. Existing saves remain compatible.

**Experimental graphics options**

Open **Settings → Graphics** to try these optional enhancements:

- **Adaptive widescreen (experimental):** renders additional real scenery
  without stretching the image. Supports field maps, world map, battle effects,
  cinematics, titles and narrow/tall adaptive views. Shared room visibility,
  sprite culling, dialogue, transitions and numerous special scenes have
  received dedicated fixes. CRT and Adaptive are mutually exclusive.
- **Improved Smoothness (experimental):** interpolates supported scrolling,
  camera motion, particles, fades, airship scaling, water and other presentation
  updates at the original gameplay speeds. Independent of display mode,
  including CRT; also improves supported field and battle input presentation.
- **Mode 7 resolution (experimental):** 1× (original), 2×, 3× or 4× rendering
  for supported worlds, Serpent Trench, intro, ending, scripted flight, mine
  carts and affine effects. 3× is recommended; 4× costs more GPU/CPU time.
  CRT retains the original resolution.
- **Blurred Field Menus (experimental):** animated blur of the actual field or
  world behind the original sharp menu panels. The reverse transition
  preserves the exploration animation phase. Available outside CRT.

All optional graphics enhancements default to off/original. Authentic Classic
and CRT paths remain available, and saves are compatible. Some scenes and
unusual aspect ratios may still have visual glitches; these features have not
had a complete manual playthrough. Reports with screenshots and location help.

Native name entry also supports direct keyboard typing, backspace and confirm;
extended enemy artwork, battle escape, mosaic and fixed-room transitions have
been improved. The previous mouse-pointer hiding behavior remains.

Comparative widescreen research was informed by [jeff-strutb/ff6](https://github.com/jeff-strutb/ff6) and [nativeshvc](https://github.com/jeff-strutb/nativeshvc). This port implements the presentation changes in its own native C++ renderer and loads artwork from the user-supplied game data.


To update, quit the game, open Builder and choose **Existing game…**.
Select your game, keep the same options and choose **Rebuild game…**.
Your saves stay in place. Builder keeps the previous app in a dated folder,
so both copies take up disk space until you remove the backup.

## Build your game

1. Download **FFVI-Builder-0.6.26-macOS-arm64.zip** from the
   [0.6.26 prerelease](https://github.com/DaniPoo999/FF6-Macos/releases/tag/v0.6.26).
2. Unzip it and open **FFVI Builder.app**.
3. Select your legally obtained **Final Fantasy III (USA) (Rev 1)** SNES ROM.
4. Choose **Original SNES**, **All Features** or **Custom**. Supply the
   additional files required for your selection.
5. Click **New folder…**, choose an empty folder and click **Build game**.
6. Open **Final Fantasy VI.app** to play.

The Builder works offline, with no Xcode, compiler, Python or Homebrew required.
It builds **Final Fantasy VI.app** and writes **FFVI Dependency Notices.txt**
alongside it. Older Content Inspector apps are left untouched.

### Presets and rebuilding

Choose **Original SNES** to turn off all options, or **All Features** to
select all ten. Changing a checkbox switches to **Custom**. You can switch
back to **Custom** to restore your last manual selection. All three presets
keep your file locations.

The Builder checks the files needed for your selection in the background.
Hover over a flagged file for details. Once the files and destination pass,
you can start the build. Progress follows each stage and soundtrack track.
The percentage can stay steady while a movie converts.

To update an installation, follow these steps.

1. Quit the game. Click **Existing game…** and select **Final Fantasy VI.app**.
   The Builder reads the installed options, including each PlayStation movie.
2. Select your source files the first time, or reconnect any missing files.
   The game contains no record of where you keep those inputs.
3. Review the options and click **Rebuild game…**. Confirm the destination
   and any changes. The Builder verifies the new app before exchanging it
   with the installed copy. It keeps the old app in a dated **Previous FFVI Build**
   folder alongside the game. Each backup uses disk space.

**Remember setup** keeps the active preset, custom selection and file locations on this Mac.
These include the path to your Switch key file. The Builder saves no keys
or game data in preferences. Uncheck it to forget the saved setup, or use
**FFVI Builder → Reset Setup…** to clear the current selections too.

Saves and game settings stay in Application Support. Changing Advance options
can change which saves appear or load. See [Game Boy Advance](#game-boy-advance).
If your disk cannot exchange apps atomically, build into a new folder.

The prerelease is ad-hoc signed, **not Developer ID signed or notarized**. macOS
may block a downloaded app. After verifying the download's checksum, use the
per-app **Open Anyway** option in System Settings → Privacy & Security if needed.
Do not disable Gatekeeper globally.

**No ROM is included. Never upload or distribute any generated app, extracted
content or ROM-derived icons through this repository or its releases.** Only the
source and the ROM-free Builder are published. The Builder's icon is procedural;
the game's Terra icon is generated locally from your ROM.

### Supported ROM

The headerless payload must be 3,145,728 bytes, with SHA-256:

```text
10eccc5d2fab81346dd759f6be478dcb682eef981e8d3d662da176e1f9a996bc
```

An optional 512-byte copier header is accepted only when its removal yields that
payload. Other revisions, translations and patched ROMs are rejected.

## Optional features

### Japanese SNES

Under **Japanese SNES**, enable **Final Fantasy VI title artwork**
and choose a **Final Fantasy VI (Japan)** SNES ROM. This adds the orange VI
wordmark and Magitek illustration and skips the US-only white III splash, as the
Japanese version does. **Game text, menus and dialogue remain English.** Leaving
that option off keeps the original US title presentation.

The separate **Restore original artwork** checkbox restores the original Japanese
SFC summon/enemy artwork, final-battle tower art, smoking effects and **PUB** signs.
English localization, fonts, menus and text-bearing effects (including **MUTE**)
remain unchanged. Select either or both options using the same Japanese ROM.
Both options default off; leave both unchecked for the original US experience.

The optional ROM must have a 3,145,728-byte payload with SHA-256
`7187333502021addc80ce27d5b0b4316dcac9318871e1c3ed5ed474b10177b65`.
A 512-byte copier header is also accepted. All artwork is extracted locally when
you build; none is included in the repository or Builder. You still need the
USA Rev 1 base ROM.

### Nintendo Switch

Select any combination of Pixel Remaster options and choose your legally obtained
base-game **NSP** and **prod.keys** file once.

**Pixel Remaster dash & Sprint Shoes** keeps the original SNES walking
speed. In towns and dungeons, hold **B** (Cancel, **Backspace** by default)
or equip Sprint Shoes on a party member for **2×** speed. Combine them for
**3×** speed. Changes take effect on the next tile. World map travel,
scripted movement, vehicles and battles keep their original speeds.
Leave this option off for SNES movement.

**Pixel Remaster English text · Preview** changes opening narration, dialogue,
character and ability names, descriptions, menu labels and battle text. With
the SNES soundtrack, the translated Opera choices keep the original timing.
With the arranged soundtrack, the captions follow the recorded performance.

The preview retains some SNES prompts, labels and dialogue, plus the original
credits and text in artwork. The title and signs follow your Japanese SNES
artwork choices. Longer labels can look condensed. Custom names are preserved.
A name matching the original six saved bytes displays as the default name.

**Pixel Remaster music · Preview** plays 74 recordings, including the opening,
rest jingle, English Opera, Dancing Mad and the ending credits. No separate
FFmpeg installation is needed. If a recording is missing or damaged, the
game warns you and uses the original SNES music for that track. Rebuild
the app from your source files to restore the soundtrack.

The Opera score, lyric choices and timed
captions follow the remaster. During the final battle, the music changes at
musical breaks. A quick victory can skip part of a movement.
The inn waits for the full rest jingle. The Phantom Train melody follows the
story cue, and the final confrontation uses the arranged soundtrack. The music
option alone leaves other dialogue unchanged. The original sound effects,
including train sounds, wind and crowd noise, remain. The game mixes the recordings
at 44.1 kHz. Vanilla builds still output 32,040 Hz.
The soundtrack option remains a preview.

The supported Switch profile is FFVI `0100AA001415E000`, base release, with
key-area-encrypted Program NCA resources. Updates, ticket/title-key packages
and other container profiles are rejected. Keys, text, recordings, lyrics and
timing data stay local and are excluded from the repository and Builder.
All optional features default off.

### PlayStation movies

Select **Opening movie**, **Ending movie** or both, then choose your US
Final Fantasy Anthology FFVI v1.1 disc image as a raw MODE2/2352 BIN.
The opening plays before startup. After the original credits and final song,
press **A** (Return) or **Start** (Right Shift) at **The End** to watch or
replay the ending. Press **A**, **B** (Backspace) or **Start** to skip.
Both movies play their own audio, including with Pixel Remaster music enabled.
They follow the game's CRT settings and keep their original 4:3 framing.

### Game Boy Advance

Choose any of the three options and supply your own unmodified **Final Fantasy VI
Advance (USA)** cartridge dump. The Builder accepts the 8 MiB release with game
code BZ6E, revision 0, and SHA-256
`1310f2ad3c13f5446cf6c43d01d48aad640d6b8a4fbba2b92c776f4f6d90e6ff`.
The original US SNES Rev 1 ROM is still required.

- **Additional adventures (preview)** adds four Espers, new spells, equipment,
  encounters and rewards, plus the Dragons’ Den and Soul Shrine. The base
  game keeps its SNES balance. Full campaign and balance testing remains open.
- **Bestiary** records enemies encountered while using the feature. Open it
  from Config or press **Y** on the Load screen for Extra.
- **Music Player** unlocks when you save clear data at the end of the game.
  Open Extra to play the 75 tracks in Advance order with your chosen soundtrack.

**Saves** are separate for games with Advance features. On the Load screen,
press the controller’s **X** button to copy an existing standard save to an
empty Advance slot. The original slot stays intact. Earlier encounters and
clears cannot be reconstructed. If you save an extras-only slot with Adventures
enabled, you’ll need Adventures to load that slot again. Keep a backup.

### Command line

Start with `--build US_ROM OUTPUT` and add the flags for the features you want.
It refuses to overwrite an existing game. To update an installation, use
`--rebuild US_ROM OUTPUT` with the same options as the installed game.
Use the GUI to change options during a rebuild. The CLI ignores saved setups.

- Japanese artwork uses `--japanese-title-rom JP_ROM`, `--japanese-restoration-rom JP_ROM` or both.
- Switch text uses `--switch-text-nsp BASE_NSP` and music uses `--switch-music-nsp BASE_NSP`.
  For dash and Sprint Shoes use `--switch-dash-nsp BASE_NSP`. Use the same NSP for
  every selected Switch option and pass `--switch-keys KEY_FILE` once.
- PlayStation movies use `--ps1-opening BIN` or `--ps1-ending BIN`, or both with the same BIN path.
- Advance options use `--gba-rom FILE` with any combination of `--gba-adventures`,
  `--gba-bestiary` and `--gba-music-player`.

### Controls

Games built with Builder 0.6.5 or later check Low Power Mode when you open
**Final Fantasy VI.app**. On Apple silicon with macOS Sonoma 14 or later,
[Game Mode](https://support.apple.com/en-us/105118) activates automatically
in full screen unless Low Power Mode is on or you previously disabled
Game Mode. This avoids a brief drop to 30 fps observed on battery.

If you change Low Power Mode during play, save and reopen the game to
apply the change. Both launch modes use the same game data and saves.

Open **Final Fantasy VI → Settings…** (**⌘,**) to enable **CRT SDR** or
**CRT HDR** and optionally a screen curved on both axes. **Advanced** offers 8:7 / 4:3 aspect
ratio, curvature, sharpness, scanlines, phosphor size/strength, glass glow and
brightness, plus **Restore Defaults**. Changes apply immediately and persist;
disabling shaders retains the selected preset and tuning. HDR falls back to SDR
when unavailable. New installations default to enabled HDR, a curved screen at
25% strength and 4:3 television aspect. **Restore Defaults** applies this complete
profile; existing saved preferences are retained until changed. The optional 8:7
aspect preserves original pixel proportions.

Use an SDL-compatible controller, including a Nintendo Switch Pro Controller,
or the keyboard:

| Action | Key |
| --- | --- |
| Move / select | Arrow keys |
| Confirm | Return |
| Cancel | Backspace |
| Menu / SNES X | X |
| SNES Y | Y |
| L / R | Q / W |
| Start / Select | Right Shift / Left Control |

In battles, **Start** (**+** on Switch Pro / **Right Shift** on the keyboard)
pauses and resumes the battle and its sound, with the original screen dimming.
Release the button before pressing it again. Original non-pausable scenes and
transitions retain their restrictions.

## Compile the Builder yourself

Developer builds require an Apple Silicon Mac, Git, **CMake 3.25+**, **Python
3.9+**, full Xcode and Apple Metal **32023.928 (metalfe-32023.928.1)**.
We verified this release with **Xcode 27.3 (27C47)** and Apple Clang
**21.0.0 (clang-2100.5.3.3)**. The converter check also recognizes the
previous Xcode 27.2 build. Other toolchains may produce different hashes.
Keep the identity checks enabled.

```sh
git clone https://github.com/DaniPoo999/FF6-Macos.git
cd FF6-Macos
./build.sh --rom "/absolute/path/to/Final Fantasy III (USA) (Rev 1).sfc"
open "build/FFVI Builder.app"
```

The first build downloads hash-pinned **SDL 3.4.16** and **FFmpeg 9.0.2** source.
This builds a standalone movie converter and a replaceable HCA decoder.
Only games built with Pixel Remaster music include the decoder.
The ROM is needed to generate
private compilation inputs. Packaging strips these from the game template
and includes validated restoration recipes. The downloaded Builder restores them
from each user's ROM. No disassembly repository or private development cache is
required to compile. Generated files remain in ignored `build/` or `.local/`.

<details>
<summary>Installing the pinned Metal component</summary>

Use Xcode 27.3's Metal Toolchain component (Apple Metal 32023.928). Install it
from Xcode's Components settings, or with Apple's tool:

```sh
xcodebuild -downloadComponent metalToolchain
```

The build verifies the compiler version, source hash and compiled shader hash.
If multiple Metal components are installed, set `FF6_METAL_COMPILER` to the
matching component's `usr/bin/metal` executable. Set `DEVELOPER_DIR` to your
full Xcode's `Contents/Developer` directory if necessary. Apple toolchains are
not included in this repository.

</details>

### Verify and package a Builder release

```sh
./build.sh --release --rom "/absolute/path/to/Final Fantasy III (USA) (Rev 1).sfc"
```

This checks the source boundary, packages only the Builder, unpacks the archive,
runs it with networking denied and an empty command PATH, checks signatures and
compares every generated app file against the expected hashes. A bounded content
scan also checks the Builder. The temporary game is deleted afterward.
The archive and `SHA256SUMS` appear in `build/releases/`; verification logs stay
private in `.local/release-verification/`.

To include a brief game launch check, run the following command.

```sh
python3 tools/release_builder.py --builder "build/FFVI Builder.app" \
  --rom "/absolute/path/to/Final Fantasy III (USA) (Rev 1).sfc" --smoke
```

These verify packaging and startup, not complete gameplay or clean-machine
compatibility. Before committing, stage the intended source and run
`python3 tools/check_repository.py --staged`. Never force-add ignored content.

## Source and licenses

Original graphics, text, names, scripts, music, samples and gameplay data are
derived from the supplied ROM. The repository contains native implementations,
extraction algorithms and functional metadata such as offsets and hashes.

The movie converter and HCA decoder use FFmpeg under LGPL-2.1-or-later.
The Builder includes the matching FFmpeg source archive, decoder bridge
source, license and rebuild instructions. Choose **FFmpeg Source and License…**
in the app menu to find them. The build disables GPL, nonfree and external
codec components.

Keep [LICENSE](LICENSE), [THIRD_PARTY.md](THIRD_PARTY.md) and
[DEPENDENCY_NOTICES.txt](DEPENDENCY_NOTICES.txt). Source is provided under
GPL-3.0; dependencies retain their own licenses. These notices grant no rights
to original game material. The historical attribution file mentions private
research documents and comparison harnesses that are not part of this source
distribution. Reconstructed routines' independent authorship has not been
established comprehensively; the content checks are not legal clearance.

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
