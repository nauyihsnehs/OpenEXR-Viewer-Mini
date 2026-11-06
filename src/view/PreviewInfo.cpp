#include "PreviewInfo.h"
#include <model/framebuffer/FramebufferModel.h>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QPalette>
#include <QSignalBlocker>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QEvent>
#include <QFontMetrics>
#include <QHideEvent>
#include <QResizeEvent>
#include <cmath>
#include <model/framebuffer/PixelDiagnostics.h>

CropIndicator::CropIndicator(QWidget* parent) : QWidget(parent)
{
    setObjectName("cropIndicator");
    setFixedSize(16, 16);
    setFocusPolicy(Qt::NoFocus);
    setAccessibleName(tr("Data outside display window"));
    hide();
}

void CropIndicator::setModel(const FramebufferModel* model)
{
    QString text;
    if (model && model->isImageLoaded() && !model->isProjected()) {
        const QRect data = model->getDataWindow();
        const QRect display = model->getDisplayWindow();
        QStringList directions;
        if (data.left() < display.left()) directions << tr("Left");
        if (data.right() > display.right()) directions << tr("Right");
        if (data.top() < display.top()) directions << tr("Top");
        if (data.bottom() > display.bottom()) directions << tr("Bottom");
        if (!directions.isEmpty()) {
            text = tr("Data outside display window") + "\n"
                 + tr("Directions: %1").arg(directions.join(", ")) + "\n";
            bool visible = false;
            const QRectF localDisplay = QRectF(display).translated(-QPointF(data.topLeft()));
            for (const QRect& area : model->pixelCoverage())
                visible |= QRectF(area).intersects(localDisplay);
            if (!visible)
                text += tr("All source data is outside the display window.") + "\n";
            text += tr("The preview is cropped. Layered Source EXR retains full source windows; Active Source follows any applied crop.");
        }
    }
    setToolTip(text);
    setAccessibleDescription(text);
    setVisible(!text.isEmpty());
}

void CropIndicator::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(palette().color(QPalette::WindowText), 1.4));
    QPainterPath path;
    path.moveTo(4., 1.);
    path.lineTo(4., 12.);
    path.lineTo(15., 12.);
    path.moveTo(1., 4.);
    path.lineTo(12., 4.);
    path.lineTo(12., 15.);
    painter.drawPath(path);
}

NonFiniteIndicator::NonFiniteIndicator(QWidget* parent) : QToolButton(parent)
{
    setObjectName("nonFiniteIndicator");
    setFixedSize(24, 24);
    setToolButtonStyle(Qt::ToolButtonIconOnly);
    setAutoRaise(true);
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tr("Mark NaN/Inf"));
    connect(this, &QToolButton::toggled, this, [this](bool enabled) {
        if (m_model) m_model->setHighlightNonFinite(enabled);
        refresh();
    });
    refresh();
}

void NonFiniteIndicator::setModel(FramebufferModel* model)
{
    if (m_model == model) return;
    if (m_model) disconnect(m_model, nullptr, this, nullptr);
    m_model = model;
    if (model) {
        connect(model, &FramebufferModel::imageLoaded, this, &NonFiniteIndicator::refresh);
        connect(model, &FramebufferModel::imageChanged, this, &NonFiniteIndicator::refresh);
        connect(model, &FramebufferModel::readinessChanged, this, &NonFiniteIndicator::refresh);
        connect(model, &FramebufferModel::anomalyMarkersChanged, this, &NonFiniteIndicator::refresh);
        connect(model, &QObject::destroyed, this, [this] {
            m_model.clear();
            refresh();
        });
    }
    refresh();
}

void NonFiniteIndicator::refresh()
{
    // With no model, retain pending preview settings until the next binding.
    if (m_model) {
        const QSignalBlocker blocker(this);
        setChecked(m_model->highlightNonFinite());
    }
    const bool available = m_model && m_model->isImageLoaded() && !m_model->isLoading();
    setEnabled(available);
    m_state = Unknown;
    QStringList lines;
    // These are source statistics, so they remain valid while a preview renders.
    if (!available) {
        lines << tr("NaN/Inf: source statistics unavailable.");
    } else {
        const auto nan = m_model->getDatasetNaNCount();
        const auto positive = m_model->getDatasetPositiveInfCount();
        const auto negative = m_model->getDatasetNegativeInfCount();
        m_state = nan || positive || negative ? NonFinite : Finite;
        lines << (m_state == NonFinite ? tr("NaN/Inf detected") : tr("No NaN/Inf"));
        lines << tr("NaN: %1").arg(QString::number(nan));
        lines << tr("+Inf: %1").arg(QString::number(positive));
        lines << tr("-Inf: %1").arg(QString::number(negative));
        lines << tr("Counts are source channel samples, before display color transforms.");
        if (m_model->hasDeepSamples())
            lines << tr("Deep: all stored samples, before Depth Range filtering.");
        if (m_model->isDerivedPreview())
            lines << tr("Stereo: both eyes combined.");
    }
    lines << (isChecked() ? tr("Markers: on.") : tr("Markers: off."));
    lines << tr("Click or press Space to toggle position markers.");
    if (!available) lines << tr("Available when source statistics are loaded.");
    const QString explanation = tr(
      "Locate isolated anomalies with circles and connected areas with outlines. "
      "Markers stay visible when zoomed out. Outlines may include normal pixels; "
      "use the pixel readout for exact values.");
    const QString priority = tr(
      "Priority: NaN, +Inf, -Inf. Finite negative and HDR values are not marked.");
    const QString detail = lines.join("\n");
    setToolTip("<b>" + tr("Mark NaN/Inf").toHtmlEscaped() + "</b><br/>"
      + detail.toHtmlEscaped().replace("\n", "<br/>")
      + "<br/><br/>" + explanation.toHtmlEscaped() + "<br/>"
      + tr("<span style=\"color:#ff00ff\">&#9632;</span> NaN: magenta<br/>"
           "<span style=\"color:#00ffff\">&#9632;</span> +Inf: cyan<br/>"
           "<span style=\"color:#ffff00\">&#9632;</span> -Inf: yellow<br/>")
      + priority.toHtmlEscaped());
    setAccessibleDescription(detail + "\n" + explanation + "\n"
      + tr("Magenta: NaN; cyan: positive infinity; yellow: negative infinity.")
      + "\n" + priority);
    update();
}

void NonFiniteIndicator::paintEvent(QPaintEvent*)
{
    QStyleOptionToolButton option;
    initStyleOption(&option);
    option.text.clear();
    option.icon = QIcon();
    QStylePainter painter(this);
    painter.drawComplexControl(QStyle::CC_ToolButton, option);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate((width() - 18.) / 2., (height() - 18.) / 2.);
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor gray = dark ? QColor(116, 123, 133) : QColor(139, 145, 154);
    const QColor color = m_state == NonFinite ? QColor(220, 62, 62) : gray;
    painter.setPen(QPen(color, 1.3));
    painter.setBrush(Qt::NoBrush);
    if (m_state != Unknown) painter.setBrush(color);
    painter.drawEllipse(QRectF(3, 3, 12, 12));
    if (m_state == NonFinite) {
        QPen mark(Qt::white, 1.5);
        mark.setCapStyle(Qt::RoundCap);
        painter.setPen(mark);
        painter.drawLine(QPointF(9, 6), QPointF(9, 9.5));
        painter.drawPoint(QPointF(9, 12));
    }
}

PixelReadoutLabel::PixelReadoutLabel(QWidget* parent) : QLabel(parent)
{
    setTextFormat(Qt::PlainText);
    setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setMinimumWidth(0);
    setAccessibleName(tr("Pixel Values"));
}

void PixelReadoutLabel::setModel(const FramebufferModel* model)
{
    if (m_model == model) return;
    if (m_model) disconnect(m_model, nullptr, this, nullptr);
    m_model = model;
    clearSample();
    if (!model) return;
    // Connect before the view so a newly committed frame can supply a fresh sample.
    connect(model, &FramebufferModel::imageChanged, this, &PixelReadoutLabel::clearSample);
    connect(model, &FramebufferModel::imageLoaded, this, &PixelReadoutLabel::clearSample);
    connect(model, &FramebufferModel::readinessChanged, this, [this] {
        if (!m_model || !m_model->isPreviewReady()) clearSample();
    });
    connect(model, &QObject::destroyed, this, &PixelReadoutLabel::clearSample);
}

void PixelReadoutLabel::queryPixel(int x, int y)
{
    if (!m_model || !m_model->isImageLoaded() || !m_model->isPreviewReady()) {
        clearSample();
        return;
    }
    // Leaving the image retains the last valid sample for its tooltip.
    if (x < 0 || y < 0 || !isVisible()) return;
    m_sample = m_model->pixelReadout(x, y);
    const QString detail = QString::fromStdString(m_model->getColorInfo(x, y));
    setToolTip(detail.isEmpty() ? QString() : tr("Last sampled pixel\n%1").arg(detail));
    setAccessibleDescription(detail);
    update();
}

void PixelReadoutLabel::clearSample()
{
    m_sample = FramebufferModel::PixelReadout();
    setToolTip(QString());
    setAccessibleDescription(QString());
    clear();
    update();
}

void PixelReadoutLabel::paintEvent(QPaintEvent* event)
{
    QLabel::paintEvent(event);
    if (!m_sample.valid) return;
    QPainter painter(this);
    painter.setClipRect(contentsRect());
    const QFont regular = font();
    QFont bold = regular;
    bold.setBold(true);
    const QFontMetrics normalMetrics(regular), boldMetrics(bold);
    const auto textWidth = [&](const QString& text) {
        return qMax(normalMetrics.horizontalAdvance(text), boldMetrics.horizontalAdvance(text));
    };
    int digitWidth = 0;
    for (int digit = 0; digit < 10; ++digit) digitWidth = qMax(digitWidth, textWidth(QString::number(digit)));
    const int valueWidth = qMax(9 * digitWidth + textWidth(QStringLiteral("-.")), textWidth(QStringLiteral("-9.99e-99"))) + 2;
    const int gap = 12;
    const QRect source = m_model ? m_model->getDataWindow() : QRect();
    const auto coordinateWidth = [&](int low, int high) {
        int width = qMax(textWidth(QString::number(low)), textWidth(QString::number(high)));
        if (m_sample.interpolated) width = qMax(width, textWidth(QStringLiteral("-9.9999e+09")));
        return width + 2;
    };
    const int xWidth = coordinateWidth(source.left(), source.right());
    const int yWidth = coordinateWidth(source.top(), source.bottom());
    const QString opening = m_sample.interpolated ? QString::fromUtf8("≈(") : QStringLiteral("(");
    const int openingWidth = textWidth(opening), commaWidth = textWidth(QStringLiteral(", "));
    const int closingWidth = textWidth(QStringLiteral(")"));
    int total = openingWidth + xWidth + commaWidth + yWidth + closingWidth;
    for (const auto& group : m_sample.groups) {
        if (!group.label.isEmpty()) total += gap + textWidth(group.label);
        for (const auto& value : group.values) {
            const bool rgb = value.role == FramebufferModel::PixelValue::Red
              || value.role == FramebufferModel::PixelValue::Green || value.role == FramebufferModel::PixelValue::Blue;
            total += gap + valueWidth + (rgb ? 0 : textWidth(value.name + " "));
        }
    }
    int left = contentsRect().right() + 1 - total;
    const QColor neutral = palette().color(QPalette::WindowText);
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const auto draw = [&](const QString& text, int width, const QColor& color, bool emphasized) {
        painter.save();
        painter.setFont(emphasized ? bold : regular);
        painter.setPen(color);
        const QRect cell(left, contentsRect().top(), width, contentsRect().height());
        painter.setClipRect(cell, Qt::IntersectClip);
        painter.drawText(cell,
                         Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, text);
        painter.restore();
        left += width;
    };
    draw(opening, openingWidth, neutral, false);
    draw(QString::number(m_sample.position.x(), m_sample.interpolated ? 'g' : 'f', m_sample.interpolated ? 5 : 0),
         xWidth, neutral, false);
    draw(QStringLiteral(", "), commaWidth, neutral, false);
    draw(QString::number(m_sample.position.y(), m_sample.interpolated ? 'g' : 'f', m_sample.interpolated ? 5 : 0),
         yWidth, neutral, false);
    draw(QStringLiteral(")"), closingWidth, neutral, false);
    for (const auto& group : m_sample.groups) {
        if (!group.label.isEmpty()) {
            left += gap;
            draw(group.label, textWidth(group.label), neutral, false);
        }
        for (const auto& value : group.values) {
            using Value = FramebufferModel::PixelValue;
            left += gap;
            QColor color = neutral;
            if (value.role == Value::Red) color = QColor(dark ? "#f28b82" : "#b83232");
            else if (value.role == Value::Green) color = QColor(dark ? "#81c995" : "#24733b");
            else if (value.role == Value::Blue) color = QColor(dark ? "#8ab4f8" : "#285ab8");
            else draw(value.name + " ", textWidth(value.name + " "), neutral, false);
            const QString text = value.available
              ? QString::fromStdString(PixelDiagnostics::compactSampleText(value.value)) : QString::fromUtf8("—");
            draw(text, valueWidth, color, value.available && std::isfinite(value.value) && value.value > 1.);
        }
    }
}

void PixelReadoutLabel::resizeEvent(QResizeEvent* event)
{
    QLabel::resizeEvent(event);
    update();
}

void PixelReadoutLabel::hideEvent(QHideEvent* event)
{
    clearSample();
    QLabel::hideEvent(event);
}

void PixelReadoutLabel::changeEvent(QEvent* event)
{
    QLabel::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        update();
}
