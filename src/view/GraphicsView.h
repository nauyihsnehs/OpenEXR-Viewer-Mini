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
#include <QGraphicsView>
#include <QPointer>
#include <memory>
#include <model/framebuffer/FramebufferModel.h>
#include <util/PreviewImage.h>

class QGraphicsRectItem;
class QLayout;
class HdrRenderer;
class HdrSurface;
class QShowEvent;

class GraphicsView: public QGraphicsView
{
    Q_OBJECT
  public:
    struct ViewState {
        double  zoom = 1.;
        bool    fit  = true;
        QPointF center;
    };
    explicit GraphicsView(QWidget* parent = nullptr);
    ~GraphicsView() override;
    QString hdrStatusText() const { return _hdrStatus; }
    QString hdrStatusDetail() const { return _hdrDetail; }
    WId hdrOutputWindow();
    ViewState viewState() const;
    void      restoreViewState(const ViewState& state);
    void setImageWindowMode();
    void applyImageWindowZoom(double zoom);
    void watchOutsideZoom(QWidget* area, QLayout* region = nullptr);
    bool beginCropEditing();
    void endCropEditing(bool restoreState = true);
    QRect cropCandidate() const { return _cropCandidate; }
    bool cropEditing() const { return _cropEditing; }
    const FramebufferModel* framebufferModel() const { return _model.data(); }
    bool beginMaskPicking();
    void endMaskPicking();
    bool maskPicking() const { return _maskPicking; }
    PreviewImage::Geometry previewGeometry() const;

  public slots:
    void setModel(const FramebufferModel* model);
    void onImageLoaded();
    void onImageChanged();
    void setZoomLevel(double zoom);
    void zoomIn();
    void zoomOut();
    void autoscale();
    void refreshPixelInfo();
    void retryHdrOutput();

  signals:
    void zoomLevelChanged(double zoom);
    void openFileOnDropEvent(const QString& filename);
    void queryPixelInfo(int x, int y);
    void controlWheel(double steps);
    void minimalViewRequested();
    void resetParametersRequested();
    void imageWindowZoomRequested(double zoom);
    void imageWindowMoveRequested(const QPoint& position);
    void hdrStatusChanged();
    void cropEditingInvalidated();
    void maskPickingChanged();
    void maskPixelPicked(int x, int y);

  protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
    void scrollContentsBy(int dx, int dy) override;

  private:
    void setCropCandidate(const QRect& crop);
    void drawPreviewOverlay(QPainter& painter, const QTransform& imageToViewport);
    QRectF cropFrame(const QTransform& imageToViewport) const;
    int cropPartAt(const QPointF& position) const;
    void updateCropCursor(const QPointF& position);
    void beginCropDrag(const QPointF& position);
    void updateCropDrag(const QPointF& position);
    void endCropDrag();
    void centerCropCanvas();
    bool _cropEditing = false;
    bool _maskPicking = false;
    bool _maskPress = false;
    bool _maskPickedClick = false;
    QPoint _maskPressPosition;
    bool _centeringCrop = false;
    QRect _cropCandidate, _cropBounds;
    int _cropDragPart = 0;
    QPointF _cropDragStart;
    QRect _cropDragInitial;
    QTransform _cropDragViewportToImage;
    ViewState _beforeCropState;
    Qt::ScrollBarPolicy _beforeCropHorizontalPolicy = Qt::ScrollBarAsNeeded;
    Qt::ScrollBarPolicy _beforeCropVerticalPolicy = Qt::ScrollBarAsNeeded;
    Qt::Alignment _beforeCropAlignment;
    void updateCheckerboard();
    void updateViewport();
    bool imageContains(const QPoint& position) const;
    bool pixelAt(const QPoint& position, QPoint& local) const;
    void queryPixelAt(const QPoint& position);
    void zoomWheel(double steps, const QPoint& anchor);
    void endProjectionGesture();
    void updateHdrOutput(bool retry = false);
    void queueHdrProbe();
    void setHdrStatus(const QString& status, const QString& detail);
    QString _hdrStatus, _hdrDetail;
    bool _hdrPainting = false, _hdrRequested = false, _hdrProbePending = false;
#ifdef Q_OS_WIN
    void setHdrPainting(bool enabled);
    void paintHdrSurface();
    HdrSurface* _hdrSurface = nullptr;
    ViewportUpdateMode _sdrUpdateMode = MinimalViewportUpdate;
    std::unique_ptr<HdrRenderer> _hdrRenderer;
    QTimer _hdrTimer;
    QPointer<QWidget> _hdrWindow;
    bool _hdrProbing = false;
#endif
    QPointer<QWidget> _wheelArea;
    QPointer<QLayout> _wheelRegion;
    QTimer _fovTimer;
    bool _projectionDragging = false;
    QPointer<const FramebufferModel> _model;
    QGraphicsPixmapItem*             _imageItem;
    QGraphicsRectItem*               _displayClip;
    QPoint                           _startDrag;
    bool                             _dragging  = false;
    bool                             _systemMoveAttempted = false;
    bool                             _imageWindow = false;
    bool                             _rightClick = false;
    QPoint                           _rightPress;
    QPoint                           _windowDragOffset;
    double                           _zoomLevel = 1.;
    bool                             _autoscale = true;
    QRectF                           _displayWindow;
    bool                             _restorePending    = false;
    ViewState                        _pendingState;
    QPixmap                          _checkerboard;
};
