#include "ViaProtocol.h"

#include <QThread>
#include <QtGlobal>
#include <cmath>

namespace keyglow {

namespace {

ViaResult checkReply(const HidTransferResult &xfer, uint8_t expectedCmd, int minBytes) {
    ViaResult res;
    if (!xfer.ok()) {
        res.hidError = xfer.error;
        res.errorMessage = xfer.errorMessage;
        return res;
    }
    if (xfer.response.size() < minBytes) {
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Short VIA response (%1 bytes, expected at least %2).")
                               .arg(xfer.response.size())
                               .arg(minBytes);
        return res;
    }
    const uint8_t cmd = static_cast<uint8_t>(xfer.response[0]);
    if (cmd == static_cast<uint8_t>(ViaCommand::Unhandled)) {
        res.unhandled = true;
        res.errorMessage = QStringLiteral("Firmware reported VIA command 0x%1 as unhandled.")
                               .arg(expectedCmd, 2, 16, QLatin1Char('0'));
        return res;
    }
    if (cmd != expectedCmd) {
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Unexpected VIA reply opcode 0x%1 (expected 0x%2).")
                               .arg(cmd, 2, 16, QLatin1Char('0'))
                               .arg(expectedCmd, 2, 16, QLatin1Char('0'));
        return res;
    }
    return res;
}

} // namespace

QColor ViaProtocol::qmkHsToQColor(uint8_t hue, uint8_t saturation) {
    const int qtHue = static_cast<int>(std::lround(static_cast<double>(hue) * 360.0 / 256.0)) % 360;
    return QColor::fromHsv(qtHue, static_cast<int>(saturation), 255);
}

void ViaProtocol::qColorToQmkHs(const QColor &color, uint8_t &hue, uint8_t &saturation) {
    if (!color.isValid()) {
        return;
    }
    const int h = color.hsvHue();
    const int s = color.hsvSaturation();
    if (h >= 0) {
        hue = static_cast<uint8_t>(static_cast<int>(std::lround(static_cast<double>(h) * 256.0 / 360.0)) & 0xFF);
    }
    saturation = static_cast<uint8_t>(qBound(0, s, 255));
}

uint8_t ViaProtocol::expectedBrightnessReadback(uint8_t written) {
    return static_cast<uint8_t>((static_cast<uint16_t>(written) * 255u) >> 8u);
}

ViaResult ViaProtocol::getProtocolVersion(HidDevice &device, uint16_t &versionOut) {
    const QByteArray req(1, static_cast<char>(ViaCommand::GetProtocolVersion));
    const HidTransferResult xfer = device.exchange(req);
    ViaResult res = checkReply(xfer, static_cast<uint8_t>(ViaCommand::GetProtocolVersion), 3);
    if (!res.ok()) {
        return res;
    }
    versionOut = (static_cast<uint16_t>(static_cast<uint8_t>(xfer.response[1])) << 8)
                 | static_cast<uint16_t>(static_cast<uint8_t>(xfer.response[2]));
    return res;
}

ViaResult ViaProtocol::getUptimeMs(HidDevice &device, uint32_t &uptimeOut) {
    QByteArray req;
    req.append(static_cast<char>(ViaCommand::GetKeyboardValue));
    req.append(static_cast<char>(0x01)); // id_uptime
    const HidTransferResult xfer = device.exchange(req);
    ViaResult res = checkReply(xfer, static_cast<uint8_t>(ViaCommand::GetKeyboardValue), 6);
    if (!res.ok()) {
        return res;
    }
    uptimeOut = (static_cast<uint32_t>(static_cast<uint8_t>(xfer.response[2])) << 24)
                | (static_cast<uint32_t>(static_cast<uint8_t>(xfer.response[3])) << 16)
                | (static_cast<uint32_t>(static_cast<uint8_t>(xfer.response[4])) << 8)
                | static_cast<uint32_t>(static_cast<uint8_t>(xfer.response[5]));
    return res;
}

ViaResult ViaProtocol::customGet(HidDevice &device, uint8_t channel, uint8_t valueId, QByteArray &payloadOut) {
    QByteArray req;
    req.append(static_cast<char>(ViaCommand::CustomGetValue));
    req.append(static_cast<char>(channel));
    req.append(static_cast<char>(valueId));

    const HidTransferResult xfer = device.exchange(req);
    ViaResult res = checkReply(xfer, static_cast<uint8_t>(ViaCommand::CustomGetValue), 4);
    if (!res.ok()) {
        return res;
    }
    if (static_cast<uint8_t>(xfer.response[1]) != channel || static_cast<uint8_t>(xfer.response[2]) != valueId) {
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Mismatched VIA custom get response (ch=%1, id=%2).")
                               .arg(static_cast<uint8_t>(xfer.response[1]))
                               .arg(static_cast<uint8_t>(xfer.response[2]));
        return res;
    }
    payloadOut = xfer.response.mid(3);
    return res;
}

ViaResult ViaProtocol::customSet(HidDevice &device, uint8_t channel, uint8_t valueId, const QByteArray &payload) {
    QByteArray req;
    req.append(static_cast<char>(ViaCommand::CustomSetValue));
    req.append(static_cast<char>(channel));
    req.append(static_cast<char>(valueId));
    req.append(payload);

    const HidTransferResult xfer = device.exchange(req);
    ViaResult res = checkReply(xfer, static_cast<uint8_t>(ViaCommand::CustomSetValue), 3);
    if (!res.ok()) {
        return res;
    }
    if (static_cast<uint8_t>(xfer.response[1]) != channel || static_cast<uint8_t>(xfer.response[2]) != valueId) {
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Mismatched VIA custom set acknowledgment (ch=%1, id=%2).")
                               .arg(static_cast<uint8_t>(xfer.response[1]))
                               .arg(static_cast<uint8_t>(xfer.response[2]));
        return res;
    }
    return res;
}

ViaResult ViaProtocol::getRgbMatrixBrightness(HidDevice &device, uint8_t &brightnessOut) {
    QByteArray payload;
    ViaResult res = customGet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::Brightness), payload);
    if (res.ok()) {
        brightnessOut = static_cast<uint8_t>(payload[0]);
    }
    return res;
}

ViaResult ViaProtocol::getRgbMatrixEffect(HidDevice &device, uint8_t &effectOut) {
    QByteArray payload;
    ViaResult res = customGet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::Effect), payload);
    if (res.ok()) {
        effectOut = static_cast<uint8_t>(payload[0]);
    }
    return res;
}

ViaResult ViaProtocol::getRgbMatrixSpeed(HidDevice &device, uint8_t &speedOut) {
    QByteArray payload;
    ViaResult res = customGet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::EffectSpeed), payload);
    if (res.ok()) {
        speedOut = static_cast<uint8_t>(payload[0]);
    }
    return res;
}

ViaResult ViaProtocol::getRgbMatrixColor(HidDevice &device, uint8_t &hueOut, uint8_t &saturationOut) {
    QByteArray payload;
    ViaResult res = customGet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::Color), payload);
    if (!res.ok()) {
        return res;
    }
    if (payload.size() < 2) {
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Short RGB Matrix color payload.");
        return res;
    }
    hueOut = static_cast<uint8_t>(payload[0]);
    saturationOut = static_cast<uint8_t>(payload[1]);
    return res;
}

ViaResult ViaProtocol::getRgbMatrixState(HidDevice &device, RgbMatrixState &stateOut) {
    RgbMatrixState state;
    if (auto res = getRgbMatrixBrightness(device, state.brightness); !res.ok()) {
        return res;
    }
    if (auto res = getRgbMatrixEffect(device, state.effect); !res.ok()) {
        return res;
    }
    if (auto res = getRgbMatrixSpeed(device, state.speed); !res.ok()) {
        return res;
    }
    if (auto res = getRgbMatrixColor(device, state.hue, state.saturation); !res.ok()) {
        return res;
    }
    stateOut = state;
    return {};
}

ViaResult ViaProtocol::setRgbMatrixBrightness(HidDevice &device, uint8_t brightness) {
    const QByteArray payload(1, static_cast<char>(brightness));
    return customSet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::Brightness), payload);
}

ViaResult ViaProtocol::setRgbMatrixEffect(HidDevice &device, uint8_t effect) {
    const QByteArray payload(1, static_cast<char>(effect));
    return customSet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::Effect), payload);
}

ViaResult ViaProtocol::setRgbMatrixSpeed(HidDevice &device, uint8_t speed) {
    const QByteArray payload(1, static_cast<char>(speed));
    return customSet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::EffectSpeed), payload);
}

ViaResult ViaProtocol::setRgbMatrixColor(HidDevice &device, uint8_t hue, uint8_t saturation) {
    QByteArray payload;
    payload.append(static_cast<char>(hue));
    payload.append(static_cast<char>(saturation));
    return customSet(device, kRgbMatrixChannel, static_cast<uint8_t>(RgbMatrixValueId::Color), payload);
}

ViaResult ViaProtocol::setRgbMatrixState(
    HidDevice &device,
    const RgbMatrixState &desired,
    const RgbMatrixState *previous,
    int interWriteDelayMs) {
    bool wroteAny = false;
    auto pace = [&]() {
        if (wroteAny && interWriteDelayMs > 0) {
            QThread::msleep(static_cast<unsigned long>(interWriteDelayMs));
        }
        wroteAny = true;
    };

    // Apply effect first so turning lighting on from Off/None takes effect before brightness/color.
    if (!previous || desired.effect != previous->effect) {
        pace();
        if (auto res = setRgbMatrixEffect(device, desired.effect); !res.ok()) {
            return res;
        }
    }
    if (!previous || desired.brightness != previous->brightness) {
        pace();
        if (auto res = setRgbMatrixBrightness(device, desired.brightness); !res.ok()) {
            return res;
        }
    }
    if (!previous || desired.speed != previous->speed) {
        pace();
        if (auto res = setRgbMatrixSpeed(device, desired.speed); !res.ok()) {
            return res;
        }
    }
    if (!previous || desired.hue != previous->hue || desired.saturation != previous->saturation) {
        pace();
        if (auto res = setRgbMatrixColor(device, desired.hue, desired.saturation); !res.ok()) {
            return res;
        }
    }
    return {};
}

ViaResult ViaProtocol::saveRgbMatrix(HidDevice &device) {
    QByteArray req;
    req.append(static_cast<char>(ViaCommand::CustomSave));
    req.append(static_cast<char>(kRgbMatrixChannel));

    const HidTransferResult xfer = device.exchange(req, 1000);
    ViaResult res = checkReply(xfer, static_cast<uint8_t>(ViaCommand::CustomSave), 2);
    if (!res.ok()) {
        return res;
    }
    if (static_cast<uint8_t>(xfer.response[1]) != kRgbMatrixChannel) {
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Mismatched VIA save response channel (%1).")
                               .arg(static_cast<uint8_t>(xfer.response[1]));
        return res;
    }
    return res;
}

ViaResult ViaProtocol::saveRgbMatrixStatePerField(
    HidDevice &device,
    const RgbMatrixState &desired,
    int interWriteDelayMs) {
    auto pause = [&]() {
        if (interWriteDelayMs > 0) {
            QThread::msleep(static_cast<unsigned long>(interWriteDelayMs));
        }
    };

    // First flush/clear any multi-bit rgb_matrix_value_id_mask accumulated during live previews.
    if (auto res = saveRgbMatrix(device); !res.ok()) {
        return res;
    }
    pause();

    if (auto res = setRgbMatrixEffect(device, desired.effect); !res.ok()) return res;
    pause();
    if (auto res = saveRgbMatrix(device); !res.ok()) return res;
    pause();

    if (auto res = setRgbMatrixBrightness(device, desired.brightness); !res.ok()) return res;
    pause();
    if (auto res = saveRgbMatrix(device); !res.ok()) return res;
    pause();

    if (auto res = setRgbMatrixSpeed(device, desired.speed); !res.ok()) return res;
    pause();
    if (auto res = saveRgbMatrix(device); !res.ok()) return res;
    pause();

    if (auto res = setRgbMatrixColor(device, desired.hue, desired.saturation); !res.ok()) return res;
    pause();
    return saveRgbMatrix(device);
}

} // namespace keyglow
