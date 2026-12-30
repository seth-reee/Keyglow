#include "ScreenTab.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPixmap>
#include <QVBoxLayout>

#include <cmath>

namespace keyglow {

namespace {

int estimateGifUploadSeconds(int frameCount) {
    // 3000ms flash pause every 16th frame (including frame 0) + ~30ms per block * 30 blocks + ~1.5s HID overhead per frame
    const int slowPauses = (frameCount + 15) / 16;
    const double ms = slowPauses * 3000.0 + frameCount * (30 * 30.0 + 450.0) + 600.0;
    return std::max(1, static_cast<int>(std::lround(ms / 1000.0)));
}

} // namespace

ScreenTab::ScreenTab(QWidget *parent)
    : QWidget(parent) {
    buildUi();

    m_previewTimer = new QTimer(this);
    connect(m_previewTimer, &QTimer::timeout, this, &ScreenTab::onPreviewTick);
    updateControls();
}

void ScreenTab::buildUi() {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(12);

    // Quick controls: Clock + Active page
    m_quickGroup = new QGroupBox(QStringLiteral("Clock && Display Page"), this);
    auto *quickLayout = new QVBoxLayout(m_quickGroup);
    quickLayout->setSpacing(8);

    auto *quickRow = new QHBoxLayout();
    m_syncClockBtn = new QPushButton(QStringLiteral("Sync Clock && Date"), m_quickGroup);
    m_syncClockBtn->setToolTip(QStringLiteral("Set the keyboard's TFT clock and date to current local system time"));
    connect(m_syncClockBtn, &QPushButton::clicked, this, &ScreenTab::syncClockRequested);
    quickRow->addWidget(m_syncClockBtn);

    quickRow->addSpacing(12);
    quickRow->addWidget(new QLabel(QStringLiteral("Show Page:"), m_quickGroup));

    m_pageHomeBtn = new QPushButton(QStringLiteral("Home"), m_quickGroup);
    m_pagePictureBtn = new QPushButton(QStringLiteral("Picture"), m_quickGroup);
    m_pageGifBtn = new QPushButton(QStringLiteral("GIF"), m_quickGroup);
    connect(m_pageHomeBtn, &QPushButton::clicked, this, [this] { emit switchPageRequested(ScreenPage::Home); });
    connect(m_pagePictureBtn, &QPushButton::clicked, this, [this] { emit switchPageRequested(ScreenPage::Picture); });
    connect(m_pageGifBtn, &QPushButton::clicked, this, [this] { emit switchPageRequested(ScreenPage::Gif); });

    quickRow->addWidget(m_pageHomeBtn);
    quickRow->addWidget(m_pagePictureBtn);
    quickRow->addWidget(m_pageGifBtn);
    quickRow->addStretch(1);
    quickLayout->addLayout(quickRow);

    auto *clockHint = new QLabel(
        QStringLiteral("Uses the same wired VIA Raw HID interface (0xFF60). Note: the B75 Pro Max firmware renders 12 AM/PM as \"00\" in its built-in 12-hour clock."),
        m_quickGroup);
    clockHint->setWordWrap(true);
    clockHint->setForegroundRole(QPalette::PlaceholderText);
    quickLayout->addWidget(clockHint);

    root->addWidget(m_quickGroup);

    // Picture / GIF upload group
    m_mediaGroup = new QGroupBox(QStringLiteral("Custom Picture && GIF (160×96 TFT · RGB565)"), this);
    auto *mediaLayout = new QVBoxLayout(m_mediaGroup);
    mediaLayout->setSpacing(10);

    auto *previewAndMeta = new QHBoxLayout();
    previewAndMeta->setSpacing(14);

    // 2x crisp preview box (320x192 for 160x96 panel)
    m_previewLabel = new QLabel(QStringLiteral("No image or GIF selected\n(160×96 TFT preview)"), m_mediaGroup);
    m_previewLabel->setFixedSize(kScreenWidth * 2 + 4, kScreenHeight * 2 + 4);
    m_previewLabel->setAlignment(Qt::AlignCenter);
    m_previewLabel->setFrameShape(QFrame::StyledPanel);
    m_previewLabel->setAutoFillBackground(true);
    QPalette previewPal = m_previewLabel->palette();
    previewPal.setColor(QPalette::Window, QColor(18, 18, 22));
    previewPal.setColor(QPalette::WindowText, QColor(170, 170, 180));
    m_previewLabel->setPalette(previewPal);
    previewAndMeta->addWidget(m_previewLabel, 0, Qt::AlignTop);

    auto *sideCol = new QVBoxLayout();
    sideCol->setSpacing(8);

    auto *pickRow = new QHBoxLayout();
    m_choosePicBtn = new QPushButton(QStringLiteral("Choose Picture…"), m_mediaGroup);
    connect(m_choosePicBtn, &QPushButton::clicked, this, &ScreenTab::onChoosePicture);
    m_chooseGifBtn = new QPushButton(QStringLiteral("Choose GIF…"), m_mediaGroup);
    connect(m_chooseGifBtn, &QPushButton::clicked, this, &ScreenTab::onChooseGif);
    pickRow->addWidget(m_choosePicBtn);
    pickRow->addWidget(m_chooseGifBtn);
    sideCol->addLayout(pickRow);

    auto *optsForm = new QFormLayout();
    optsForm->setContentsMargins(0, 4, 0, 0);
    optsForm->setHorizontalSpacing(10);
    optsForm->setVerticalSpacing(6);

    m_placementCombo = new QComboBox(m_mediaGroup);
    m_placementCombo->addItem(QStringLiteral("Contain (keep aspect)"), static_cast<int>(ScreenPlacement::Contain));
    m_placementCombo->addItem(QStringLiteral("Fill (stretch 160×96)"), static_cast<int>(ScreenPlacement::Fill));
    connect(m_placementCombo, &QComboBox::currentIndexChanged, this, &ScreenTab::onPlacementChanged);
    optsForm->addRow(QStringLiteral("Fit:"), m_placementCombo);

    m_fpsRowWidget = new QWidget(m_mediaGroup);
    auto *fpsRow = new QHBoxLayout(m_fpsRowWidget);
    fpsRow->setContentsMargins(0, 0, 0, 0);
    m_fpsSpin = new QSpinBox(m_fpsRowWidget);
    m_fpsSpin->setRange(kScreenGifFpsMin, kScreenGifFpsMax);
    m_fpsSpin->setValue(kScreenGifFpsDefault);
    m_fpsSpin->setSuffix(QStringLiteral(" FPS"));
    connect(m_fpsSpin, &QSpinBox::valueChanged, this, &ScreenTab::onFpsChanged);
    fpsRow->addWidget(m_fpsSpin);
    fpsRow->addStretch(1);
    optsForm->addRow(QStringLiteral("GIF Speed:"), m_fpsRowWidget);

    sideCol->addLayout(optsForm);

    m_mediaInfoLabel = new QLabel(QStringLiteral("Choose a PNG/JPEG picture or an animated GIF to preview before uploading."), m_mediaGroup);
    m_mediaInfoLabel->setWordWrap(true);
    sideCol->addWidget(m_mediaInfoLabel);

    m_mediaNoteLabel = new QLabel(m_mediaGroup);
    m_mediaNoteLabel->setWordWrap(true);
    m_mediaNoteLabel->setForegroundRole(QPalette::PlaceholderText);
    m_mediaNoteLabel->setVisible(false);
    sideCol->addWidget(m_mediaNoteLabel);

    sideCol->addStretch(1);
    previewAndMeta->addLayout(sideCol, 1);
    mediaLayout->addLayout(previewAndMeta);

    // Upload & clear actions
    auto *actionRow = new QHBoxLayout();
    m_clearPicBtn = new QPushButton(QStringLiteral("Clear Picture"), m_mediaGroup);
    m_clearPicBtn->setToolTip(QStringLiteral("Erase the stored still picture on the keyboard"));
    connect(m_clearPicBtn, &QPushButton::clicked, this, &ScreenTab::onClearPictureClicked);

    m_clearGifBtn = new QPushButton(QStringLiteral("Clear GIF"), m_mediaGroup);
    m_clearGifBtn->setToolTip(QStringLiteral("Erase the stored GIF animation on the keyboard"));
    connect(m_clearGifBtn, &QPushButton::clicked, this, &ScreenTab::onClearGifClicked);

    m_uploadBtn = new QPushButton(QStringLiteral("Upload to Keyboard"), m_mediaGroup);
    m_uploadBtn->setDefault(false);
    connect(m_uploadBtn, &QPushButton::clicked, this, &ScreenTab::onUploadClicked);

    actionRow->addWidget(m_clearPicBtn);
    actionRow->addWidget(m_clearGifBtn);
    actionRow->addStretch(1);
    actionRow->addWidget(m_uploadBtn);
    mediaLayout->addLayout(actionRow);

    root->addWidget(m_mediaGroup);

    // Transfer progress bar
    m_progressWidget = new QWidget(this);
    auto *progLayout = new QHBoxLayout(m_progressWidget);
    progLayout->setContentsMargins(0, 0, 0, 0);
    progLayout->setSpacing(10);

    m_progressLabel = new QLabel(QStringLiteral("Ready"), m_progressWidget);
    m_progressBar = new QProgressBar(m_progressWidget);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);

    m_cancelBtn = new QPushButton(QStringLiteral("Cancel"), m_progressWidget);
    connect(m_cancelBtn, &QPushButton::clicked, this, [this] {
        m_cancelBtn->setEnabled(false);
        m_progressLabel->setText(QStringLiteral("Cancelling…"));
        emit cancelTransferRequested();
    });

    progLayout->addWidget(m_progressLabel);
    progLayout->addWidget(m_progressBar, 1);
    progLayout->addWidget(m_cancelBtn);
    m_progressWidget->setVisible(false);
    root->addWidget(m_progressWidget);

    root->addStretch(1);
}

ScreenPlacement ScreenTab::currentPlacement() const {
    return static_cast<ScreenPlacement>(m_placementCombo->currentData().toInt());
}

void ScreenTab::setDeviceAvailable(bool connected, bool busy) {
    m_connected = connected;
    m_busy = busy;
    if (!connected) {
        m_transferActive = false;
        m_progressWidget->setVisible(false);
    }
    updateControls();
}

void ScreenTab::setTransferProgress(int done, int total, const QString &stage) {
    m_transferActive = true;
    m_progressWidget->setVisible(true);
    m_progressLabel->setText(stage);
    m_progressBar->setRange(0, std::max(1, total));
    m_progressBar->setValue(done);
    m_cancelBtn->setEnabled(true);
    updateControls();
}

void ScreenTab::setTransferFinished(bool ok, bool cancelled, const QString &message) {
    Q_UNUSED(ok);
    Q_UNUSED(cancelled);
    Q_UNUSED(message);
    m_transferActive = false;
    m_progressWidget->setVisible(false);
    updateControls();
}

void ScreenTab::onChoosePicture() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Choose Picture for Keyboard TFT"),
        QString(),
        QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }

    ScreenMedia loaded;
    QString err;
    if (!ScreenProtocol::loadPicture(path, currentPlacement(), loaded, &err)) {
        QMessageBox::warning(this, QStringLiteral("Could Not Load Picture"), err);
        return;
    }

    m_previewTimer->stop();
    m_media = std::move(loaded);
    m_previewFrameIndex = 0;
    updatePreviewFrame();
    updateControls();
}

void ScreenTab::onChooseGif() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Choose Animated GIF for Keyboard TFT"),
        QString(),
        QStringLiteral("GIF Animations (*.gif);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }

    ScreenMedia loaded;
    QString err;
    if (!ScreenProtocol::loadGif(path, currentPlacement(), loaded, &err)) {
        QMessageBox::warning(this, QStringLiteral("Could Not Load GIF"), err);
        return;
    }

    m_media = std::move(loaded);
    m_previewFrameIndex = 0;
    m_fpsSpin->setValue(m_media->suggestedFps);
    updatePreviewFrame();
    if (m_media->previewFrames.size() > 1) {
        m_previewTimer->start(std::max(16, 1000 / m_fpsSpin->value()));
    } else {
        m_previewTimer->stop();
    }
    updateControls();
}

void ScreenTab::onPlacementChanged() {
    reloadSelectedMedia();
}

void ScreenTab::onFpsChanged(int fps) {
    if (m_media.has_value() && m_media->isGif && m_media->previewFrames.size() > 1) {
        m_previewTimer->start(std::max(16, 1000 / std::max(1, fps)));
    }
}

void ScreenTab::reloadSelectedMedia() {
    if (!m_media.has_value()) {
        return;
    }
    const QString path = m_media->sourcePath;
    const bool isGif = m_media->isGif;

    ScreenMedia reloaded;
    QString err;
    const bool ok = isGif
                        ? ScreenProtocol::loadGif(path, currentPlacement(), reloaded, &err)
                        : ScreenProtocol::loadPicture(path, currentPlacement(), reloaded, &err);
    if (!ok) {
        return;
    }

    m_media = std::move(reloaded);
    m_previewFrameIndex = 0;
    updatePreviewFrame();
    updateControls();
}

void ScreenTab::onPreviewTick() {
    if (!m_media.has_value() || m_media->previewFrames.isEmpty()) {
        m_previewTimer->stop();
        return;
    }
    m_previewFrameIndex = (m_previewFrameIndex + 1) % m_media->previewFrames.size();
    updatePreviewFrame();
}

void ScreenTab::updatePreviewFrame() {
    if (!m_media.has_value() || m_media->previewFrames.isEmpty()) {
        m_previewLabel->setPixmap(QPixmap());
        m_previewLabel->setText(QStringLiteral("No image or GIF selected\n(160×96 TFT preview)"));
        return;
    }

    const QImage &frame = m_media->previewFrames[m_previewFrameIndex % m_media->previewFrames.size()];
    const QPixmap pix = QPixmap::fromImage(
        frame.scaled(kScreenWidth * 2, kScreenHeight * 2, Qt::IgnoreAspectRatio, Qt::FastTransformation));
    m_previewLabel->setPixmap(pix);

    const QString baseName = QFileInfo(m_media->sourcePath).fileName();
    if (m_media->isGif) {
        const int frames = m_media->rgb565Frames.size();
        const int estSec = estimateGifUploadSeconds(frames);
        m_mediaInfoLabel->setText(
            QStringLiteral("<b>%1</b><br>GIF · %2 frame%3 · %4 bytes/frame · est. upload ~%5s")
                .arg(baseName.toHtmlEscaped())
                .arg(frames)
                .arg(frames == 1 ? QString() : QStringLiteral("s"))
                .arg(kScreenFrameBytes)
                .arg(estSec));
    } else {
        m_mediaInfoLabel->setText(
            QStringLiteral("<b>%1</b><br>Picture · 160×96 RGB565 (30,720 bytes · 552 HID reports)")
                .arg(baseName.toHtmlEscaped()));
    }

    m_mediaNoteLabel->setText(m_media->note);
    m_mediaNoteLabel->setVisible(!m_media->note.isEmpty());
}

void ScreenTab::onUploadClicked() {
    if (!m_connected || m_busy || !m_media.has_value() || m_media->rgb565Frames.isEmpty()) {
        return;
    }

    if (m_media->isGif) {
        m_progressWidget->setVisible(true);
        m_progressLabel->setText(QStringLiteral("Starting GIF upload…"));
        m_progressBar->setRange(0, ScreenProtocol::gifUploadReportCount(m_media->rgb565Frames.size()));
        m_progressBar->setValue(0);
        m_cancelBtn->setEnabled(true);
        emit uploadGifRequested(m_media->rgb565Frames, static_cast<quint8>(m_fpsSpin->value()));
    } else {
        m_progressWidget->setVisible(true);
        m_progressLabel->setText(QStringLiteral("Starting picture upload…"));
        m_progressBar->setRange(0, ScreenProtocol::pictureUploadReportCount());
        m_progressBar->setValue(0);
        m_cancelBtn->setEnabled(true);
        emit uploadPictureRequested(m_media->rgb565Frames.first());
    }
}

void ScreenTab::onClearPictureClicked() {
    if (!m_connected || m_busy) {
        return;
    }
    const auto reply = QMessageBox::question(
        this,
        QStringLiteral("Clear Stored Picture"),
        QStringLiteral("Erase the custom picture stored on the keyboard's TFT screen?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        emit clearPictureRequested();
    }
}

void ScreenTab::onClearGifClicked() {
    if (!m_connected || m_busy) {
        return;
    }
    const auto reply = QMessageBox::question(
        this,
        QStringLiteral("Clear Stored GIF"),
        QStringLiteral("Erase the custom GIF animation stored on the keyboard's TFT screen?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        emit clearGifRequested();
    }
}

void ScreenTab::updateControls() {
    const bool hwReady = m_connected && !m_busy && !m_transferActive;
    m_quickGroup->setEnabled(hwReady);

    // Allow picking/previewing images offline even before connecting; only hardware sends require hwReady.
    const bool allowFilePick = !m_transferActive;
    m_choosePicBtn->setEnabled(allowFilePick);
    m_chooseGifBtn->setEnabled(allowFilePick);
    m_placementCombo->setEnabled(allowFilePick);

    const bool isGif = m_media.has_value() && m_media->isGif;
    m_fpsRowWidget->setEnabled(allowFilePick && isGif);
    m_fpsSpin->setEnabled(allowFilePick && isGif);

    m_clearPicBtn->setEnabled(hwReady);
    m_clearGifBtn->setEnabled(hwReady);
    m_uploadBtn->setEnabled(hwReady && m_media.has_value() && !m_media->rgb565Frames.isEmpty());
    if (m_media.has_value()) {
        m_uploadBtn->setText(m_media->isGif ? QStringLiteral("Upload GIF to Keyboard")
                                            : QStringLiteral("Upload Picture to Keyboard"));
    } else {
        m_uploadBtn->setText(QStringLiteral("Upload to Keyboard"));
    }
}

} // namespace keyglow
