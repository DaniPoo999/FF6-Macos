[← Final Fantasy VI for macOS](../README.md) · [Build from source](BUILDING.md)

# Player guide

[Install](#installation) · [Update](#updating-and-saves) · [Controls](#controls) · [Graphics](#graphics) · [Optional features](#optional-features) · [Command line](#command-line)

## Installation

You need an Apple Silicon Mac running macOS 13 or later and your own legally obtained
**Final Fantasy III (USA) (Rev 1)** SNES ROM. [Check your ROM](#supported-rom)
if the Builder rejects it.

1. Download the Builder ZIP from the [0.6.66 prerelease](https://github.com/DaniPoo999/FF6-Macos/releases/tag/v0.6.66) and check it against the release’s `SHA256SUMS`.
2. Unzip it and open **FFVI Builder.app**.
3. Click **Choose game ROM…**, select your US ROM and choose **Original SNES**, **All Features** or **Custom**.
   Supply the [additional files](#optional-features) for the options you select.
4. Click **Choose folder…**, choose an empty folder and click **Build game**.
5. Open **Final Fantasy VI.app** to play.

The Builder works offline. You don’t need Xcode, a compiler, Python or Homebrew.
It builds **Final Fantasy VI.app** and writes **FFVI Dependency Notices.txt**
alongside it.

The prerelease is ad-hoc signed, **not Developer ID signed or notarized**. macOS
may block a downloaded app. After verifying the download's checksum, use the
per-app **Open Anyway** option in System Settings → Privacy & Security if needed.
Do not disable Gatekeeper globally.

### Supported ROM

The headerless ROM must be 3,145,728 bytes and match this SHA-256 checksum.

```text
10eccc5d2fab81346dd759f6be478dcb682eef981e8d3d662da176e1f9a996bc
```

An optional 512-byte copier header is accepted only when its removal yields that
payload. Other revisions, translations and patched ROMs are rejected.

### Presets and validation

Choose **Original SNES** to turn off all options, or **All Features** to
select all eleven. Changing a checkbox switches to **Custom**. You can switch
back to **Custom** to restore your last manual selection. All three presets
keep your file locations.

Options are grouped by platform. Resize the window to see more at once.
In smaller windows, use the scrollbar or **Scroll for more** to reach the
remaining options. **Back to top** returns to the first group. The Builder
remembers its window size. Turn on Reduce Motion in macOS Accessibility
settings to pause the animated background.

The Builder checks the files needed for your selection in the background.
Hover over a flagged file for details. Once the files and destination pass,
you can start the build. Progress follows each stage and soundtrack track.
The percentage can stay steady while a movie converts.

## Updating and saves

Back up your saves before updating. You can reinstall the game without deleting your progress.

1. Quit the game. Click **Load existing game…** and select **Final Fantasy VI.app**.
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

### Choosing a save slot

**Load** starts on the last slot you saved to in this bank. Press **B** or
choose **No** at the load prompt to return to that slot. If the game has no
record of a usable slot, it selects the first available save or **New Game**.

When a slot has both a current save and a usable backup, press **L**
or **R** (**Q** or **W** on the keyboard) to switch between them.
Check the party, level, play time and any **Clear** marker. Press
**A** to review **Load backup?** and confirm, or **B** to cancel.
Changing rows also returns to the current saves. To keep both versions
when you next save, choose a different empty slot.

When Import is unavailable, **X** keeps your backup selected.
If you press **X** and **A** together, release them and press **A**
separately to review the backup.

- **Empty** slots save immediately. Occupied slots ask for confirmation.
- **Backup** means the game found a usable previous save. You can load it
  without changing either file. Saving to that slot asks for confirmation.
- **Protected** means the game will leave the files alone. Choose another
  slot. If a save needs Advance adventures or a newer version, rebuild
  with the required options or version to use it.

In Save and Advance Import, press **A** separately after moving the
cursor. Holding Up or Down scrolls the list but changes a Yes/No
answer only once. The same applies when saving clear data.

When overwriting a slot, the game prepares both files first and
keeps the previous backup until it can replace the current save.
Use a Mac save folder that supports hard links, such as the default
Application Support folder on APFS.

Save checks for files restored while you choose a slot and while it
prepares the write. This includes a file appearing in an empty slot.
If you see **Slot changed. Review slots**, check the updated list
before trying again. Load also checks both files when you confirm a
backup. Quit the game before restoring saves manually.

Saving exactly the same data keeps a valid backup.
A different saved time or save count makes it a new save.

**Clear** marks completed Advance saves on Save and Load. If you try
to replace your last cleared save with ordinary progress, the game
selects **No**. Press **A** to keep it. To overwrite, move to **Yes**
and press **A** separately. Choose another slot to keep your postgame
progress and Music Player access.

If you overwrite your last cleared Advance save, the clear may still
be in the backup. Before erasing that last copy, the game asks
**Erase last clear backup?** with **No** selected. Press **A** to keep
it and choose another slot. A clear hidden behind a valid ordinary
save does not unlock Music Player.

Save checks again if another slot holds the clear that lets you
overwrite without a last-clear warning. If a restore removes that
clear during the write, review the updated list before trying again.

If you see **Protected. Recover in Load**, save any unsaved progress in
a different slot before returning to the title. Keep all files together,
including any `.exchange` and `.recovery` files.

1. Highlight the affected slot in **Load**. If it says **L/R for recovery
   copy**, press **L** or **R** (**Q** or **W** on the keyboard).
2. Check the **Recovery** row and press **A** to review **Recover save?**.
   Confirm to play from that copy. Loading leaves the files intact.
3. Save to a different empty slot when saving is available. The original
   slot stays protected across restarts while the conflict is unresolved.

After an interrupted overwrite, the game checks for a recovery record
and restores the previous backup when the files match. If you see
**Check recovery files**, wait for any other window to finish and reopen
the menu. If the warning persists, keep the whole save folder together
and use another slot. A lone compatible backup left by 0.6.57 can load
when both regular files are missing. Save it in another slot.

If another window changes the selected save, the game refreshes the list
and asks you to choose again. **Load** checks when you open the preview
and again when you confirm. **Save** also checks before an overwrite.
If you repair a slot or free up space at the Advance clear-save prompt,
select the slot again to review it.

After the ending, **B** asks whether to skip saving clear data. Press
**A** on **Return to slots** or press **B** to keep the prompt open.
To leave without saving, select **Skip saving** with Up or Down and
press **A**. Skipping discards the unsaved clear data.

If you press **Escape**, close the game window or use **Command-Q**
while clear data is pending, the game asks before quitting. Press
Return or Escape to **Continue saving**. **Quit without saving**
discards your clear data. Other quits work as before.

If a save fails, check the message below the slots. Free up disk space
or check that your account can write to the save folder. If you see
**Save uncertain. Check slot**, review the slot before trying again.
If the same file is still there, confirming it again on the same Save
screen retries the folder update and keeps your previous backup.
Leaving Save or successfully saving elsewhere ends this retry. An
uncertain import returns you to Load so you can check the copy.

If another window is saving, **Save** and **Import** ask you to try
again. Wait for the other save to finish, then press **A** again.
Holding the button cannot retry.

With Advance extras enabled, the **Extra** menu checks your saves when
you enter, choose an option or return from the Bestiary or Music Player.
Changing a save leaves an open book or playing track undisturbed.
The title Bestiary remembers entries you viewed for each unchanged
save while you browse. Those markers disappear when you leave the
title menu and never change what you load.

**X Import** copies a current original save into an empty Advance slot.
If the original changes or another window fills the proposed slot, the
copy stops. Choose the source again in the same menu and confirm the
destination. If only a backup remains, you can still load it in the
original game. Your existing saves and settings carry over.

## Controls

Use an SDL-compatible controller, including a Nintendo Switch Pro Controller,
or the keyboard.

| Action | Key |
| --- | --- |
| Move / select | Arrow keys |
| Confirm | Return |
| Cancel | Backspace |
| Menu / SNES X | X |
| SNES Y | Y |
| L / R | Q / W |
| Start / Select | Right Shift / Left Control |
| Pause or resume the game, including movies | P |
| Mute or unmute | M |
| Open Settings | Command-comma |
| Ask before quitting | Escape |
| Toggle local failure reports | F10 or Fn-F10 |

In battles, **Start** (**+** on Switch Pro / **Right Shift** on the keyboard)
pauses and resumes the battle and its sound, with the original screen dimming.
Release the button before pressing it again. Original non-pausable scenes and
transitions retain their restrictions.

You can also type character names directly. Use Backspace to delete a letter and Return to confirm.

While entering a name, P and M type letters. Hold Command or Control with
P or M to use those shortcuts. Escape and F10 still work.

**Backspace** cancels in menus. **Escape** opens a quit confirmation.
Press Return or Escape to **Continue Playing**, or click **Quit** to exit
and lose any progress since your last save. Closing the window or pressing
Command-Q quits directly during ordinary play. When an Advance clear save
is pending, all three routes ask whether to continue saving.

## Reporting a problem

Select the game in Finder and press Command-I to check its version and
build. Games made with earlier Builders may show 0.1.0. For those games,
check the Builder version instead.

For a stop with an on-screen error, press **F10** (Fn-F10 on some keyboards)
before closing the game. Local failure reporting defaults to off and
remembers your choice. Turning it on after a stop records that stop.
Press F10 again to disable it. The game keeps up to eight reports locally
and uploads nothing. The newest report is here.

`~/Library/Application Support/FFVI Native/Final Fantasy VI/Diagnostics/failure-0.log`

The report includes the reason, scene, release and build, installed options
and graphics settings. The requested CRT mode can differ from the active
mode. If the app closed unexpectedly, look for a macOS crash report instead.

[Report a macOS problem](https://github.com/DaniPoo999/FF6-Macos/issues/new?template=macos-bug.yml)
with your Mac model, macOS version, options, graphics, scene and shortest
reproduction steps. Review any excerpts first. Keep personal details,
paths, full logs, ROMs, keys, saves and generated apps private.

## Field magic and relics

Cure, Cure 2 and Cure 3 use the caster’s Magic and level outside battle.
Targeting the party halves the healing per character, rounding up, and
costs the same MP as healing one character. Casting Cure on an invisible
ally removes Vanish.

Equipping a Star Pendant or Ribbon clears Poison before the next step.
Goggles clear Blind and a White Cape clears Imp. Cherub Down grants
Float while equipped.

## Final battle

When the battle moves to the next tier, surviving characters keep eligible
status effects. Equipment effects and low-HP conditions update again.
A character wearing a Cursed Ring starts a new countdown. A replacement
character enters with their own conditions and equipment.

## Graphics

Press **⌘,** to open **Settings**, then select **Graphics**.
Choose **Classic** or **Adaptive widescreen** under **Display mode**.
Set **CRT filter** to **Off**, **CRT SDR** or **CRT HDR**. Your filter
follows the layout when you switch or resize the window.
The graphics settings work independently of the eleven optional Builder features.

If the game cannot save your graphics choices, they still apply while
the game is open. Settings shows a warning until a write succeeds.
Change any setting to try again.

### Experimental graphics

- **Adaptive widescreen** reveals more of each scene without stretching the
  sprites. It works on field and world maps, in battles and in supported
  cutscenes. In small interiors the camera stays steady as you walk.
  Larger rooms scroll to their edges, and scripted pans still move the view.
  Jumping characters and linked sprites stay together at room edges.
  The view keeps adjacent rooms hidden during scripted camera pans.
  The camera holds its framing when a pan ends and when you return
  from a menu or battle to the same view.
  In Adaptive, world travel keeps terrain and vehicles aligned during
  flight, takeoff, landing and returns from battle.
  Adaptive also supports narrow windows. Both CRT filters cover the full view.
- **Improved Smoothness** works in every display mode. Camera pans,
  scrolling backgrounds and the ATB, Bushido and Morph meters can move
  by fractions of a pixel. It also smooths battle movement, projectiles,
  screen shake, spell effects, particles, fades, water and airship scaling.
  Turn timing, movement speed and scripted pauses stay the same.
- **Mode 7 resolution** controls how finely the game draws the world map,
  Serpent Trench, the opening, the ending, flight, mine carts and other
  supported effects. Try **3×** first. Choose **1×** for the original
  resolution, **2×** for lighter processing or **4×** for maximum detail.
  At 3× and 4×, enable **Improved Smoothness** to reduce shimmer on
  distant terrain during flight. The CRT scanlines keep their original spacing.
- **Blurred Field Menus** keeps the menu sharp over a softly blurred, animated
  view of the field or world map. When you close the menu, the background
  animation continues from the same point.

Classic and Adaptive support all three enhancements together with either
CRT filter. Switching layouts keeps your chosen Mode 7 resolution and
menu blur. For the original look, choose **1×** and turn off
**Blurred Field Menus**.

These options are off by default. Changing graphics settings leaves saves
intact. Some scenes and unusual aspect ratios may still have visual glitches.
If you see one, please include a screenshot and the location in your report.

### CRT display

New installations default to **CRT HDR** with 25% curvature and a 4:3 picture.
The game switches to SDR if the display cannot show HDR. You can also choose
**CRT SDR** directly.

In **Advanced**, tune curvature, sharpness, scanlines, phosphor size and
strength, glass glow and brightness. In Classic, the optional 8:7 aspect ratio preserves
the original pixel proportions. Changes apply immediately. The game remembers
them even when you turn CRT off. **Restore Defaults** resets the full profile.

### Game Mode

Games built with Builder 0.6.5 or later check Low Power Mode when you open
**Final Fantasy VI.app**. On Apple silicon with macOS Sonoma 14 or later,
[Game Mode](https://support.apple.com/en-us/105118) activates automatically
in full screen unless Low Power Mode is on or you previously disabled
Game Mode. This avoids a brief drop to 30 fps observed on battery.

If you change Low Power Mode during play, save and reopen the game to
apply the change. Both launch modes use the same game data and saves.

## Optional features

All eleven options are off by default. Keep the US Rev 1 ROM selected for every build.
Provide your own legally obtained copy of each additional edition you use.

[Japanese SNES](#japanese-snes) · [PlayStation](#playstation-movies) · [Game Boy Advance](#game-boy-advance) · [Switch Pixel Remaster](#nintendo-switch)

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

The optional ROM must have a 3,145,728-byte payload with SHA-256
`7187333502021addc80ce27d5b0b4316dcac9318871e1c3ed5ed474b10177b65`.
A 512-byte copier header is also accepted. All artwork is extracted locally when
you build. The repository and Builder contain no extracted game artwork.

### PlayStation movies

Select **Opening movie**, **Ending movie** or both, then choose your US
Final Fantasy Anthology FFVI v1.1 disc image as a raw MODE2/2352 BIN.
The opening plays before startup. After the original credits and final song,
press **A** (Return) or **Start** (Right Shift) at **The End** to watch or
replay the ending. Press **A**, **B** (Backspace) or **Start** to skip.
Both movies play their own audio, including with Pixel Remaster music enabled.
They follow the game's CRT settings and keep their original 4:3 framing.

Builder includes the Core ML model in your game only when you choose
at least one movie. It enhances each 320×240 picture to 1280×960 during
playback, using nearby frames and the Neural Engine when available.
The original 15 fps timing and audio stay intact. If enhancement falls
behind or cannot start, playback uses the original picture. The filter
does not run during gameplay. Rebuild an older game with your disc image
to get this update.

Press **F10** during a movie to toggle failure reporting and see the
confirmation. If you press Escape while skipping, continuing from the
quit dialog returns to the game. If a movie fails or stalls, the game
shows a short message and continues.

To repair missing or damaged movie files, quit the game, choose **Load
existing game…** in Builder, keep the affected films selected and supply
the original disc image again. Choose **Rebuild game…**. Builder checks
the repair against the previous app’s signature and keeps that app as a
backup. If verification fails, build in a new folder. Unrelated damage
or older movies with embedded audio can prevent an in-place repair.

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

### Nintendo Switch

<p align="center">
  <img src="https://github.com/user-attachments/assets/02529268-6d19-4f04-bd31-b58ac52891fa" width="78%" alt="Magitek command menu during the opening battle in Narshe, with Pixel Remaster English text">
  <br>
  <sub>Pixel Remaster battle commands in Adaptive widescreen</sub>
</p>

Select any combination of Pixel Remaster options and choose your legally obtained
base-game **NSP** and **prod.keys** file once.

**Diagonal movement** lets you walk in eight directions in towns, dungeons
and on both world maps. Hold two arrow keys, press a diagonal on the D-pad
or tilt the left stick. On the world map, you can add the second direction
during the first half of a step. Moving diagonally covers more ground per
tile and takes proportionally longer, so your speed stays the same.

Turn on **Improved Smoothness** for smoother diagonal scrolling in towns,
dungeons and on both world maps. It also smooths turns during a 3× dash
and the change of direction when you slide along a wall. It works in
Classic and Adaptive at every Mode 7 resolution.

With Diagonal movement enabled, you can hold a direction as a conversation
ends or a shop closes. Release Confirm and press again to interact with
someone else, including after walking through a doorway. An NPC beside
a clear door no longer keeps you waiting. An NPC in the doorway still
blocks your path.

On the world map, press Confirm when you reach a vehicle. With Diagonal
movement enabled, you can keep holding a direction while boarding.
When two paths lead to a floor switch and another party blocks one,
a diagonal takes the clear approach. Lifts and conveyors set their own
speed, even when you hold Dash.

This option works with or without **Dash & Sprint Shoes**. Vehicles,
scripted movement and menu navigation keep their original controls.

**Dash & Sprint Shoes** keeps the original SNES walking
speed. In towns and dungeons, hold **B** (Cancel, **Backspace** by default)
or equip Sprint Shoes on a party member for **2×** speed. Combine them for
**3×** speed. Changes take effect on the next tile. World map travel,
scripted movement, vehicles and battles keep their original speeds.
Leave both movement options off for the original SNES controls.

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

If the music index itself is missing or damaged, the game switches to
the SNES score and Opera timing, keeping your chosen text option. You
can still answer the lyric prompts and retry after a mistake.

The Opera score, lyric choices and timed captions follow the remaster. During the final battle, the music changes at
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

## Command line

Start with `--build US_ROM OUTPUT` and add the flags for the features you want.
It refuses to overwrite an existing game. To update an installation, use
`--rebuild US_ROM OUTPUT` with the same options as the installed game.
Use the GUI to change options during a rebuild. The CLI ignores saved setups.

- Japanese artwork uses `--japanese-title-rom JP_ROM`, `--japanese-restoration-rom JP_ROM` or both.
- Switch text uses `--switch-text-nsp BASE_NSP` and music uses `--switch-music-nsp BASE_NSP`.
  For diagonal movement use `--switch-diagonal-nsp BASE_NSP`. For dash and Sprint Shoes
  use `--switch-dash-nsp BASE_NSP`. Use the same NSP for
  every selected Switch option and pass `--switch-keys KEY_FILE` once.
- PlayStation movies use `--ps1-opening BIN` or `--ps1-ending BIN`, or both with the same BIN path.
- Advance options use `--gba-rom FILE` with any combination of `--gba-adventures`,
  `--gba-bestiary` and `--gba-music-player`.
