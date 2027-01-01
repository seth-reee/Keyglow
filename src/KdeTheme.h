#pragma once

#include <QApplication>

namespace keyglow {

// When running inside an AppImage (or other environment where Qt did not load
// KDE's native Breeze style/platform theme), reads the active KDE Plasma color
// scheme from ~/.config/kdeglobals and applies it to Qt's Fusion style.
// No-op when native Breeze/Oxygen is already active.
void applyKdePaletteFallbackIfNeeded(QApplication &app);

} // namespace keyglow
