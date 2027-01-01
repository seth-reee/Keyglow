#include "HidDevice.h"
#include "KdeTheme.h"
#include "KeyboardProfile.h"
#include "MainWindow.h"
#include "ScreenProtocol.h"
#include "ViaProtocol.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDateTime>
#include <QIcon>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTextStream>

namespace {

QIcon makeKeyglowIcon() {
    QPixmap pm(128, 128);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient rgb(10, 10, 118, 118);
    rgb.setColorAt(0.0, QColor(0xff, 0x5e, 0x62));
    rgb.setColorAt(0.35, QColor(0xff, 0x99, 0x66));
    rgb.setColorAt(0.70, QColor(0x38, 0xef, 0x7d));
    rgb.setColorAt(1.0, QColor(0x4f, 0xac, 0xfe));

    p.setPen(Qt::NoPen);
    p.setBrush(rgb);
    p.drawRoundedRect(QRectF(10, 10, 108, 108), 24, 24);

    p.setBrush(QColor(0x14, 0x17, 0x1f));
    p.drawRoundedRect(QRectF(18, 18, 92, 92), 18, 18);

    QLinearGradient top(0, 24, 0, 96);
    top.setColorAt(0.0, QColor(0x2c, 0x30, 0x3a));
    top.setColorAt(1.0, QColor(0x1b, 0x1e, 0x26));
    p.setBrush(top);
    p.setPen(QPen(QBrush(rgb), 3.0));
    p.drawRoundedRect(QRectF(26, 24, 76, 72), 13, 13);

    p.setPen(QPen(QColor(0xf5, 0xf7, 0xfa), 7.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(48, 42), QPointF(48, 76));
    p.drawLine(QPointF(48, 60), QPointF(70, 42));
    p.drawLine(QPointF(56, 54), QPointF(72, 76));

    p.setPen(Qt::NoPen);
    p.setBrush(rgb);
    p.drawRoundedRect(QRectF(42, 84, 44, 5), 2.5, 2.5);
    p.end();
    return QIcon(pm);
}

int runSmokeTest(const QString &preferredDevice) {
    QTextStream out(stdout);
    const QVector<keyglow::HidDeviceInfo> all = keyglow::HidDevice::discoverAllSupported();
    if (all.isEmpty()) {
        out << "No supported VIA keyboard found (connect YUNZII B75 Pro Max or Keychron R3 in wired USB mode).\n";
        return 1;
    }

    int tested = 0;
    int exitCode = 0;
    for (const auto &info : all) {
        if (!preferredDevice.isEmpty() && info.devicePath != preferredDevice) {
            continue;
        }
        ++tested;
        const auto *profile = keyglow::KeyboardProfiles::findById(info.profileId);
        out << info.displayName
            << " [" << QStringLiteral("%1:%2").arg(info.vendorId, 4, 16, QLatin1Char('0')).arg(info.productId, 4, 16, QLatin1Char('0')) << "]"
            << " @ " << info.devicePath
            << " (if" << (info.interfaceNumber.isEmpty() ? QStringLiteral("?") : info.interfaceNumber) << ")"
            << " · " << (info.accessible ? "Accessible" : "Device access unavailable")
            << " · reports " << info.inputReportBytes << "/" << info.outputReportBytes << "B\n";

        if (!info.accessible) {
            exitCode = 2;
            continue;
        }

        keyglow::HidDevice dev;
        QString err;
        if (!dev.open(info, &err)) {
            out << "  Open failed: " << err << "\n";
            exitCode = 2;
            continue;
        }

        uint16_t version = 0;
        if (const auto res = keyglow::ViaProtocol::getProtocolVersion(dev, version); !res.ok()) {
            out << "  VIA protocol query failed: " << res.errorMessage << "\n";
            exitCode = 3;
            continue;
        }
        out << "  VIA protocol version: " << version << "\n";

        keyglow::RgbMatrixState state;
        if (const auto res = keyglow::ViaProtocol::getRgbMatrixState(dev, state); !res.ok()) {
            out << "  RGB Matrix query failed: " << res.errorMessage << "\n";
            exitCode = 4;
            continue;
        }
        const QString effName = profile ? profile->effectName(state.effect) : QString::number(state.effect);
        out << "  RGB Matrix: effect=" << state.effect << " (" << effName << ")"
            << " brightness=" << state.brightness
            << " speed=" << state.speed
            << " color=(H:" << state.hue << ", S:" << state.saturation << ")\n";
    }

    if (tested == 0) {
        out << "Requested device " << preferredDevice << " was not found among supported VIA keyboards.\n";
        return 1;
    }
    return exitCode;
}

int runReversibleLightingTest(const QString &preferredDevice, bool testSaveAck) {
    QTextStream out(stdout);
    const auto info = keyglow::HidDevice::discoverViaInterface(preferredDevice);
    if (!info.has_value() || !info->accessible) {
        out << "No accessible supported VIA keyboard found.\n";
        return 1;
    }

    const auto *profile = keyglow::KeyboardProfiles::findById(info->profileId);
    auto effName = [&](uint8_t id) {
        return profile ? profile->effectName(id) : QString::number(id);
    };

    keyglow::HidDevice dev;
    QString err;
    if (!dev.open(*info, &err)) {
        out << "Open failed: " << err << "\n";
        return 1;
    }

    uint16_t version = 0;
    if (const auto res = keyglow::ViaProtocol::getProtocolVersion(dev, version); !res.ok()) {
        out << "VIA protocol query failed: " << res.errorMessage << "\n";
        return 2;
    }
    out << "Connected to " << info->displayName << " on " << info->devicePath << " (VIA v" << version << ")\n";

    keyglow::RgbMatrixState original;
    if (const auto res = keyglow::ViaProtocol::getRgbMatrixState(dev, original); !res.ok()) {
        out << "Failed to read original lighting state: " << res.errorMessage << "\n";
        return 3;
    }
    out << "Original: effect=" << original.effect << " (" << effName(original.effect) << ")"
        << " brightness=" << original.brightness
        << " speed=" << original.speed
        << " color=(H:" << original.hue << ", S:" << original.saturation << ")\n";

    // Build a safe, reversible test state (RAM-only via id_custom_set_value).
    keyglow::RgbMatrixState testState = original;
    testState.brightness = (original.brightness >= 64)
                               ? static_cast<uint8_t>(original.brightness - 32)
                               : static_cast<uint8_t>(original.brightness + 32);
    testState.speed = static_cast<uint8_t>((original.speed + 40) & 0xFF);
    testState.hue = static_cast<uint8_t>((original.hue + 32) & 0xFF);
    testState.saturation = (original.saturation >= 64)
                               ? static_cast<uint8_t>(original.saturation - 32)
                               : static_cast<uint8_t>(original.saturation + 32);
    testState.effect = (original.effect == 1) ? 2 : 1; // Solid Color or Breathing

    out << "Writing reversible RAM preview: effect=" << testState.effect
        << " (" << effName(testState.effect) << ")"
        << " brightness=" << testState.brightness
        << " speed=" << testState.speed
        << " color=(H:" << testState.hue << ", S:" << testState.saturation << ")\n";

    const int writeDelayMs = profile ? profile->writeDelayMs : 0;

    if (const auto res = keyglow::ViaProtocol::setRgbMatrixState(dev, testState, &original, writeDelayMs); !res.ok()) {
        out << "Write failed: " << res.errorMessage << "\n";
        return 4;
    }

    keyglow::RgbMatrixState readback;
    if (const auto res = keyglow::ViaProtocol::getRgbMatrixState(dev, readback); !res.ok()) {
        out << "Readback failed: " << res.errorMessage << "\n";
        keyglow::ViaProtocol::setRgbMatrixState(dev, original, nullptr, writeDelayMs);
        return 5;
    }

    out << "Readback: effect=" << readback.effect
        << " (" << effName(readback.effect) << ")"
        << " brightness=" << readback.brightness
        << " speed=" << readback.speed
        << " color=(H:" << readback.hue << ", S:" << readback.saturation << ")\n";

    const bool allowScale8 = !profile || profile->brightnessScale8Quirk;
    const auto stateMatchesAfterWrite = [&](const keyglow::RgbMatrixState &written, const keyglow::RgbMatrixState &actual) {
        const bool brightnessOk = (actual.brightness == written.brightness)
                                  || (allowScale8 && actual.brightness == keyglow::ViaProtocol::expectedBrightnessReadback(written.brightness));
        return brightnessOk
               && actual.effect == written.effect
               && actual.speed == written.speed
               && actual.hue == written.hue
               && actual.saturation == written.saturation;
    };

    const bool writeMatched = stateMatchesAfterWrite(testState, readback);
    if (!writeMatched) {
        out << "WARNING: Readback differed from written preview state!\n";
    } else if (readback.brightness != testState.brightness) {
        out << "Note: Firmware quantized brightness " << testState.brightness
            << " -> " << readback.brightness << " via scale8(v, 255).\n";
    }

    // Always restore original settings.
    if (const auto res = keyglow::ViaProtocol::setRgbMatrixState(dev, original, nullptr, writeDelayMs); !res.ok()) {
        out << "Restore failed: " << res.errorMessage << "\n";
        return 6;
    }

    keyglow::RgbMatrixState restored;
    if (const auto res = keyglow::ViaProtocol::getRgbMatrixState(dev, restored); !res.ok()) {
        out << "Post-restore readback failed: " << res.errorMessage << "\n";
        return 7;
    }

    out << "Restored: effect=" << restored.effect
        << " (" << effName(restored.effect) << ")"
        << " brightness=" << restored.brightness
        << " speed=" << restored.speed
        << " color=(H:" << restored.hue << ", S:" << restored.saturation << ")\n";

    if (!stateMatchesAfterWrite(original, restored)) {
        out << "ERROR: Restored state does not match original state!\n";
        return 8;
    }

    if (testSaveAck) {
        const auto saveRes = keyglow::ViaProtocol::saveRgbMatrix(dev);
        if (saveRes.ok()) {
            out << "VIA custom save (0x09 ch=3) acknowledged by firmware.\n";
        } else {
            out << "VIA custom save (0x09 ch=3) result: " << saveRes.errorMessage << "\n";
        }
    }

    if (!writeMatched) {
        return 9;
    }

    out << "PASS: Write, readback, and restore verified.\n";
    return 0;
}

int runSyncClock(const QString &preferredDevice) {
    QTextStream out(stdout);
    const auto info = keyglow::HidDevice::discoverViaInterface(preferredDevice);
    if (!info.has_value() || !info->accessible) {
        out << "No accessible supported VIA keyboard found.\n";
        return 1;
    }

    const auto *profile = keyglow::KeyboardProfiles::findById(info->profileId);
    if (!profile || !profile->hasTftScreen) {
        out << info->displayName << " (" << info->devicePath << ") does not have a supported TFT screen.\n";
        return 1;
    }

    keyglow::HidDevice dev;
    QString err;
    if (!dev.open(*info, &err)) {
        out << "Open failed: " << err << "\n";
        return 1;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const auto fields = keyglow::ScreenClockFields::fromDateTime(now);
    const auto res = keyglow::ScreenProtocol::setTime(dev, fields);
    if (!res.ok()) {
        out << "Clock sync failed: " << res.errorMessage << "\n";
        return 2;
    }

    out << "PASS: Synced TFT clock on " << info->devicePath
        << " to " << now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
        << " (18/18 HID ACKs verified).\n";
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Keyglow"));
    app.setApplicationVersion(QStringLiteral("0.2.0"));
    app.setDesktopFileName(QStringLiteral("keyglow"));
    app.setWindowIcon(makeKeyglowIcon());
    keyglow::applyKdePaletteFallbackIfNeeded(app);

    qRegisterMetaType<keyglow::HidDeviceInfo>();
    qRegisterMetaType<QVector<keyglow::HidDeviceInfo>>();
    qRegisterMetaType<keyglow::RgbMatrixState>();
    qRegisterMetaType<keyglow::ScreenPage>();
    qRegisterMetaType<keyglow::ScreenPlacement>();
    qRegisterMetaType<keyglow::ScreenClockFields>();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Native Qt 6 configurator for QMK/VIA keyboards (YUNZII B75 Pro Max, Keychron R3)."));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption smokeOpt(QStringLiteral("smoke-test"), QStringLiteral("Discover supported keyboards, read lighting state, and exit."));
    QCommandLineOption verifyOpt(QStringLiteral("verify-lighting"), QStringLiteral("Run a reversible RAM-only lighting write/readback/restore test."));
    QCommandLineOption verifySaveOpt(QStringLiteral("verify-save-ack"), QStringLiteral("With --verify-lighting, also verify firmware ACK for VIA custom save after restoring original state."));
    QCommandLineOption verifyScreenProtoOpt(QStringLiteral("verify-screen-protocol"), QStringLiteral("Run offline self-test of TFT screen framing, checksums, and RGB565 encoding."));
    QCommandLineOption syncClockOpt(QStringLiteral("sync-clock"), QStringLiteral("Sync the keyboard TFT clock and date to current local system time."));
    QCommandLineOption deviceOpt(QStringLiteral("device"), QStringLiteral("Target a specific hidraw device path (e.g. /dev/hidraw2)."), QStringLiteral("path"));
    QCommandLineOption tabOpt(QStringLiteral("tab"), QStringLiteral("Open directly on a specific tab (lighting or screen)."), QStringLiteral("name"));
    parser.addOption(smokeOpt);
    parser.addOption(verifyOpt);
    parser.addOption(verifySaveOpt);
    parser.addOption(verifyScreenProtoOpt);
    parser.addOption(syncClockOpt);
    parser.addOption(deviceOpt);
    parser.addOption(tabOpt);
    parser.process(app);

    const QString preferredDevice = parser.value(deviceOpt);

    if (parser.isSet(verifyScreenProtoOpt)) {
        QTextStream out(stdout);
        QString report;
        const bool ok = keyglow::ScreenProtocol::runOfflineSelfTest(&report);
        out << report << "\n";
        return ok ? 0 : 1;
    }
    if (parser.isSet(smokeOpt)) {
        return runSmokeTest(preferredDevice);
    }
    if (parser.isSet(verifyOpt)) {
        return runReversibleLightingTest(preferredDevice, parser.isSet(verifySaveOpt));
    }
    if (parser.isSet(syncClockOpt)) {
        return runSyncClock(preferredDevice);
    }

    keyglow::MainWindow window;
    if (parser.isSet(tabOpt)) {
        const QString tab = parser.value(tabOpt).trimmed().toLower();
        if (tab == QStringLiteral("screen") || tab == QStringLiteral("tft")) {
            window.selectTab(1);
        } else {
            window.selectTab(0);
        }
    }
    window.show();
    return app.exec();
}
