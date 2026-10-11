#include "CropControls.h"
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <algorithm>

CropControls::CropControls(QWidget* parent) : QWidget(parent)
{
    setObjectName("cropControls");
    setAutoFillBackground(true);
    setToolTip(tr("Drag the crop frame to move it, or its edges and corners to resize it. Use these absolute pixel values for precision. All layers and channels share the region."));
    m_layout = new QGridLayout(this);
    m_layout->setSizeConstraint(QLayout::SetNoConstraint);
    m_layout->setContentsMargins(6, 3, 6, 3);
    m_layout->setSpacing(6);
    m_x = new QSpinBox(this);
    m_y = new QSpinBox(this);
    m_width = new QSpinBox(this);
    m_height = new QSpinBox(this);
    const QString labels[] = {tr("X"), tr("Y"), tr("W"), tr("H")};
    const QString names[] = {tr("Crop X"), tr("Crop Y"), tr("Crop Width"), tr("Crop Height")};
    QSpinBox* controls[] = {m_x, m_y, m_width, m_height};
    for (int i = 0; i < 4; ++i) {
        m_fields[i] = new QWidget(this);
        auto* field = new QHBoxLayout(m_fields[i]);
        field->setContentsMargins(0, 0, 0, 0);
        field->setSpacing(4);
        auto* label = new QLabel(labels[i], m_fields[i]);
        label->setBuddy(controls[i]);
        controls[i]->setSingleStep(1);
        controls[i]->setAccessibleName(names[i]);
        controls[i]->setToolTip(names[i]);
        field->addWidget(label);
        field->addWidget(controls[i], 1);
        connect(controls[i], static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
                this, [this, i](int value) {
            if (i == 0) m_crop.moveLeft(value);
            else if (i == 1) m_crop.moveTop(value);
            else if (i == 2) m_crop.setWidth(value);
            else m_crop.setHeight(value);
            syncControls();
            emit cropAdjusted(m_crop);
        });
    }
    m_buttons = new QWidget(this);
    auto* buttons = new QHBoxLayout(m_buttons);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(4);
    auto* reset = new QPushButton(tr("Reset"), m_buttons);
    auto* cancel = new QPushButton(tr("Cancel"), m_buttons);
    auto* apply = new QPushButton(tr("Apply"), m_buttons);
    reset->setToolTip(tr("Reset Crop"));
    cancel->setToolTip(tr("Cancel Crop (Esc)"));
    apply->setToolTip(tr("Apply Crop (Enter)"));
    connect(reset, &QPushButton::clicked, this, &CropControls::resetRequested);
    connect(cancel, &QPushButton::clicked, this, &CropControls::cancelRequested);
    connect(apply, &QPushButton::clicked, this, &CropControls::applyCrop);
    for (auto* button : {reset, cancel, apply}) buttons->addWidget(button);
    reflow();
    hide();
}

void CropControls::applyCrop()
{
    for (auto* control : {m_x, m_y, m_width, m_height})
        if (control->hasFocus()) control->interpretText();
    emit applyRequested();
}

void CropControls::setCrop(const QRect& bounds, const QRect& crop)
{
    const bool boundsChanged = bounds != m_bounds;
    m_bounds = bounds;
    m_crop = crop.intersected(bounds);
    if (m_crop.isEmpty()) m_crop = bounds;
    if (boundsChanged) updateCoordinateWidths();
    syncControls();
}

void CropControls::updateCoordinateWidths()
{
    if (m_bounds.isEmpty()) return;
    const QSignalBlocker x(m_x), y(m_y), width(m_width), height(m_height);
    // Measure each spin box with its complete canvas range, including the sign,
    // locale and style. Keep that width while the current crop limits change.
    m_x->setRange(m_bounds.left(), m_bounds.right());
    m_y->setRange(m_bounds.top(), m_bounds.bottom());
    m_width->setRange(1, m_bounds.width());
    m_height->setRange(1, m_bounds.height());
    for (auto* control : {m_x, m_y, m_width, m_height})
        control->setFixedWidth(control->sizeHint().width());
}

void CropControls::syncControls()
{
    const QSignalBlocker x(m_x), y(m_y), width(m_width), height(m_height);
    m_x->setRange(m_bounds.left(), int(qint64(m_bounds.right()) - m_crop.width() + 1));
    m_y->setRange(m_bounds.top(), int(qint64(m_bounds.bottom()) - m_crop.height() + 1));
    m_width->setRange(1, int(qint64(m_bounds.right()) - m_crop.x() + 1));
    m_height->setRange(1, int(qint64(m_bounds.bottom()) - m_crop.y() + 1));
    m_x->setValue(m_crop.x());
    m_y->setValue(m_crop.y());
    m_width->setValue(m_crop.width());
    m_height->setValue(m_crop.height());
    reflow();
}

int CropControls::columnsForWidth(int width) const
{
    int fieldsWidth = 0;
    for (auto* field : m_fields) fieldsWidth += field->sizeHint().width();
    if (width >= fieldsWidth + m_buttons->sizeHint().width() + 12 + 4 * 6) return 5;
    if (width >= fieldsWidth + 12 + 3 * 6) return 4;
    return 2;
}

QSize CropControls::minimumSizeHint() const
{
    int fieldWidth = 0;
    for (auto* field : m_fields) fieldWidth = std::max(fieldWidth, field->sizeHint().width());
    return QSize(std::max(2 * fieldWidth + 6, m_buttons->sizeHint().width()) + 12,
                 heightForWidth(0));
}

int CropControls::heightForWidth(int width) const
{
    int fieldHeight = 0;
    for (auto* field : m_fields) fieldHeight = std::max(fieldHeight, field->sizeHint().height());
    const int buttonHeight = m_buttons->sizeHint().height();
    const int columns = columnsForWidth(width);
    if (columns == 5) return std::max(fieldHeight, buttonHeight) + 6;
    const int rows = 4 / columns;
    return rows * fieldHeight + buttonHeight + rows * 6 + 6;
}

void CropControls::reflow()
{
    const int columns = columnsForWidth(width());
    for (auto* field : m_fields) m_layout->removeWidget(field);
    m_layout->removeWidget(m_buttons);
    for (int i = 0; i < 5; ++i) m_layout->setColumnStretch(i, i < std::min(columns, 4) ? 1 : 0);
    for (int i = 0; i < 4; ++i) m_layout->addWidget(m_fields[i], i / columns, i % columns);
    if (columns == 5) m_layout->addWidget(m_buttons, 0, 4);
    else m_layout->addWidget(m_buttons, 4 / columns, 0, 1, columns, Qt::AlignRight);
    const int nextHeight = heightForWidth(width());
    if (height() != nextHeight || minimumHeight() != nextHeight) setFixedHeight(nextHeight);
    emit metricsChanged();
}

void CropControls::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (event->size().width() != event->oldSize().width()) reflow();
}

void CropControls::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        updateCoordinateWidths();
        syncControls();
    }
}
