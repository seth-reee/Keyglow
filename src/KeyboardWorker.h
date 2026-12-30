#pragma once

#include "HidDevice.h"
#include "ScreenProtocol.h"
#include "ViaProtocol.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

#include <atomic>
#include <optional>

namespace keyglow {

// Lives on a dedicated worker QThread so all sysfs and hidraw I/O runs off the UI thread.
class KeyboardWorker : public QObject {
    Q_OBJECT

public:
    explicit KeyboardWorker(QObject *parent = nullptr);
    ~KeyboardWorker() override;

    // Safe to call directly from the UI thread to interrupt a running screen upload.
    void requestCancel();

public slots:
    void start();
    void stop();
    void rescanAndLoad();
    void reloadLighting();
    void previewState(const keyglow::RgbMatrixState &state);
    void saveState(const keyglow::RgbMatrixState &state);
    void revertState(const keyglow::RgbMatrixState &savedState);

    // TFT screen operations (over the same 0xFF60 / 0x61 Raw HID interface)
    void syncScreenClock();
    void switchScreenPage(keyglow::ScreenPage page);
    void clearScreenPicture();
    void clearScreenGif();
    void uploadScreenPicture(const QByteArray &rgb565);
    void uploadScreenGif(const QVector<QByteArray> &rgb565Frames, quint8 fps);

signals:
    void deviceDisconnected(const QString &reason, bool permissionIssue, const QString &devicePath);
    void deviceReady(const keyglow::HidDeviceInfo &info, quint16 protocolVersion, const keyglow::RgbMatrixState &state);
    void lightingLoaded(const keyglow::RgbMatrixState &state);
    void previewApplied(const keyglow::RgbMatrixState &state);
    void stateSaved(const keyglow::RgbMatrixState &state);
    void stateReverted(const keyglow::RgbMatrixState &state);
    void operationError(const QString &message, bool disconnected);

    void screenProgress(int done, int total, const QString &stage);
    void screenOperationFinished(bool ok, bool cancelled, const QString &message);

private slots:
    void flushPendingPreview();
    void pollPresence();

private:
    bool ensureConnected(bool forceReopen = false);
    void handleFailure(const ViaResult &res);
    void handleScreenResult(const ScreenResult &res, const QString &successMessage);
    void dropConnection(const QString &reason, bool permissionIssue = false, const QString &devicePath = {});

    HidDevice m_device;
    std::optional<RgbMatrixState> m_lastApplied;
    std::optional<RgbMatrixState> m_pendingPreview;
    std::atomic<bool> m_cancelScreen{false};
    QTimer *m_previewTimer = nullptr;
    QTimer *m_presenceTimer = nullptr;
    bool m_hadDevice = false;
    QString m_lastKnownPath;
};

} // namespace keyglow
