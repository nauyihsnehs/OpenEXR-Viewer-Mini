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

#include <QTabWidget>
#include <QLabel>
#include <QMainWindow>
#include <QList>
#include <QPointer>
#include <QVector>
#include <QCloseEvent>
#include <QDropEvent>
#include <QByteArray>
#include <QPoint>
#include <QString>
#include <QtGlobal>
#include <QTimer>
#include <memory>

#include <model/framebuffer/RGBFramebufferModel.h>

#include "ImageFileWidget.h"
#include "GraphicsView.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
    class MainWindow;
}
QT_END_NAMESPACE

class QEvent;
class QResizeEvent;
class QToolButton;
class QStackedWidget;
class QToolBar;
class QMoveEvent;
class QShowEvent;
class HdrRenderer;
class MinimalImageWidget;
class MaskingControls;
class QActionGroup;
class QMenu;
#ifdef _WIN32
class WindowsWindowFrameFilter;
#endif

class MainWindow: public QMainWindow
{
    Q_OBJECT

  public:
    MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

  public slots:
    void open(std::istream& stream);
    void open(const QString& filename);

  private slots:
    void on_action_Open_triggered();
    void on_action_Save_triggered();
    void on_action_Quit_triggered();
    void on_action_CopyImage_triggered();
    void on_action_CopyImageFullResolution_triggered();
    void on_action_Crop_triggered();
    void on_action_ResetCrop_triggered();

  protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

#ifdef _WIN32
#    if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEvent(
      const QByteArray& eventType, void* message, qintptr* result) override;
#    else
    bool nativeEvent(
      const QByteArray& eventType, void* message, long* result) override;
#    endif
#endif



  private:
    void dropEvent(QDropEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* ev) override;

    void writeSettings();
    void readSettings();
    void installEmptyOpenEventFilters();
    bool handleEmptyOpenClick(QObject* watched, QEvent* event);

  private slots:
    void onTabCloseRequested(int idx);

    void on_action_About_triggered();

    void on_action_Refresh_triggered();

    void on_action_ShowInspector_toggled(bool checked);
    void on_action_ModeExposure_triggered();
    void on_action_ModeToneMapping_triggered();
    void on_action_ModeScalarMapping_triggered();
    void on_action_ModeHDR_triggered();
    void on_action_ThemeLight_triggered();
    void on_action_ThemeDark_triggered();

    void onCurrentChanged(int index);

    void on_action_Close_triggered();
    void toggleMaximized();

    void updateShowActions();
    void toggleMinimalView();

  private:
    void             addFileTab(ImageFileWidget* widget, const QString& title);
    void             queueFileTab(ImageFileWidget* widget, const QString& title);
    ImageFileWidget* currentFileWidget() const;
    void             applyPanelVisibility(ImageFileWidget* widget) const;
    void             applyPanelVisibilityToAllTabs() const;
    void             setupTitleBar();
    void             setupWorkspace();
    void             setupPreviewModeActions();
    void             setupStereoActions();
    void             setupThemeActions();
    void             applyRgbPreviewMode(RGBFramebufferModel::PreviewMode mode);
    void             syncPreviewModeActions();
    void             updateHdrAvailability();
    void             queueHdrAvailabilityProbe();
    void             applyTheme(const QString& themeName);
    QString          normalizedThemeName(const QString& themeName) const;
    QString          themeStyleSheetPath(const QString& themeName) const;
    void             updateTitleBarButtons();
    void             updateWindowFrame();
    void             updateFileTabPresentation();
    void             copyActiveImage(bool fullResolution);
    void finishCropEditing(bool apply = false);
    void finishMaskEditing();
    void leaveMinimalView();
    void bindMinimalModel(const FramebufferModel* model);
    void resizeMinimalView(double zoom);
    void moveMinimalView(const QPoint& position);
    void updateMinimalSummary();
    void resetMinimalParameters();
    void adjustMinimalParameter(double steps);
    QRect availableScreenGeometry(const QPoint& center) const;
#ifdef _WIN32
    friend class WindowsWindowFrameFilter;
    int windowsResizeHitTest(const QPoint& nativeGlobalPos) const;
    std::unique_ptr<WindowsWindowFrameFilter> m_windowsWindowFrameFilter;
#endif
    bool isTitleBarDragArea(const QPoint& pos) const;

    Ui::MainWindow* ui;
    QPointer<GraphicsView> m_cropView;
    QPointer<ImageFileWidget> m_cropDocument;
    QPointer<const FramebufferModel> m_cropModel;
    QVector<QMetaObject::Connection> m_cropConnections;
    QAction* m_applyCropAction = nullptr;
    QAction* m_cancelCropAction = nullptr;
    QByteArray m_cropWindowGeometry;
#ifdef Q_OS_WIN
    std::unique_ptr<HdrRenderer> m_hdrAvailabilityProbe;
    QTimer m_hdrAvailabilityTimer;
    bool m_hdrAvailabilityProbePending = false;
#endif
    QMenu* m_projectionMenu = nullptr;
    QActionGroup* m_projectionActions = nullptr;
    QAction* m_resetProjection = nullptr;
    QMenu* m_resolutionMenu = nullptr;
    QActionGroup* m_resolutionActions = nullptr;
    std::vector<ResolutionLevel> m_menuResolutionLevels;
    bool m_menuRipmap = false;
    QActionGroup* m_stereoActions = nullptr;

    QTabWidget* m_openFileTabs;
    QStackedWidget* m_workspace = nullptr;
    QWidget* m_welcomePage = nullptr;
    QToolBar* m_workspaceToolbar = nullptr;
    QAction* m_maskAction = nullptr;
    QAction* m_cancelMaskAction = nullptr;
    QPointer<MaskingControls> m_maskControls;
    MinimalImageWidget* m_minimalPage = nullptr;
    QPointer<GraphicsView> m_completeView;
    QPointer<QWidget> m_minimalPreview;
    QPointer<const FramebufferModel> m_minimalModel;
    GraphicsView::ViewState m_completeViewState;
    QByteArray m_completeGeometry;
    QSize m_completeMinimumSize;
    QSize m_completeMaximumSize;
    bool m_minimalView = false;
    bool m_switchingMinimalView = false;
    bool m_rebindingMinimalModel = false;
    double m_minimalReloadZoom = 1.;
    bool m_resizingMinimalView = false;
    bool m_completeToolbarVisible = true;
    bool m_completeTitleVisible = true;
    QVector<QMetaObject::Connection> m_minimalConnections;

    QLabel*      m_windowTitleLabel;
    QWidget*     m_titleBar;
    QToolButton* m_minimizeButton;
    QToolButton* m_maximizeButton;
    QToolButton* m_closeButton;

    QString                          m_currentTheme;
    QString                          m_currentOpenedFolder;
    RGBFramebufferModel::PreviewMode m_rgbPreviewMode;

    QByteArray m_splitterImageState;
    QByteArray m_inspectorSplitterState;

    QPoint m_titleDragPosition;
    bool   m_titleBarDragging;
};
