#pragma once

#include <QColor>
#include <QPushButton>

namespace keyglow {

class ColorSwatchButton : public QPushButton {
    Q_OBJECT

public:
    explicit ColorSwatchButton(QWidget *parent = nullptr);

    QColor color() const { return m_color; }
    void setColor(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor m_color = Qt::white;
};

} // namespace keyglow
