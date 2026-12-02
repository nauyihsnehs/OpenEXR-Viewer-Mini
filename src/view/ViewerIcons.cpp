#include "ViewerIcons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QPolygonF>
#include <QToolButton>
#include <QVariant>
#include <QtMath>
#include <cmath>

namespace {
QPen strokePen(const QPainter* painter, const QColor& color, qreal width)
{
    const QTransform transform = painter->deviceTransform();
    const qreal scale = std::hypot(transform.m11(), transform.m12());
    QPen pen(color, scale > 0. ? qMax(1, qRound(width * scale)) / scale : width);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen;
}

// Snap only straight, axis-aligned segments in device space. Keep curves and
// diagonals antialiased, and share vertices so joined strokes stay connected.
void strokePath(QPainter* painter, const QPainterPath& path)
{
    const QTransform transform = painter->deviceTransform();
    bool invertible = false;
    const QTransform inverse = transform.inverted(&invertible);
    if (!invertible) return;
    const QPainterPath device = transform.map(path);
    QPainterPath aligned = device;
    const qreal scale = std::hypot(transform.m11(), transform.m12());
    const int width = qMax(1, qRound(painter->pen().widthF() * scale));
    const qreal phase = width % 2 ? 0.5 : 0.;
    const auto snap = [phase](qreal value) { return std::floor(value - phase + 0.5) + phase; };
    for (int i = 1; i < device.elementCount(); ++i) {
        const auto b = device.elementAt(i);
        if (!b.isLineTo()) continue;
        const auto a = device.elementAt(i - 1);
        if (std::abs(a.x - b.x) < 1e-6) {
            aligned.setElementPositionAt(i - 1, snap(a.x), aligned.elementAt(i - 1).y);
            aligned.setElementPositionAt(i, snap(b.x), aligned.elementAt(i).y);
        }
        if (std::abs(a.y - b.y) < 1e-6) {
            aligned.setElementPositionAt(i - 1, aligned.elementAt(i - 1).x, snap(a.y));
            aligned.setElementPositionAt(i, aligned.elementAt(i).x, snap(b.y));
        }
    }
    // Closing points and branches can repeat a vertex, including after a curve.
    for (int i = 0; i < device.elementCount(); ++i) {
        const auto a = device.elementAt(i);
        for (int j = i + 1; j < device.elementCount(); ++j) {
            const auto b = device.elementAt(j);
            if (a.x != b.x || a.y != b.y) continue;
            const auto first = aligned.elementAt(i), second = aligned.elementAt(j);
            const qreal x = first.x != a.x ? first.x : second.x;
            const qreal y = first.y != a.y ? first.y : second.y;
            aligned.setElementPositionAt(i, x, y);
            aligned.setElementPositionAt(j, x, y);
        }
    }
    painter->drawPath(inverse.map(aligned));
}

void strokeLine(QPainter* painter, const QPointF& from, const QPointF& to)
{
    QPainterPath path(from);
    path.lineTo(to);
    strokePath(painter, path);
}

void strokeRect(QPainter* painter, const QRectF& rect, qreal radius = 0.)
{
    QPainterPath path;
    if (radius > 0.) path.addRoundedRect(rect, radius, radius);
    else path.addRect(rect);
    strokePath(painter, path);
}

void strokePolygon(QPainter* painter, const QPolygonF& polygon)
{
    QPainterPath path;
    path.addPolygon(polygon);
    path.closeSubpath();
    strokePath(painter, path);
}

class IconEngine : public QIconEngine
{
  public:
    explicit IconEngine(ViewerIcons::Kind kind, const QColor& ink)
      : m_kind(kind), m_ink(ink) {}
    QIconEngine* clone() const override { return new IconEngine(m_kind, m_ink); }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        // Qt's scaled-pixmap hook supplies the requested physical size here.
        // Render afresh; do not cache a raster across palette or DPR changes.
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return result;
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode,
               QIcon::State) override
    {
        // Read the current palette on every draw, including after a theme change.
        const QPalette palette = QApplication::palette();
        const QColor color = m_ink.isValid() ? m_ink : palette.color(mode == QIcon::Disabled
          ? QPalette::Disabled : QPalette::Active, QPalette::ButtonText);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const qreal edge = qMin(rect.width(), rect.height());
        painter->translate(rect.x() + (rect.width() - edge) / 2.,
                           rect.y() + (rect.height() - edge) / 2.);
        const bool windowIcon = m_kind >= ViewerIcons::WindowMinimize
                             && m_kind <= ViewerIcons::WindowClose;
        const bool sampleIcon = m_kind >= ViewerIcons::SamplesUnknown
                             && m_kind <= ViewerIcons::SamplesNonFinite;
        const bool resetIcon = m_kind == ViewerIcons::ProjectionReset;
        const qreal canvas = windowIcon ? 32. : sampleIcon ? 18. : resetIcon ? 16. : 20.;
        painter->scale(edge / canvas, edge / canvas);
        painter->setPen(strokePen(painter, color,
          windowIcon ? 2. : sampleIcon ? 1.3 : resetIcon ? 1.4 : 1.5));
        painter->setBrush(Qt::NoBrush);
        QPainterPath path;
        using namespace ViewerIcons;
        switch (m_kind) {
            case Mask:
                painter->drawEllipse(QRectF(3, 3, 14, 14));
                painter->save();
                painter->setClipRect(QRectF(10, 2, 8, 16));
                painter->setBrush(color);
                painter->drawEllipse(QRectF(3, 3, 14, 14));
                painter->restore();
                break;
            case Open:
                path.moveTo(2, 16); path.lineTo(2, 4); path.lineTo(8, 4);
                path.lineTo(10, 6); path.lineTo(17, 6); path.lineTo(17, 8);
                strokePath(painter, path);
                strokePolygon(painter, QPolygonF() << QPointF(2, 16) << QPointF(5, 9)
                  << QPointF(18, 9) << QPointF(15, 16));
                break;
            case Export:
                path.moveTo(8, 4); path.lineTo(3, 4); path.lineTo(3, 17);
                path.lineTo(16, 17); path.lineTo(16, 12);
                path.moveTo(9, 11); path.lineTo(17, 3);
                path.moveTo(11, 3); path.lineTo(17, 3); path.lineTo(17, 9);
                strokePath(painter, path);
                break;
            case Exposure:
                painter->drawEllipse(QRectF(6, 6, 8, 8));
                painter->translate(10, 10);
                for (int i = 0; i < 8; ++i) {
                    strokeLine(painter, QPointF(0, -7), QPointF(0, -9));
                    painter->rotate(45);
                }
                break;
            case ToneMapping:
                path.moveTo(3, 3); path.lineTo(3, 17); path.lineTo(17, 17);
                strokePath(painter, path);
                path = QPainterPath(QPointF(5, 14));
                path.cubicTo(12, 14, 8, 5, 17, 5);
                strokePath(painter, path);
                break;
            case Hdr:
                strokeRect(painter, QRectF(2, 4, 16, 12), 2);
                strokeLine(painter, QPointF(5, 13), QPointF(5, 7));
                strokeLine(painter, QPointF(5, 10), QPointF(8, 10));
                strokeLine(painter, QPointF(8, 13), QPointF(8, 7));
                path = QPainterPath(QPointF(11, 13));
                path.lineTo(11, 7); path.cubicTo(17, 7, 17, 13, 11, 13);
                strokePath(painter, path);
                break;
            case ScalarMapping: {
                const QColor colors[] = {QColor(79, 117, 211), QColor(58, 178, 159),
                                         QColor(225, 185, 65), QColor(213, 92, 78)};
                for (int i = 0; i < 4; ++i) {
                    const QColor band = mode == QIcon::Disabled ? color : colors[i];
                    painter->fillRect(QRectF(2 + i * 4.2, 4, 3, 12), band);
                }
                break;
            }
            case Inspector:
                strokeRect(painter, QRectF(2, 2, 16, 16), 2);
                for (int y : {6, 10, 14}) {
                    painter->drawPoint(QPointF(5, y));
                    strokeLine(painter, QPointF(8, y), QPointF(15, y));
                }
                break;
            case File:
                path.moveTo(4, 2); path.lineTo(12, 2); path.lineTo(16, 6);
                path.lineTo(16, 18); path.lineTo(4, 18); path.closeSubpath();
                path.moveTo(12, 2); path.lineTo(12, 6); path.lineTo(16, 6);
                strokePath(painter, path);
                break;
            case Part:
                strokeRect(painter, QRectF(2, 3, 16, 14), 1.5);
                path.moveTo(4, 14); path.lineTo(8, 9); path.lineTo(11, 12);
                path.lineTo(14, 8); path.lineTo(16, 14);
                strokePath(painter, path);
                painter->drawEllipse(QRectF(5, 6, 2, 2));
                break;
            case Layer:
                strokePolygon(painter, QPolygonF() << QPointF(10, 2) << QPointF(18, 7)
                  << QPointF(10, 12) << QPointF(2, 7));
                path.moveTo(2, 11); path.lineTo(10, 16); path.lineTo(18, 11);
                path.moveTo(2, 14); path.lineTo(10, 19); path.lineTo(18, 14);
                strokePath(painter, path);
                break;
            case Group:
                path.moveTo(2, 16); path.lineTo(2, 4); path.lineTo(8, 4);
                path.lineTo(10, 6); path.lineTo(18, 6); path.lineTo(18, 16);
                path.closeSubpath();
                strokePath(painter, path);
                break;
            case Channel:
                path.moveTo(2, 10); path.lineTo(5, 10); path.lineTo(8, 4);
                path.lineTo(12, 16); path.lineTo(15, 10); path.lineTo(18, 10);
                strokePath(painter, path);
                break;
            case Preview:
                path.moveTo(2, 10); path.cubicTo(6, 3, 14, 3, 18, 10);
                path.cubicTo(14, 17, 6, 17, 2, 10);
                strokePath(painter, path);
                painter->drawEllipse(QRectF(8, 8, 4, 4));
                break;
            case Stereo:
                for (qreal center : {5., 15.}) {
                    path = QPainterPath(QPointF(center - 4, 10));
                    path.cubicTo(center - 2, 5, center + 2, 5, center + 4, 10);
                    path.cubicTo(center + 2, 15, center - 2, 15, center - 4, 10);
                    strokePath(painter, path);
                    painter->drawEllipse(QRectF(center - 1, 9, 2, 2));
                }
                break;
            case Search:
                painter->drawEllipse(QRectF(3, 3, 10, 10));
                strokeLine(painter, QPointF(12, 12), QPointF(17, 17));
                break;
            case Copy:
                path.moveTo(12, 4); path.lineTo(12, 2); path.lineTo(3, 2);
                path.lineTo(3, 13); path.lineTo(5, 13);
                strokePath(painter, path);
                strokeRect(painter, QRectF(7, 6, 10, 12), 1);
                break;
            case Close:
                strokeLine(painter, QPointF(5, 5), QPointF(15, 15));
                strokeLine(painter, QPointF(15, 5), QPointF(5, 15));
                break;
            case Crop:
                path.moveTo(5, 2); path.lineTo(5, 15); path.lineTo(18, 15);
                path.moveTo(2, 5); path.lineTo(15, 5); path.lineTo(15, 18);
                strokePath(painter, path);
                break;
            case AutoRange:
                path.moveTo(5, 3); path.lineTo(2, 3); path.lineTo(2, 17); path.lineTo(5, 17);
                path.moveTo(15, 3); path.lineTo(18, 3); path.lineTo(18, 17); path.lineTo(15, 17);
                strokePath(painter, path);
                strokePolygon(painter, QPolygonF() << QPointF(10, 5) << QPointF(11.5, 8.5)
                  << QPointF(15, 10) << QPointF(11.5, 11.5) << QPointF(10, 15)
                  << QPointF(8.5, 11.5) << QPointF(5, 10) << QPointF(8.5, 8.5));
                break;
            case ColorScale:
                strokeRect(painter, QRectF(4, 2, 7, 16));
                for (int i = 0; i < 4; ++i) {
                    QColor band = color;
                    band.setAlphaF(0.2 + i * 0.2);
                    painter->fillRect(QRectF(4.75, 2.75 + i * 3.65, 5.5, 3.65), band);
                }
                for (int y : {3, 10, 17})
                    strokeLine(painter, QPointF(14, y), QPointF(17, y));
                break;
            case ProjectionReset:
                painter->drawArc(QRectF(2, 2, 12, 12), 35 * 16, -295 * 16);
                path.moveTo(13, 1); path.lineTo(13, 5); path.lineTo(9, 5);
                path.moveTo(8, 11); path.lineTo(8, 5); path.lineTo(6, 7);
                path.moveTo(8, 5); path.lineTo(10, 7);
                strokePath(painter, path);
                break;
            case SamplesUnknown:
            case SamplesFinite:
            case SamplesNonFinite:
                if (m_kind != SamplesUnknown) painter->setBrush(color);
                painter->drawEllipse(QRectF(3, 3, 12, 12));
                if (m_kind == SamplesNonFinite) {
                    painter->setBrush(Qt::NoBrush);
                    painter->setPen(strokePen(painter, Qt::white, 1.5));
                    strokeLine(painter, QPointF(9, 6), QPointF(9, 9.5));
                    painter->drawPoint(QPointF(9, 12));
                }
                break;
            case WindowMinimize:
                strokeLine(painter, QPointF(9, 20), QPointF(23, 20));
                break;
            case WindowMaximize:
                strokeRect(painter, QRectF(10, 10, 12, 12));
                break;
            case WindowRestore:
                strokeRect(painter, QRectF(12, 9, 10, 10));
                strokeRect(painter, QRectF(9, 13, 10, 10));
                break;
            case WindowClose:
                strokeLine(painter, QPointF(10, 10), QPointF(22, 22));
                strokeLine(painter, QPointF(22, 10), QPointF(10, 22));
                break;
            case FlipHorizontal:
                path.moveTo(10, 2); path.lineTo(10, 18);
                path.moveTo(7, 4); path.lineTo(2, 10); path.lineTo(7, 16); path.closeSubpath();
                path.moveTo(13, 4); path.lineTo(18, 10); path.lineTo(13, 16); path.closeSubpath();
                strokePath(painter, path);
                break;
        }
        painter->restore();
    }

  private:
    ViewerIcons::Kind m_kind;
    QColor m_ink;
};
}

QIcon ViewerIcons::icon(Kind kind, const QColor& ink)
{
    return QIcon(new IconEngine(kind, ink));
}

void ViewerIcons::setupButton(QAbstractButton* button, Kind kind, const QString& name,
                              const QString& toolTip, int buttonSize, int iconSize)
{
    button->setText(QString());
    button->setIcon(icon(kind));
    button->setIconSize(QSize(iconSize, iconSize));
    button->setFixedSize(buttonSize, buttonSize);
    button->setProperty("compactIcon", true);
    button->setAccessibleName(name);
    button->setToolTip(toolTip);
    button->setFocusPolicy(Qt::StrongFocus);
    if (auto* tool = qobject_cast<QToolButton*>(button))
        tool->setToolButtonStyle(Qt::ToolButtonIconOnly);
}
