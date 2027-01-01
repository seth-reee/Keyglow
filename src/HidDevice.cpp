#include "HidDevice.h"
#include "KeyboardProfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace keyglow {

namespace {

QByteArray readSysfsFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

QString ueventValue(const QByteArray &uevent, const QByteArray &key) {
    const QByteArray prefix = key + "=";
    for (const QByteArray &line : uevent.split('\n')) {
        if (line.startsWith(prefix)) {
            return QString::fromUtf8(line.mid(prefix.size())).trimmed();
        }
    }
    return {};
}

bool parseHidId(const QString &hidId, uint16_t &busType, uint16_t &vid, uint16_t &pid) {
    const QStringList parts = hidId.split(':');
    if (parts.size() != 3) {
        return false;
    }
    bool ok0 = false, ok1 = false, ok2 = false;
    const uint b = parts[0].toUInt(&ok0, 16);
    const uint v = parts[1].toUInt(&ok1, 16);
    const uint p = parts[2].toUInt(&ok2, 16);
    if (!ok0 || !ok1 || !ok2) {
        return false;
    }
    busType = static_cast<uint16_t>(b);
    vid = static_cast<uint16_t>(v);
    pid = static_cast<uint16_t>(p);
    return true;
}

bool isDisconnectErrno(int err) {
    return err == ENODEV || err == ENXIO || err == EIO || err == ESHUTDOWN || err == EPIPE;
}

} // namespace

HidDevice::~HidDevice() {
    close();
}

DescriptorInfo HidDevice::parseReportDescriptor(const QByteArray &descriptor) {
    DescriptorInfo info;
    if (descriptor.isEmpty()) {
        return info;
    }

    uint16_t currentUsagePage = 0;
    uint16_t firstUsage = 0;
    bool capturedTopCollection = false;
    uint32_t reportSizeBits = 0;
    uint32_t reportCount = 0;
    int inputBits = 0;
    int outputBits = 0;

    int i = 0;
    const int n = descriptor.size();
    while (i < n) {
        const uint8_t prefix = static_cast<uint8_t>(descriptor[i++]);
        if (prefix == 0xFE) {
            // Long item: dataSize, longItemTag, data...
            if (i + 2 > n) {
                break;
            }
            const uint8_t dataSize = static_cast<uint8_t>(descriptor[i]);
            i += 2 + dataSize;
            continue;
        }

        const uint8_t sizeCode = prefix & 0x03;
        const int dataLen = (sizeCode == 3) ? 4 : sizeCode;
        const uint8_t type = (prefix >> 2) & 0x03; // 0=Main, 1=Global, 2=Local
        const uint8_t tag = (prefix >> 4) & 0x0F;

        if (i + dataLen > n) {
            break;
        }

        uint32_t value = 0;
        for (int b = 0; b < dataLen; ++b) {
            value |= static_cast<uint32_t>(static_cast<uint8_t>(descriptor[i + b])) << (8 * b);
        }
        i += dataLen;

        if (type == 1) { // Global
            switch (tag) {
            case 0x0: // Usage Page
                currentUsagePage = static_cast<uint16_t>(value);
                break;
            case 0x7: // Report Size
                reportSizeBits = value;
                break;
            case 0x8: // Report ID
                info.usesReportIds = true;
                break;
            case 0x9: // Report Count
                reportCount = value;
                break;
            default:
                break;
            }
        } else if (type == 2) { // Local
            if (tag == 0x0 && !capturedTopCollection && firstUsage == 0) {
                firstUsage = static_cast<uint16_t>(value);
            }
        } else if (type == 0) { // Main
            switch (tag) {
            case 0xA: // Collection
                if (!capturedTopCollection) {
                    info.usagePage = currentUsagePage;
                    info.usage = firstUsage;
                    capturedTopCollection = true;
                }
                break;
            case 0x8: // Input
                inputBits += static_cast<int>(reportSizeBits * reportCount);
                break;
            case 0x9: // Output
                outputBits += static_cast<int>(reportSizeBits * reportCount);
                break;
            default:
                break;
            }
        }
    }

    info.inputReportBytes = (inputBits + 7) / 8;
    info.outputReportBytes = (outputBits + 7) / 8;
    info.valid = capturedTopCollection;
    return info;
}

QVector<HidDeviceInfo> HidDevice::discoverAllSupported(uint16_t usagePage, uint16_t usage) {
    QVector<HidDeviceInfo> found;
    QDir hidrawDir(QStringLiteral("/sys/class/hidraw"));
    const QStringList nodes = hidrawDir.entryList({QStringLiteral("hidraw*")}, QDir::Dirs, QDir::Name);

    for (const QString &node : nodes) {
        const QString devBase = hidrawDir.filePath(node + QStringLiteral("/device/"));
        const QByteArray uevent = readSysfsFile(devBase + QStringLiteral("uevent"));
        if (uevent.isEmpty()) {
            continue;
        }

        uint16_t busType = 0, vid = 0, pid = 0;
        if (!parseHidId(ueventValue(uevent, "HID_ID"), busType, vid, pid)) {
            continue;
        }
        // 0x0003 = BUS_USB
        if (busType != 0x0003) {
            continue;
        }

        const KeyboardProfile *profile = KeyboardProfiles::findByVidPid(vid, pid);
        if (!profile) {
            continue;
        }

        const QByteArray reportDesc = readSysfsFile(devBase + QStringLiteral("report_descriptor"));
        const DescriptorInfo parsed = parseReportDescriptor(reportDesc);
        if (!parsed.valid || parsed.usagePage != usagePage || parsed.usage != usage) {
            continue;
        }

        HidDeviceInfo result;
        result.devicePath = QStringLiteral("/dev/") + node;
        result.profileId = profile->id;
        result.displayName = profile->displayName;
        result.hidName = ueventValue(uevent, "HID_NAME");
        result.hidPhys = ueventValue(uevent, "HID_PHYS");
        result.interfaceNumber = QString::fromUtf8(
            readSysfsFile(devBase + QStringLiteral("../bInterfaceNumber"))).trimmed();
        result.vendorId = vid;
        result.productId = pid;
        result.usagePage = parsed.usagePage;
        result.usage = parsed.usage;
        result.inputReportBytes = parsed.inputReportBytes;
        result.outputReportBytes = parsed.outputReportBytes;
        result.usesReportIds = parsed.usesReportIds;

        const QByteArray devPathUtf8 = result.devicePath.toUtf8();
        result.accessible = (::access(devPathUtf8.constData(), R_OK | W_OK) == 0);
        found.append(result);
    }

    return found;
}

std::optional<HidDeviceInfo> HidDevice::discoverViaInterface(const QString &preferredDevicePath) {
    const QVector<HidDeviceInfo> all = discoverAllSupported();
    if (all.isEmpty()) {
        return std::nullopt;
    }

    if (!preferredDevicePath.isEmpty()) {
        for (const auto &dev : all) {
            if (dev.devicePath == preferredDevicePath) {
                return dev;
            }
        }
    }

    for (const auto &dev : all) {
        if (dev.accessible) {
            return dev;
        }
    }
    return all.first();
}

bool HidDevice::open(const HidDeviceInfo &info, QString *errorMessage, HidError *errorOut) {
    close();

    if (!info.isValid()) {
        if (errorOut) *errorOut = HidError::NotFound;
        if (errorMessage) *errorMessage = QStringLiteral("No VIA keyboard interface found.");
        return false;
    }

    const QByteArray pathUtf8 = info.devicePath.toUtf8();
    const int fd = ::open(pathUtf8.constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        const int err = errno;
        if (errorOut) {
            if (err == EACCES || err == EPERM) {
                *errorOut = HidError::PermissionDenied;
            } else if (err == ENOENT || err == ENODEV || err == ENXIO) {
                *errorOut = HidError::NotFound;
            } else {
                *errorOut = HidError::OpenFailed;
            }
        }
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not open %1: %2")
                                .arg(info.devicePath, QString::fromLocal8Bit(std::strerror(err)));
        }
        return false;
    }

    m_fd = fd;
    m_info = info;
    if (errorOut) *errorOut = HidError::None;
    return true;
}

void HidDevice::close() {
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

void HidDevice::drainPendingInput() {
    if (m_fd < 0) {
        return;
    }
    char scratch[128];
    for (int i = 0; i < 16; ++i) {
        struct pollfd pfd {};
        pfd.fd = m_fd;
        pfd.events = POLLIN;
        const int rc = ::poll(&pfd, 1, 0);
        if (rc <= 0 || !(pfd.revents & POLLIN)) {
            break;
        }
        const ssize_t got = ::read(m_fd, scratch, sizeof(scratch));
        if (got <= 0) {
            break;
        }
    }
}

bool HidDevice::waitForEvent(short events, int timeoutMs, HidError *errorOut, QString *errorMessage) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    while (true) {
        const auto now = std::chrono::steady_clock::now();
        const auto remainingMs = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        if (remainingMs <= 0) {
            if (errorOut) *errorOut = HidError::Timeout;
            if (errorMessage) *errorMessage = QStringLiteral("Timed out waiting for keyboard response.");
            return false;
        }

        struct pollfd pfd {};
        pfd.fd = m_fd;
        pfd.events = events;

        const int rc = ::poll(&pfd, 1, static_cast<int>(remainingMs));
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            const int err = errno;
            if (errorOut) *errorOut = isDisconnectErrno(err) ? HidError::Disconnected : HidError::IoError;
            if (errorMessage) {
                *errorMessage = QStringLiteral("HID poll error: %1").arg(QString::fromLocal8Bit(std::strerror(err)));
            }
            if (isDisconnectErrno(err)) {
                close();
            }
            return false;
        }
        if (rc == 0) {
            if (errorOut) *errorOut = HidError::Timeout;
            if (errorMessage) *errorMessage = QStringLiteral("Timed out waiting for keyboard response.");
            return false;
        }
        if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
            close();
            if (errorOut) *errorOut = HidError::Disconnected;
            if (errorMessage) *errorMessage = QStringLiteral("Keyboard disconnected.");
            return false;
        }
        if (pfd.revents & events) {
            return true;
        }
    }
}

HidTransferResult HidDevice::exchange(const QByteArray &request, int timeoutMs) {
    HidTransferResult result;
    if (m_fd < 0) {
        result.error = HidError::Disconnected;
        result.errorMessage = QStringLiteral("Keyboard device is not open.");
        return result;
    }

    const int reportSize = (m_info.outputReportBytes > 0) ? m_info.outputReportBytes : kViaReportSize;
    const int inputSize = (m_info.inputReportBytes > 0) ? m_info.inputReportBytes : kViaReportSize;
    if (request.isEmpty() || request.size() > reportSize) {
        result.error = HidError::InvalidResponse;
        result.errorMessage = QStringLiteral("Invalid VIA request size (%1 bytes for %2-byte report).")
                                  .arg(request.size())
                                  .arg(reportSize);
        return result;
    }

    drainPendingInput();

    // Linux hidraw requires a leading 0x00 report ID byte when the report descriptor
    // does not define numbered report IDs.
    QByteArray packet;
    packet.reserve(reportSize + 1);
    if (!m_info.usesReportIds) {
        packet.append('\0');
    }
    packet.append(request);
    if (packet.size() < reportSize + (m_info.usesReportIds ? 0 : 1)) {
        packet.append(QByteArray(reportSize + (m_info.usesReportIds ? 0 : 1) - packet.size(), '\0'));
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    int totalWritten = 0;
    while (totalWritten < packet.size()) {
        const ssize_t n = ::write(
            m_fd,
            packet.constData() + totalWritten,
            static_cast<size_t>(packet.size() - totalWritten));
        if (n < 0) {
            const int err = errno;
            if (err == EINTR) {
                continue;
            }
            if (err == EAGAIN || err == EWOULDBLOCK) {
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                    deadline - std::chrono::steady_clock::now()).count();
                if (!waitForEvent(POLLOUT, static_cast<int>(remaining), &result.error, &result.errorMessage)) {
                    return result;
                }
                continue;
            }
            result.error = isDisconnectErrno(err) ? HidError::Disconnected : HidError::IoError;
            result.errorMessage = QStringLiteral("HID write failed: %1").arg(QString::fromLocal8Bit(std::strerror(err)));
            if (result.error == HidError::Disconnected) {
                close();
            }
            return result;
        }
        totalWritten += static_cast<int>(n);
    }

    const uint8_t expectedCmd = static_cast<uint8_t>(request[0]);
    QByteArray readBuf(inputSize, '\0');

    while (true) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) {
            result.error = HidError::Timeout;
            result.errorMessage = QStringLiteral("Timed out waiting for VIA response to command 0x%1.")
                                      .arg(expectedCmd, 2, 16, QLatin1Char('0'));
            return result;
        }

        if (!waitForEvent(POLLIN, static_cast<int>(remaining), &result.error, &result.errorMessage)) {
            return result;
        }

        const ssize_t n = ::read(m_fd, readBuf.data(), static_cast<size_t>(readBuf.size()));
        if (n < 0) {
            const int err = errno;
            if (err == EINTR || err == EAGAIN || err == EWOULDBLOCK) {
                continue;
            }
            result.error = isDisconnectErrno(err) ? HidError::Disconnected : HidError::IoError;
            result.errorMessage = QStringLiteral("HID read failed: %1").arg(QString::fromLocal8Bit(std::strerror(err)));
            if (result.error == HidError::Disconnected) {
                close();
            }
            return result;
        }
        if (n == 0) {
            close();
            result.error = HidError::Disconnected;
            result.errorMessage = QStringLiteral("Keyboard disconnected during read.");
            return result;
        }

        QByteArray reply = readBuf.left(static_cast<int>(n));
        const uint8_t replyCmd = static_cast<uint8_t>(reply[0]);
        if (replyCmd == expectedCmd || replyCmd == 0xFF) {
            result.error = HidError::None;
            result.response = reply;
            return result;
        }
        // Ignore stray/out-of-band packets until timeout expires.
    }
}

} // namespace keyglow
