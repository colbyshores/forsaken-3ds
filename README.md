# Forsaken 3DS

A native Nintendo 3DS port of *Forsaken* (Acclaim / Probe, 1998), the
six-degrees-of-freedom tunnel shooter, built on the
[ForsakenX](https://github.com/ForsakenX/forsaken) community source port.

It runs at a mostly steady 60 fps, in stereoscopic 3D, on both Old and New 3DS.

## Features

- **Native citro3d renderer** written for the 3DS GPU, with no OpenGL layer
  in between.
- **Hardware stereoscopic 3D**, with depth set by the 3D slider. Under
  Pause → Options → 3DS Visual Settings (and the same menu on the front-end)
  you can pick a **3D style** — **Deep** (the shipped look) or **Classic**.
  Deep lets what is near stand out in front of the screen; Classic keeps more
  of the world behind it, like looking through a window. There is also a **3D
  depth** from 0 (flat) to 10 (full, the default). The front-end always
  draws in Classic; gameplay uses whatever you picked.
- **800px Mode** (3DS only, off by default): with the option on and the 3D
  slider all the way down, the top screen switches to its 800-column mode and
  draws a single crisp 800×240 picture. It keeps the same 5:3 proportions, so
  nothing is stretched — the pixels are simply twice as tall as they are wide.
  Raising the slider gives stereoscopic 400×240-per-eye 3D back, which makes the
  3D slider the mode selector. The **800px Mode** row is in both 3DS Visual
  Settings menus (the front-end one and Pause → Options → 3DS Visual Settings), is
  remembered on the SD card as `Wide800`. The row is **hidden** on the original
  Old 2DS — the one model that cannot drive the panel at 800 columns — and offered
  on every other 3DS model, New 2DS XL included. PC and Linux builds are
  unaffected.
- **2x AA** (3DS only, off by default): the top screen renders **twice the samples**
  across its 240 lines — 480 instead of 240, per eye or in 800px Mode — and the
  hardware averages each pair into one pixel as it puts the finished frame on the
  panel. Edges stop stair-stepping and the CPU does nothing extra for it; the cost is
  GPU fill, so a heavy level on an Old 3DS can lose frame-rate. The **2x AA** row sits
  next to **800px Mode** in both 3DS Visual Settings menus (the front-end one and
  Pause → Options → 3DS Visual Settings) and is remembered on the SD card as
  `Antialias`. Every 3DS model can do it, the original Old 2DS included, so the row
  is never hidden; if video RAM cannot hold the doubled targets the game runs at 1x
  instead. The bottom screen and its HUD are not supersampled, and PC and Linux
  builds are unaffected.
- **HD textures** from the 4K community pack, compressed to ETC1 with
  Gaussian mipmaps: 512×512 on New 3DS (and Old 3DS with HIMEM), 256×256 on
  a standard Old 3DS install.
- **GPU lighting**: dynamic lights computed per vertex in the vertex shader,
  plus optional per-pixel shine on enemies and pickups and procedural wall
  detail. Both can be toggled under Pause → Options → Visuals.
- **Streamed DSP-ADPCM music** (the original CD soundtrack), decoded by the
  3DS's DSP hardware.
- **Two editions:** the 1998 game, or the Forsaken Remastered content (more
  levels including the N64 ones, new music tracks, N64 enemies and bosses)
  from a Steam copy you own.
- **One CIA for every 3DS**: it detects the console's memory at start-up and
  picks the matching heap and texture set.
- **Remappable controls** (Pause → 3DS Controls), saved on the SD card.
- **Gyroscopic aiming** (3DS): turn the console to aim. Off by
  default; enable **Gyro Aiming** and set **Gyro Speed** (1–10) in the
  same 3DS Controls menu. The gyroscope stays off while the option is
  off, and never steers a menu.

The technical details — renderer, memory, data pipelines, engine changes —
are in [docs/PORT_DETAILS.md](docs/PORT_DETAILS.md).

## Installing

Install `forsaken3ds.cia` with FBI on a 3DS running custom firmware. The game
needs the DSP firmware dump at `sdmc:/3ds/dspfirm.cdc` for sound; if you
haven't made it, run [DSP1](https://github.com/zoogie/DSP1) once, otherwise
the game shows a reminder at start-up.

| Default control | Action |
|---|---|
| Circle Pad | Pitch / yaw |
| A / B | Fire primary / secondary |
| X / Y | Forward / back |
| L / R | Strafe left / right |
| D-pad left / right | Previous / next primary weapon |
| D-pad up / down | Slide vertically |
| ZL / ZR *(New 3DS)* | Turbo / drop mine |
| Select | Rear view *(New 3DS)*, turbo *(Old 3DS)* |
| Start | Pause menu |

### Updates

With the updater built in, the game checks for a newer release when the title
screen appears (the archive.org item
[`forsaken3ds`](https://archive.org/details/forsaken3ds), and the
[GitHub releases](https://github.com/colbyshores/forsaken-3ds/releases) when
archive.org cannot be reached). It never opens a menu by itself: a line at the
bottom of the top screen says an update is waiting, and **Y** opens the
update menu, where **install now** downloads it and installs it over the
installed `.cia` and **restart now** restarts into it. The menu stays locked
while an update is in progress, because a level load would release the
updater and cancel the download or stop the install mid-write.

The updater keeps its settings in `sdmc:/3ds/forsaken/updater.cfg` (seeded on
the first boot, never rewritten afterwards); `checked=0` there turns the check
off. `sdmc:/3ds/forsaken/updater_ca.pem` is the TLS root bundle it rewrites at
every start.

## Building

Requirements: [devkitPro](https://devkitpro.org/wiki/Getting_Started) with
the 3DS toolchain (`3ds-dev`), `citro3d`, `tex3ds`, `3ds-libpng`, `3ds-zlib`
and `3ds-liblua51`; Python 3; `p7zip`, `bchunk` and `ffmpeg` for asset
extraction; `git` and network access once, for the 3DS build's ENet (the
first `make -f Makefile.3ds` fetches ENet 1.3.18 into `tools/enet-build/`
and checks the commit; `make -f Makefile.3ds enet-fetch` does it alone).

The self-updater is a git submodule at
`forsaken_3ds/third_party/3ds-updater`, pinned to the commit
`052751ba` (the same one mdk-sdl uses). Check it out once:

```bash
git submodule update --init --recursive
```

The updater also needs the `3ds-curl` and `3ds-mbedtls` portlibs
(`sudo dkp-pacman -S 3ds-curl 3ds-mbedtls`). Without them, or without the
submodule, the build leaves the updater out and the game is otherwise the
same; a release build refuses to run without it.

**1. Game data** (not included — use a copy you own). Either:

```bash
# the 1998 game, from the disc image (BIN/CUE also gives the CD music)
python3 tools/assets/extract_assets.py "Forsaken (USA).bin"

# or Forsaken Remastered, from the Steam install
python3 tools/assets/extract_remaster_levels.py \
    ~/.steam/steam/steamapps/common/Forsaken\ Remastered/ForsakenEX.kpf
```

**2. HD textures** (optional; without them the game uses the original
textures). Download the
[4K texture pack](https://www.moddb.com/mods/upscaled-forsaken-textures/addons/4k-texture-pack)
to `~/Downloads/4ktexturepack.rar`, then:

```bash
tools/texture/regen_hd_textures_4k.sh
```

**3. Build.**

```bash
make -f Makefile.3ds                      # 1998 edition
make -f Makefile.3ds EDITION=remaster     # Remastered edition
make -f Makefile.3ds tools-fetch          # once, before the first CIA build
make -f Makefile.3ds EDITION=remaster cia # installable CIA
make -f Makefile.3ds release              # all public artifacts, from clean
```

Everything is written to `build/3ds/` (`forsaken3ds.3dsx`, `.cia`, `.elf`,
...). The `.3dsx` runs from the Homebrew Launcher on a New 3DS; on an Old 3DS
the launcher doesn't give it enough memory, so install the CIA. Packaging
details are in
[assets/README.md](assets/README.md).

The repository also builds a PC version (`make`, SDL2 + Vulkan, output
`build/pc/projectx`, run from the repository root) used for development and
comparison.

## Credits

- **Original game:** Probe Entertainment / Acclaim (1998)
- **Forsaken 64:** Iguana Entertainment (1998) — the N64 levels, enemies and
  bosses in the Remastered edition
- **Forsaken Remastered:** Night Dive Studios (2018)
- **Community source port:** [ForsakenX](https://github.com/ForsakenX/forsaken)
- **3DS port:** Colby Shores
- **HD texture source:** the Upscaled Forsaken Textures 4K pack
- **CIA tooling:** 3DSGuy/Project_CTR (`makerom`), carstene1ns/3ds-bannertool
- **Networking:** [ENet](http://enet.bespin.org) by Lee Salzman (MIT license),
  linked into both builds

## License

GNU General Public License, version 2, the same as upstream ForsakenX. See
[`LICENSE`](LICENSE).
