#pragma once

#include <QString>
#include <QVector>

#include <cstdint>

namespace keyglow {

struct RgbEffectOption {
    uint8_t id;
    const char *name;
};

enum class KeyboardModel : uint8_t {
    YunziiB75ProMax,
    KeychronR3,
};

struct KeyboardProfile {
    KeyboardModel model = KeyboardModel::YunziiB75ProMax;
    QString id;
    QString displayName;
    uint16_t vendorId = 0;
    QVector<uint16_t> productIds;
    bool hasRgbMatrix = true;
    bool hasTftScreen = false;
    bool brightnessScale8Quirk = false;
    // Keychron QMK 2025q3 via_qmk_rgb_matrix_save() compares rgb_matrix_value_id_mask with `==`
    // instead of `&`, so saving multiple fields requires clearing the mask and saving per-field.
    bool savePerFieldQuirk = false;
    int writeDelayMs = 0;
    QVector<RgbEffectOption> effects;
    bool (*speedEnabledForEffect)(uint8_t effectId) = nullptr;
    bool (*colorEnabledForEffect)(uint8_t effectId) = nullptr;

    QString effectName(uint8_t effectId) const;
    bool isSpeedEnabled(uint8_t effectId) const;
    bool isColorEnabled(uint8_t effectId) const;
    bool matches(uint16_t vid, uint16_t pid) const;
};

class KeyboardProfiles {
public:
    static const QVector<KeyboardProfile> &all();
    static const KeyboardProfile *findByVidPid(uint16_t vid, uint16_t pid);
    static const KeyboardProfile *findById(const QString &id);
    static const KeyboardProfile &yunziiB75ProMax();
    static const KeyboardProfile &keychronR3();
};

} // namespace keyglow
