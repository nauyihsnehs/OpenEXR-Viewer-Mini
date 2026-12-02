#pragma once
#include <QWidget>
#include <QPointer>

class FramebufferModel;
class QLabel;
class QToolButton;
class QDoubleSpinBox;
class QSlider;
class QHideEvent;

// Shared orientation controls in color, scalar and minimal views.
class ProjectionControls : public QWidget {
    Q_OBJECT
public:
    explicit ProjectionControls(QWidget* parent = nullptr);
    ~ProjectionControls() override;
    void setModel(const FramebufferModel* model);
signals:
    void presentationChanged();
protected:
    bool event(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    void refresh();
    void setYaw(double yaw);
    void endInteraction();
    QPointer<const FramebufferModel> m_model;
    QLabel* m_angles;
    QToolButton* m_reset;
    QToolButton* m_flipHorizontal;
    QDoubleSpinBox* m_yaw;
    QSlider* m_slider;
    bool m_dragging = false;
};
