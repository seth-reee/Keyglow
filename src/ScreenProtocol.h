// SPDX-License-Identifier: GPL-3.0-only
//
// YUNZII B75 Pro Max TFT screen wire protocol implementation.
// Based on the reverse-engineered protocol specification (PROTOCOL.md, fields.json,
// command constants, and timing requirements) documented in hamen/yunzii-b75-tui
// (https://github.com/hamen/yunzii-b75-tui), Copyright (c) 2026 Ivan Morgillo (MIT).
// See THIRD_PARTY_NOTICES.md for the full upstream license notice.

#pragma once

#include "HidDevice.h"

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <atomic>
#include <cstdint>
#include <functional>

namespace keyglow {

// YUNZII B75 Pro Max TFT display geometry and limits (verified on USB 28e9:31c8).
constexpr int kScreenWidth = 160;
constexpr int kScreenHeight = 96;
constexpr int kScreenFrameBytes = kScreenWidth * kScreenHeight * 2; // 30,720 bytes RGB565 BE
constexpr int kScreenMaxGifFrames = 160;                          // Mode 1 ("Save to device")
constexpr int kScreenGifFpsMin = 1;
constexpr int kScreenGifFpsMax = 60;
constexpr int kScreenGifFpsDefault = 30;

enum class ScreenPage : uint8_t {
    Home = 0,
    Picture = 1,
    Gif = 2,
};

enum class ScreenPlacement : uint8_t {
    Contain = 0, // Preserve aspect ratio, centered on black
    Fill = 1,    // Stretch to exact 160x96
};

struct ScreenClockFields {
    uint8_t hour = 0;       // 0..23
    uint8_t minute = 0;     // 0..59
    uint8_t second = 0;     // 0..59
    uint8_t year2Digit = 0; // 0..99
    uint8_t weekday = 1;    // 1=Monday .. 7=Sunday
    uint8_t month = 1;      // 1..12
    uint8_t day = 1;        // 1..31

    static ScreenClockFields fromDateTime(const QDateTime &dt);
};

struct ScreenMedia {
    bool isGif = false;
    QString sourcePath;
    int sourceFrameCount = 0;
    int suggestedFps = kScreenGifFpsDefault;
    QString note;
    QVector<QImage> previewFrames;  // 160x96 RGB565-quantized preview images
    QVector<QByteArray> rgb565Frames; // 30,720-byte RGB565 big-endian frames
};

struct ScreenResult {
    HidError hidError = HidError::None;
    bool cancelled = false;
    QString errorMessage;

    bool ok() const { return hidError == HidError::None && !cancelled && errorMessage.isEmpty(); }
};

using ScreenProgressCallback = std::function<void(int doneReports, int totalReports, const QString &stage)>;

class ScreenProtocol {
public:
    // Pure frame builders (strictly whitelisted opcodes 0x40, 0x41, 0x42 only; never DFU 0xB0..0xB7).
    static QByteArray buildInfoPackage(const QByteArray &payload);
    static QByteArray buildDataPacket(const QByteArray &payload, uint16_t offset = 0);
    static QByteArray buildFinish();
    static bool isValidAck(const QByteArray &sent, const QByteArray &reply);

    static QVector<QByteArray> buildSetTimeSequence(const ScreenClockFields &fields);
    static QVector<QByteArray> buildSwitchPageSequence(ScreenPage page);
    static QVector<QByteArray> buildClearPictureSequence();
    static QVector<QByteArray> buildClearGifSequence();
    static QByteArray buildPictureUploadStart();
    static QVector<QByteArray> buildPictureUploadBody(const QByteArray &rgb565);
    static int pictureUploadReportCount();
    static int gifUploadReportCount(int frameCount);

    // Image & GIF preparation (pure offline QtGui decoding & RGB565 big-endian encoding).
    static QImage fitImageToPanel(const QImage &src, ScreenPlacement placement, bool flattenPartialAlpha);
    static QByteArray encodeRgb565BigEndian(const QImage &panelImage);
    static QImage decodeRgb565BigEndian(const QByteArray &rgb565);
    static bool loadPicture(const QString &path, ScreenPlacement placement, ScreenMedia &out, QString *errorOut);
    static bool loadGif(const QString &path, ScreenPlacement placement, ScreenMedia &out, QString *errorOut);

    // Hardware execution over HidDevice (0xFF60 / 0x61).
    static ScreenResult setTime(HidDevice &device, const ScreenClockFields &fields);
    static ScreenResult switchPage(HidDevice &device, ScreenPage page);
    static ScreenResult clearPicture(HidDevice &device, const std::atomic<bool> *cancel = nullptr);
    static ScreenResult clearGif(HidDevice &device);
    static ScreenResult uploadPicture(
        HidDevice &device,
        const QByteArray &rgb565,
        const std::atomic<bool> *cancel = nullptr,
        const ScreenProgressCallback &progress = {});
    static ScreenResult uploadGif(
        HidDevice &device,
        const QVector<QByteArray> &rgb565Frames,
        uint8_t fps,
        const std::atomic<bool> *cancel = nullptr,
        const ScreenProgressCallback &progress = {});

    // Self-check verifying wire framing & checksums offline against known protocol constants.
    static bool runOfflineSelfTest(QString *reportOut = nullptr);

private:
    static QByteArray buildReport(uint8_t opcode, uint16_t offset, uint8_t lengthField, const QByteArray &payload);
    static ScreenResult sendReportWithAck(HidDevice &device, const QByteArray &report, int timeoutMs = 1500);
    static ScreenResult sendSequence(
        HidDevice &device,
        const QVector<QByteArray> &reports,
        int &doneReports,
        int totalReports,
        const QString &stage,
        const std::atomic<bool> *cancel,
        const ScreenProgressCallback &progress);
    static bool sleepCancellable(int ms, const std::atomic<bool> *cancel);
};

} // namespace keyglow

Q_DECLARE_METATYPE(keyglow::ScreenPage)
Q_DECLARE_METATYPE(keyglow::ScreenPlacement)
Q_DECLARE_METATYPE(keyglow::ScreenClockFields)
