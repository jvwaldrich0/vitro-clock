// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QQuickPaintedItem>
#include <QtQmlIntegration/qqmlintegration.h>

// A ring that fills up, and on it the face of a clock when it has an hour. Drawn on the processor, so it is as smooth without a GPU.
class Dial : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal part MEMBER m_part NOTIFY changed) // of the ring, 0 to 1
    Q_PROPERTY(qreal thick MEMBER m_thick NOTIFY changed)
    Q_PROPERTY(QColor track MEMBER m_track NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(int hour MEMBER m_hour NOTIFY changed) // -1 without hands
    Q_PROPERTY(int minute MEMBER m_minute NOTIFY changed)
    Q_PROPERTY(int second MEMBER m_second NOTIFY changed) // -1 without its hand
    Q_PROPERTY(QColor hands MEMBER m_hands NOTIFY changed)

public:
    explicit Dial(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void changed();

private:
    qreal m_part = 0, m_thick = 6;
    QColor m_track, m_color, m_hands;
    int m_hour = -1, m_minute = 0, m_second = -1;
};
