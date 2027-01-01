#include "KeyboardWorker.h"

#include <QDateTime>

namespace keyglow {

KeyboardWorker::KeyboardWorker(QObject *parent)
    : QObject(parent) {}

KeyboardWorker::~KeyboardWorker() {
    m_device.close();
}

void KeyboardWorker::requestCancel() {
    m_cancelScreen.store(true, std::memory_order_relaxed);
}

void KeyboardWorker::start() {
    if (!m_previewTimer) {
        m_previewTimer = new QTimer(this);
        m_previewTimer->setSingleShot(true);
        m_previewTimer->setInterval(45);
        connect(m_previewTimer, &QTimer::timeout, this, &KeyboardWorker::flushPendingPreview);
    }
    if (!m_presenceTimer) {
        m_presenceTimer = new QTimer(this);
        m_presenceTimer->setInterval(2000);
        connect(m_presenceTimer, &QTimer::timeout, this, &KeyboardWorker::pollPresence);
        m_presenceTimer->start();
    }
    rescanAndLoad();
}

void KeyboardWorker::stop() {
    m_cancelScreen.store(true, std::memory_order_relaxed);
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    if (m_presenceTimer) {
        m_presenceTimer->stop();
    }
    m_pendingPreview.reset();
    m_device.close();
}

void KeyboardWorker::dropConnection(const QString &reason, bool permissionIssue, const QString &devicePath) {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    m_device.close();
    m_lastApplied.reset();
    m_hadDevice = false;
    m_lastKnownPath.clear();
    emit deviceDisconnected(reason, permissionIssue, devicePath);
}

bool KeyboardWorker::ensureConnected(bool forceReopen) {
    if (m_device.isOpen() && !forceReopen) {
        return true;
    }

    m_device.close();

    const QVector<HidDeviceInfo> all = HidDevice::discoverAllSupported();
    m_lastDiscovered = all;

    if (all.isEmpty()) {
        emit devicesUpdated(all, {});
        dropConnection(QStringLiteral("Connect a supported keyboard (YUNZII B75 Pro Max or Keychron R3) in wired USB mode and rescan."));
        return false;
    }

    const HidDeviceInfo *chosen = nullptr;
    if (!m_preferredDevicePath.isEmpty()) {
        for (const auto &dev : all) {
            if (dev.devicePath == m_preferredDevicePath) {
                chosen = &dev;
                break;
            }
        }
    }
    if (!chosen) {
        for (const auto &dev : all) {
            if (dev.accessible) {
                chosen = &dev;
                break;
            }
        }
    }
    if (!chosen) {
        chosen = &all.first();
    }

    m_preferredDevicePath = chosen->devicePath;
    emit devicesUpdated(all, chosen->devicePath);

    if (!chosen->accessible) {
        dropConnection(
            QStringLiteral("Found %1 (%2 · USB %3:%4 if%5), but the current user lacks read/write permission. "
                           "Install the Keyglow udev rule (70-keyglow.rules) and reconnect.")
                .arg(chosen->displayName, chosen->devicePath)
                .arg(chosen->vendorId, 4, 16, QLatin1Char('0'))
                .arg(chosen->productId, 4, 16, QLatin1Char('0'))
                .arg(chosen->interfaceNumber.isEmpty() ? QStringLiteral("?") : chosen->interfaceNumber),
            true,
            chosen->devicePath);
        return false;
    }

    QString openErr;
    HidError errCode = HidError::None;
    if (!m_device.open(*chosen, &openErr, &errCode)) {
        dropConnection(openErr, errCode == HidError::PermissionDenied, chosen->devicePath);
        return false;
    }

    m_hadDevice = true;
    m_lastKnownPath = chosen->devicePath;
    return true;
}

bool KeyboardWorker::ensureTftSupported(QString *errorOut) const {
    if (!m_device.isOpen()) {
        if (errorOut) *errorOut = QStringLiteral("Keyboard not connected.");
        return false;
    }
    const KeyboardProfile *profile = KeyboardProfiles::findById(m_device.info().profileId);
    if (!profile || !profile->hasTftScreen) {
        if (errorOut) {
            *errorOut = QStringLiteral("TFT screen control is not supported on %1.").arg(m_device.info().displayName);
        }
        return false;
    }
    return true;
}

void KeyboardWorker::handleFailure(const ViaResult &res) {
    const bool disconnected = (res.hidError == HidError::Disconnected || res.hidError == HidError::NotFound);
    if (disconnected) {
        dropConnection(res.errorMessage.isEmpty() ? QStringLiteral("Keyboard disconnected.") : res.errorMessage);
    }
    emit operationError(res.errorMessage, disconnected);
}

void KeyboardWorker::handleScreenResult(const ScreenResult &res, const QString &successMessage) {
    if (res.ok()) {
        emit screenOperationFinished(true, false, successMessage);
        return;
    }
    if (res.cancelled) {
        emit screenOperationFinished(false, true, res.errorMessage);
        return;
    }
    const bool disconnected = (res.hidError == HidError::Disconnected || res.hidError == HidError::NotFound);
    if (disconnected) {
        dropConnection(res.errorMessage.isEmpty() ? QStringLiteral("Keyboard disconnected.") : res.errorMessage);
    }
    emit screenOperationFinished(false, false, res.errorMessage);
    emit operationError(res.errorMessage, disconnected);
}

void KeyboardWorker::selectDevice(const QString &devicePath) {
    if (devicePath.isEmpty()) {
        return;
    }
    m_preferredDevicePath = devicePath;
    rescanAndLoad();
}

void KeyboardWorker::rescanAndLoad() {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }

    if (!ensureConnected(true)) {
        return;
    }

    uint16_t version = 0;
    if (const ViaResult verRes = ViaProtocol::getProtocolVersion(m_device, version); !verRes.ok()) {
        handleFailure(verRes);
        return;
    }

    RgbMatrixState state;
    if (const ViaResult stateRes = ViaProtocol::getRgbMatrixState(m_device, state); !stateRes.ok()) {
        handleFailure(stateRes);
        return;
    }

    m_lastApplied = state;
    emit deviceReady(m_device.info(), version, state);
}

void KeyboardWorker::reloadLighting() {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }

    if (!ensureConnected(false)) {
        return;
    }

    RgbMatrixState state;
    if (const ViaResult res = ViaProtocol::getRgbMatrixState(m_device, state); !res.ok()) {
        handleFailure(res);
        return;
    }

    m_lastApplied = state;
    emit lightingLoaded(state);
}

void KeyboardWorker::previewState(const RgbMatrixState &state) {
    m_pendingPreview = state;
    if (m_previewTimer && !m_previewTimer->isActive()) {
        m_previewTimer->start();
    }
}

void KeyboardWorker::flushPendingPreview() {
    if (!m_pendingPreview.has_value()) {
        return;
    }

    const RgbMatrixState target = *m_pendingPreview;
    m_pendingPreview.reset();

    if (!ensureConnected(false)) {
        return;
    }

    const KeyboardProfile *profile = KeyboardProfiles::findById(m_device.info().profileId);
    const int delayMs = profile ? profile->writeDelayMs : 0;

    const RgbMatrixState *prev = m_lastApplied.has_value() ? &(*m_lastApplied) : nullptr;
    if (const ViaResult res = ViaProtocol::setRgbMatrixState(m_device, target, prev, delayMs); !res.ok()) {
        handleFailure(res);
        return;
    }

    m_lastApplied = target;
    emit previewApplied(target);
}

void KeyboardWorker::saveState(const RgbMatrixState &state) {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }

    if (!ensureConnected(false)) {
        return;
    }

    const KeyboardProfile *profile = KeyboardProfiles::findById(m_device.info().profileId);
    const int delayMs = profile ? profile->writeDelayMs : 0;

    if (profile && profile->savePerFieldQuirk) {
        if (const ViaResult saveRes = ViaProtocol::saveRgbMatrixStatePerField(m_device, state, delayMs); !saveRes.ok()) {
            handleFailure(saveRes);
            return;
        }
        m_lastApplied = state;
        emit stateSaved(state);
        return;
    }

    const RgbMatrixState *prev = m_lastApplied.has_value() ? &(*m_lastApplied) : nullptr;
    if (const ViaResult setRes = ViaProtocol::setRgbMatrixState(m_device, state, prev, delayMs); !setRes.ok()) {
        handleFailure(setRes);
        return;
    }
    m_lastApplied = state;

    if (const ViaResult saveRes = ViaProtocol::saveRgbMatrix(m_device); !saveRes.ok()) {
        handleFailure(saveRes);
        return;
    }

    emit stateSaved(state);
}

void KeyboardWorker::revertState(const RgbMatrixState &savedState) {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }

    if (!ensureConnected(false)) {
        return;
    }

    const KeyboardProfile *profile = KeyboardProfiles::findById(m_device.info().profileId);
    const int delayMs = profile ? profile->writeDelayMs : 0;

    const RgbMatrixState *prev = m_lastApplied.has_value() ? &(*m_lastApplied) : nullptr;
    if (const ViaResult setRes = ViaProtocol::setRgbMatrixState(m_device, savedState, prev, delayMs); !setRes.ok()) {
        handleFailure(setRes);
        return;
    }

    m_lastApplied = savedState;
    emit stateReverted(savedState);
}

void KeyboardWorker::syncScreenClock() {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    QString err;
    if (!ensureConnected(false) || !ensureTftSupported(&err)) {
        emit screenOperationFinished(false, false, err.isEmpty() ? QStringLiteral("Keyboard not connected.") : err);
        return;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const ScreenClockFields fields = ScreenClockFields::fromDateTime(now);
    const ScreenResult res = ScreenProtocol::setTime(m_device, fields);
    handleScreenResult(
        res,
        QStringLiteral("Synced keyboard clock to %1.").arg(now.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
}

void KeyboardWorker::switchScreenPage(ScreenPage page) {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    QString err;
    if (!ensureConnected(false) || !ensureTftSupported(&err)) {
        emit screenOperationFinished(false, false, err.isEmpty() ? QStringLiteral("Keyboard not connected.") : err);
        return;
    }

    QString pageName = QStringLiteral("Home");
    if (page == ScreenPage::Picture) {
        pageName = QStringLiteral("Picture");
    } else if (page == ScreenPage::Gif) {
        pageName = QStringLiteral("GIF");
    }

    const ScreenResult res = ScreenProtocol::switchPage(m_device, page);
    handleScreenResult(res, QStringLiteral("Switched TFT screen to %1 page.").arg(pageName));
}

void KeyboardWorker::clearScreenPicture() {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    QString err;
    if (!ensureConnected(false) || !ensureTftSupported(&err)) {
        emit screenOperationFinished(false, false, err.isEmpty() ? QStringLiteral("Keyboard not connected.") : err);
        return;
    }

    m_cancelScreen.store(false, std::memory_order_relaxed);
    const ScreenResult res = ScreenProtocol::clearPicture(m_device, &m_cancelScreen);
    handleScreenResult(res, QStringLiteral("Cleared stored picture on keyboard."));
}

void KeyboardWorker::clearScreenGif() {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    QString err;
    if (!ensureConnected(false) || !ensureTftSupported(&err)) {
        emit screenOperationFinished(false, false, err.isEmpty() ? QStringLiteral("Keyboard not connected.") : err);
        return;
    }

    const ScreenResult res = ScreenProtocol::clearGif(m_device);
    handleScreenResult(res, QStringLiteral("Cleared stored GIF on keyboard."));
}

void KeyboardWorker::uploadScreenPicture(const QByteArray &rgb565) {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    QString err;
    if (!ensureConnected(false) || !ensureTftSupported(&err)) {
        emit screenOperationFinished(false, false, err.isEmpty() ? QStringLiteral("Keyboard not connected.") : err);
        return;
    }

    m_cancelScreen.store(false, std::memory_order_relaxed);
    const ScreenResult res = ScreenProtocol::uploadPicture(
        m_device,
        rgb565,
        &m_cancelScreen,
        [this](int done, int total, const QString &stage) {
            if (done == 1 || done == total || (done % 8) == 0) {
                emit screenProgress(done, total, stage);
            }
        });
    handleScreenResult(res, QStringLiteral("Picture uploaded to keyboard TFT (160×96)."));
}

void KeyboardWorker::uploadScreenGif(const QVector<QByteArray> &rgb565Frames, quint8 fps) {
    m_pendingPreview.reset();
    if (m_previewTimer) {
        m_previewTimer->stop();
    }
    QString err;
    if (!ensureConnected(false) || !ensureTftSupported(&err)) {
        emit screenOperationFinished(false, false, err.isEmpty() ? QStringLiteral("Keyboard not connected.") : err);
        return;
    }

    m_cancelScreen.store(false, std::memory_order_relaxed);
    const ScreenResult res = ScreenProtocol::uploadGif(
        m_device,
        rgb565Frames,
        fps,
        &m_cancelScreen,
        [this](int done, int total, const QString &stage) {
            if (done == 1 || done == total || (done % 19) == 0) {
                emit screenProgress(done, total, stage);
            }
        });
    handleScreenResult(
        res,
        QStringLiteral("Uploaded %1-frame GIF (%2 FPS) to keyboard TFT.")
            .arg(rgb565Frames.size())
            .arg(fps));
}

void KeyboardWorker::pollPresence() {
    // Lightweight sysfs-only presence check (never sends unsolicited HID traffic).
    const QVector<HidDeviceInfo> all = HidDevice::discoverAllSupported();
    const bool listChanged = (all != m_lastDiscovered);
    if (listChanged) {
        m_lastDiscovered = all;
        emit devicesUpdated(all, m_device.isOpen() ? m_lastKnownPath : m_preferredDevicePath);
    }

    if (m_device.isOpen()) {
        bool stillPresent = false;
        for (const auto &dev : all) {
            if (dev.devicePath == m_lastKnownPath && dev.profileId == m_device.info().profileId) {
                stillPresent = true;
                break;
            }
        }
        if (!stillPresent) {
            m_preferredDevicePath.clear();
            if (!all.isEmpty()) {
                rescanAndLoad();
            } else {
                dropConnection(QStringLiteral("Keyboard disconnected."));
            }
        }
        return;
    }

    if (!m_hadDevice) {
        for (const auto &dev : all) {
            if (dev.accessible) {
                rescanAndLoad();
                return;
            }
        }
    }
}

} // namespace keyglow
