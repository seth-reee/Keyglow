# Keyglow

Native Qt 6 keyboard configurator for QMK/VIA keyboards on Linux (KDE Plasma / NixOS), with no browser or proprietary Windows/macOS driver required.

![Keyglow Lighting tab on KDE Plasma (YUNZII B75 Pro Max)](docs/screenshot-lighting.png)

![Keyglow TFT Screen tab on KDE Plasma (YUNZII B75 Pro Max)](docs/screenshot-screen.png)

## Supported Hardware

Tested and working on physical hardware in **wired USB mode** on KDE Plasma / NixOS:

- **YUNZII B75 Pro Max** (`28e9:31c8`, firmware `1.09`, VIA v12, 64-byte reports):
  - **RGB Matrix Lighting (VIA Channel 3)**: 20 effects (`0–19`), live RAM preview, revert, and **Save to Keyboard** (EEPROM persistence verified across keyboard reboot/power cycle).
  - **TFT Screen (160×96 RGB565)**: Clock & date sync, display page switching, custom still picture upload, and animated GIF upload (GIF transfers take ~1.5–1.8 s per frame plus a 3 s flash pause every 16 frames due to firmware-mandated flash-write delays).
- **Keychron R3 Retro** (`3434:1430` ANSI RGB, plus `1431`/`1432`/`1433` variants, VIA v12, 32-byte reports):
  - **RGB Matrix Lighting (VIA Channel 3)**: 25 effects (`0–24`, `None` through `Mix RGB`), per-effect Speed/Color rules from Keychron's official `Keychron/qmk_firmware` (`2025q3`) VIA definition, live RAM preview, revert, and **Save to Keyboard** (with per-field EEPROM save workaround).
  - **TFT Screen tab** is automatically hidden on keyboards without a display.
- **Multi-keyboard switching**: When multiple supported keyboards are connected simultaneously, a header dropdown lets you switch between them live.
- **Not yet implemented**: Key remapping and wireless modes (2.4 GHz / Bluetooth).

## Features (Wired USB Mode)

Keyglow dynamically discovers all connected supported VIA Raw HID interfaces over sysfs (usage page `0xFF60`, usage `0x61`, adapting automatically to 32-byte or 64-byte reports) and runs all HID I/O off the UI thread.

### Lighting Tab (RGB Matrix · VIA Channel 3)
- **Effect**: Profile-driven effect list (`0–19` on YUNZII B75 Pro Max; `0–24` on Keychron R3).
- **Brightness** (`0–255`) and **Effect Speed** (`0–255`, enabled per profile/effect rules).
- **Color**: QMK Hue (`0–255`) and Saturation (`0–255`), native KDE color picker, and quick presets (enabled per profile/effect rules).
- **Live preview vs. explicit save**: Adjustments send VIA `id_custom_set_value` (`0x07`, channel `3`) for immediate RAM preview, **Revert** restores the last loaded/saved state, and **Save to Keyboard** sends VIA `id_custom_save` (`0x09`, channel `3`) to persist to EEPROM.

### TFT Screen Tab (YUNZII B75 Pro Max · 160×96 Color Display · RGB565)
Uses the same wired `0xFF60 / 0x61` Raw HID interface with strictly whitelisted screen opcodes (`0x40`, `0x41`, `0x42`; bootloader/DFU opcodes `0xB0–0xB7` are never emitted):
- **Sync Clock & Date**: Pushes current local time and date to the keyboard's RTC.
- **Display Page Switching**: Switch between **Home**, **Picture**, and **GIF** pages.
- **Picture Upload & Clear**: Decode PNG/JPEG/BMP/WebP images, fit via **Contain** or **Fill** into 160×96 RGB565 big-endian with an offline pixel-accurate preview, upload with progress + cancel, or clear the stored picture.
- **GIF Upload & Clear**: Decode animated GIFs (mode 1, up to 160 frames, auto-subsampled if longer), preview animation live at configurable `1–60 FPS`, upload with required firmware flash pauses + cancel, or clear the stored GIF.

## Hardware Mode & Device Permissions

Connect your keyboard in **wired USB mode**. Keep the GUI unprivileged—do not run Keyglow as root.

Only USB interface `01` (the VIA Raw HID interface, usage page `0xFF60`, usage `0x61`) is granted desktop-session access (`TAG+="uaccess"`). Boot keyboard (`if00`), mouse/consumer/NKRO (`if02`), and vendor (`if03`) interfaces remain root-only.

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

For non-NixOS distributions (install permanently to `/etc/udev/rules.d/70-keyglow.rules`) or temporary session testing:

```bash
sudo install -Dm644 udev/70-keyglow.rules /etc/udev/rules.d/70-keyglow.rules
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

### AppImage (GitHub Releases & Actions)

GitHub Actions automatically builds `x86_64` and `aarch64` AppImages (with bundled Qt 6, native Wayland + XCB plugins, KDE Plasma color-scheme support, XDG Desktop Portal dialogs, image format plugins, `SHA256SUMS`, and `70-keyglow.rules`) on every push to `master` and publishes them to GitHub Releases on `v*` tags:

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

# Discover all supported keyboards, check permissions, and print VIA version & RGB Matrix state
./build/keyglow --smoke-test

# Target a specific keyboard when multiple are connected
./build/keyglow --device /dev/hidraw2 --verify-lighting

# Run a reversible RAM-only lighting write, readback, and restore test (does not write EEPROM)
./build/keyglow --verify-lighting

# Verify TFT screen framing, checksums, offsets, and RGB565 encoding offline
./build/keyglow --verify-screen-protocol

# Sync the keyboard's TFT clock and date to current local system time (YUNZII B75 Pro Max)
./build/keyglow --sync-clock
```

## Protocol & Firmware Notes

- **VIA channel 3 (`id_qmk_rgb_matrix_channel`)**: Brightness (`3, 1`), Effect (`3, 2`), Effect Speed (`3, 3`), Color (`3, 4` as `[hue, saturation]`).
- **Brightness quantization quirk**: Both the YUNZII B75 Pro Max and Keychron R3 apply QMK `scale8(v, 255)` (`(v * 255) >> 8`) when writing brightness via VIA `0x07 0x03 0x01`, so any written brightness `v >= 1` reads back as `v - 1` (max `254` over VIA). Keyglow preserves the raw `0–255` wire values without silently mutating them.
- **Keychron R3 firmware quirks**:
  - **Inter-command pacing**: Sending multiple `0x07` RGB Matrix writes back-to-back immediately after changing an effect drops intermediate brightness/speed updates unless paced (~10 ms between writes), which Keyglow handles automatically.
  - **EEPROM save mask bug**: Keychron's `2025q3` `via_qmk_rgb_matrix_save()` checks `rgb_matrix_value_id_mask == (1 << id)` instead of `&`, so saving after modifying multiple fields in RAM writes nothing to EEPROM. Keyglow works around this on Keychron R3 by clearing the mask and saving each field individually (`set -> save` per field).
- **YUNZII B75 Pro Max Channel 2 (`id_qmk_rgblight_channel`)**: Responds to read-only VIA queries on hardware, likely corresponding to secondary/accent lighting (`Rgblight` custom keycodes), but is omitted from YUNZII's official VIA JSON menus and therefore not written by Keyglow until its effect table and ranges are documented.
- **YUNZII B75 Pro Max TFT Screen protocol (`0x40`/`0x41`/`0x42`)**: Shares the `0xFF60 / 0x61` interface. Every 64-byte outbound report carries a 16-bit LE additive checksum at bytes `4–5` and receives a 64-byte ACK identical except byte `6` (`0x00 -> 0x55`). Firmware 1.09 displays `00` instead of `12` at midnight/noon in its built-in 12-hour clock rendering (a device firmware quirk present in YUNZII's own web tool as well).

## Acknowledgments

- **[hamen/yunzii-b75-tui](https://github.com/hamen/yunzii-b75-tui)** by Ivan Morgillo (MIT License): Keyglow's TFT screen protocol implementation (`src/ScreenProtocol.h`, `src/ScreenProtocol.cpp`) is based directly on the reverse-engineered B75 Pro Max protocol specification (`PROTOCOL.md`, `fields.json`), command payloads, chunking layout, and flash timing documentation from that project. See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for the full MIT copyright and permission notice.
- **[Keychron/qmk_firmware](https://github.com/Keychron/qmk_firmware/tree/2025q3/keyboards/keychron/r3)** by Keychron (GPL-2.0-or-later): Official Keychron R3 QMK firmware and VIA JSON definition (`r3_ansi_rgb.json`) used for USB PIDs, the 25-effect RGB Matrix table, per-effect Speed/Color rules, and diagnosing the `via_qmk_rgb_matrix_save()` mask quirk.
- **[antenore/yunzii-b75-pro-max-clock](https://github.com/antenore/yunzii-b75-pro-max-clock)** by Antenore Gatta: Early Linux `hidraw` reference confirming the B75 Pro Max clock-sync channel.
- **QMK / VIA** and YUNZII's published `YUNZII_B75_PRO_MAX_VIA_V0102_250829.json` definition for RGB Matrix lighting channels and effect indices.

## License

Keyglow is licensed under the **GNU General Public License v3.0** (`GPL-3.0-only`). See [`LICENSE`](LICENSE) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for details.
