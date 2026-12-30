# Bakugan Battle Brawlers for PC

Bakugan Battle Brawlers, the Xbox 360 game, running natively on Windows. The game's own code is statically recompiled with
[ReXGlue](https://github.com/rexglue/rexglue-sdk) and drawn by [ReGPU](third_party/ReGPU) on Direct3D 12.

![A battle in Bakugan Battle Brawlers on PC](docs/img/battle.jpg)

## Play it

**[Download the ready build and see how to play](https://nobkonline.com/bakugan/how-to-play/)** (Windows 10 / 11).
The same file is under [Releases](https://github.com/ChunchunQ/bakugan-pc/releases).

**You need your own Bakugan Battle Brawlers disc for Xbox 360** (USA) and a legal copy made from it. This project contains no game
files. Please do not ask for them here.

The ready build is the whole port: online battles, the settings panel (F1), Turkish texts and automatic updates. **This repository is the
port without those parts**, so what you build from it runs offline: Story, Battle Arena for up to four players on one PC, Tutorial and
My Room.

## What it does

- **Online multiplayer, which the game never had** (in the ready build): 1 on 1 and 2 on 2 battles through
  [NOBK Online](https://nobkonline.com/bakugan/). ONLINE is a row of the game's own main menu, with ranked quick matches, rooms with a
  code, invitations for friends and a ranking. An account is free.
- Real 60 FPS, up to 240. The game moves in 30 steps a second and still does, so its speed and rules are unchanged; ReGPU draws the
  pictures between the steps from the game's own geometry.
- Up to 4K. The 3D scene is drawn at full width instead of the console's 1120 x 584.
- 21:9 and 32:9 fill the whole screen, with the HUD in the middle.
- NVIDIA DLSS, DLAA and DLSS 5 neural rendering, AMD FSR, MSAA and anisotropic filtering.
- PlayStation buttons or your keyboard keys in the game's own menus and battles.
- A loading screen that could wait for ever on a PC no longer does.

The ONLINE screen of the ready build:

![The ONLINE screen: 1 on 1 and 2 on 2](docs/img/online.jpg)

In a battle, straight from the game in 4K:

| | |
|---|---|
| ![Aiming](docs/img/play_1.jpg) | ![A throw](docs/img/play_2.jpg) |
| ![A Bakugan opens](docs/img/play_3.jpg) | ![Two on one card](docs/img/play_4.jpg) |

DLSS 5 off and on, the same frame:

![DLSS 5 off and on](docs/img/dlss5.jpg)

A 21:9 screen:

![21:9](docs/img/wide.jpg)

| | |
|---|---|
| ![Title](docs/img/title.jpg) | ![Main menu in the ready build](docs/img/main_menu.jpg) |
| ![Julie](docs/img/close_up.jpg) | ![The settings panel of the ready build](docs/img/f1_panel.jpg) |

## Build it

See [BUILDING.md](BUILDING.md).

| Path | What |
|---|---|
| `src/` | the app and the game fixes; `src/offline/` paths and settings |
| `config/`, `bakugan_manifest.toml` | ReXGlue codegen configuration |
| `regpu/` | the renderer plugin for this game: boot screen, shader finder, the pictures between the steps, button icons |
| `third_party/ReGPU/` | ReGPU (Direct3D 12) with the changes the port needs |
| `tools/` | build scripts and a disc image extractor |

Settings are in `bakugan.toml` beside `bakugan.exe`, for example:

```toml
bakugan_render = "auto"          # auto, 720p, 1080p, 1440p, 4k
bakugan_fps = 60                 # 30, 60, 120, 144, 165, 180, 240
bakugan_wide = "full"            # full, 16:9
bakugan_language = "en"          # en, de, fr, es, it, nl, sv
bakugan_button_icons = "auto"    # auto (your keys when the keyboard plays), xbox, ps, kb
bakugan_msaa = 1                 # 1, 2, 4, 8
bakugan_upscaler = "off"         # off, dlaa, dlss_quality, dlss_balanced, dlss_performance, fsr_native, fsr_quality, ...
bakugan_neural = "off"           # DLSS 5: off, on (fast), full; needs NVIDIA's nvngx_dlssnr.dll beside the exe and an RTX card
```

## Credits and licences

- This port: MIT ([LICENSE](LICENSE)).
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), BSD. ReGPU, MIT. The glue in `regpu/` builds on Glue2GPU, MIT.
- Licence texts: [docs/licenses](docs/licenses).

Bakugan and Bakugan Battle Brawlers are trademarks of Spin Master Ltd. and Sega Toys. The game was published by Activision. This project
is not affiliated with or endorsed by any of them.
