#pragma once

#include "ScreenProtocol.h"

#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QWidget>

#include <optional>

namespace keyglow {

class ScreenTab : public QWidget {
    Q_OBJECT

public:
    explicit ScreenTab(QWidget *parent = nullptr);

    void setDeviceAvailable(bool connected, bool busy);
    void setTransferProgress(int done, int total, const QString &stage);
    void setTransferFinished(bool ok, bool cancelled, const QString &message);

signals:
    void syncClockRequested();
    void switchPageRequested(keyglow::ScreenPage page);
    void clearPictureRequested();
    void clearGifRequested();
    void uploadPictureRequested(const QByteArray &rgb565);
    void uploadGifRequested(const QVector<QByteArray> &rgb565Frames, quint8 fps);
    void cancelTransferRequested();

private slots:
    void onChoosePicture();
    void onChooseGif();
    void onPlacementChanged();
    void onFpsChanged(int fps);
    void onUploadClicked();
    void onClearPictureClicked();
    void onClearGifClicked();
    void onPreviewTick();

private:
    void buildUi();
    void reloadSelectedMedia();
    void updatePreviewFrame();
    void updateControls();
    ScreenPlacement currentPlacement() const;

    QGroupBox *m_quickGroup = nullptr;
    QPushButton *m_syncClockBtn = nullptr;
    QPushButton *m_pageHomeBtn = nullptr;
    QPushButton *m_pagePictureBtn = nullptr;
    QPushButton *m_pageGifBtn = nullptr;

    QGroupBox *m_mediaGroup = nullptr;
    QLabel *m_previewLabel = nullptr;
    QLabel *m_mediaInfoLabel = nullptr;
    QLabel *m_mediaNoteLabel = nullptr;
    QPushButton *m_choosePicBtn = nullptr;
    QPushButton *m_chooseGifBtn = nullptr;
    QComboBox *m_placementCombo = nullptr;
    QWidget *m_fpsRowWidget = nullptr;
    QSpinBox *m_fpsSpin = nullptr;
    QPushButton *m_uploadBtn = nullptr;
    QPushButton *m_clearPicBtn = nullptr;
    QPushButton *m_clearGifBtn = nullptr;

    QWidget *m_progressWidget = nullptr;
    QLabel *m_progressLabel = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QPushButton *m_cancelBtn = nullptr;

    QTimer *m_previewTimer = nullptr;
    std::optional<ScreenMedia> m_media;
    int m_previewFrameIndex = 0;

    bool m_connected = false;
    bool m_busy = false;
    bool m_transferActive = false;
};

} // namespace keyglow
