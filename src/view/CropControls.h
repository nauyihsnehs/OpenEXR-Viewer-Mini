#pragma once

#include <QWidget>
#include <QRect>

class QGridLayout;
class QSpinBox;

// Embedded above the image; no separate window or overlay over image pixels.
class CropControls : public QWidget
{
    Q_OBJECT
  public:
    explicit CropControls(QWidget* parent = nullptr);
    void setCrop(const QRect& bounds, const QRect& crop);
    void applyCrop();
    QSize minimumSizeHint() const override;
    int heightForWidth(int width) const override;

  signals:
    void cropAdjusted(const QRect& crop);
    void applyRequested();
    void cancelRequested();
    void resetRequested();
    void metricsChanged();

  protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    void syncControls();
    void updateCoordinateWidths();
    void reflow();
    int columnsForWidth(int width) const;
    QRect m_bounds, m_crop;
    QGridLayout* m_layout;
    QWidget* m_fields[4];
    QWidget* m_buttons;
    QSpinBox* m_x;
    QSpinBox* m_y;
    QSpinBox* m_width;
    QSpinBox* m_height;
};
