<h1 align="center">Final Fantasy VI for macOS</h1>

<p align="center">
  A native port of the SNES game for <strong>Apple Silicon</strong> · macOS 13 or later
</p>

<p align="center">
  <strong><a href="https://github.com/DaniPoo999/FF6-Macos/releases/download/v0.6.66/FFVI-Builder-0.6.66-macOS-arm64.zip">Download Builder 0.6.66</a></strong> ·
  <a href="https://github.com/DaniPoo999/FF6-Macos/releases/tag/v0.6.66">Release notes &amp; checksum</a> ·
  <a href="docs/PLAYER.md">Player guide</a> ·
  <a href="docs/BUILDING.md">Build from source</a>
</p>

<p align="center">
  <img src="https://github.com/user-attachments/assets/7866f485-6423-46c8-9ad8-e0d3b919b715" width="49%" alt="Three Magitek suits cross the snow on the approach to Narshe in Adaptive widescreen">
  <img src="https://github.com/user-attachments/assets/caa4a71a-048a-44cc-b6fb-7d31e95f2fd8" width="49%" alt="The airship banks over a river and bridge with Mode 7 set to 3×">
  <br>
  <sub>Narshe in Adaptive widescreen · Airship flight in 3× Mode 7</sub>
</p>

## Get started

The offline Builder turns your own **Final Fantasy III (USA) (Rev 1)** SNES ROM into a standalone Mac app.

1. Unzip the download, open **FFVI Builder.app** and select your [SNES ROM](docs/PLAYER.md#supported-rom).
2. Choose **Original SNES** or add [optional features](docs/PLAYER.md#optional-features) from other editions you own.
3. Click **Choose folder…**, select an empty folder and click **Build game**. Open **Final Fantasy VI.app** to play.

**Updating?** Quit the game, then choose **Load existing game…** → **Rebuild game…**.
[Back up your saves](docs/PLAYER.md#updating-and-saves) first. Advance features use separate slots.

**New in 0.6.66** — The optional [PlayStation movies](docs/PLAYER.md#playstation-movies)
now play with real-time 4× enhancement. Select either movie when building
your game. The filter runs locally and leaves gameplay graphics unchanged.

**Building from source?** The build is byte-exact and needs the exact toolchain in
[Build from source](docs/BUILDING.md). Read its requirements before you start.

## Display and game options

<p align="center">
  <img src="https://github.com/user-attachments/assets/55d38f6c-3dec-46a8-9991-4bb5726d54c8" width="32%" alt="Japanese Final Fantasy VI title artwork on the curved CRT display">
  <img src="https://github.com/user-attachments/assets/00623f4c-4338-4315-80c2-42cc9bc0a7ed" width="32%" alt="Ultros and his stats in the Game Boy Advance Bestiary">
  <img src="https://github.com/user-attachments/assets/32d9fa48-79e6-4260-a00a-93be57f4c119" width="32%" alt="The unlockable Music Player in the original blue menu style">
  <br>
  <sub>Japanese title on CRT · Bestiary · Music Player</sub>
</p>

In [Settings → Graphics](docs/PLAYER.md#graphics), choose **Classic** or **Adaptive widescreen**, then select **Off**, **CRT SDR** or **CRT HDR**.
Both layouts support higher Mode 7 resolutions and blurred field menus with either CRT filter.
Enable **Improved Smoothness** for smoother camera pans, scrolling backgrounds, battle animations and gauges at the original game speed.

| Source edition | Builder options |
| --- | --- |
| [Japanese SNES](docs/PLAYER.md#japanese-snes) | Final Fantasy VI title screen and restored artwork with English text |
| [PlayStation](docs/PLAYER.md#playstation-movies) | Opening and ending movies, selectable separately |
| [Game Boy Advance](docs/PLAYER.md#game-boy-advance) | Dragons’ Den, Soul Shrine, four Espers, new gear, Bestiary and Music Player |
| [Switch Pixel Remaster](docs/PLAYER.md#nintendo-switch) | English translation, arranged soundtrack with a sung Opera, diagonal movement, dash and Sprint Shoes |

[Installation help](docs/PLAYER.md#installation) · [Controls](docs/PLAYER.md#controls) · [Report a bug](https://github.com/DaniPoo999/FF6-Macos/issues) · [Credits and licenses](docs/BUILDING.md#source-and-licenses)

---

**Unofficial prerelease.** Bugs and audiovisual differences remain. This fan project is unaffiliated with Square Enix. No game, ROM or extracted assets are distributed.
