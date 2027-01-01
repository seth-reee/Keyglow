#pragma once

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

namespace keyglow {

constexpr uint16_t kYunziiVendorId = 0x28E9;
constexpr uint16_t kYunziiB75ProMaxProductId = 0x31C8;
constexpr uint16_t kKeychronVendorId = 0x3434;
constexpr uint16_t kViaUsagePage = 0xFF60;
constexpr uint16_t kViaUsage = 0x61;
constexpr int kViaReportSize = 64;

enum class HidError {
    None,
    NotFound,
    PermissionDenied,
    OpenFailed,
    Timeout,
    Disconnected,
    IoError,
    InvalidResponse,
};

struct HidDeviceInfo {
    QString devicePath;      // e.g. /dev/hidraw2
    QString profileId;       // e.g. "yunzii-b75-pro-max" or "keychron-r3"
    QString displayName;     // e.g. "YUNZII B75 Pro Max" or "Keychron R3"
    QString hidName;         // e.g. SmartCloud YUNZII B75 PRO MAX Keyboard
    QString hidPhys;         // e.g. usb-0000:0d:00.3-4/input1
    QString interfaceNumber; // e.g. 01
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    int inputReportBytes = 0;
    int outputReportBytes = 0;
    bool usesReportIds = false;
    bool accessible = false;

    bool isValid() const { return !devicePath.isEmpty(); }
    bool operator==(const HidDeviceInfo &other) const = default;
};

struct HidTransferResult {
    HidError error = HidError::None;
    QString errorMessage;
    QByteArray response;

    bool ok() const { return error == HidError::None; }
};

struct DescriptorInfo {
    bool valid = false;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    int inputReportBytes = 0;
    int outputReportBytes = 0;
    bool usesReportIds = false;
};

class HidDevice {
public:
    HidDevice() = default;
    ~HidDevice();

    HidDevice(const HidDevice &) = delete;
    HidDevice &operator=(const HidDevice &) = delete;

    static DescriptorInfo parseReportDescriptor(const QByteArray &descriptor);

    // Discovers all connected VIA Raw HID (0xFF60:0x61) interfaces matching registered keyboard profiles.
    static QVector<HidDeviceInfo> discoverAllSupported(
        uint16_t usagePage = kViaUsagePage,
        uint16_t usage = kViaUsage);

    // Convenience helper returning the first accessible device (or first discovered if none accessible).
    static std::optional<HidDeviceInfo> discoverViaInterface(const QString &preferredDevicePath = {});

    bool open(const HidDeviceInfo &info, QString *errorMessage = nullptr, HidError *errorOut = nullptr);
    void close();
    bool isOpen() const { return m_fd >= 0; }
    const HidDeviceInfo &info() const { return m_info; }

    // Sends a VIA report (sized dynamically to the device's outputReportBytes) and waits for the reply.
    // Expects response[0] to match request[0] or 0xFF (VIA id_unhandled).
    HidTransferResult exchange(const QByteArray &request, int timeoutMs = 500);

private:
    void drainPendingInput();
    bool waitForEvent(short events, int timeoutMs, HidError *errorOut, QString *errorMessage);

    int m_fd = -1;
    HidDeviceInfo m_info;
};

} // namespace keyglow

Q_DECLARE_METATYPE(keyglow::HidDeviceInfo)
Q_DECLARE_METATYPE(QVector<keyglow::HidDeviceInfo>)
