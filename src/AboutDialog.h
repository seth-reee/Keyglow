#pragma once

#include <QDialog>

namespace keyglow {

// Standard KDE-style tabbed About dialog (icon + header + About / Credits / License tabs).
class AboutDialog : public QDialog {
    Q_OBJECT

public:
    explicit AboutDialog(QWidget *parent = nullptr);

    static void showAboutKde(QWidget *parent = nullptr);
};

} // namespace keyglow
