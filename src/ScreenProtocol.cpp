// SPDX-License-Identifier: GPL-3.0-only
//
// Wire framing, command constants, checksums, and mandatory flash timing pauses are
// derived from the MIT-licensed protocol specification in hamen/yunzii-b75-tui
// (https://github.com/hamen/yunzii-b75-tui, Copyright (c) 2026 Ivan Morgillo).
// See THIRD_PARTY_NOTICES.md for full attribution and license terms.

#include "ScreenProtocol.h"

#include <QColor>
#include <QImageReader>
#include <QPainter>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <set>

namespace keyglow {

namespace {

// Strictly whitelisted screen-control opcodes on the 0xFF60 / 0x61 Raw HID interface.
// Bootloader / DFU opcodes (0xB0..0xB7) are intentionally absent.
constexpr uint8_t kOpInfoPackage = 0x40;
constexpr uint8_t kOpDataPacket = 0x41;
constexpr uint8_t kOpFinish = 0x42;
constexpr uint8_t kFinishLengthConst = 0x38;
constexpr uint8_t kAckStatusByte = 0x55;

constexpr int kBulkChunkBytes = 56;     // 64 - 7-byte header = 57; vendor uses 56
constexpr int kGifBlockBytes = 1024;    // 18 * 56 + 16 = 19 packets per block; 30 blocks per frame
constexpr uint8_t kGifModeSaveToDevice = 1;

// Mandatory host sleeps verified against vendor JS and live hardware captures.
constexpr int kPictureStartDelayMs = 300;
constexpr int kGifSessionOpenDelayMs = 30;
constexpr int kGifFrameHeaderSlowDelayMs = 3000;
constexpr int kGifFrameHeaderDelayMs = 30;
constexpr int kGifSlowDelayEveryFrames = 16;
constexpr int kGifBlockDelayMs = 30;
constexpr int kGifSessionCloseDelayMs = 30;
constexpr int kGifPreFinishDelayMs = 500;

constexpr int kClearPictureRepeats = 16;
constexpr int kSetTimeRepeats = 3;

// Vendor-precomputed inner payloads (magic 0xA5 0x5A + cmd + args + CRC16-MODBUS).
const QByteArray kCmd9ClockInfo = QByteArray::fromRawData("\xA5\x5A\x09\x00\x03\xC3\xE1", 7);
const QByteArray kCmd10DateInfo = QByteArray::fromRawData("\xA5\x5A\x0A\x00\x04\x01\x50", 7);
const QByteArray kCmd11HomePage = QByteArray::fromRawData("\xA5\x5A\x0B\x00\x00\x02\x00", 7);
const QByteArray kCmd12PictureDeclareSize = QByteArray::fromRawData("\xA5\x5A\x0C\x78\x00\xC3\x93", 7);
const QByteArray kCmd13PicturePage = QByteArray::fromRawData("\xA5\x5A\x0D\x00\x00\x03\xE0", 7);
const QByteArray kCmd14ClearPicture = QByteArray::fromRawData("\xA5\x5A\x0E\x00\x00\x03\x10", 7);
const QByteArray kCmd15GifPage = QByteArray::fromRawData("\xA5\x5A\x0F\x00\x00\xC3\x41", 7);
const QByteArray kCmd16PictureStart = QByteArray::fromRawData("\xA5\x5A\x10\x00\x01\xC5\xB1\x01", 8);
const QByteArray kCmd17GifDeclareSize = QByteArray::fromRawData("\xA5\x5A\x11\x78\x00\xC5\x03", 7);
const QByteArray kCmd18ClearGif = QByteArray::fromRawData("\xA5\x5A\x12\x00\x01\x05\x10\x01\x00", 9);
const QByteArray kCmd19ClearGif = QByteArray::fromRawData("\xA5\x5A\x13\x00\x02\xC4\x01\x01\x00", 9);

QByteArray gifSessionPayload(uint8_t cmd, uint8_t crcLo, uint8_t crcHi, uint8_t mode, uint8_t arg) {
    QByteArray out(9, '\0');
    out[0] = static_cast<char>(0xA5);
    out[1] = static_cast<char>(0x5A);
    out[2] = static_cast<char>(cmd);
    out[3] = 0x00;
    out[4] = 0x02;
    out[5] = static_cast<char>(crcLo);
    out[6] = static_cast<char>(crcHi);
    out[7] = static_cast<char>(mode);
    out[8] = static_cast<char>(arg);
    return out;
}

QByteArray gifFrameHeaderPayload(uint8_t mode, uint8_t frameIndex) {
    QByteArray out(10, '\0');
    out[0] = static_cast<char>(0xA5);
    out[1] = static_cast<char>(0x5A);
    out[2] = static_cast<char>(16);
    out[3] = 0x00;
    out[4] = 0x03;
    out[5] = 0x04;
    out[6] = 0x30;
    out[7] = 0x02;
    out[8] = static_cast<char>(mode);
    out[9] = static_cast<char>(frameIndex);
    return out;
}

std::set<int> selectFrameIndices(int sourceCount, int maxFrames) {
    std::set<int> keep;
    if (sourceCount <= maxFrames) {
        for (int i = 0; i < sourceCount; ++i) {
            keep.insert(i);
        }
        return keep;
    }
    // Evenly subsample across [0, sourceCount - 1]
    for (int k = 0; k < maxFrames; ++k) {
        const int idx = static_cast<int>(std::lround(static_cast<double>(k) * (sourceCount - 1) / (maxFrames - 1)));
        keep.insert(qBound(0, idx, sourceCount - 1));
    }
    return keep;
}

} // namespace

ScreenClockFields ScreenClockFields::fromDateTime(const QDateTime &dt) {
    const QDate d = dt.date();
    const QTime t = dt.time();
    ScreenClockFields f;
    f.hour = static_cast<uint8_t>(t.hour());
    f.minute = static_cast<uint8_t>(t.minute());
    f.second = static_cast<uint8_t>(t.second());
    f.year2Digit = static_cast<uint8_t>(d.year() % 100);
    // Qt dayOfWeek(): Monday=1 .. Sunday=7, matching the vendor's encoding directly.
    f.weekday = static_cast<uint8_t>(d.dayOfWeek());
    f.month = static_cast<uint8_t>(d.month());
    f.day = static_cast<uint8_t>(d.day());
    return f;
}

QByteArray ScreenProtocol::buildReport(uint8_t opcode, uint16_t offset, uint8_t lengthField, const QByteArray &payload) {
    Q_ASSERT(opcode == kOpInfoPackage || opcode == kOpDataPacket || opcode == kOpFinish);
    Q_ASSERT(payload.size() <= kViaReportSize - 7);

    QByteArray buf(kViaReportSize, '\0');
    const uint8_t b1 = static_cast<uint8_t>(offset & 0xFF);
    const uint8_t b2 = static_cast<uint8_t>((offset >> 8) & 0xFF);

    buf[0] = static_cast<char>(opcode);
    buf[1] = static_cast<char>(b1);
    buf[2] = static_cast<char>(b2);
    buf[3] = static_cast<char>(lengthField);

    uint32_t sum = static_cast<uint32_t>(opcode) + b1 + b2 + lengthField;
    for (int i = 0; i < payload.size(); ++i) {
        const uint8_t byte = static_cast<uint8_t>(payload[i]);
        sum += byte;
        buf[7 + i] = static_cast<char>(byte);
    }

    buf[4] = static_cast<char>(sum & 0xFF);
    buf[5] = static_cast<char>((sum >> 8) & 0xFF);
    buf[6] = 0x00; // outbound status
    return buf;
}

QByteArray ScreenProtocol::buildInfoPackage(const QByteArray &payload) {
    return buildReport(kOpInfoPackage, 0, static_cast<uint8_t>(payload.size()), payload);
}

QByteArray ScreenProtocol::buildDataPacket(const QByteArray &payload, uint16_t offset) {
    return buildReport(kOpDataPacket, offset, static_cast<uint8_t>(payload.size()), payload);
}

QByteArray ScreenProtocol::buildFinish() {
    return buildReport(kOpFinish, 0, kFinishLengthConst, {});
}

bool ScreenProtocol::isValidAck(const QByteArray &sent, const QByteArray &reply) {
    if (sent.size() != kViaReportSize || reply.size() != kViaReportSize) {
        return false;
    }
    if (static_cast<uint8_t>(reply[6]) != kAckStatusByte) {
        return false;
    }
    for (int i = 0; i < kViaReportSize; ++i) {
        if (i == 6) {
            continue;
        }
        if (sent[i] != reply[i]) {
            return false;
        }
    }
    return true;
}

QVector<QByteArray> ScreenProtocol::buildSetTimeSequence(const ScreenClockFields &fields) {
    QByteArray clock(3, '\0');
    clock[0] = static_cast<char>(fields.hour);
    clock[1] = static_cast<char>(fields.minute);
    clock[2] = static_cast<char>(fields.second);

    QByteArray cal(4, '\0');
    cal[0] = static_cast<char>(fields.year2Digit);
    cal[1] = static_cast<char>(fields.weekday);
    cal[2] = static_cast<char>(fields.month);
    cal[3] = static_cast<char>(fields.day);

    QVector<QByteArray> seq;
    seq.reserve(kSetTimeRepeats * 6);
    for (int i = 0; i < kSetTimeRepeats; ++i) {
        seq.append(buildInfoPackage(kCmd9ClockInfo));
        seq.append(buildDataPacket(clock));
        seq.append(buildFinish());
        seq.append(buildInfoPackage(kCmd10DateInfo));
        seq.append(buildDataPacket(cal));
        seq.append(buildFinish());
    }
    return seq;
}

QVector<QByteArray> ScreenProtocol::buildSwitchPageSequence(ScreenPage page) {
    const QByteArray *info = &kCmd11HomePage;
    switch (page) {
    case ScreenPage::Home:
        info = &kCmd11HomePage;
        break;
    case ScreenPage::Picture:
        info = &kCmd13PicturePage;
        break;
    case ScreenPage::Gif:
        info = &kCmd15GifPage;
        break;
    }
    return {buildInfoPackage(*info), buildFinish()};
}

QVector<QByteArray> ScreenProtocol::buildClearPictureSequence() {
    QVector<QByteArray> seq;
    seq.reserve(kClearPictureRepeats * 2);
    for (int i = 0; i < kClearPictureRepeats; ++i) {
        seq.append(buildInfoPackage(kCmd14ClearPicture));
        seq.append(buildFinish());
    }
    return seq;
}

QVector<QByteArray> ScreenProtocol::buildClearGifSequence() {
    return {
        buildInfoPackage(kCmd18ClearGif),
        buildFinish(),
        buildInfoPackage(kCmd19ClearGif),
        buildFinish(),
    };
}

QByteArray ScreenProtocol::buildPictureUploadStart() {
    return buildInfoPackage(kCmd16PictureStart);
}

QVector<QByteArray> ScreenProtocol::buildPictureUploadBody(const QByteArray &rgb565) {
    Q_ASSERT(rgb565.size() == kScreenFrameBytes);

    const int chunkCount = (rgb565.size() + kBulkChunkBytes - 1) / kBulkChunkBytes;
    QVector<QByteArray> seq;
    seq.reserve(chunkCount + 2);
    seq.append(buildDataPacket(kCmd12PictureDeclareSize));

    for (int offset = 0; offset < rgb565.size(); offset += kBulkChunkBytes) {
        const int len = std::min(kBulkChunkBytes, static_cast<int>(rgb565.size()) - offset);
        seq.append(buildDataPacket(rgb565.mid(offset, len), static_cast<uint16_t>(offset)));
    }
    seq.append(buildFinish());
    return seq;
}

int ScreenProtocol::pictureUploadReportCount() {
    const int chunks = (kScreenFrameBytes + kBulkChunkBytes - 1) / kBulkChunkBytes; // 549
    return 1 + 1 + chunks + 1; // 552
}

int ScreenProtocol::gifUploadReportCount(int frameCount) {
    const int blocksPerFrame = (kScreenFrameBytes + kGifBlockBytes - 1) / kGifBlockBytes; // 30
    const int packetsPerBlock = (kGifBlockBytes + kBulkChunkBytes - 1) / kBulkChunkBytes; // 19
    return 2 + frameCount * (2 + blocksPerFrame * packetsPerBlock) + 2 + 1;
}

QImage ScreenProtocol::fitImageToPanel(const QImage &src, ScreenPlacement placement, bool flattenPartialAlpha) {
    if (src.isNull()) {
        return {};
    }

    QImage rgba = src.convertToFormat(QImage::Format_RGBA8888);

    // Clear RGB of fully transparent pixels (or composite onto black for GIFs) so scaling
    // never bleeds hidden transparent colors into adjacent pixels.
    for (int y = 0; y < rgba.height(); ++y) {
        uint8_t *row = rgba.scanLine(y);
        for (int x = 0; x < rgba.width(); ++x) {
            uint8_t *px = row + x * 4;
            if (px[3] == 0) {
                px[0] = 0;
                px[1] = 0;
                px[2] = 0;
            } else if (flattenPartialAlpha && px[3] < 255) {
                const uint32_t a = px[3];
                px[0] = static_cast<uint8_t>((px[0] * a + 127) / 255);
                px[1] = static_cast<uint8_t>((px[1] * a + 127) / 255);
                px[2] = static_cast<uint8_t>((px[2] * a + 127) / 255);
                px[3] = 255;
            }
        }
    }

    if (placement == ScreenPlacement::Fill) {
        return rgba.scaled(kScreenWidth, kScreenHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_RGBA8888);
    }

    QImage canvas(kScreenWidth, kScreenHeight, QImage::Format_RGBA8888);
    canvas.fill(QColor(0, 0, 0, 255));

    const QImage scaled = rgba.scaled(kScreenWidth, kScreenHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const int dstX = (kScreenWidth - scaled.width()) / 2;
    const int dstY = (kScreenHeight - scaled.height()) / 2;

    QPainter painter(&canvas);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.drawImage(dstX, dstY, scaled);
    painter.end();
    return canvas;
}

QByteArray ScreenProtocol::encodeRgb565BigEndian(const QImage &panelImage) {
    Q_ASSERT(panelImage.width() == kScreenWidth && panelImage.height() == kScreenHeight);

    const QImage rgba = panelImage.convertToFormat(QImage::Format_RGBA8888);
    QByteArray out;
    out.resize(kScreenFrameBytes);
    uint8_t *dst = reinterpret_cast<uint8_t *>(out.data());

    for (int y = 0; y < kScreenHeight; ++y) {
        const uint8_t *row = rgba.constScanLine(y);
        for (int x = 0; x < kScreenWidth; ++x) {
            const uint8_t *px = row + x * 4;
            const uint8_t r = (px[3] == 0) ? 0 : px[0];
            const uint8_t g = (px[3] == 0) ? 0 : px[1];
            const uint8_t b = (px[3] == 0) ? 0 : px[2];
            const uint16_t v = static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            *dst++ = static_cast<uint8_t>(v >> 8);
            *dst++ = static_cast<uint8_t>(v & 0xFF);
        }
    }
    return out;
}

QImage ScreenProtocol::decodeRgb565BigEndian(const QByteArray &rgb565) {
    if (rgb565.size() != kScreenFrameBytes) {
        return {};
    }
    QImage img(kScreenWidth, kScreenHeight, QImage::Format_RGB888);
    const uint8_t *src = reinterpret_cast<const uint8_t *>(rgb565.constData());
    for (int y = 0; y < kScreenHeight; ++y) {
        uint8_t *row = img.scanLine(y);
        for (int x = 0; x < kScreenWidth; ++x) {
            const uint16_t v = (static_cast<uint16_t>(src[0]) << 8) | src[1];
            src += 2;
            const uint8_t r5 = static_cast<uint8_t>((v >> 11) & 0x1F);
            const uint8_t g6 = static_cast<uint8_t>((v >> 5) & 0x3F);
            const uint8_t b5 = static_cast<uint8_t>(v & 0x1F);
            row[x * 3 + 0] = static_cast<uint8_t>((r5 << 3) | (r5 >> 2));
            row[x * 3 + 1] = static_cast<uint8_t>((g6 << 2) | (g6 >> 4));
            row[x * 3 + 2] = static_cast<uint8_t>((b5 << 3) | (b5 >> 2));
        }
    }
    return img;
}

bool ScreenProtocol::loadPicture(const QString &path, ScreenPlacement placement, ScreenMedia &out, QString *errorOut) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage img = reader.read();
    if (img.isNull()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Could not decode image: %1").arg(reader.errorString());
        }
        return false;
    }

    const QImage fitted = fitImageToPanel(img, placement, false);
    const QByteArray rgb565 = encodeRgb565BigEndian(fitted);

    out = ScreenMedia{};
    out.isGif = false;
    out.sourcePath = path;
    out.sourceFrameCount = 1;
    out.suggestedFps = kScreenGifFpsDefault;
    out.rgb565Frames = {rgb565};
    out.previewFrames = {decodeRgb565BigEndian(rgb565)};
    return true;
}

bool ScreenProtocol::loadGif(const QString &path, ScreenPlacement placement, ScreenMedia &out, QString *errorOut) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (!reader.canRead()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Could not read GIF: %1").arg(reader.errorString());
        }
        return false;
    }

    QVector<QImage> rawFrames;
    QVector<int> delaysMs;
    constexpr int kHardSourceCap = 2000;

    while (reader.canRead() && rawFrames.size() < kHardSourceCap) {
        const int delay = reader.nextImageDelay();
        const QImage frame = reader.read();
        if (frame.isNull()) {
            break;
        }
        rawFrames.append(frame);
        delaysMs.append(delay);
    }

    if (rawFrames.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("GIF contained no readable frames (%1).").arg(reader.errorString());
        }
        return false;
    }

    const int sourceCount = rawFrames.size();
    const std::set<int> keep = selectFrameIndices(sourceCount, kScreenMaxGifFrames);

    out = ScreenMedia{};
    out.isGif = true;
    out.sourcePath = path;
    out.sourceFrameCount = sourceCount;
    out.rgb565Frames.reserve(static_cast<int>(keep.size()));
    out.previewFrames.reserve(static_cast<int>(keep.size()));

    for (int idx : keep) {
        const QImage fitted = fitImageToPanel(rawFrames[idx], placement, true);
        const QByteArray rgb565 = encodeRgb565BigEndian(fitted);
        out.rgb565Frames.append(rgb565);
        out.previewFrames.append(decodeRgb565BigEndian(rgb565));
    }

    // Derive suggested FPS from GIF delays
    bool allEqual = true;
    int firstDelay = delaysMs.first();
    int64_t totalDelay = 0;
    for (int d : delaysMs) {
        if (d != firstDelay) {
            allEqual = false;
        }
        totalDelay += std::max(0, d);
    }

    QStringList notes;
    if (sourceCount > kScreenMaxGifFrames) {
        notes.append(QStringLiteral("Subsampled %1 frames down to %2 (device limit).")
                         .arg(sourceCount)
                         .arg(out.rgb565Frames.size()));
    }

    if (allEqual && firstDelay > 0) {
        const double fps = 1000.0 / static_cast<double>(firstDelay);
        if (fps >= kScreenGifFpsMin && fps <= kScreenGifFpsMax) {
            out.suggestedFps = static_cast<int>(std::lround(fps));
        } else {
            out.suggestedFps = kScreenGifFpsDefault;
            notes.append(QStringLiteral("GIF timing (~%1 FPS) is outside %2–%3 FPS; defaulting to %4 FPS.")
                             .arg(fps, 0, 'f', fps < 1.0 ? 2 : 0)
                             .arg(kScreenGifFpsMin)
                             .arg(kScreenGifFpsMax)
                             .arg(kScreenGifFpsDefault));
        }
    } else if (totalDelay > 0) {
        const double meanMs = static_cast<double>(totalDelay) / sourceCount;
        const double avgFps = (meanMs > 0.0) ? (1000.0 / meanMs) : kScreenGifFpsDefault;
        out.suggestedFps = qBound(kScreenGifFpsMin, static_cast<int>(std::lround(avgFps)), kScreenGifFpsMax);
        notes.append(QStringLiteral("GIF has variable frame delays (avg ~%1 FPS); keyboard plays at one constant FPS.")
                         .arg(avgFps, 0, 'f', 0));
    } else {
        out.suggestedFps = kScreenGifFpsDefault;
        notes.append(QStringLiteral("GIF specifies no frame delay; defaulting to %1 FPS.").arg(kScreenGifFpsDefault));
    }

    out.note = notes.join(QLatin1Char(' '));
    return true;
}

bool ScreenProtocol::sleepCancellable(int ms, const std::atomic<bool> *cancel) {
    int remaining = ms;
    while (remaining > 0) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return false;
        }
        const int step = std::min(remaining, 50);
        QThread::msleep(static_cast<unsigned long>(step));
        remaining -= step;
    }
    return !(cancel && cancel->load(std::memory_order_relaxed));
}

ScreenResult ScreenProtocol::sendReportWithAck(HidDevice &device, const QByteArray &report, int timeoutMs) {
    ScreenResult res;
    const HidTransferResult xfer = device.exchange(report, timeoutMs);
    if (!xfer.ok()) {
        res.hidError = xfer.error;
        res.errorMessage = xfer.errorMessage;
        return res;
    }
    if (!isValidAck(report, xfer.response)) {
        const uint8_t respCmd = xfer.response.size() > 0 ? static_cast<uint8_t>(xfer.response[0]) : 0;
        const uint8_t respStatus = xfer.response.size() > 6 ? static_cast<uint8_t>(xfer.response[6]) : 0;
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Unexpected screen ACK (cmd 0x%1, status 0x%2).")
                               .arg(respCmd, 2, 16, QLatin1Char('0'))
                               .arg(respStatus, 2, 16, QLatin1Char('0'));
        return res;
    }
    return res;
}

ScreenResult ScreenProtocol::sendSequence(
    HidDevice &device,
    const QVector<QByteArray> &reports,
    int &doneReports,
    int totalReports,
    const QString &stage,
    const std::atomic<bool> *cancel,
    const ScreenProgressCallback &progress) {
    for (const QByteArray &report : reports) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            ScreenResult res;
            res.cancelled = true;
            res.errorMessage = QStringLiteral("Transfer cancelled.");
            return res;
        }
        ScreenResult r = sendReportWithAck(device, report);
        if (!r.ok()) {
            return r;
        }
        ++doneReports;
        if (progress) {
            progress(doneReports, totalReports, stage);
        }
    }
    return {};
}

ScreenResult ScreenProtocol::setTime(HidDevice &device, const ScreenClockFields &fields) {
    const QVector<QByteArray> seq = buildSetTimeSequence(fields);
    int done = 0;
    return sendSequence(device, seq, done, seq.size(), QStringLiteral("Syncing clock…"), nullptr, {});
}

ScreenResult ScreenProtocol::switchPage(HidDevice &device, ScreenPage page) {
    const QVector<QByteArray> seq = buildSwitchPageSequence(page);
    int done = 0;
    return sendSequence(device, seq, done, seq.size(), QStringLiteral("Switching page…"), nullptr, {});
}

ScreenResult ScreenProtocol::clearPicture(HidDevice &device, const std::atomic<bool> *cancel) {
    const QVector<QByteArray> seq = buildClearPictureSequence();
    int done = 0;
    return sendSequence(device, seq, done, seq.size(), QStringLiteral("Clearing picture…"), cancel, {});
}

ScreenResult ScreenProtocol::clearGif(HidDevice &device) {
    const QVector<QByteArray> seq = buildClearGifSequence();
    int done = 0;
    return sendSequence(device, seq, done, seq.size(), QStringLiteral("Clearing GIF…"), nullptr, {});
}

ScreenResult ScreenProtocol::uploadPicture(
    HidDevice &device,
    const QByteArray &rgb565,
    const std::atomic<bool> *cancel,
    const ScreenProgressCallback &progress) {
    if (rgb565.size() != kScreenFrameBytes) {
        ScreenResult res;
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("Invalid picture frame size (%1 bytes, expected %2).")
                               .arg(rgb565.size())
                               .arg(kScreenFrameBytes);
        return res;
    }

    const int total = pictureUploadReportCount();
    int done = 0;

    if (auto r = sendSequence(device, {buildPictureUploadStart()}, done, total, QStringLiteral("Starting picture upload…"), cancel, progress); !r.ok()) {
        return r;
    }
    if (!sleepCancellable(kPictureStartDelayMs, cancel)) {
        return {HidError::None, true, QStringLiteral("Picture upload cancelled.")};
    }

    const QVector<QByteArray> body = buildPictureUploadBody(rgb565);
    return sendSequence(device, body, done, total, QStringLiteral("Uploading picture…"), cancel, progress);
}

ScreenResult ScreenProtocol::uploadGif(
    HidDevice &device,
    const QVector<QByteArray> &rgb565Frames,
    uint8_t fps,
    const std::atomic<bool> *cancel,
    const ScreenProgressCallback &progress) {
    if (rgb565Frames.isEmpty() || rgb565Frames.size() > kScreenMaxGifFrames) {
        ScreenResult res;
        res.hidError = HidError::InvalidResponse;
        res.errorMessage = QStringLiteral("GIF frame count (%1) must be between 1 and %2.")
                               .arg(rgb565Frames.size())
                               .arg(kScreenMaxGifFrames);
        return res;
    }
    for (const QByteArray &f : rgb565Frames) {
        if (f.size() != kScreenFrameBytes) {
            ScreenResult res;
            res.hidError = HidError::InvalidResponse;
            res.errorMessage = QStringLiteral("Invalid GIF frame size (%1 bytes).").arg(f.size());
            return res;
        }
    }

    const uint8_t clampedFps = static_cast<uint8_t>(qBound(kScreenGifFpsMin, static_cast<int>(fps), kScreenGifFpsMax));
    const int frameCount = rgb565Frames.size();
    const int total = gifUploadReportCount(frameCount);
    int done = 0;

    // 1. Open GIF session: cmd18 as 0x40 (info package), cmd19 as 0x41 (data packet), then 30 ms sleep.
    const QVector<QByteArray> openSeq = {
        buildInfoPackage(gifSessionPayload(18, 4, 80, kGifModeSaveToDevice, 0)),
        buildDataPacket(gifSessionPayload(19, 196, 1, kGifModeSaveToDevice, 0)),
    };
    if (auto r = sendSequence(device, openSeq, done, total, QStringLiteral("Opening GIF session…"), cancel, progress); !r.ok()) {
        return r;
    }
    if (!sleepCancellable(kGifSessionOpenDelayMs, cancel)) {
        return {HidError::None, true, QStringLiteral("GIF upload cancelled.")};
    }

    // 2. Upload each frame in 30 independent 1024-byte blocks (offsets reset to 0 per block).
    for (int fIdx = 0; fIdx < frameCount; ++fIdx) {
        const QString stage = QStringLiteral("Uploading GIF frame %1 of %2…").arg(fIdx + 1).arg(frameCount);
        const QByteArray hdr = buildDataPacket(gifFrameHeaderPayload(kGifModeSaveToDevice, static_cast<uint8_t>(fIdx)));
        if (auto r = sendSequence(device, {hdr}, done, total, stage, cancel, progress); !r.ok()) {
            return r;
        }

        const int hdrDelay = (fIdx % kGifSlowDelayEveryFrames == 0)
                                 ? kGifFrameHeaderSlowDelayMs
                                 : kGifFrameHeaderDelayMs;
        if (!sleepCancellable(hdrDelay, cancel)) {
            return {HidError::None, true, QStringLiteral("GIF upload cancelled (stored animation may be partial).")};
        }

        const QByteArray decl = buildDataPacket(kCmd17GifDeclareSize);
        if (auto r = sendSequence(device, {decl}, done, total, stage, cancel, progress); !r.ok()) {
            return r;
        }

        const QByteArray &pixels = rgb565Frames[fIdx];
        for (int blockStart = 0; blockStart < kScreenFrameBytes; blockStart += kGifBlockBytes) {
            const int blockLen = std::min(kGifBlockBytes, kScreenFrameBytes - blockStart);
            QVector<QByteArray> blockReports;
            blockReports.reserve((blockLen + kBulkChunkBytes - 1) / kBulkChunkBytes);

            for (int inBlock = 0; inBlock < blockLen; inBlock += kBulkChunkBytes) {
                const int chunkLen = std::min(kBulkChunkBytes, blockLen - inBlock);
                blockReports.append(buildDataPacket(
                    pixels.mid(blockStart + inBlock, chunkLen),
                    static_cast<uint16_t>(inBlock))); // Offset resets per 1024-byte block!
            }

            if (auto r = sendSequence(device, blockReports, done, total, stage, cancel, progress); !r.ok()) {
                return r;
            }
            if (!sleepCancellable(kGifBlockDelayMs, cancel)) {
                return {HidError::None, true, QStringLiteral("GIF upload cancelled (stored animation may be partial).")};
            }
        }
    }

    // 3. Close GIF session: cmd18 (frame count) + 30ms, cmd19 (fps) + 30ms, 500ms pause, finish (0x42).
    const QString closingStage = QStringLiteral("Finalizing GIF on keyboard…");
    const QByteArray close18 = buildDataPacket(
        gifSessionPayload(18, 4, 80, kGifModeSaveToDevice, static_cast<uint8_t>(frameCount)));
    if (auto r = sendSequence(device, {close18}, done, total, closingStage, cancel, progress); !r.ok()) {
        return r;
    }
    if (!sleepCancellable(kGifSessionCloseDelayMs, cancel)) {
        return {HidError::None, true, QStringLiteral("GIF upload cancelled before finalize.")};
    }

    const QByteArray close19 = buildDataPacket(
        gifSessionPayload(19, 196, 1, kGifModeSaveToDevice, clampedFps));
    if (auto r = sendSequence(device, {close19}, done, total, closingStage, cancel, progress); !r.ok()) {
        return r;
    }
    if (!sleepCancellable(kGifSessionCloseDelayMs, cancel)) {
        return {HidError::None, true, QStringLiteral("GIF upload cancelled before finalize.")};
    }
    if (!sleepCancellable(kGifPreFinishDelayMs, cancel)) {
        return {HidError::None, true, QStringLiteral("GIF upload cancelled before finalize.")};
    }

    return sendSequence(device, {buildFinish()}, done, total, closingStage, cancel, progress);
}

bool ScreenProtocol::runOfflineSelfTest(QString *reportOut) {
    auto fail = [&](const QString &msg) {
        if (reportOut) *reportOut = msg;
        return false;
    };

    // 1. Verify finish (0x42): len=0x38, checksum=0x007A ([0x7A, 0x00])
    const QByteArray fin = buildFinish();
    if (fin.size() != 64 || static_cast<uint8_t>(fin[0]) != 0x42
        || static_cast<uint8_t>(fin[3]) != 0x38
        || static_cast<uint8_t>(fin[4]) != 0x7A
        || static_cast<uint8_t>(fin[5]) != 0x00) {
        return fail(QStringLiteral("Finish report framing mismatch."));
    }

    // 2. Verify Clear GIF cmd18 checksum = 369 (0x0171 -> [0x71, 0x01]) and cmd19 = 547 (0x0223 -> [0x23, 0x02])
    const QVector<QByteArray> clrGif = buildClearGifSequence();
    if (clrGif.size() != 4
        || static_cast<uint8_t>(clrGif[0][4]) != 0x71 || static_cast<uint8_t>(clrGif[0][5]) != 0x01
        || static_cast<uint8_t>(clrGif[2][4]) != 0x23 || static_cast<uint8_t>(clrGif[2][5]) != 0x02) {
        return fail(QStringLiteral("Clear GIF checksum mismatch."));
    }

    // 3. Verify Set Time produces 18 reports and ACK check matches 0x00->0x55 flip only
    ScreenClockFields cf;
    cf.hour = 14; cf.minute = 30; cf.second = 0;
    cf.year2Digit = 26; cf.weekday = 2; cf.month = 12; cf.day = 29;
    const QVector<QByteArray> timeSeq = buildSetTimeSequence(cf);
    if (timeSeq.size() != 18) {
        return fail(QStringLiteral("Set time sequence length mismatch."));
    }
    QByteArray fakeAck = timeSeq[0];
    fakeAck[6] = static_cast<char>(0x55);
    if (!isValidAck(timeSeq[0], fakeAck) || isValidAck(timeSeq[0], timeSeq[0])) {
        return fail(QStringLiteral("ACK validator logic failed."));
    }

    // 4. Verify Picture upload report count (552) and final chunk length (32) + offset (30688 = 0x77E0)
    const QByteArray dummyPixels(kScreenFrameBytes, '\x55');
    const QVector<QByteArray> picBody = buildPictureUploadBody(dummyPixels);
    if (1 + picBody.size() != pictureUploadReportCount() || pictureUploadReportCount() != 552) {
        return fail(QStringLiteral("Picture upload report count mismatch."));
    }
    const QByteArray &lastBulk = picBody[picBody.size() - 2];
    if (static_cast<uint8_t>(lastBulk[1]) != 0xE0
        || static_cast<uint8_t>(lastBulk[2]) != 0x77
        || static_cast<uint8_t>(lastBulk[3]) != 32) {
        return fail(QStringLiteral("Picture final bulk packet offset/length mismatch."));
    }

    // 5. Verify GIF upload report count for 2 frames == 1149
    if (gifUploadReportCount(2) != 1149) {
        return fail(QStringLiteral("GIF 2-frame report count mismatch (expected 1149, got %1).")
                        .arg(gifUploadReportCount(2)));
    }

    // 6. Verify RGB565 big-endian encoding of pure red (0xF800), pure green (0x07E0), pure blue (0x001F), transparent (0x0000)
    QImage testImg(kScreenWidth, kScreenHeight, QImage::Format_RGBA8888);
    testImg.fill(QColor(0, 0, 0, 255));
    testImg.setPixelColor(0, 0, QColor(255, 0, 0, 255));
    testImg.setPixelColor(1, 0, QColor(0, 255, 0, 255));
    testImg.setPixelColor(2, 0, QColor(0, 0, 255, 255));
    testImg.setPixelColor(3, 0, QColor(255, 255, 255, 0)); // fully transparent -> black
    const QByteArray enc = encodeRgb565BigEndian(testImg);
    if (static_cast<uint8_t>(enc[0]) != 0xF8 || static_cast<uint8_t>(enc[1]) != 0x00
        || static_cast<uint8_t>(enc[2]) != 0x07 || static_cast<uint8_t>(enc[3]) != 0xE0
        || static_cast<uint8_t>(enc[4]) != 0x00 || static_cast<uint8_t>(enc[5]) != 0x1F
        || static_cast<uint8_t>(enc[6]) != 0x00 || static_cast<uint8_t>(enc[7]) != 0x00) {
        return fail(QStringLiteral("RGB565 big-endian pixel encoding mismatch."));
    }

    if (reportOut) {
        *reportOut = QStringLiteral("PASS: Offline screen protocol self-test verified (checksums, offsets, counts, RGB565 BE).");
    }
    return true;
}

} // namespace keyglow
