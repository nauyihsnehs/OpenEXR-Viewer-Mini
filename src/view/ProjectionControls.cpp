#include "ProjectionControls.h"
#include "WorkspaceWidgets.h"
#include <model/framebuffer/FramebufferModel.h>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QSignalBlocker>
#include <QHideEvent>
#include <QLabel>
#include <QToolButton>
#include <QStylePainter>
#include <QStyleOptionToolButton>
#include <cmath>

namespace {
class ResetButton : public QToolButton {
public:
    explicit ResetButton(QWidget* parent) : QToolButton(parent) {
        setObjectName("projectionResetButton");
        setFixedSize(28, 28);
        setIconSize(QSize(16, 16));
        setToolButtonStyle(Qt::ToolButtonIconOnly);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(tr("Reset Projection View"));
        setToolTip(tr("Reset Projection View\nFace +Z, +Y up; horizontal FOV 90°. Image zoom and colors are unchanged."));
        setAccessibleDescription(toolTip());
    }
    void paintEvent(QPaintEvent*) override {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        option.text.clear(); option.icon = QIcon();
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate((width() - 16.) / 2., (height() - 16.) / 2.);
        QPen pen(option.palette.color(isEnabled() ? QPalette::Active : QPalette::Disabled,
                                       QPalette::ButtonText), 1.4);
        pen.setCapStyle(Qt::RoundCap); pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen); painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF(2., 2., 12., 12.), 35 * 16, -295 * 16);
        painter.drawLine(QPointF(13., 1.), QPointF(13., 5.));
        painter.drawLine(QPointF(13., 5.), QPointF(9., 5.));
        painter.drawLine(QPointF(8., 11.), QPointF(8., 5.));
        painter.drawLine(QPointF(8., 5.), QPointF(6., 7.));
        painter.drawLine(QPointF(8., 5.), QPointF(10., 7.));
    }
};
}

ProjectionControls::ProjectionControls(QWidget* parent) : QWidget(parent)
{
    setObjectName("projectionControls");
    auto* items = new QVBoxLayout(this);
    items->setContentsMargins(0, 0, 0, 0); items->setSpacing(2);
    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0); row->setSpacing(6);
    m_reset = new ResetButton(this);
    m_yaw = new QDoubleSpinBox(this);
    m_yaw->setObjectName("projectionYawSpinBox");
    m_yaw->setRange(-180., 180.);
    m_yaw->setDecimals(1); m_yaw->setSingleStep(1.);
    m_yaw->setSuffix(QString::fromUtf8("°"));
    m_yaw->setKeyboardTracking(false);
    m_yaw->setAccessibleName(tr("Horizontal Rotation (Yaw)"));
    m_yaw->setToolTip(tr("Horizontal rotation. 0° faces +Z; positive yaw turns toward +X, matching a rightward view drag."));
    applySpinBoxPresentation(m_yaw);
    auto* label = new QLabel(tr("Yaw"), this);
    label->setBuddy(m_yaw);
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setObjectName("projectionYawSlider");
    m_slider->setRange(-1800, 1800);
    m_slider->setSingleStep(10); m_slider->setPageStep(150);
    m_slider->setMinimumWidth(64);
    m_slider->setFocusPolicy(Qt::StrongFocus);
    m_slider->setAccessibleName(m_yaw->accessibleName());
    m_slider->setToolTip(m_yaw->toolTip());
    m_slider->installEventFilter(this);
    m_angles = new QLabel(this);
    m_angles->setObjectName("projectionAngles");
    m_angles->setTextFormat(Qt::PlainText);
    m_angles->setMinimumWidth(0);
    m_angles->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    row->addWidget(m_reset); row->addWidget(label); row->addWidget(m_yaw);
    row->addWidget(m_slider, 1);
    items->addLayout(row); items->addWidget(m_angles);
    connect(m_yaw, static_cast<void(QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged),
      this, &ProjectionControls::setYaw);
    connect(m_slider, &QSlider::sliderPressed, this, [this] {
        if (!m_model || !m_model->environmentSource().available()) return;
        m_dragging = true;
        const_cast<FramebufferModel*>(m_model.data())->beginProjectionInteraction();
    });
    connect(m_slider, &QSlider::valueChanged, this, [this](int value) { setYaw(value / 10.); });
    connect(m_slider, &QSlider::sliderReleased, this, &ProjectionControls::endInteraction);
    connect(m_reset, &QToolButton::clicked, this, [this] {
        if (m_model) const_cast<FramebufferModel*>(m_model.data())->resetProjectionView();
    });
    hide();
}

ProjectionControls::~ProjectionControls()
{
    if (m_model) disconnect(m_model, nullptr, this, nullptr);
    endInteraction();
}

void ProjectionControls::setYaw(double yaw)
{
    if (!m_model || !m_model->isImageLoaded() || !m_model->environmentSource().available()) return;
    auto* model = const_cast<FramebufferModel*>(m_model.data());
    auto state = model->requestedProjectionState();
    state.yaw = yaw;
    if (m_dragging) model->updateProjectionInteraction(state);
    else model->setProjectionState(state);
    refresh();
}

void ProjectionControls::endInteraction()
{
    if (!m_dragging) return;
    m_dragging = false;
    const QSignalBlocker blocker(m_slider);
    m_slider->setSliderDown(false);
    if (m_model) const_cast<FramebufferModel*>(m_model.data())->endProjectionInteraction();
}

void ProjectionControls::hideEvent(QHideEvent* event)
{
    endInteraction();
    QWidget::hideEvent(event);
}

bool ProjectionControls::event(QEvent* event)
{
    const bool handled = QWidget::event(event);
    if (event->type() == QEvent::LayoutRequest) emit presentationChanged();
    return handled;
}

bool ProjectionControls::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_slider && (event->type() == QEvent::FocusOut || event->type() == QEvent::UngrabMouse))
        endInteraction();
    return QWidget::eventFilter(watched, event);
}

void ProjectionControls::setModel(const FramebufferModel* model)
{
    if (m_model != model) {
        endInteraction();
        if (m_model) disconnect(m_model, nullptr, this, nullptr);
        m_model = model;
        if (model) {
            connect(model, &FramebufferModel::imageChanged, this, &ProjectionControls::refresh);
            connect(model, &FramebufferModel::readinessChanged, this, &ProjectionControls::refresh);
            connect(model, &QObject::destroyed, this, [this] { m_model.clear(); refresh(); });
        }
    }
    refresh();
}

void ProjectionControls::refresh()
{
    const auto state = m_model ? m_model->requestedProjectionState() : EnvironmentProjection::State();
    const bool available = m_model && m_model->isImageLoaded() && m_model->environmentSource().available();
    if (m_dragging && (!available || !m_model->projectionInteracting())) endInteraction();
    const QSignalBlocker yawBlock(m_yaw), sliderBlock(m_slider);
    const double displayedYaw = std::round(state.yaw * 10.) / 10.;
    if (m_yaw->value() != displayedYaw) m_yaw->setValue(displayedYaw);
    m_slider->setValue(int(std::round(state.yaw * 10.)));
    setVisible(available);
    m_reset->setEnabled(available); m_yaw->setEnabled(available); m_slider->setEnabled(available);
    const bool camera = state.type == EnvironmentProjection::Perspective || state.type == EnvironmentProjection::Sphere;
    m_angles->setVisible(available && camera);
    QString text = tr("Pitch %1°").arg(state.pitch, 0, 'f', 1);
    if (state.type == EnvironmentProjection::Perspective)
        text += tr("  FOV %1°").arg(state.fieldOfView, 0, 'f', 1);
    m_angles->setText(text);
    m_angles->setToolTip(tr("Yaw 0°, pitch 0° faces +Z with +Y up. Reset View also restores 90° FOV."));
    emit presentationChanged();
}
