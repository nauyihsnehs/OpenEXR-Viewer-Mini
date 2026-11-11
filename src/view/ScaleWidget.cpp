/**
 * Copyright (c) 2021 Alban Fichet <alban dot fichet at gmx dot fr>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *  * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following
 * disclaimer in the documentation and/or other materials provided
 * with the distribution.
 *  * Neither the name of the organization(s) nor the names of its
 * contributors may be used to endorse or promote products derived
 * from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
 * OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "ScaleWidget.h"

#include <QPainter>
#include <QEvent>
#include <QFontMetricsF>
#include <QtMath>
#include <model/framebuffer/ToneMapping.h>

ScaleWidget::ScaleWidget(QWidget* parent)
  : QWidget(parent)
  , m_min(0.)
  , m_max(1.)
  , m_cmap(ColormapModule::create("grayscale"))
{}

QSize ScaleWidget::minimumSizeHint() const
{
    return sizeHint();
}

QSize ScaleWidget::sizeHint() const
{
    const QFontMetricsF metrics(font(), this);
    qreal textWidth = 0.;
    for (int i = 0; i < 5; ++i) {
        const double a = i / 4.;
        textWidth = qMax(textWidth, metrics.horizontalAdvance(QString::number((1. - a) * m_max + a * m_min)));
    }
    return QSize(qMax(100, 45 + qCeil(textWidth) + 3),
                 qMax(100, 5 * (qCeil(metrics.height()) + 2) + 8));
}

void ScaleWidget::setMin(double value)
{
    m_min = value;
    updateGeometry();
    update();
}

void ScaleWidget::setMax(double value)
{
    m_max = value;
    updateGeometry();
    update();
}

void ScaleWidget::setColormap(ColormapModule::Map map)
{
    m_cmap.reset(ColormapModule::create(map));

    update();
}

bool ScaleWidget::event(QEvent* event)
{
    const bool handled = QWidget::event(event);
    switch (event->type()) {
        case QEvent::FontChange:
        case QEvent::ApplicationFontChange:
        case QEvent::StyleChange:
        case QEvent::ScreenChangeInternal:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        case QEvent::DevicePixelRatioChange:
#endif
            updateGeometry();
            update();
            break;
        default:
            break;
    }
    return handled;
}

void ScaleWidget::paintEvent(QPaintEvent* e)
{
    QWidget::paintEvent(e);

    QPainter painter(this);
    const QFontMetricsF metrics(font(), this);
    const int textHeight = qCeil(metrics.height()) + 2;

    const int barWidth    = 30;
    const int left_margin = 5;

    const int topBottom_margins = qMax(10, (textHeight + 1) / 2 + 1);

    const int start_y = topBottom_margins;
    const int end_y   = height() - topBottom_margins;
    if (end_y <= start_y) return;

    for (int y = start_y; y < end_y; y++) {
        float RGB[3];
        m_cmap->getRGBValue(
          float(end_y - 1 - y) / qMax(1, end_y - 1 - start_y),
          RGB);

        painter.setPen(QColor(
          ToneMapping::toByte(RGB[0]),
          ToneMapping::toByte(RGB[1]),
          ToneMapping::toByte(RGB[2])));
        painter.drawLine(left_margin, y, barWidth + left_margin, y);
    }

    painter.setPen(QColor(125, 125, 125));
    painter.drawRect(QRect(left_margin, start_y, barWidth, end_y - start_y));

    const int end_bar_x        = left_margin + barWidth;
    const int text_left_margin = 10;
    const int start_text_x     = end_bar_x + text_left_margin;

    const int n_sec    = 5;

    for (int i = 0; i < n_sec; i++) {
        const double a = double(i) / double(n_sec - 1);
        const double y = a * (end_y - start_y) + start_y;

        painter.setPen(QColor(125, 125, 125));
        painter.drawLine(left_margin, y, start_text_x - 5, y);

        const double value = (1. - a) * m_max + a * m_min;
        QRectF textBox(
          start_text_x + 1,
          y - textHeight / 2.,
          qMax(0, width() - start_text_x - 2),
          textHeight);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(
          textBox,
          Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
          metrics.elidedText(QString::number(value), Qt::ElideRight, textBox.width()));
    }
}
