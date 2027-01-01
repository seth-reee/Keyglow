#pragma once

#include "ColorSwatchButton.h"
#include "HidDevice.h"
#include "KeyboardProfile.h"
#include "KeyboardWorker.h"
#include "ScreenTab.h"
#include "ViaProtocol.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QThread>
#include <QToolButton>

#include <optional>

namespace keyglow {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void selectTab(int index);

private slots:
    void onDevicesUpdated(const QVector<keyglow::HidDeviceInfo> &devices, const QString &activeDevicePath);
    void onDeviceDisconnected(const QString &reason, bool permissionIssue, const QString &devicePath);
    void onDeviceReady(const keyglow::HidDeviceInfo &info, quint16 protocolVersion, const keyglow::RgbMatrixState &state);
    void onLightingLoaded(const keyglow::RgbMatrixState &state);
    void onPreviewApplied(const keyglow::RgbMatrixState &state);
    void onStateSaved(const keyglow::RgbMatrixState &state);
    void onStateReverted(const keyglow::RgbMatrixState &state);
    void onOperationError(const QString &message, bool disconnected);
    void onScreenProgress(int done, int total, const QString &stage);
    void onScreenOperationFinished(bool ok, bool cancelled, const QString &message);

    void onDeviceSelectorChanged(int index);
    void onControlEdited();
    void onColorPickerRequested();
    void onPreviewClicked();
    void onSaveClicked();
    void onRevertClicked();
    void onRescanClicked();
    void onReloadClicked();
    void onAboutKeyglow();
    void onAboutKde();
    void onAboutQt();

private:
    void buildUi();
    QWidget *buildLightingTab(QWidget *parent);
    void applyProfile(const KeyboardProfile *profile);
    void populateEffects(const KeyboardProfile &profile);
    void applyStateToControls(const RgbMatrixState &state);
    RgbMatrixState readStateFromControls() const;
    void updateControlAvailability();
    void updateDirtyBanner();
    void updateReadouts();
    void showNotice(const QString &message, bool isError);
    void clearNotice();

    QThread m_workerThread;
    KeyboardWorker *m_worker = nullptr;

    // Connection header
    QLabel *m_titleLabel = nullptr;
    QComboBox *m_deviceCombo = nullptr;
    QLabel *m_deviceSubtitle = nullptr;
    QLabel *m_connectionBadge = nullptr;
    QPushButton *m_rescanButton = nullptr;
    QPushButton *m_reloadButton = nullptr;
    QToolButton *m_menuButton = nullptr;
    QAction *m_actionRescan = nullptr;
    QAction *m_actionReload = nullptr;
    QAction *m_actionSyncClock = nullptr;
    QLabel *m_noticeBanner = nullptr;

    QTabWidget *m_tabs = nullptr;
    ScreenTab *m_screenTab = nullptr;

    // Lighting controls
    QGroupBox *m_lightingGroup = nullptr;
    QComboBox *m_effectCombo = nullptr;
    QSlider *m_brightnessSlider = nullptr;
    QLabel *m_brightnessValue = nullptr;
    QSlider *m_speedSlider = nullptr;
    QLabel *m_speedValue = nullptr;

    QWidget *m_colorContainer = nullptr;
    ColorSwatchButton *m_colorSwatch = nullptr;
    QLabel *m_colorHexLabel = nullptr;
    QSlider *m_hueSlider = nullptr;
    QLabel *m_hueValue = nullptr;
    QSlider *m_satSlider = nullptr;
    QLabel *m_satValue = nullptr;
    QLabel *m_colorHint = nullptr;

    // Footer preview / save actions
    QCheckBox *m_livePreviewCheck = nullptr;
    QLabel *m_dirtyLabel = nullptr;
    QPushButton *m_previewButton = nullptr;
    QPushButton *m_revertButton = nullptr;
    QPushButton *m_saveButton = nullptr;

    const KeyboardProfile *m_activeProfile = nullptr;
    bool m_connected = false;
    bool m_busy = false;
    bool m_updatingUi = false;
    bool m_updatingDeviceCombo = false;
    bool m_previewOutOfSync = false;

    std::optional<RgbMatrixState> m_savedState;
    std::optional<RgbMatrixState> m_lastSentState;
};

} // namespace keyglow
