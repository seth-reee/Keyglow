#include "ColorSwatchButton.h"

#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionButton>

namespace keyglow {

ColorSwatchButton::ColorSwatchButton(QWidget *parent)
    : QPushButton(parent) {
    setMinimumSize(72, 32);
    setCursor(Qt::PointingHandCursor);
}

void ColorSwatchButton::setColor(const QColor &color) {
    if (!color.isValid() || m_color == color) {
        return;
    }
    m_color = color;
    update();
}

void ColorSwatchButton::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(2, 2, -2, -2);
    QPainterPath path;
    path.addRoundedRect(r, 6.0, 6.0);

    QColor fill = m_color;
    if (!isEnabled()) {
        fill.setAlpha(90);
    }
    painter.fillPath(path, fill);

    QColor border = palette().color(QPalette::Mid);
    if (underMouse() && isEnabled()) {
        border = palette().color(QPalette::Highlight);
    }
    painter.setPen(QPen(border, hasFocus() ? 2.0 : 1.2));
    painter.drawPath(path);
}

} // namespace keyglow
