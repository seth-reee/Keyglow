#pragma once

#include "HidDevice.h"
#include "KeyboardProfile.h"

#include <QColor>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <cstdint>

namespace keyglow {

// VIA v3 protocol command IDs
enum class ViaCommand : uint8_t {
    GetProtocolVersion = 0x01,
    GetKeyboardValue = 0x02,
    CustomSetValue = 0x07,
    CustomGetValue = 0x08,
    CustomSave = 0x09,
    Unhandled = 0xFF,
};

// VIA v3 QMK RGB Matrix channel and value IDs
constexpr uint8_t kRgbMatrixChannel = 0x03;

enum class RgbMatrixValueId : uint8_t {
    Brightness = 0x01,   // [0..255]
    Effect = 0x02,       // profile-defined effect index
    EffectSpeed = 0x03,  // [0..255]
    Color = 0x04,        // [hue 0..255, saturation 0..255]
};

struct RgbMatrixState {
    uint8_t brightness = 255;
    uint8_t effect = 0;
    uint8_t speed = 128;
    uint8_t hue = 0;
    uint8_t saturation = 255;

    bool operator==(const RgbMatrixState &other) const = default;
    bool operator!=(const RgbMatrixState &other) const = default;
};

struct ViaResult {
    HidError hidError = HidError::None;
    bool unhandled = false;
    QString errorMessage;

    bool ok() const { return hidError == HidError::None && !unhandled; }
};

class ViaProtocol {
public:
    static QColor qmkHsToQColor(uint8_t hue, uint8_t saturation);
    static void qColorToQmkHs(const QColor &color, uint8_t &hue, uint8_t &saturation);
    // Some QMK builds (such as YUNZII B75 Pro Max) apply scale8(v, 255) = (v * 255) >> 8 on brightness writes.
    static uint8_t expectedBrightnessReadback(uint8_t written);

    static ViaResult getProtocolVersion(HidDevice &device, uint16_t &versionOut);
    static ViaResult getUptimeMs(HidDevice &device, uint32_t &uptimeOut);

    static ViaResult getRgbMatrixState(HidDevice &device, RgbMatrixState &stateOut);
    static ViaResult getRgbMatrixBrightness(HidDevice &device, uint8_t &brightnessOut);
    static ViaResult getRgbMatrixEffect(HidDevice &device, uint8_t &effectOut);
    static ViaResult getRgbMatrixSpeed(HidDevice &device, uint8_t &speedOut);
    static ViaResult getRgbMatrixColor(HidDevice &device, uint8_t &hueOut, uint8_t &saturationOut);

    // Live preview writes (RAM / noeeprom in QMK VIA v3)
    static ViaResult setRgbMatrixBrightness(HidDevice &device, uint8_t brightness);
    static ViaResult setRgbMatrixEffect(HidDevice &device, uint8_t effect);
    static ViaResult setRgbMatrixSpeed(HidDevice &device, uint8_t speed);
    static ViaResult setRgbMatrixColor(HidDevice &device, uint8_t hue, uint8_t saturation);
    static ViaResult setRgbMatrixState(
        HidDevice &device,
        const RgbMatrixState &desired,
        const RgbMatrixState *previous = nullptr,
        int interWriteDelayMs = 0);

    // Explicit persistence (EEPROM save for channel 3)
    static ViaResult saveRgbMatrix(HidDevice &device);
    // Workaround for Keychron QMK via_qmk_rgb_matrix_save() `==` mask bug: clears mask, then saves each field individually.
    static ViaResult saveRgbMatrixStatePerField(
        HidDevice &device,
        const RgbMatrixState &desired,
        int interWriteDelayMs = 10);

private:
    static ViaResult customGet(HidDevice &device, uint8_t channel, uint8_t valueId, QByteArray &payloadOut);
    static ViaResult customSet(HidDevice &device, uint8_t channel, uint8_t valueId, const QByteArray &payload);
};

} // namespace keyglow

Q_DECLARE_METATYPE(keyglow::RgbMatrixState)
