# Atari 2600 (experimental)

A large (IPROG) core for the TRX64 Ultimate. The machine is [MiSTle-Dev A2600Nano](https://github.com/MiSTle-Dev/A2600Nano) (`rtl/`, commit in `rtl/NOTICE`); the board glue and the core’s own app are in `trx/` and `app/`.

It is experimental. There is no console BIOS. No cartridge image is shipped, and none belongs in this repository. Do not add title lists. A report is welcome; a fix is not promised.

This file is the manual. The code is GPL-3.0-or-later (`LICENSE`). `rtl/NOTICE` names the vendored machine.

## Checkout and build

This repository is the core only. It builds when it is checked out at `cores/a2600` inside a TRX64U-MultiCore tree, and that tree is the commit named in `mono/host/FROM`. The host HDL in the bitstream is the copy under `mono/host/`. The TRX64U checkout supplies `cores/common`, `vendor/gideon`, `vendor/icepi`, and `tools/`.

`build.sh` is bash. Run it with `bash`, not `sh`. When `vivado` is not already on `PATH`, the script sources `/opt/Xilinx/Vivado/2024.1/settings64.sh`. Vivado 2024.1 wants `libtinfo.so.5`; on Ubuntu 22.04 the script points that name at `libtinfo.so.6`. Without that install, use the `vivado-env:2024.1` image and run the script inside it from the TRX64U root.

```bash
git clone https://github.com/Jondalar/TRX64U-MultiCore.git
git clone <this-repo> TRX64U-MultiCore/cores/a2600
cd TRX64U-MultiCore
bash cores/a2600/build.sh --checkout-platform
```

```bash
docker run --rm -v "$PWD":/src -w /src vivado-env:2024.1 \
  bash cores/a2600/build.sh --checkout-platform
```

`cores/a2600` is untracked in the TRX64U clone. Without `--checkout-platform`, a HEAD other than the commit in `mono/host/FROM` is an error and that checkout stays where it is. With the flag, `build.sh` detaches the TRX64U tree at that commit when no tracked file is modified. It refuses the switch when `cores/a2600` is tracked, because the checkout would replace this core. Vivado writes its products under `host/build_mono_a2600/` there.

`vendor/gideon` has to be present (`tools/vendor_gideon.sh` in the TRX64U tree). `--app` builds the SDK from that tree and links the Atari app from the package it just packed. The compiler is `riscv32-unknown-elf-gcc` on `PATH`, or an xPack `riscv-none-elf-gcc` under `/opt/xpacks`, which the script exposes under the name the TRX64U makefiles use. GCC 12 and later (the xPack 15.2 install) require `-march=rv32im_zicsr` for the FreeRTOS CSR instructions. The script adds that for the SDK build, and passes the same `-march` into the app link, when the compiler rejects `rv32im`. `--sdk` names a tarball instead of building one.

```bash
bash cores/a2600/build.sh --app
bash cores/a2600/build.sh --pack-cor --bit host/build_mono_a2600/a2600_mono.bit --app-bin dist/a2600.app
```

`--app` writes `dist/a2600.app` in the TRX64U checkout, and the tarball under `dist/sdk/`. After the link it stamps the F8 Build version from `mono/core.toml` and this repo's commit: `0.0.1-dev+<sha>` on a development commit, and `0.0.1` when that commit is tagged `v0.0.1`. `--pack-cor` writes `dist/a2600.cor`.

## Start

Copy `a2600.cor` to the stick (`/SD/cores/a2600.cor`). Start it from the host boot menu. That IPROGs the FPGA; **F8** → `Return to host menu` IPROGs the host back.

The machine stays held until a cartridge is loaded. Open **F3** Library, pick a `.a26`, `.bin` or `.zip`, **RETURN**, `Run`. A zip with one cartridge member loads it; several members open a list. Home slot: `Cartridge`.

The image must be **32 KiB or smaller**. Larger files are refused. Bankswitching is autodetected from the bytes (A2600Nano `detect2600`). The cartridge logic implements 2K, 4K, F8, F6, F4 (those three also with Superchip RAM), FA, FE, E0, 3F, UA, E7, CV, and DPC. Each of these has been run on the board.

## Keys while the menu is closed

The 2600 has no typing keyboard, so the C64 keys are used as console and joystick. They are read only while the core menu is closed. A key that is still down is not repeated.

### Player 1 joystick

| Key | 2600 |
|---|---|
| **W** | up |
| **A** | left |
| **S** | down |
| **D** | right |
| **Space** | fire |

That is port 1, and only while **Software Joystick** is `Keyboard`. There is no keyboard for port 2. A real joystick on the C64 9-pin ports is a separate source and stays live in every mode. **Joystick ports** `Swapped` (F5 Input, or **CTRL**+**J**) exchanges the two ports.

### Console switches

No modifier. These are the number keys **1**–**5** as printed on the C64 keyboard (the same digits on a USB keyboard).

| Key | Switch |
|---|---|
| **1** | Color / Black and white (toggle) |
| **2** | Left difficulty A / B (toggle) |
| **3** | Right difficulty A / B (toggle) |
| **4** | Game select (momentary) |
| **5** | Game reset (momentary) |

**Game reset** is the console’s Reset switch, not a reboot of the core. Home **Reset** (and **CTRL**+**R**) is a cold restart.

Color and difficulty also live on **F5**. Game reset and Game select are Home tasks as well, so they can be pressed with the menu open (the machine is frozen until the menu closes; the gateware holds the switch for 200 ms once the clock runs again).

### Menu and hotkeys

The common core menu: **F1** Home, **F3** Library, **F5** machine, **F7** App, **F8** System. Open or close it with the board Menu button, **F10**, **Scroll Lock**, the USB **Menu** key, or the menu hotkey.

This core uses the console hotkey map: modifier **CTRL** (USB keyboards too).

| Keys | Action |
|---|---|
| **CTRL**+**RESTORE** (USB: **CTRL**+**F12**) | open / close the menu |
| **CTRL**+**+** / **CTRL**+**-** | volume |
| **CTRL**+**R** | cold reset |
| **CTRL**+**J** | swap joystick ports |
| **CTRL**+**P** | picture mode |

**F7** → `Hotkeys` can relearn them. In the open menu, **SHIFT**+**+** / **SHIFT**+**-** change volume.

## Settings (F5)

| Setting | Values (default) | When |
|---|---|---|
| Color | Color, Black and white (Color) | live |
| Left difficulty | A, B (A) | live |
| Right difficulty | A, B (A) | live |
| Controllers (Input tab) | Joystick, Paddles (Joystick) | live |
| Joystick ports (Input tab) | Normal, Swapped (Normal) | live |
| Software Joystick (Input tab) | USB Controller(s), Keyboard, None (Keyboard) | live |
| Pad map (Input tab) | Default, Custom (Default) | live |

`Software Joystick` chooses the one software source written into the host joystick lines. `USB Controller(s)` is the pad service: the first controller is port 1, a second is port 2. `Keyboard` is W A S D and Space on port 1. `None` releases both software ports. Until you choose a value, a plugged-in USB controller selects `USB Controller(s)`, and no controller leaves the row on `Keyboard`. That choice is for the session and is not saved; plugging or unplugging follows the controller. A value you pick is kept. The 9-pin joysticks are OR'd with that word, so they keep working. **Map buttons, pad 1** and **Map buttons, pad 2** on the Input tab learn a controller; `Pad map` `Custom` keeps that map.

`Paddles` is the analog pot path of the 9-pin ports (positions on pins 9 and 5 of each port; the pair’s buttons are the port’s right and left). It is not a proven board path. Leave `Joystick` unless you are testing paddles.

There is no region setting and no PAL/NTSC colour switch.

## Picture and sound

The TIA colour lookup is NTSC. The colour clock is NTSC (28.80 MHz palette, 3.60 MHz TIA). A PAL cartridge still draws its own longer frame (about 50 Hz, up to 288 visible lines) and can play; its hues are the NTSC table, and the clock is about 0.9 % fast for PAL.

The stored frame is 160 colour clocks wide, 8:5 pixel aspect. The app shows 240 NTSC lines or 288 PAL lines, not a 192-line crop.

## Not in this core

- Images larger than 32 KiB (including 64K F0 / EF and Supercharger-size files the detector would otherwise name)
- Video Touch Pad, driving controller, keypad
- A PAL colour table or a PAL master clock
- Save states, tape, or a BIOS
- Two software sources at once (USB controllers and the keyboard are one setting, not both)

## Layout

| Path | What |
|---|---|
| `rtl/` | A2600Nano machine (unmodified except as `rtl/NOTICE` says) |
| `trx/` | board glue: registers, cart window, pots, NCO, pixel writer |
| `app/` | own SDK app: `desc.toml`, `gateware.toml`, `lib/a2600.cc` |
| `mono/` | large-core host copy and `core.toml` |
| `logo/` | 32×32 boot-menu icon (same Fuji mark as the Atari 800 XL) |
| `sim/` | iVerilog / xsim benches; no cartridge images |
