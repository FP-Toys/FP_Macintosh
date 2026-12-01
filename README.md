# FP_Macintosh

A classic Macintosh (Mac Plus, System 6 and System 7) running on a **Nokia 215 4G** (Unisoc UMS9117, Cortex-A7, 64 MB RAM, 240×320 screen).

> This project is for fun only and is not useful in any way.

<p align="center">
  <img src="phone-macintosh.webp" alt="System 7.0.1 on Nokia 215 4G" height="400">
</p>

Built on [umac](https://github.com/evansm7/umac), a small Mac Plus emulator (68000 CPU via [Musashi](https://github.com/kstenerud/Musashi), 4 MB RAM, disk driver, keyboard and mouse), ported to the phone using the [FPDoom](https://github.com/ilyakurdyukov/fpdoom) bare-metal runtime.

## How it works

The emulator runs bare-metal on the phone's ARM CPU — no operating system, no Android, no Linux. The phone boots via USB using the same loader chain as FPDoom:

```
PC (spd_dump) ──USB──▶ BootROM ──▶ t117_fdl1.bin ──▶ umac.bin
                                                        │
                                                        ▼
                                                  68000 emulation
                                                  Mac Plus ROM → System 6 / 7
```

The ROM and the disk image are read from the PC over USB at startup, and the whole disk is kept in the phone's RAM (max 48 MB). Changes are lost on reboot.

The Mac screen is 320×240, exactly the phone screen, so every Mac pixel is one phone pixel. The emulated Mac runs about 7–9 times faster than a real Mac Plus.

## Running

### What you need

1. A Nokia 215 4G (2024 model) with a USB cable.
2. The **WinUSB driver** for the phone's download mode (`1782:4D00`). If FPDoom already works from this PC, the driver is installed.
3. The release zip from [Releases](../../releases). It includes two bootable disks with the system software Apple released as free downloads:
   - `workdir/disk.img`: System 7.0.1 with the desk accessories (Puzzle, Calculator, Key Caps, Note Pad, Alarm Clock, Scrapbook, Chooser). Starts by default.
   - `workdir/system608.img`: System 6.0.8, faster on a Mac Plus.
4. A **Mac Plus ROM** (v3, 128 KB, checksum `4D1F8172`): copy it to `workdir/rom.bin`. The ROM is not included: it is Apple's copyrighted firmware, never released for free. It can be dumped from a real Mac Plus (e.g. with CopyROM), or found in [macmade/Macintosh-ROMs](https://github.com/macmade/Macintosh-ROMs) (`Mac-Plus.ROM`, rename it to `rom.bin`; the extra bytes after the first 128 KB are ignored). umac does not work with any other ROM.

Other disks work too: any bootable raw image of System 6 or 7 (max 48 MB). Disk Copy 4.2 images are detected and converted automatically.

`tools/mk701.py` builds a 3 MB System 7.0.1 boot disk with the desk accessories (Puzzle, Calculator, Key Caps, Note Pad, Alarm Clock, Scrapbook, Chooser) from the 7.0.1 "Disk Tools" and "Tidbits" floppies. It needs [machfs](https://pypi.org/project/machfs/):

```bash
pip install machfs
python3 tools/mk701.py disk_tools.img tidbits.img workdir/disk.img 3072
```

### Boot

1. Double-click `run_usb_macintosh.bat`. A window says "waiting for the phone".
2. Disconnect the cable, remove and reinsert the battery (don't turn the phone on).
3. Hold `*` and connect the cable.
4. Hold the phone **sideways** (landscape). The screen is rotated, and the arrow keys rotate with it.

The Mac starts in **mouse mode** (yellow square in the top-right corner). Press `*` to switch to keyboard mode (blue square).

Other ROM or disk names (inside `workdir`): `run_usb_macintosh.bat rom.bin system608.img`. `run_usb_macintosh.bat --kbd` starts in keyboard mode.

## Keys

`*` toggles between mouse and keyboard mode. The square in the top-right corner shows the current state:

| Square | Meaning |
|---|---|
| **Yellow** | Mouse mode (default) |
| **Blue** | Keyboard mode |
| **Red** | Mouse button locked down (see below) |
| **White** flash | A key was pressed |

| Key | Mouse mode | Keyboard mode |
|---|---|---|
| Arrows | Move cursor | Move cursor |
| 2, 4, 6, 8 | Move cursor | Digits |
| 1, 3, 7, 9 | Diagonal movement | Digits |
| 5 | Lock / release the mouse button | 5 |
| Center | Click | Click |
| 0 | Double-click | 0 |
| `#` | Switch view (640×480 build only) | Backspace |
| Dial | Tab | Tab |
| Left softkey | Return | Return |
| Right softkey | ⌘. (Cancel) | ⌘. (Cancel) |
| Power + Center | Space | Space |
| Power + Left softkey | ⌘Q (Quit) | ⌘Q (Quit) |
| Power + Right softkey | ⌘W (Close window) | ⌘W (Close window) |
| Power + Dial (1 second) | Exit the emulator | Exit the emulator |

The cursor speeds up while a direction key is held.

### Clicking, menus and dragging

On the classic Mac a menu stays open **only while the mouse button is held down**, and the item under the cursor is chosen when the button is released. A plain click opens the menu and closes it at once. Dragging windows, icons and scroll bars works the same way: press, move, release.

The phone can't hold Center and an arrow at the same time (it is the same physical key), so there are two kinds of click:

- **Center** is a normal click: the button is down only while the key is held. Use it for icons, buttons and the Puzzle tiles.
- **5** locks the button down. The square turns **red**, and the Mac sees the button held while you move the cursor freely. Press **5** again (or Center) to release it, and the square turns back to yellow.

To choose a menu item:

1. Move the cursor to the menu title, e.g. the Apple menu.
2. Press **5**: the menu opens and the square turns red.
3. Move down with **8** or the arrows to the item.
4. Press **5** again: the item is chosen and the menu closes.

To drag a window or an icon: point at it (a window by its title bar), press **5**, move, and press **5** again to drop it.

**0** double-clicks, to open a disk, folder or application.

## RAM disk

`libc_server` opens the ROM and the disk image read-only, and the emulator copies the whole disk into the phone's RAM (max 48 MB). The image on the PC is never modified, and changes are lost on reboot. Loading takes a while, because the whole image goes over USB; the progress is printed in the window.

## Building from source

The port source is in `src/`. It patches [umac](https://github.com/evansm7/umac) and builds on top of [FPDoom](https://github.com/ilyakurdyukov/fpdoom). On macOS with Homebrew LLVM (`brew install llvm lld`) and python3:

```bash
./build.sh
```

The script downloads FPDoom and umac (with Musashi) into `_build/` at pinned commits, applies `src/umac.patch`, builds with clang and lld, and copies `umac.bin` to the top directory.

Settings go to make, e.g. `./build.sh DISP_WIDTH=640 DISP_HEIGHT=480` for a 640×480 Mac screen shown 2:1 in 5 grays (with `#` switching to a 1:1 zoom view around the cursor), or `./build.sh MEMSIZE=2048` for a 2 MB Mac.

## Credits

- [umac](https://github.com/evansm7/umac) by Matt Evans — the Mac Plus emulator (MIT; parts from Basilisk II and Mini vMac, GPLv2)
- [Musashi](https://github.com/kstenerud/Musashi) by Karl Stenerud — 68000 CPU emulator (MIT)
- [FPDoom](https://github.com/ilyakurdyukov/fpdoom) by Ilya Kurdyukov — bare-metal runtime for feature phones (Unlicense)
- [spreadtrum_flash](https://github.com/ilyakurdyukov/spreadtrum_flash) by Ilya Kurdyukov — USB loader tools (Unlicense)
- [machfs](https://pypi.org/project/machfs/) by Elliot Nunn — HFS disk images, used by `tools/mk701.py` (MIT)

## License

Our port code (`src/`, `tools/`, scripts): GPL-3.0 ([`LICENSE`](LICENSE)).
umac and Musashi: MIT. Parts of umac come from Basilisk II and Mini vMac (GPLv2).
FPDoom runtime and loader tools: Unlicense (public domain).
System 6.0.8 and 7.0.1 (in the release zip): © Apple, released by Apple as free downloads.
