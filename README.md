# CP-9971 IP-Phone Arcade

> **Disclaimer:** Unofficial community hobby project. Not affiliated with, endorsed by, or connected to Cisco Systems, Inc., Nintendo Co., Ltd., or id Software LLC (DOOM). All trademarks belong to their respective owners. No copyrighted ROMs or WAD files are included in this repository.

A standalone, **100% offline native gaming console** for **Cisco CP-9971** IP phones (ARMv6, Linux `2.6.18`, 640×480 32-bit framebuffer). Everything compiles into two tiny, statically linked musl ARMv6 binaries (`~198 KiB` for the Arcade + 18 built-in games, `~200 KiB` for the optional Game Boy / Game Boy Color emulator) with zero external server or VM required at runtime.

![CP-9971 IP-Phone Arcade Main Menu](docs/menu.png)

## Prerequisites

Before building or installing CP-9971 IP-Phone Arcade, make sure you meet both the **phone** and **build host** requirements:

### Target Phone Requirements
- **Hardware:** Cisco Unified IP Phone **CP-9971** (ARMv6 / ARM1136, 640×480 32-bit `/dev/fb1`, Raven keypad `/dev/input/keypad0`, touchscreen `/dev/input/touchscreen0`).
- **Firmware with Linux Shell Access:** Tested on SIP firmware **`sip9971.9-2-1`** (Linux kernel `2.6.18_pro500`). Newer firmware versions (such as `9.4(2)SR4-1`) remove the Linux shell account and only expose a restricted `debugsh` console, so downgrading to a compatible firmware in an isolated lab VLAN is required if your phone is on a newer build.
- **Provisioning Environment (Setup Only):** A local DHCP (Option 150) + TFTP server in an **isolated lab network / VLAN** to serve `SEP<MAC>.cnf.xml` (needed once to enable temporary SSH access for installation and to add the **Applications → CP-9971 Arcade** menu entry; afterwards the phone runs completely offline with SSH/Web disabled).
- **On-Phone Storage & Services:**
  - Writable flash partition `/mnt/flash2` with at least **~450 KiB free** for `arcade` + `gbc` (plus space for your own optional ROMs and saves; a typical `.gbc.xz` ROM takes 90–900 KiB).
  - Stock `xinetd` daemon reading `/usr/local/etc/` (used strictly on `127.0.0.1:8096`).
- **Optional User-Supplied Content:** Your own legally obtained `.gb`/`.gbc`/`.gbc.xz` ROMs (placed in `/mnt/flash2/gb/`) and/or an existing local Freedoom launcher on `127.0.0.1:8095`.

### Build Host Requirements
- **OS:** Linux (tested on Debian 13 x86_64).
- **Toolchain & Tools:**
  - `gcc-arm-linux-gnueabi` & `binutils-arm-linux-gnueabi` (tested with GCC 14)
  - Unpacked Debian `armel` **`musl-dev`** sysroot (`MUSL_ROOT`, tested with musl 1.2.5) — required because modern glibc binaries target Linux ≥ 3.2 and will not run on the CP-9971's Linux `2.6.18` kernel
  - `qemu-user` (`qemu-arm` supporting `-cpu arm1136`) for automated ARMv6 test execution
  - `bash`, GNU `tar`, `gzip`, and `python3` (standard library including `lzma`)
- **Local Test Ports:** Integration tests bind strictly to loopback (`127.0.0.1:8095` TCP, an ephemeral local TCP port, and `127.0.0.1:20480` UDP).

## Features

- **18 Built-in Native C11 Games** packed into a single ~198 KiB static ARMv6 binary (zero external assets, procedural graphics & synthesized sound):
  - **Arcade & Action:** *Cable Worm* (Snake), *Pulse Duel* (Pong), *Color Drop* (Falling Color Blocks), *Prism Break* (Breakout), *Nova Guard* (Space Shooter), *Chomper* (Pac-Man style), *River Rush* (Frogger style), *Turbo Lane* (OutRun-style Racer), *Astro Rock* (Asteroids style)
  - **Puzzle & Strategy:** *Minesweeper*, *2048 Fusion*, *DTMF Echo* (DTMF Memory), *Box Pusher* (Sokoban, 12 levels), *Mini Chess* (8×8 Chess with native 2-ply Alpha-Beta CPU)
  - **Homelab / IT Specials:** *Cable Chaos* (6×6 network pipe puzzle), *Packet Loss* (firewall maze), *Helpdesk* (9-rack SLA panic), *Server Room* (3D Raycaster)
- **Dynamic Game Boy / Game Boy Color Launcher (`gbc/`):**
  - Drop up to **8** user-supplied `.gb`, `.gbc`, `.gb.xz`, `.gbc.xz`, `.gb.gz`, or `.gbc.gz` regular files (filename `< 64` bytes) into `/mnt/flash2/gb/` and CP-9971 Arcade automatically discovers them in alphabetical order on Page 1.
  - Built on **gnuboy** (GPL-2.0) + **XZ Embedded** with 3× integer scaling (`480×432` centered in `640×480`), clean dark borders without on-screen overlay buttons, dirty-row rendering, light auto-frameskip, CGB H-Blank HDMA & MBC5 bank-0 fixes, atomic `.sav`/`.rtc` persistence, collision-safe save naming, and PackBits-RLE quick save states (`.st`).
- **Optional Local Freedoom Handoff (Tile 1):**
  - Tile 1 cleanly hands off `/dev/fb1`, `/dev/input/keypad0`, and audio to an optional local Freedoom launcher listening on `127.0.0.1:8095` (`/music`, `/sound`, `/silent` + lock file `/mnt/flash2/freedoom/guard`, options written to `/tmp/cp9971-arcade/doom-opts`).
  - No Freedoom launcher, binary, or WAD is bundled here; without it, Tile 1 shows a friendly error dialog and all 18 built-in games plus the GBC emulator work completely standalone.
- **Native CP-9971 Hardware Integration:**
  - **Framebuffer (`/dev/fb1`):** 640×480×32 full-frame repaint prevents phone UI bleed-through; parent guard process restores the original phone UI byte-for-byte on exit or crash.
  - **Touchscreen (`/dev/input/touchscreen0`):** Native parser for the phone's factory-calibrated 20-byte `TsSample` driver packets (`640×480`) for menu navigation, options, and touch-friendly games (*Minesweeper*, *Mini Chess*, *Cable Chaos*, *Helpdesk*, *DTMF Echo*) — without cluttered on-screen overlay buttons.
  - **Hardware Volume & Mute Keys:** Physical Volume Up (`0x021e`), Volume Down (`0x021f`), and Microphone Mute (`0x022a`) work live across Arcade and GBC, syncing volume through a `0700`-protected `/tmp/cp9971-arcade/arcade.vol` (skipped in `/silent` mode so silent launches never overwrite saved volume).
  - **Real Phone LEDs (`/dev/led1`):** Red Microphone Mute LED (`led 30`), MWI flash (`led 33`) on new high score, and Line LED (`led 9`) for win, game-over, and GBC turbo feedback.
  - **Handset Boss-Key (`/dev/input/hookswitch0`):** Lifting the handset automatically pauses running Arcade & GBC games; replacing it resumes.
  - **Local Loopback Audio:** 8 kHz G.711 µ-Law RTP audio streamed locally to `127.0.0.1:20480` via the phone's native `RTPRx` XML trigger.

![Sample Games](docs/games.png)

## Unified Two-Handed Controls

Left hand on the physical **D-Pad**, right hand on the **numeric keypad**:

| Key | Arcade & Built-in Games | Settings (`#`) | Game Boy / GBC |
|---|---|---|---|
| **D-Pad** | Move / Navigate | Up/Down: Row, Left/Right: Value | D-Pad |
| **OK** | Primary Action / Start | Activate / Cycle | **A** |
| **Back** (next to D-Pad) | Secondary Action (Flag / Undo / Cancel / Nova / Warp) / Resume Pause / Back in submenus | Back to Menu | **B** |
| **6 / 5** | `5` = Primary Action | `6` = Value +, `5` = Activate | **A** |
| **4** | Left (keypad) | Value − | **B** |
| **2 / 8** | Up / Down (keypad) | Row Up / Down | – |
| **9** | Drop / Restart (game-specific) | – | **Start** |
| **7** | Secondary Action (alt to Back) | – | **Select** |
| **1 / 3** | Menu shortcut | – | `1` = Load State, `3` = Turbo |
| **#** | Pause / Open Settings | Back to Menu | **Save State** (+ SRAM) |
| **`*`** | Back to Menu (in Menu: Quit) | Back to Menu | Save & Return to Arcade |
| **Red Handset** | Quit Arcade completely | Quit Arcade completely | Save & Return to Arcade |
| **0** | Toggle FPS counter | Toggle FPS counter | Toggle FPS counter |
| **Vol+ / Vol− / Mute** | Live volume + red Mute LED | Live volume + Mute LED | Live volume + Mute LED |

## Building from Source

```sh
# Build, verify reproducibility, and run all ARM1136 QEMU tests for CP-9971 Arcade
MUSL_ROOT=/path/to/armel-musl-sysroot bash tools/build.sh

# Build, verify reproducibility, and run ARM1136 QEMU tests for the GBC emulator
MUSL_ROOT=/path/to/armel-musl-sysroot bash tools/build_gbc.sh
```

Both scripts build each binary twice and assert byte-identical output, verify `Tag_CPU_arch: v6`, `-mno-unaligned-access`, and full static linking (`musl`), and execute automated unit + QEMU ARM1136 tests.

## Deploying to a CP-9971

1. Copy the compiled binaries to the phone:
   - `dist/arcade` + `deploy/run-xml` → `/mnt/flash2/arcade/` (`chmod 755`)
   - `dist/gbc` → `/mnt/flash2/gb/` (`chmod 755`)
   - Optional: place up to 8 of your own `.gb`/`.gbc`/`.gbc.xz` regular ROM files (`< 64` bytes filename) in `/mnt/flash2/gb/`.
2. Install the loopback `xinetd` service:
   - Copy `deploy/arcade.xinetd` to `/usr/local/etc/arcade` (binds strictly to `127.0.0.1:8096`).
3. Add the Applications menu entry from `deploy/sep-snippet.xml` to your phone's `SEP<MAC>.cnf.xml` (`http://127.0.0.1:8096/hub`), then restore `<sshAccess>1</sshAccess>` and `<webAccess>1</webAccess>` to lock the phone back down.
4. Launch via **Applications → CP-9971 Arcade** on the phone.

## Licensing & Credits

- **CP-9971 IP-Phone Arcade** (`src/`, `tests/`, `tools/`, `deploy/`, `docs/`, `gbc/test_gbc.py`): **MIT License** — see [LICENSE](LICENSE).
- **Game Boy / GBC Emulator** (`gbc/core/`, `gbc/cp9971_sys.c`): Derived from [rofl0r/gnuboy](https://github.com/rofl0r/gnuboy), licensed under **GPL-2.0-only** — see [gbc/core/COPYING](gbc/core/COPYING). If you distribute compiled `gbc` binaries, you must include the GPL-2.0 license text (`dist/GBC-GPL-2.0.txt`) and provide corresponding complete source code.
  - Bundled inside `gbc/core/`: `miniz` by Rich Geldreich (MIT / Public Domain) and `inflate.c` (Public Domain).
- **XZ Decompressor** (`gbc/core/xz/`): **XZ Embedded** by Lasse Collin and Igor Pavlov — Public Domain.
- Hardware reference & inspiration: [dennishilk/cisco9951-doom](https://github.com/dennishilk/cisco9951-doom) and [Cisco Unified IP Phone Services Application Development Notes](https://www.cisco.com/en/US/docs/voice_ip_comm/cuipph/all_models/xsi/9_1_1/xsidevguide911.pdf#page=73).
