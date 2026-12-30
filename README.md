# Keyglow

Native Qt 6 keyboard configurator for the **YUNZII B75 Pro Max** on Linux (KDE Plasma / NixOS), with no browser or proprietary Windows/macOS driver required.

![Keyglow Lighting tab on KDE Plasma](docs/screenshot-lighting.png)

![Keyglow TFT Screen tab on KDE Plasma](docs/screenshot-screen.png)

## Hardware Status

Tested and working on a physical **YUNZII B75 Pro Max** (USB `28e9:31c8`, firmware `1.09`, VIA protocol v12) in **wired USB mode** on KDE Plasma / NixOS:

- **RGB Matrix Lighting (VIA Channel 3)**: Reading current state, live RAM preview, revert, and **Save to Keyboard** (EEPROM persistence verified across keyboard reboot/power cycle).
- **TFT Screen (160×96 RGB565)**: Clock & date sync, display page switching, custom still picture upload, and animated GIF upload (GIF transfers take ~1.5–1.8 s per frame plus a 3 s flash pause every 16 frames due to firmware-mandated flash-write delays).
- **Not yet implemented**: Key remapping and wireless modes (2.4 GHz / Bluetooth).

## Features (Wired USB Mode)

Keyglow dynamically discovers the keyboard's VIA Raw HID interface over sysfs (USB `28e9:31c8`, usage page `0xFF60`, usage `0x61`, 64-byte input/output reports) and runs all HID I/O off the UI thread.

### Lighting Tab (RGB Matrix · VIA Channel 3)
Matches YUNZII's official VIA definition (`YUNZII_B75_PRO_MAX_VIA_V0102_250829.json`):
- **Effect** (`0–19`, All Off through Solid Splash)
- **Brightness** (`0–255`)
- **Effect Speed** (`0–255`, disabled when Effect is `All Off`)
- **Color** (QMK Hue `0–255` and Saturation `0–255`, with native color picker and quick presets; disabled when Effect is `All Off`)
- **Live preview vs. explicit save**: adjustments send VIA `id_custom_set_value` (`0x07`, channel `3`) for immediate RAM preview, **Revert** restores the last loaded/saved state, and **Save to Keyboard** sends VIA `id_custom_save` (`0x09`, channel `3`) to persist to EEPROM.

### TFT Screen Tab (160×96 Color Display · RGB565)
Uses the same wired `0xFF60 / 0x61` Raw HID interface with strictly whitelisted screen opcodes (`0x40`, `0x41`, `0x42`; bootloader/DFU opcodes `0xB0–0xB7` are never emitted):
- **Sync Clock & Date**: pushes current local time and date to the keyboard's RTC.
- **Display Page Switching**: switch between **Home**, **Picture**, and **GIF** pages.
- **Picture Upload & Clear**: decode PNG/JPEG/BMP/WebP images, fit via **Contain** or **Fill** into 160×96 RGB565 big-endian with an offline pixel-accurate preview, upload with progress + cancel, or clear the stored picture.
- **GIF Upload & Clear**: decode animated GIFs (mode 1, up to 160 frames, auto-subsampled if longer), preview animation live at configurable `1–60 FPS`, upload with required firmware flash pauses + cancel, or clear the stored GIF.

## Hardware Mode & Device Permissions

Connect the keyboard in **wired USB mode**. Keep the GUI unprivileged—do not run Keyglow as root.

Only USB interface `01` (the VIA Raw HID interface, usage page `0xFF60`, usage `0x61`) should be granted desktop-session access. Interfaces `00` (boot keyboard), `02` (mouse/consumer/NKRO), and `03` (vendor `0xFF31`) remain root-only.

### Reusable NixOS Module (Recommended)

This repository includes a flake-free NixOS module at [`nix/udev.nix`](nix/udev.nix) that installs [`udev/70-keyglow.rules`](udev/70-keyglow.rules) via `services.udev.packages`:

```nix
{
  imports = [
    /path/to/Keyglow/nix/udev.nix
  ];
}
```

> **Why `services.udev.packages` instead of `services.udev.extraRules`?**
> On NixOS, `services.udev.extraRules` renders as `99-local.rules`, which runs *after* systemd's `73-seat-late.rules` processes `TAG+="uaccess"`. Installing `70-keyglow.rules` via `services.udev.packages` ensures it runs after `60-persistent-hidraw.rules` (which populates `ID_USB_*`) and before `73-seat-late.rules` (which applies the session ACL) across any `hidraw*` renumbering on reconnect.

### Standard Linux / Temporary Session Rule

For non-NixOS distributions (install permanently to `/etc/udev/rules.d/70-keyglow.rules`) or temporary session testing (`/run/udev/rules.d/70-keyglow.rules`):

```bash
sudo install -Dm644 udev/70-keyglow.rules /run/udev/rules.d/70-keyglow.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=hidraw
```

Verify access (no root required):

```bash
getfacl /dev/hidraw* 2>/dev/null | grep -B1 -A4 'user:'
```

## Build & Launch

### Development shell (Classic Flake-Free Nix)

```bash
nix-shell --run "cmake -S . -B build -G Ninja && cmake --build build"
nix-shell --run "./build/keyglow"
```

### Nix package build (`nix-build`)

```bash
nix-build
./result/bin/keyglow
```

### AppImage (GitHub Actions)

GitHub Actions automatically builds `x86_64` and `aarch64` AppImages (with bundled Qt 6, Wayland/XCB, image format plugins, `SHA256SUMS`, and `70-keyglow.rules`) on every push to `master` and attaches them to GitHub Releases on `v*` tags:

```bash
chmod +x Keyglow-*.AppImage
./Keyglow-*.AppImage              # standard Linux distros
appimage-run ./Keyglow-*.AppImage # NixOS
```

### CLI Options

```bash
# Launch directly on the Lighting or TFT Screen tab
./build/keyglow --tab lighting
./build/keyglow --tab screen

# Discover VIA interface, check permissions, and print current VIA version & RGB Matrix state
./build/keyglow --smoke-test

# Run a reversible RAM-only lighting write, readback, and restore test (does not write EEPROM)
./build/keyglow --verify-lighting

# Verify TFT screen framing, checksums, offsets, and RGB565 encoding offline
./build/keyglow --verify-screen-protocol

# Sync the keyboard's TFT clock and date to current local system time
./build/keyglow --sync-clock
```

## Protocol & Firmware Notes

- **VIA channel 3 (`id_qmk_rgb_matrix_channel`)**: Brightness (`3, 1`), Effect (`3, 2`), Effect Speed (`3, 3`), Color (`3, 4` as `[hue, saturation]`).
- **Brightness quantization quirk**: The B75 Pro Max firmware applies QMK `scale8(v, 255)` (`(v * 255) >> 8`) when writing brightness via VIA `0x07 0x03 0x01`, so any written brightness `v >= 1` reads back as `v - 1` (max `254` over VIA). Keyglow preserves the raw `0–255` wire values without silently mutating them.
- **Channel 2 (`id_qmk_rgblight_channel`)**: Responds to read-only VIA queries on hardware, likely corresponding to the keyboard's secondary/accent lighting (`Rgblight` custom keycodes), but is omitted from YUNZII's official VIA JSON menus and therefore not written by Keyglow until its effect table and ranges are documented.
- **TFT Screen protocol (`0x40`/`0x41`/`0x42`)**: Shares the `0xFF60 / 0x61` interface. Every 64-byte outbound report carries a 16-bit LE additive checksum at bytes `4–5` and receives a 64-byte ACK identical except byte `6` (`0x00 -> 0x55`). Firmware 1.09 displays `00` instead of `12` at midnight/noon in its built-in 12-hour clock rendering (a device firmware quirk present in YUNZII's own web tool as well).

## Acknowledgments

- **[hamen/yunzii-b75-tui](https://github.com/hamen/yunzii-b75-tui)** by Ivan Morgillo (MIT License): Keyglow's TFT screen protocol implementation (`src/ScreenProtocol.h`, `src/ScreenProtocol.cpp`) is based directly on the reverse-engineered B75 Pro Max protocol specification (`PROTOCOL.md`, `fields.json`), command payloads, chunking layout, and flash timing documentation from that project. See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for the full MIT copyright and permission notice.
- **[antenore/yunzii-b75-pro-max-clock](https://github.com/antenore/yunzii-b75-pro-max-clock)** by Antenore Gatta: Early Linux `hidraw` reference confirming the B75 Pro Max clock-sync channel.
- **QMK / VIA** and YUNZII's published `YUNZII_B75_PRO_MAX_VIA_V0102_250829.json` definition for RGB Matrix lighting channels and effect indices.

## License

Keyglow is licensed under the **GNU General Public License v3.0** (`GPL-3.0-only`). See [`LICENSE`](LICENSE) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for details.
