#include "MainWindow.h"
#include "AboutDialog.h"

#include <QApplication>
#include <QColorDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QStatusBar>
#include <QVBoxLayout>

#include <cmath>

namespace keyglow {

namespace {

struct ColorPreset {
    const char *label;
    uint8_t hue;
    uint8_t sat;
};

constexpr ColorPreset kColorPresets[] = {
    {"White",      0,   0},
    {"Warm White", 22,  95},
    {"Red",        0,   255},
    {"Orange",     14,  255},
    {"Gold",       32,  255},
    {"Green",      85,  255},
    {"Cyan",       128, 255},
    {"Blue",       170, 255},
    {"Purple",     202, 255},
    {"Magenta",    228, 255},
};

int percentOf255(int v) {
    return static_cast<int>(std::lround(v * 100.0 / 255.0));
}

QIcon makeHamburgerIcon(const QColor &color) {
    // Draw a crisp Breeze-style 3-bar hamburger icon directly so it never depends on
    // external SVG icon plugins (works identically on NixOS, KDE Plasma, and AppImages).
    QPixmap pm(22, 22);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(3.0, 5.0, 16.0, 2.0), 1.0, 1.0);
    p.drawRoundedRect(QRectF(3.0, 10.0, 16.0, 2.0), 1.0, 1.0);
    p.drawRoundedRect(QRectF(3.0, 15.0, 16.0, 2.0), 1.0, 1.0);
    p.end();
    return QIcon(pm);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Keyglow"));
    setMinimumWidth(660);
    buildUi();

    m_worker = new KeyboardWorker();
    m_worker->moveToThread(&m_workerThread);

    connect(&m_workerThread, &QThread::started, m_worker, &KeyboardWorker::start);
    connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);

    connect(m_worker, &KeyboardWorker::devicesUpdated, this, &MainWindow::onDevicesUpdated);
    connect(m_worker, &KeyboardWorker::deviceDisconnected, this, &MainWindow::onDeviceDisconnected);
    connect(m_worker, &KeyboardWorker::deviceReady, this, &MainWindow::onDeviceReady);
    connect(m_worker, &KeyboardWorker::lightingLoaded, this, &MainWindow::onLightingLoaded);
    connect(m_worker, &KeyboardWorker::previewApplied, this, &MainWindow::onPreviewApplied);
    connect(m_worker, &KeyboardWorker::stateSaved, this, &MainWindow::onStateSaved);
    connect(m_worker, &KeyboardWorker::stateReverted, this, &MainWindow::onStateReverted);
    connect(m_worker, &KeyboardWorker::operationError, this, &MainWindow::onOperationError);
    connect(m_worker, &KeyboardWorker::screenProgress, this, &MainWindow::onScreenProgress);
    connect(m_worker, &KeyboardWorker::screenOperationFinished, this, &MainWindow::onScreenOperationFinished);

    // Wire TFT screen tab signals to worker slots
    connect(m_screenTab, &ScreenTab::syncClockRequested, this, [this] {
        if (!m_connected || m_busy) return;
        m_busy = true;
        updateControlAvailability();
        statusBar()->showMessage(QStringLiteral("Syncing clock and date to keyboard TFT…"));
        QMetaObject::invokeMethod(m_worker, "syncScreenClock", Qt::QueuedConnection);
    });
    connect(m_screenTab, &ScreenTab::switchPageRequested, this, [this](ScreenPage page) {
        if (!m_connected || m_busy) return;
        m_busy = true;
        updateControlAvailability();
        statusBar()->showMessage(QStringLiteral("Switching keyboard TFT page…"));
        QMetaObject::invokeMethod(m_worker, "switchScreenPage", Qt::QueuedConnection, Q_ARG(keyglow::ScreenPage, page));
    });
    connect(m_screenTab, &ScreenTab::clearPictureRequested, this, [this] {
        if (!m_connected || m_busy) return;
        m_busy = true;
        updateControlAvailability();
        statusBar()->showMessage(QStringLiteral("Clearing stored picture…"));
        QMetaObject::invokeMethod(m_worker, "clearScreenPicture", Qt::QueuedConnection);
    });
    connect(m_screenTab, &ScreenTab::clearGifRequested, this, [this] {
        if (!m_connected || m_busy) return;
        m_busy = true;
        updateControlAvailability();
        statusBar()->showMessage(QStringLiteral("Clearing stored GIF…"));
        QMetaObject::invokeMethod(m_worker, "clearScreenGif", Qt::QueuedConnection);
    });
    connect(m_screenTab, &ScreenTab::uploadPictureRequested, this, [this](const QByteArray &rgb565) {
        if (!m_connected || m_busy) return;
        m_busy = true;
        updateControlAvailability();
        statusBar()->showMessage(QStringLiteral("Uploading 160×96 picture to keyboard TFT…"));
        QMetaObject::invokeMethod(m_worker, "uploadScreenPicture", Qt::QueuedConnection, Q_ARG(QByteArray, rgb565));
    });
    connect(m_screenTab, &ScreenTab::uploadGifRequested, this, [this](const QVector<QByteArray> &frames, quint8 fps) {
        if (!m_connected || m_busy) return;
        m_busy = true;
        updateControlAvailability();
        statusBar()->showMessage(QStringLiteral("Uploading %1-frame GIF (%2 FPS) to keyboard TFT…").arg(frames.size()).arg(fps));
        QMetaObject::invokeMethod(
            m_worker,
            "uploadScreenGif",
            Qt::QueuedConnection,
            Q_ARG(QVector<QByteArray>, frames),
            Q_ARG(quint8, fps));
    });
    connect(m_screenTab, &ScreenTab::cancelTransferRequested, this, [this] {
        if (m_worker) {
            m_worker->requestCancel();
        }
    });

    m_workerThread.start();
}

MainWindow::~MainWindow() {
    if (m_worker) {
        m_worker->requestCancel();
    }
    if (m_workerThread.isRunning()) {
        QMetaObject::invokeMethod(m_worker, "stop", Qt::BlockingQueuedConnection);
        m_workerThread.quit();
        m_workerThread.wait();
    }
}

void MainWindow::selectTab(int index) {
    if (m_tabs && index >= 0 && index < m_tabs->count() && m_tabs->isTabVisible(index)) {
        m_tabs->setCurrentIndex(index);
    }
}

void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(20, 20, 20, 14);
    root->setSpacing(12);

    // Header row
    auto *headerLayout = new QHBoxLayout();
    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(2);

    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(8);

    m_titleLabel = new QLabel(QStringLiteral("Keyglow"), central);
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 5);
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);
    titleRow->addWidget(m_titleLabel);

    m_deviceCombo = new QComboBox(central);
    m_deviceCombo->setVisible(false);
    m_deviceCombo->setToolTip(QStringLiteral("Select active keyboard"));
    connect(m_deviceCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onDeviceSelectorChanged);
    titleRow->addWidget(m_deviceCombo);
    titleRow->addStretch(1);

    m_deviceSubtitle = new QLabel(QStringLiteral("Searching for supported VIA keyboards…"), central);
    m_deviceSubtitle->setForegroundRole(QPalette::PlaceholderText);

    titleBox->addLayout(titleRow);
    titleBox->addWidget(m_deviceSubtitle);
    headerLayout->addLayout(titleBox, 1);

    m_connectionBadge = new QLabel(QStringLiteral("Scanning…"), central);
    m_connectionBadge->setAlignment(Qt::AlignCenter);
    m_connectionBadge->setMargin(6);
    m_connectionBadge->setFrameShape(QFrame::StyledPanel);
    headerLayout->addWidget(m_connectionBadge);

    m_reloadButton = new QPushButton(QStringLiteral("Reload"), central);
    m_reloadButton->setToolTip(QStringLiteral("Read current lighting values from the keyboard"));
    m_reloadButton->setEnabled(false);
    connect(m_reloadButton, &QPushButton::clicked, this, &MainWindow::onReloadClicked);
    headerLayout->addWidget(m_reloadButton);

    m_rescanButton = new QPushButton(QStringLiteral("Rescan"), central);
    m_rescanButton->setToolTip(QStringLiteral("Discover supported VIA hidraw interfaces via sysfs"));
    connect(m_rescanButton, &QPushButton::clicked, this, &MainWindow::onRescanClicked);
    headerLayout->addWidget(m_rescanButton);

    // Standard KDE-style hamburger menu button
    m_menuButton = new QToolButton(central);
    m_menuButton->setIcon(makeHamburgerIcon(palette().color(QPalette::WindowText)));
    m_menuButton->setIconSize(QSize(20, 20));
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setAutoRaise(true);
    m_menuButton->setToolTip(QStringLiteral("Open menu"));
    m_menuButton->setAccessibleName(QStringLiteral("Open menu"));
    m_menuButton->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));

    auto *appMenu = new QMenu(m_menuButton);

    m_actionRescan = appMenu->addAction(
        QIcon::fromTheme(QStringLiteral("view-refresh")),
        QStringLiteral("Rescan Keyboards"),
        QKeySequence::Refresh,
        this,
        &MainWindow::onRescanClicked);
    addAction(m_actionRescan);

    m_actionReload = appMenu->addAction(
        QIcon::fromTheme(QStringLiteral("document-revert")),
        QStringLiteral("Reload Lighting"),
        QKeySequence(Qt::CTRL | Qt::Key_R),
        this,
        &MainWindow::onReloadClicked);
    m_actionReload->setEnabled(false);
    addAction(m_actionReload);

    m_actionSyncClock = appMenu->addAction(
        QIcon::fromTheme(QStringLiteral("clock")),
        QStringLiteral("Sync TFT Clock && Date"),
        this,
        [this] {
            if (!m_connected || m_busy || !m_activeProfile || !m_activeProfile->hasTftScreen) return;
            m_busy = true;
            updateControlAvailability();
            statusBar()->showMessage(QStringLiteral("Syncing clock and date to keyboard TFT…"));
            QMetaObject::invokeMethod(m_worker, "syncScreenClock", Qt::QueuedConnection);
        });
    m_actionSyncClock->setEnabled(false);

    appMenu->addSeparator();

    appMenu->addAction(
        QApplication::windowIcon(),
        QStringLiteral("About Keyglow"),
        this,
        &MainWindow::onAboutKeyglow);

    QIcon kdeIcon = QIcon::fromTheme(QStringLiteral("kde"));
    if (kdeIcon.isNull()) {
        kdeIcon = QIcon::fromTheme(QStringLiteral("help-about"));
    }
    appMenu->addAction(kdeIcon, QStringLiteral("About KDE"), this, &MainWindow::onAboutKde);

    appMenu->addAction(
        QIcon::fromTheme(QStringLiteral("help-about")),
        QStringLiteral("About Qt"),
        this,
        &MainWindow::onAboutQt);

    appMenu->addSeparator();

    auto *quitAction = appMenu->addAction(
        QIcon::fromTheme(QStringLiteral("application-exit")),
        QStringLiteral("Quit"),
        QKeySequence::Quit,
        this,
        &QWidget::close);
    addAction(quitAction);

    m_menuButton->setMenu(appMenu);
    headerLayout->addWidget(m_menuButton);

    root->addLayout(headerLayout);

    // Inline notice / error banner
    m_noticeBanner = new QLabel(central);
    m_noticeBanner->setWordWrap(true);
    m_noticeBanner->setMargin(10);
    m_noticeBanner->setFrameShape(QFrame::StyledPanel);
    m_noticeBanner->setVisible(false);
    root->addWidget(m_noticeBanner);

    // Tabs: Lighting + TFT Screen (dynamically shown only on TFT-equipped keyboards)
    m_tabs = new QTabWidget(central);
    m_tabs->addTab(buildLightingTab(m_tabs), QStringLiteral("Lighting"));
    m_screenTab = new ScreenTab(m_tabs);
    m_tabs->addTab(m_screenTab, QStringLiteral("TFT Screen"));
    root->addWidget(m_tabs, 1);

    setCentralWidget(central);

    applyProfile(&KeyboardProfiles::yunziiB75ProMax());
    statusBar()->showMessage(QStringLiteral("Scanning for supported keyboards…"));
    updateControlAvailability();
}

QWidget *MainWindow::buildLightingTab(QWidget *parent) {
    auto *tab = new QWidget(parent);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(12);

    // Lighting group
    m_lightingGroup = new QGroupBox(QStringLiteral("Backlight (RGB Matrix · VIA Channel 3)"), tab);
    auto *groupLayout = new QVBoxLayout(m_lightingGroup);
    groupLayout->setSpacing(12);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);

    // Effect selector (populated per active KeyboardProfile)
    m_effectCombo = new QComboBox(m_lightingGroup);
    connect(m_effectCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onControlEdited);
    form->addRow(QStringLiteral("Effect:"), m_effectCombo);

    // Brightness slider
    auto *brightRow = new QHBoxLayout();
    m_brightnessSlider = new QSlider(Qt::Horizontal, m_lightingGroup);
    m_brightnessSlider->setRange(0, 255);
    m_brightnessValue = new QLabel(QStringLiteral("0 (0%)"), m_lightingGroup);
    m_brightnessValue->setMinimumWidth(84);
    m_brightnessValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(m_brightnessSlider, &QSlider::valueChanged, this, &MainWindow::onControlEdited);
    brightRow->addWidget(m_brightnessSlider, 1);
    brightRow->addWidget(m_brightnessValue);
    form->addRow(QStringLiteral("Brightness:"), brightRow);

    // Speed slider
    auto *speedRow = new QHBoxLayout();
    m_speedSlider = new QSlider(Qt::Horizontal, m_lightingGroup);
    m_speedSlider->setRange(0, 255);
    m_speedValue = new QLabel(QStringLiteral("0 (0%)"), m_lightingGroup);
    m_speedValue->setMinimumWidth(84);
    m_speedValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(m_speedSlider, &QSlider::valueChanged, this, &MainWindow::onControlEdited);
    speedRow->addWidget(m_speedSlider, 1);
    speedRow->addWidget(m_speedValue);
    form->addRow(QStringLiteral("Effect Speed:"), speedRow);

    groupLayout->addLayout(form);

    // Color controls container
    m_colorContainer = new QWidget(m_lightingGroup);
    auto *colorLayout = new QVBoxLayout(m_colorContainer);
    colorLayout->setContentsMargins(0, 4, 0, 0);
    colorLayout->setSpacing(10);

    auto *colorDivider = new QFrame(m_colorContainer);
    colorDivider->setFrameShape(QFrame::HLine);
    colorDivider->setFrameShadow(QFrame::Sunken);
    colorLayout->addWidget(colorDivider);

    auto *colorHeaderRow = new QHBoxLayout();
    auto *colorLabel = new QLabel(QStringLiteral("Color:"), m_colorContainer);
    m_colorSwatch = new ColorSwatchButton(m_colorContainer);
    m_colorSwatch->setToolTip(QStringLiteral("Choose a color (converted to QMK Hue/Saturation)"));
    connect(m_colorSwatch, &QPushButton::clicked, this, &MainWindow::onColorPickerRequested);

    auto *pickButton = new QPushButton(QStringLiteral("Pick Color…"), m_colorContainer);
    connect(pickButton, &QPushButton::clicked, this, &MainWindow::onColorPickerRequested);

    m_colorHexLabel = new QLabel(QStringLiteral("#FFFFFF"), m_colorContainer);
    m_colorHexLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    colorHeaderRow->addWidget(colorLabel);
    colorHeaderRow->addWidget(m_colorSwatch);
    colorHeaderRow->addWidget(pickButton);
    colorHeaderRow->addSpacing(8);
    colorHeaderRow->addWidget(m_colorHexLabel);
    colorHeaderRow->addStretch(1);
    colorLayout->addLayout(colorHeaderRow);

    // Preset swatches
    auto *presetsRow = new QHBoxLayout();
    presetsRow->setSpacing(6);
    auto *presetsLabel = new QLabel(QStringLiteral("Presets:"), m_colorContainer);
    presetsRow->addWidget(presetsLabel);
    for (const auto &preset : kColorPresets) {
        auto *btn = new ColorSwatchButton(m_colorContainer);
        btn->setMinimumSize(26, 24);
        btn->setMaximumSize(32, 24);
        btn->setColor(ViaProtocol::qmkHsToQColor(preset.hue, preset.sat));
        btn->setToolTip(QStringLiteral("%1 (H:%2, S:%3)")
                            .arg(QString::fromUtf8(preset.label))
                            .arg(preset.hue)
                            .arg(preset.sat));
        connect(btn, &QPushButton::clicked, this, [this, preset] {
            if (!m_connected) {
                return;
            }
            m_updatingUi = true;
            m_hueSlider->setValue(preset.hue);
            m_satSlider->setValue(preset.sat);
            m_updatingUi = false;
            onControlEdited();
        });
        presetsRow->addWidget(btn);
    }
    presetsRow->addStretch(1);
    colorLayout->addLayout(presetsRow);

    // Direct QMK Hue and Saturation sliders (0..255)
    auto *hsForm = new QFormLayout();
    hsForm->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    hsForm->setHorizontalSpacing(14);
    hsForm->setVerticalSpacing(8);

    auto *hueRow = new QHBoxLayout();
    m_hueSlider = new QSlider(Qt::Horizontal, m_colorContainer);
    m_hueSlider->setRange(0, 255);
    m_hueValue = new QLabel(QStringLiteral("0 / 255"), m_colorContainer);
    m_hueValue->setMinimumWidth(84);
    m_hueValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(m_hueSlider, &QSlider::valueChanged, this, &MainWindow::onControlEdited);
    hueRow->addWidget(m_hueSlider, 1);
    hueRow->addWidget(m_hueValue);
    hsForm->addRow(QStringLiteral("Hue:"), hueRow);

    auto *satRow = new QHBoxLayout();
    m_satSlider = new QSlider(Qt::Horizontal, m_colorContainer);
    m_satSlider->setRange(0, 255);
    m_satValue = new QLabel(QStringLiteral("255 (100%)"), m_colorContainer);
    m_satValue->setMinimumWidth(84);
    m_satValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    connect(m_satSlider, &QSlider::valueChanged, this, &MainWindow::onControlEdited);
    satRow->addWidget(m_satSlider, 1);
    satRow->addWidget(m_satValue);
    hsForm->addRow(QStringLiteral("Saturation:"), satRow);

    colorLayout->addLayout(hsForm);

    m_colorHint = new QLabel(
        QStringLiteral("QMK stores color as Hue (0–255) and Saturation (0–255); brightness is controlled separately. "
                       "Multi-color rainbow effects may ignore the selected color."),
        m_colorContainer);
    m_colorHint->setWordWrap(true);
    m_colorHint->setForegroundRole(QPalette::PlaceholderText);
    colorLayout->addWidget(m_colorHint);

    groupLayout->addWidget(m_colorContainer);
    layout->addWidget(m_lightingGroup);

    // Preview & persistence bar
    auto *footerTop = new QHBoxLayout();
    m_livePreviewCheck = new QCheckBox(QStringLiteral("Live preview on keyboard (RAM only until saved)"), tab);
    m_livePreviewCheck->setChecked(true);
    connect(m_livePreviewCheck, &QCheckBox::toggled, this, [this](bool checked) {
        updateControlAvailability();
        updateDirtyBanner();
        if (checked && m_connected && m_previewOutOfSync) {
            onPreviewClicked();
        }
    });
    footerTop->addWidget(m_livePreviewCheck);
    footerTop->addStretch(1);
    layout->addLayout(footerTop);

    auto *footerBottom = new QHBoxLayout();
    m_dirtyLabel = new QLabel(QStringLiteral("Waiting for keyboard…"), tab);
    footerBottom->addWidget(m_dirtyLabel, 1);

    m_previewButton = new QPushButton(QStringLiteral("Preview"), tab);
    m_previewButton->setToolTip(QStringLiteral("Send current settings to keyboard RAM without saving to EEPROM"));
    connect(m_previewButton, &QPushButton::clicked, this, &MainWindow::onPreviewClicked);
    footerBottom->addWidget(m_previewButton);

    m_revertButton = new QPushButton(QStringLiteral("Revert"), tab);
    m_revertButton->setToolTip(QStringLiteral("Restore the last saved/loaded settings to the keyboard"));
    connect(m_revertButton, &QPushButton::clicked, this, &MainWindow::onRevertClicked);
    footerBottom->addWidget(m_revertButton);

    m_saveButton = new QPushButton(QStringLiteral("Save to Keyboard"), tab);
    m_saveButton->setDefault(true);
    m_saveButton->setToolTip(QStringLiteral("Persist current lighting settings to keyboard EEPROM (VIA custom save)"));
    connect(m_saveButton, &QPushButton::clicked, this, &MainWindow::onSaveClicked);
    footerBottom->addWidget(m_saveButton);

    layout->addLayout(footerBottom);
    layout->addStretch(1);
    return tab;
}

void MainWindow::populateEffects(const KeyboardProfile &profile) {
    m_updatingUi = true;
    m_effectCombo->clear();
    for (const auto &opt : profile.effects) {
        m_effectCombo->addItem(
            QStringLiteral("%1 — %2").arg(opt.id, 2, 10, QLatin1Char('0')).arg(QString::fromUtf8(opt.name)),
            opt.id);
    }
    m_updatingUi = false;
}

void MainWindow::applyProfile(const KeyboardProfile *profile) {
    if (!profile) {
        return;
    }
    const bool changed = (m_activeProfile != profile);
    m_activeProfile = profile;

    if (changed) {
        populateEffects(*profile);
    }

    const bool hasTft = profile->hasTftScreen;
    if (m_tabs && m_tabs->count() > 1) {
        m_tabs->setTabVisible(1, hasTft);
        if (!hasTft && m_tabs->currentIndex() == 1) {
            m_tabs->setCurrentIndex(0);
        }
    }
    if (m_actionSyncClock) {
        m_actionSyncClock->setVisible(hasTft);
    }
}

void MainWindow::onDevicesUpdated(const QVector<HidDeviceInfo> &devices, const QString &activeDevicePath) {
    m_updatingDeviceCombo = true;
    m_deviceCombo->clear();

    int selectedIdx = 0;
    for (int i = 0; i < devices.size(); ++i) {
        const auto &d = devices[i];
        const QString label = d.accessible
                                  ? QStringLiteral("%1 (%2)").arg(d.displayName, d.devicePath)
                                  : QStringLiteral("%1 (%2 · No Access)").arg(d.displayName, d.devicePath);
        m_deviceCombo->addItem(label, d.devicePath);
        if (d.devicePath == activeDevicePath) {
            selectedIdx = i;
        }
    }

    const bool showSwitcher = (devices.size() > 1);
    m_deviceCombo->setVisible(showSwitcher);
    m_titleLabel->setVisible(!showSwitcher);
    if (showSwitcher && selectedIdx < m_deviceCombo->count()) {
        m_deviceCombo->setCurrentIndex(selectedIdx);
    }
    m_updatingDeviceCombo = false;
}

void MainWindow::onDeviceSelectorChanged(int index) {
    if (m_updatingDeviceCombo || index < 0) {
        return;
    }
    const QString path = m_deviceCombo->itemData(index).toString();
    if (path.isEmpty()) {
        return;
    }
    m_busy = true;
    updateControlAvailability();
    m_connectionBadge->setText(QStringLiteral("Connecting…"));
    statusBar()->showMessage(QStringLiteral("Switching to %1…").arg(m_deviceCombo->currentText()));
    QMetaObject::invokeMethod(m_worker, "selectDevice", Qt::QueuedConnection, Q_ARG(QString, path));
}

void MainWindow::onDeviceDisconnected(const QString &reason, bool permissionIssue, const QString &devicePath) {
    m_connected = false;
    m_busy = false;
    m_previewOutOfSync = false;
    m_savedState.reset();
    m_lastSentState.reset();

    m_connectionBadge->setText(permissionIssue ? QStringLiteral("No Access") : QStringLiteral("Disconnected"));
    if (permissionIssue && !devicePath.isEmpty()) {
        m_deviceSubtitle->setText(QStringLiteral("%1 (permission denied)").arg(devicePath));
    } else {
        m_titleLabel->setText(QStringLiteral("Keyglow"));
        m_deviceSubtitle->setText(QStringLiteral("YUNZII B75 Pro Max / Keychron R3 · Wired USB mode"));
    }

    showNotice(reason, true);
    statusBar()->showMessage(permissionIssue ? QStringLiteral("Permission denied on VIA hidraw interface.")
                                             : QStringLiteral("No supported keyboard connected."));
    updateControlAvailability();
    updateDirtyBanner();
}

void MainWindow::onDeviceReady(
    const HidDeviceInfo &info,
    quint16 protocolVersion,
    const RgbMatrixState &state) {
    const KeyboardProfile *profile = KeyboardProfiles::findById(info.profileId);
    if (!profile) {
        profile = &KeyboardProfiles::yunziiB75ProMax();
    }
    applyProfile(profile);

    m_connected = true;
    m_busy = false;
    m_previewOutOfSync = false;
    m_savedState = state;
    m_lastSentState = state;

    m_titleLabel->setText(profile->displayName);
    const QString iface = info.interfaceNumber.isEmpty() ? QStringLiteral("?") : info.interfaceNumber;
    m_deviceSubtitle->setText(
        QStringLiteral("USB %1:%2 · %3 (if%4) · VIA v%5")
            .arg(info.vendorId, 4, 16, QLatin1Char('0'))
            .arg(info.productId, 4, 16, QLatin1Char('0'))
            .arg(info.devicePath, iface)
            .arg(protocolVersion));
    m_connectionBadge->setText(QStringLiteral("Connected"));

    clearNotice();
    applyStateToControls(state);
    updateControlAvailability();
    updateDirtyBanner();
    statusBar()->showMessage(
        QStringLiteral("Loaded %1 lighting from %2 (Effect: %3).")
            .arg(profile->displayName, info.devicePath, profile->effectName(state.effect)),
        4000);
}

void MainWindow::onLightingLoaded(const RgbMatrixState &state) {
    m_busy = false;
    m_previewOutOfSync = false;
    m_savedState = state;
    m_lastSentState = state;

    clearNotice();
    applyStateToControls(state);
    updateControlAvailability();
    updateDirtyBanner();
    statusBar()->showMessage(QStringLiteral("Reloaded current lighting from keyboard."), 3000);
}

void MainWindow::onPreviewApplied(const RgbMatrixState &state) {
    m_lastSentState = state;
    m_previewOutOfSync = (readStateFromControls() != state);
    updateControlAvailability();
    updateDirtyBanner();
    statusBar()->showMessage(QStringLiteral("Preview updated on keyboard (not yet saved to EEPROM)."), 2500);
}

void MainWindow::onStateSaved(const RgbMatrixState &state) {
    m_busy = false;
    m_savedState = state;
    m_lastSentState = state;
    m_previewOutOfSync = (readStateFromControls() != state);

    clearNotice();
    updateControlAvailability();
    updateDirtyBanner();
    statusBar()->showMessage(QStringLiteral("Lighting settings saved to keyboard EEPROM."), 4000);
}

void MainWindow::onStateReverted(const RgbMatrixState &state) {
    m_busy = false;
    m_savedState = state;
    m_lastSentState = state;
    m_previewOutOfSync = false;

    clearNotice();
    applyStateToControls(state);
    updateControlAvailability();
    updateDirtyBanner();
    statusBar()->showMessage(QStringLiteral("Reverted keyboard lighting to last saved state."), 3500);
}

void MainWindow::onOperationError(const QString &message, bool disconnected) {
    m_busy = false;
    if (!disconnected) {
        showNotice(message, true);
        statusBar()->showMessage(message, 5000);
    }
    updateControlAvailability();
    updateDirtyBanner();
}

void MainWindow::onScreenProgress(int done, int total, const QString &stage) {
    if (m_screenTab) {
        m_screenTab->setTransferProgress(done, total, stage);
    }
    statusBar()->showMessage(QStringLiteral("%1 (%2 / %3 reports)").arg(stage).arg(done).arg(total));
}

void MainWindow::onScreenOperationFinished(bool ok, bool cancelled, const QString &message) {
    m_busy = false;
    if (m_screenTab) {
        m_screenTab->setTransferFinished(ok, cancelled, message);
    }
    if (ok) {
        clearNotice();
    } else if (cancelled) {
        showNotice(message, false);
    }
    statusBar()->showMessage(message, 5000);
    updateControlAvailability();
}

void MainWindow::applyStateToControls(const RgbMatrixState &state) {
    m_updatingUi = true;

    int comboIdx = m_effectCombo->findData(state.effect);
    if (comboIdx < 0) {
        m_effectCombo->addItem(
            QStringLiteral("%1 — Unknown Effect").arg(state.effect, 2, 10, QLatin1Char('0')),
            state.effect);
        comboIdx = m_effectCombo->count() - 1;
    }
    m_effectCombo->setCurrentIndex(comboIdx);
    m_brightnessSlider->setValue(state.brightness);
    m_speedSlider->setValue(state.speed);
    m_hueSlider->setValue(state.hue);
    m_satSlider->setValue(state.saturation);

    m_updatingUi = false;
    updateReadouts();
    updateControlAvailability();
}

RgbMatrixState MainWindow::readStateFromControls() const {
    RgbMatrixState state;
    state.effect = static_cast<uint8_t>(m_effectCombo->currentData().toUInt());
    state.brightness = static_cast<uint8_t>(m_brightnessSlider->value());
    state.speed = static_cast<uint8_t>(m_speedSlider->value());
    state.hue = static_cast<uint8_t>(m_hueSlider->value());
    state.saturation = static_cast<uint8_t>(m_satSlider->value());
    return state;
}

void MainWindow::updateReadouts() {
    const int b = m_brightnessSlider->value();
    const int s = m_speedSlider->value();
    const int h = m_hueSlider->value();
    const int sat = m_satSlider->value();

    m_brightnessValue->setText(QStringLiteral("%1 (%2%)").arg(b).arg(percentOf255(b)));
    m_speedValue->setText(QStringLiteral("%1 (%2%)").arg(s).arg(percentOf255(s)));
    m_hueValue->setText(QStringLiteral("%1 / 255").arg(h));
    m_satValue->setText(QStringLiteral("%1 (%2%)").arg(sat).arg(percentOf255(sat)));

    const QColor previewColor = ViaProtocol::qmkHsToQColor(
        static_cast<uint8_t>(h),
        static_cast<uint8_t>(sat));
    m_colorSwatch->setColor(previewColor);
    m_colorHexLabel->setText(previewColor.name(QColor::HexRgb).toUpper());
}

void MainWindow::updateControlAvailability() {
    const bool active = m_connected && !m_busy;
    const bool hasTft = m_activeProfile && m_activeProfile->hasTftScreen;

    m_lightingGroup->setEnabled(active);
    m_reloadButton->setEnabled(active);
    m_rescanButton->setEnabled(!m_busy);
    m_deviceCombo->setEnabled(!m_busy);
    if (m_actionRescan) m_actionRescan->setEnabled(!m_busy);
    if (m_actionReload) m_actionReload->setEnabled(active);
    if (m_actionSyncClock) {
        m_actionSyncClock->setVisible(hasTft);
        m_actionSyncClock->setEnabled(active && hasTft);
    }

    if (m_screenTab) {
        m_screenTab->setDeviceAvailable(m_connected && hasTft, m_busy);
    }

    const uint8_t effectId = static_cast<uint8_t>(m_effectCombo->currentData().toUInt());
    const bool speedOk = m_activeProfile ? m_activeProfile->isSpeedEnabled(effectId) : (effectId != 0);
    const bool colorOk = m_activeProfile ? m_activeProfile->isColorEnabled(effectId) : (effectId != 0);

    m_speedSlider->setEnabled(active && speedOk);
    m_speedValue->setEnabled(active && speedOk);
    m_colorContainer->setEnabled(active && colorOk);

    const bool hasChanges = m_connected && m_savedState.has_value() && (readStateFromControls() != *m_savedState);
    const bool needsManualPreview = active && !m_livePreviewCheck->isChecked()
                                    && (!m_lastSentState.has_value() || readStateFromControls() != *m_lastSentState);

    m_previewButton->setVisible(!m_livePreviewCheck->isChecked());
    m_previewButton->setEnabled(needsManualPreview);
    m_revertButton->setEnabled(active && (hasChanges || (m_lastSentState.has_value() && m_savedState.has_value() && *m_lastSentState != *m_savedState)));
    m_saveButton->setEnabled(active && hasChanges);
}

void MainWindow::updateDirtyBanner() {
    if (!m_connected || !m_savedState.has_value()) {
        m_dirtyLabel->setText(QStringLiteral("No active keyboard connection."));
        return;
    }

    const RgbMatrixState current = readStateFromControls();
    if (current == *m_savedState) {
        m_dirtyLabel->setText(QStringLiteral("Matches keyboard settings."));
    } else if (m_lastSentState.has_value() && current == *m_lastSentState) {
        m_dirtyLabel->setText(QStringLiteral("Previewing unsaved changes in keyboard RAM."));
    } else {
        m_dirtyLabel->setText(QStringLiteral("Unsaved changes (not yet sent to keyboard)."));
    }
}

void MainWindow::showNotice(const QString &message, bool isError) {
    Q_UNUSED(isError);
    m_noticeBanner->setText(message);
    m_noticeBanner->setVisible(true);
}

void MainWindow::clearNotice() {
    m_noticeBanner->clear();
    m_noticeBanner->setVisible(false);
}

void MainWindow::onControlEdited() {
    updateReadouts();
    updateControlAvailability();
    updateDirtyBanner();

    if (m_updatingUi || !m_connected) {
        return;
    }

    const RgbMatrixState desired = readStateFromControls();
    if (m_livePreviewCheck->isChecked()) {
        m_previewOutOfSync = false;
        QMetaObject::invokeMethod(m_worker, "previewState", Qt::QueuedConnection, Q_ARG(keyglow::RgbMatrixState, desired));
    } else {
        m_previewOutOfSync = (!m_lastSentState.has_value() || desired != *m_lastSentState);
        updateControlAvailability();
    }
}

void MainWindow::onColorPickerRequested() {
    if (!m_connected) {
        return;
    }
    const QColor initial = ViaProtocol::qmkHsToQColor(
        static_cast<uint8_t>(m_hueSlider->value()),
        static_cast<uint8_t>(m_satSlider->value()));
    const QColor chosen = QColorDialog::getColor(initial, this, QStringLiteral("Choose Backlight Color"));
    if (!chosen.isValid()) {
        return;
    }

    uint8_t h = static_cast<uint8_t>(m_hueSlider->value());
    uint8_t s = static_cast<uint8_t>(m_satSlider->value());
    ViaProtocol::qColorToQmkHs(chosen, h, s);

    m_updatingUi = true;
    m_hueSlider->setValue(h);
    m_satSlider->setValue(s);
    m_updatingUi = false;
    onControlEdited();
}

void MainWindow::onPreviewClicked() {
    if (!m_connected || m_busy) {
        return;
    }
    const RgbMatrixState desired = readStateFromControls();
    QMetaObject::invokeMethod(m_worker, "previewState", Qt::QueuedConnection, Q_ARG(keyglow::RgbMatrixState, desired));
}

void MainWindow::onSaveClicked() {
    if (!m_connected || m_busy) {
        return;
    }
    m_busy = true;
    updateControlAvailability();
    statusBar()->showMessage(QStringLiteral("Saving lighting settings to keyboard EEPROM…"));
    const RgbMatrixState desired = readStateFromControls();
    QMetaObject::invokeMethod(m_worker, "saveState", Qt::QueuedConnection, Q_ARG(keyglow::RgbMatrixState, desired));
}

void MainWindow::onRevertClicked() {
    if (!m_connected || m_busy || !m_savedState.has_value()) {
        return;
    }
    m_busy = true;
    updateControlAvailability();
    statusBar()->showMessage(QStringLiteral("Reverting lighting to last saved state…"));
    QMetaObject::invokeMethod(m_worker, "revertState", Qt::QueuedConnection, Q_ARG(keyglow::RgbMatrixState, *m_savedState));
}

void MainWindow::onRescanClicked() {
    if (m_busy) {
        return;
    }
    m_busy = true;
    updateControlAvailability();
    m_connectionBadge->setText(QStringLiteral("Scanning…"));
    statusBar()->showMessage(QStringLiteral("Rescanning for supported keyboards…"));
    QMetaObject::invokeMethod(m_worker, "rescanAndLoad", Qt::QueuedConnection);
}

void MainWindow::onReloadClicked() {
    if (!m_connected || m_busy) {
        return;
    }
    m_busy = true;
    updateControlAvailability();
    statusBar()->showMessage(QStringLiteral("Reloading lighting state from keyboard…"));
    QMetaObject::invokeMethod(m_worker, "reloadLighting", Qt::QueuedConnection);
}

void MainWindow::onAboutKeyglow() {
    AboutDialog dlg(this);
    dlg.exec();
}

void MainWindow::onAboutKde() {
    AboutDialog::showAboutKde(this);
}

void MainWindow::onAboutQt() {
    QMessageBox::aboutQt(this, QStringLiteral("About Qt"));
}

} // namespace keyglow
