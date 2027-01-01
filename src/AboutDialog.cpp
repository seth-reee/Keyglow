#include "AboutDialog.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QVBoxLayout>

namespace keyglow {

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("About Keyglow"));
    setMinimumSize(480, 380);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 18, 18, 14);
    root->setSpacing(14);

    // KDE KAboutApplicationDialog-style header: 64x64 icon + title + version
    auto *header = new QHBoxLayout();
    header->setSpacing(14);

    auto *iconLabel = new QLabel(this);
    iconLabel->setPixmap(QApplication::windowIcon().pixmap(64, 64));
    iconLabel->setFixedSize(64, 64);
    header->addWidget(iconLabel, 0, Qt::AlignTop);

    auto *titleCol = new QVBoxLayout();
    titleCol->setSpacing(2);

    auto *nameLabel = new QLabel(QApplication::applicationName(), this);
    QFont nameFont = nameLabel->font();
    nameFont.setPointSize(nameFont.pointSize() + 6);
    nameFont.setBold(true);
    nameLabel->setFont(nameFont);

    auto *versionLabel = new QLabel(
        QStringLiteral("Version %1").arg(QApplication::applicationVersion()),
        this);
    versionLabel->setForegroundRole(QPalette::PlaceholderText);

    titleCol->addWidget(nameLabel);
    titleCol->addWidget(versionLabel);
    titleCol->addStretch(1);
    header->addLayout(titleCol, 1);
    root->addLayout(header);

    // Standard KDE tabs: About | Credits | License
    auto *tabs = new QTabWidget(this);

    // Tab 1: About
    auto *aboutTab = new QWidget(tabs);
    auto *aboutLayout = new QVBoxLayout(aboutTab);
    aboutLayout->setContentsMargins(12, 12, 12, 12);
    aboutLayout->setSpacing(10);

    auto *descLabel = new QLabel(
        QStringLiteral(
            "<p>Native Qt 6 keyboard configurator for QMK/VIA keyboards on Linux / KDE Plasma.</p>"
            "<p>Supports <b>YUNZII B75 Pro Max</b> (RGB Matrix lighting + 160×96 TFT screen) "
            "and <b>Keychron R3</b> (RGB Matrix lighting) directly over unprivileged <code>hidraw</code> access.</p>"
            "<p><b>Project Home:</b> <a href=\"https://github.com/seth-reee/Keyglow\">https://github.com/seth-reee/Keyglow</a></p>"
            "<p><b>License:</b> GNU General Public License v3.0 (GPL-3.0-only)</p>"),
        aboutTab);
    descLabel->setWordWrap(true);
    descLabel->setOpenExternalLinks(true);
    descLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    aboutLayout->addWidget(descLabel);
    aboutLayout->addStretch(1);
    tabs->addTab(aboutTab, QStringLiteral("About"));

    // Tab 2: Credits / Acknowledgments
    auto *creditsTab = new QWidget(tabs);
    auto *creditsLayout = new QVBoxLayout(creditsTab);
    creditsLayout->setContentsMargins(12, 12, 12, 12);
    creditsLayout->setSpacing(10);

    auto *creditsLabel = new QLabel(
        QStringLiteral(
            "<p><b>TFT Screen Protocol Reference</b><br>"
            "<a href=\"https://github.com/hamen/yunzii-b75-tui\">hamen/yunzii-b75-tui</a> — Ivan Morgillo (MIT License)<br>"
            "Reverse-engineered B75 Pro Max screen protocol specification, packet framing, checksums, and flash timing documentation.</p>"
            "<p><b>Linux Clock Sync Reference</b><br>"
            "<a href=\"https://github.com/antenore/yunzii-b75-pro-max-clock\">antenore/yunzii-b75-pro-max-clock</a> — Antenore Gatta</p>"
            "<p><b>RGB Lighting Definitions</b><br>"
            "QMK / VIA v3 protocol, YUNZII's <code>YUNZII_B75_PRO_MAX_VIA_V0102_250829.json</code>, and "
            "<a href=\"https://github.com/Keychron/qmk_firmware/tree/2025q3/keyboards/keychron/r3\">Keychron/qmk_firmware</a> "
            "(Keychron R3 VIA JSON &amp; QMK firmware reference, GPL-2.0-or-later).</p>"),
        creditsTab);
    creditsLabel->setWordWrap(true);
    creditsLabel->setOpenExternalLinks(true);
    creditsLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    creditsLayout->addWidget(creditsLabel);
    creditsLayout->addStretch(1);
    tabs->addTab(creditsTab, QStringLiteral("Credits"));

    // Tab 3: License & Third-Party Notices
    auto *licenseTab = new QWidget(tabs);
    auto *licenseLayout = new QVBoxLayout(licenseTab);
    licenseLayout->setContentsMargins(12, 12, 12, 12);

    auto *licenseText = new QPlainTextEdit(licenseTab);
    licenseText->setReadOnly(true);
    licenseText->setPlainText(QStringLiteral(
        "Keyglow is free software licensed under the GNU General Public License v3.0 (GPL-3.0-only).\n"
        "See LICENSE in the source repository or share/licenses/keyglow/LICENSE for the full GPL-3.0 text.\n\n"
        "------------------------------------------------------------------------\n"
        "Third-Party Notice: hamen/yunzii-b75-tui (MIT License)\n"
        "------------------------------------------------------------------------\n\n"
        "MIT License\n\n"
        "Copyright (c) 2026 Ivan Morgillo\n\n"
        "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
        "of this software and associated documentation files (the \"Software\"), to deal\n"
        "in the Software without restriction, including without limitation the rights\n"
        "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
        "copies of the Software, and to permit persons to whom the Software is\n"
        "furnished to do so, subject to the following conditions:\n\n"
        "The above copyright notice and this permission notice shall be included in all\n"
        "copies or substantial portions of the Software.\n\n"
        "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\n"
        "IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\n"
        "FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\n"
        "AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\n"
        "LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
        "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE\n"
        "SOFTWARE."));
    licenseLayout->addWidget(licenseText);
    tabs->addTab(licenseTab, QStringLiteral("License"));

    root->addWidget(tabs, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);
}

void AboutDialog::showAboutKde(QWidget *parent) {
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("About KDE"));
    dlg.setMinimumWidth(440);

    auto *root = new QVBoxLayout(&dlg);
    root->setContentsMargins(18, 18, 18, 14);
    root->setSpacing(14);

    auto *header = new QHBoxLayout();
    header->setSpacing(14);

    auto *iconLabel = new QLabel(&dlg);
    QIcon kdeIcon = QIcon::fromTheme(QStringLiteral("kde"));
    if (kdeIcon.isNull()) {
        kdeIcon = QIcon::fromTheme(QStringLiteral("plasma"));
    }
    if (kdeIcon.isNull()) {
        kdeIcon = QIcon::fromTheme(QStringLiteral("help-about"));
    }
    const QPixmap kdePix = kdeIcon.isNull() ? QPixmap() : kdeIcon.pixmap(48, 48);
    if (!kdePix.isNull()) {
        iconLabel->setPixmap(kdePix);
        iconLabel->setFixedSize(48, 48);
        header->addWidget(iconLabel, 0, Qt::AlignTop);
    } else {
        iconLabel->hide();
    }

    auto *title = new QLabel(QStringLiteral("<b>KDE — Be Free!</b>"), &dlg);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 4);
    title->setFont(titleFont);
    header->addWidget(title, 1, Qt::AlignVCenter);
    root->addLayout(header);

    auto *body = new QLabel(
        QStringLiteral(
            "<p><b>KDE</b> is a world-wide community of software engineers, artists, writers, "
            "translators and creators who are committed to Free Software development.</p>"
            "<p>Keyglow is built natively with Qt 6 for the <b>KDE Plasma</b> desktop environment "
            "and follows standard KDE desktop, theme, and Wayland conventions.</p>"
            "<p>Learn more at <a href=\"https://kde.org/\">https://kde.org/</a>.</p>"),
        &dlg);
    body->setWordWrap(true);
    body->setOpenExternalLinks(true);
    body->setTextInteractionFlags(Qt::TextBrowserInteraction);
    root->addWidget(body);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::accept);
    root->addWidget(buttons);

    dlg.exec();
}

} // namespace keyglow
