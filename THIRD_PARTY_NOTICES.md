# Third-Party Notices

Keyglow is licensed under the GNU General Public License v3.0 (see [LICENSE](LICENSE)).

## yunzii-b75-tui

Keyglow's YUNZII B75 Pro Max TFT screen protocol implementation (`src/ScreenProtocol.h`,
`src/ScreenProtocol.cpp`) is based on the reverse-engineered wire protocol documentation,
command constants, timing requirements, and hardware findings published by
[hamen/yunzii-b75-tui](https://github.com/hamen/yunzii-b75-tui) under the MIT License
(compatible with GPL-3.0):

```text
MIT License

Copyright (c) 2026 Ivan Morgillo

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Keychron/qmk_firmware (Keychron R3)

Keyglow's Keychron R3 profile (`src/KeyboardProfile.cpp`: USB Product IDs `0x1430`/`0x1432`/`0x1433`,
RGB Matrix effect table `0–24`, per-effect Speed/Color `showIf` rules, and the per-field EEPROM save
workaround in `src/ViaProtocol.cpp`) references Keychron's official QMK firmware repository
[Keychron/qmk_firmware](https://github.com/Keychron/qmk_firmware/tree/2025q3/keyboards/keychron/r3)
(`branch: 2025q3`, Copyright 2025–2026 Keychron, licensed under GNU GPL v2.0 or later, compatible with GPL-3.0).

## YUNZII B75 Pro Max VIA Definition

Keyglow's YUNZII B75 Pro Max RGB Matrix effect table (`0–19`) and VIA Channel 3 value IDs reference
YUNZII's published VIA definition (`YUNZII_B75_PRO_MAX_VIA_V0102_250829.json`, from
`https://www.yunzii.com/pages/software`).
