// SPDX-License-Identifier: GPL-3.0-only
//
// Keyboard lighting profiles derived from vendor VIA definitions:
//   - YUNZII B75 Pro Max: YUNZII_B75_PRO_MAX_VIA_V0102_250829.json (yunzii.com/pages/software)
//   - Keychron R3 Retro:  Keychron/qmk_firmware (branch 2025q3, keyboards/keychron/r3/via_json/r3_ansi_rgb.json)
//                         Copyright (c) 2025 ~ 2026 Keychron (GPL-2.0-or-later)
// See THIRD_PARTY_NOTICES.md for full attribution and license notices.

#include "KeyboardProfile.h"

namespace keyglow {

namespace {

bool yunziiSpeedEnabled(uint8_t effectId) {
    return effectId != 0;
}

bool yunziiColorEnabled(uint8_t effectId) {
    return effectId != 0;
}

// Exact showIf predicates from Keychron/qmk_firmware (2025q3)
// keyboards/keychron/r3/via_json/r3_ansi_rgb.json
bool keychronR3SpeedEnabled(uint8_t effectId) {
    return effectId > 1 && effectId < 23;
}

bool keychronR3ColorEnabled(uint8_t effectId) {
    return (effectId >= 1 && effectId <= 3)
           || (effectId >= 18 && effectId <= 20)
           || effectId == 22;
}

QVector<KeyboardProfile> buildProfiles() {
    KeyboardProfile b75;
    b75.model = KeyboardModel::YunziiB75ProMax;
    b75.id = QStringLiteral("yunzii-b75-pro-max");
    b75.displayName = QStringLiteral("YUNZII B75 Pro Max");
    b75.vendorId = 0x28E9;
    b75.productIds = {0x31C8};
    b75.hasRgbMatrix = true;
    b75.hasTftScreen = true;
    b75.brightnessScale8Quirk = true;
    b75.speedEnabledForEffect = &yunziiSpeedEnabled;
    b75.colorEnabledForEffect = &yunziiColorEnabled;
    // Exact effect indices (0..19) from YUNZII_B75_PRO_MAX_VIA_V0102_250829.json.
    b75.effects = {
        {0,  "All Off"},
        {1,  "Solid Color"},
        {2,  "Breathing"},
        {3,  "Band Val."},
        {4,  "Cycle All"},
        {5,  "Cycle Left/Right"},
        {6,  "Cycle Up/Down"},
        {7,  "Rainbow Moving Chevron"},
        {8,  "Cycle Out/In"},
        {9,  "Cycle Out/In Dual"},
        {10, "Cycle Pinwheel"},
        {11, "Cycle Spiral"},
        {12, "Dual Beacon"},
        {13, "Rainbow Beacon"},
        {14, "Typing Heatmap"},
        {15, "Digital Rain"},
        {16, "Solid Reactive Simple"},
        {17, "Solid Reactive Nexus"},
        {18, "Splash"},
        {19, "Solid Splash"},
    };

    KeyboardProfile r3;
    r3.model = KeyboardModel::KeychronR3;
    r3.id = QStringLiteral("keychron-r3");
    r3.displayName = QStringLiteral("Keychron R3");
    r3.vendorId = 0x3434;
    // 0x1430 = ANSI RGB, 0x1431 = ISO (reserved), 0x1432 = JIS RGB, 0x1433 = ANSI TH
    r3.productIds = {0x1430, 0x1431, 0x1432, 0x1433};
    r3.hasRgbMatrix = true;
    r3.hasTftScreen = false;
    r3.brightnessScale8Quirk = true;
    r3.savePerFieldQuirk = true;
    r3.writeDelayMs = 10;
    r3.speedEnabledForEffect = &keychronR3SpeedEnabled;
    r3.colorEnabledForEffect = &keychronR3ColorEnabled;
    // Exact effect indices (0..24) from Keychron/qmk_firmware (2025q3)
    // keyboards/keychron/r3/via_json/r3_ansi_rgb.json.
    r3.effects = {
        {0,  "None"},
        {1,  "Solid Color"},
        {2,  "Breathing"},
        {3,  "Band Spiral Val"},
        {4,  "Cycle All"},
        {5,  "Cycle Left Right"},
        {6,  "Cycle Up Down"},
        {7,  "Rainbow Moving Chevron"},
        {8,  "Cycle Out In"},
        {9,  "Cycle Out In Dual"},
        {10, "Cycle Pinwheel"},
        {11, "Cycle Spiral"},
        {12, "Dual Beacon"},
        {13, "Rainbow Beacon"},
        {14, "Jellybean Raindrops"},
        {15, "Pixel Rain"},
        {16, "Typing Heatmap"},
        {17, "Digital Rain"},
        {18, "Reactive Simple"},
        {19, "Reactive Multiwide"},
        {20, "Reactive Multinexus"},
        {21, "Splash"},
        {22, "Solid Splash"},
        {23, "Per Key RGB"},
        {24, "Mix RGB"},
    };

    return {b75, r3};
}

} // namespace

QString KeyboardProfile::effectName(uint8_t effectId) const {
    for (const auto &opt : effects) {
        if (opt.id == effectId) {
            return QString::fromUtf8(opt.name);
        }
    }
    return QStringLiteral("Effect %1").arg(effectId);
}

bool KeyboardProfile::isSpeedEnabled(uint8_t effectId) const {
    return speedEnabledForEffect ? speedEnabledForEffect(effectId) : (effectId != 0);
}

bool KeyboardProfile::isColorEnabled(uint8_t effectId) const {
    return colorEnabledForEffect ? colorEnabledForEffect(effectId) : (effectId != 0);
}

bool KeyboardProfile::matches(uint16_t vid, uint16_t pid) const {
    return vendorId == vid && productIds.contains(pid);
}

const QVector<KeyboardProfile> &KeyboardProfiles::all() {
    static const QVector<KeyboardProfile> kProfiles = buildProfiles();
    return kProfiles;
}

const KeyboardProfile *KeyboardProfiles::findByVidPid(uint16_t vid, uint16_t pid) {
    for (const auto &p : all()) {
        if (p.matches(vid, pid)) {
            return &p;
        }
    }
    return nullptr;
}

const KeyboardProfile *KeyboardProfiles::findById(const QString &id) {
    for (const auto &p : all()) {
        if (p.id == id) {
            return &p;
        }
    }
    return nullptr;
}

const KeyboardProfile &KeyboardProfiles::yunziiB75ProMax() {
    return all()[0];
}

const KeyboardProfile &KeyboardProfiles::keychronR3() {
    return all()[1];
}

} // namespace keyglow
