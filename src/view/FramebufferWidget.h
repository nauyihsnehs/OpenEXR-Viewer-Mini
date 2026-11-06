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

#pragma once

#include <QPoint>
#include <QWidget>
#include "PreviewState.h"
#include <model/framebuffer/RGBFramebufferModel.h>

class QEvent;
class QDoubleSpinBox;
class QPushButton;
class QSlider;
class GraphicsView;
class YFramebufferModel;

namespace Ui
{
    class FramebufferWidget;
}

class CropIndicator;
class NonFiniteIndicator;
class ScalarMappingControls;

class FramebufferWidget: public QWidget
{
    Q_OBJECT

  public:
    enum Kind { Color, Scalar };
    explicit FramebufferWidget(Kind kind, QWidget* parent = nullptr);
    ~FramebufferWidget();

    void                    setModel(FramebufferModel* model);
    void adoptPreparedModel(FramebufferModel* model, const PreviewState& state);
    const FramebufferModel* framebufferModel() const { return m_model; }
    void         setPreviewMode(RGBFramebufferModel::PreviewMode mode);
    PreviewState previewState() const;
    void         restorePreviewState(const PreviewState& state);
    QString currentParameterText() const;
    GraphicsView* graphicsView() const;
    bool isScalar() const { return m_kind == Scalar; }

  public slots:
    void resetCurrentMode();
    void onControlWheel(double steps);

  signals:
    void minimalViewRequested();
    void openFileOnDropEvent(const QString& filename);
    void fileInfoHoverRequested(QWidget* widget, const QPoint& position);
    void fileInfoHoverLeft();

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

  private slots:
    void on_sbExposure_valueChanged(double arg1);

    void on_slExposure_valueChanged(int value);
    void on_exposureButton_clicked();
    void on_cbToneMappingMethod_currentIndexChanged(int index);
    void on_toneClampRangeSlider_rangeChanged(double min, double max);

    void updateZoomLevelText(double zoom);
    void updateFramebufferSummary();
    void on_zoomButton_clicked();

  private:
    void bindModel(FramebufferModel* model, bool initialize);
    void syncScalarMappingToModel();
    struct ToneParamControls {
        QWidget*        container;
        QPushButton*    button;
        QSlider*        slider;
        QDoubleSpinBox* spinBox;
    };

    void            setExposure(double value);
    void            setSpinBoxCompact(QDoubleSpinBox* spinBox, bool compact);
    void            installCompactSpinBox(QDoubleSpinBox* spinBox);
    QDoubleSpinBox* compactSpinBox(QObject* watched) const;
    void            updateToneMappingControls();
    void            configureToneParam(
      int            index,
      const QString& label,
      double         minimum,
      double         maximum,
      double         step,
      double         value,
      const QString& fullLabel = QString());
    void                hideToneParams(int firstHiddenIndex);
    void                setToneParamValue(int index, double value);
    void                setToneClampRange(double min, double max);
    void                updateToneClampBounds();
    void                resetToneParam(int index);
    void                syncToneParamsToModel();
    QDoubleSpinBox*     toneParamSpinBox(int index) const;
    RGBFramebufferModel::ToneMappingMethod currentToneMappingMethod() const;

    Ui::FramebufferWidget*        ui;
    const Kind                      m_kind;
    FramebufferModel*                m_model = nullptr;
    RGBFramebufferModel*             m_rgb = nullptr;
    YFramebufferModel*               m_scalar = nullptr;
    ScalarMappingControls*           m_mappingControls;
    CropIndicator*                   m_cropIndicator;
    NonFiniteIndicator*              m_nonFiniteIndicator;
    RGBFramebufferModel::PreviewMode m_previewMode;
    ToneParamControls                m_toneParamControls[4];
    double                           m_toneParamDefaults[4];
    double                           m_zoomLevel;
};
