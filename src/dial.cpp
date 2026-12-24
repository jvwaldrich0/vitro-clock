// SPDX-License-Identifier: GPL-3.0-or-later
#include "dial.h"

#include <QPainter>
#include <cmath>
#include <numbers>

Dial::Dial(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &Dial::changed, this, [this] { update(); });
}

void Dial::paint(QPainter *painter)
{
    painter->setRenderHint(QPainter::Antialiasing);
    const qreal size = qMin(width(), height());
    painter->translate(width() / 2, height() / 2);
    const QRectF ring(-size / 2 + m_thick / 2, -size / 2 + m_thick / 2, size - m_thick, size - m_thick);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(m_track, m_thick));
    painter->drawEllipse(ring);
    if (m_part > 0) {
        painter->setPen(QPen(m_color, m_thick, Qt::SolidLine, Qt::RoundCap));
        painter->drawArc(ring, 90 * 16, -qRound(qMin(m_part, 1.0) * 360 * 16));
    }
    if (m_hour < 0)
        return;
    const qreal in = size / 2 - m_thick;
    const auto line = [&](qreal turn, qreal from, qreal to, qreal thick, const QColor &color) {
        const qreal angle = turn * 2 * std::numbers::pi;
        const QPointF way(std::sin(angle), -std::cos(angle));
        painter->setPen(QPen(color, thick, Qt::SolidLine, Qt::RoundCap));
        painter->drawLine(way * from * in, way * to * in);
    };
    QColor faint = m_hands;
    faint.setAlphaF(faint.alphaF() * 0.35);
    const int step = size < 70 ? 3 : 1;
    for (int i = 0; i < 12; i += step)
        line(i / 12.0, i % 3 ? 0.88 : 0.82, 0.92, size * (i % 3 ? 0.008 : 0.014) + 0.5, faint);
    line((m_hour % 12 + m_minute / 60.0) / 12, 0, 0.48, size * 0.03 + 1, m_hands);
    line((m_minute + qMax(0, m_second) / 60.0) / 60, 0, 0.74, size * 0.02 + 0.8, m_hands);
    if (m_second >= 0)
        line(m_second / 60.0, -0.14, 0.82, size * 0.006 + 0.8, m_color);
    painter->setPen(Qt::NoPen);
    painter->setBrush(m_second >= 0 ? m_color : m_hands);
    painter->drawEllipse(QPointF(), size * 0.022 + 0.8, size * 0.022 + 0.8);
}
