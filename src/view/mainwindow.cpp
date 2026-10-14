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

#include "mainwindow.h"
#include "FileDrop.h"
#include "WorkspaceWidgets.h"
#include "ViewerIcons.h"
#include "FramebufferInfo.h"
#include "MinimalImageWidget.h"
#include "RGBFramebufferWidget.h"
#include <util/PreviewImage.h>
#include <OpenEXR/ImfTileDescription.h>
#include "YFramebufferWidget.h"
#include <QShortcut>
#include <QSignalBlocker>
#include "./ui_mainwindow.h"
#include <view/about.h>
#include <io/ImageSave.h>
#include <view/SaveImageDialog.h>
#include <view/MaskingControls.h>

#include <cassert>

#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDebug>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QIcon>
#include <QMessageBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QProcess>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QStyle>
#include <QSettings>
#include <QTabBar>
#include <QTextStream>
#include <QToolButton>
#include <QToolBar>
#include <QStackedWidget>
#include <QMdiArea>
#include <QPalette>
#include <QScreen>
#include <QWindow>
#include <QMoveEvent>
#include <QShowEvent>
#include <QScopedValueRollback>
#include <QUrl>
#include <QVariant>
#include <QtAlgorithms>
#include <cmath>

#ifdef _WIN32
#    include "HdrRenderer.h"
#    include <QAbstractNativeEventFilter>
#    include <windows.h>
#    include <windowsx.h>
#endif

#include <model/attribute/LayerItem.h>

static QPoint mouseGlobalPosition(QMouseEvent* event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->globalPosition().toPoint();
#else
    return event->globalPos();
#endif
}


static const int   s_windowResizeBorder = 8;
static const int   s_clipboardMaxWidth  = 1024;
static const char* s_darkTheme          = "dark";
static const char* s_lightTheme         = "light";


static ImageSave::ConflictPolicy
conflictChoice(QWidget* parent, const QStringList& paths)
{
    QMessageBox box(parent);
    box.setWindowTitle(QObject::tr("Export"));
    box.setIcon(QMessageBox::Warning);
    box.setText(QObject::tr("The output file already exists."));
    box.setInformativeText(paths.join("\n"));

    QPushButton* overwriteButton
      = box.addButton(QObject::tr("Overwrite"), QMessageBox::AcceptRole);
    QPushButton* renameButton
      = box.addButton(QObject::tr("Auto Rename"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Cancel);

    box.exec();

    if (box.clickedButton() == overwriteButton) {
        return ImageSave::ConflictOverwrite;
    }
    if (box.clickedButton() == renameButton) {
        return ImageSave::ConflictRename;
    }

    return ImageSave::ConflictCancel;
}


enum TitleButtonIcon
{
    TitleButtonMinimize,
    TitleButtonMaximize,
    TitleButtonRestore,
    TitleButtonClose
};


static QIcon titleButtonIcon(TitleButtonIcon icon, const QColor& color)
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(color, 2);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (icon) {
        case TitleButtonMinimize:
            painter.drawLine(9, 20, 23, 20);
            break;

        case TitleButtonMaximize:
            painter.drawRect(10, 10, 12, 12);
            break;

        case TitleButtonRestore:
            painter.drawRect(12, 9, 10, 10);
            painter.drawRect(9, 13, 10, 10);
            break;

        case TitleButtonClose:
            painter.drawLine(10, 10, 22, 22);
            painter.drawLine(22, 10, 10, 22);
            break;
    }

    QIcon result;
    result.addPixmap(pixmap, QIcon::Normal, QIcon::Off);
    result.addPixmap(pixmap, QIcon::Active, QIcon::Off);

    return result;
}


#ifdef _WIN32
static bool containsWindowPoint(
  QWidget* widget, const QWidget* window, const QPoint& point)
{
    return widget && widget->isVisible()
           && widget->rect().contains(widget->mapFrom(window, point));
}


static const DWORD s_dwmWindowCornerPreference = 33;
static const DWORD s_dwmWindowCornerDefault    = 0;
static const DWORD s_dwmWindowCornerRound      = 2;


static int scaledWindowsMetric(HWND hwnd, int value)
{
    UINT dpi = 96;

    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return value;

    typedef UINT(WINAPI * DpiForWindow)(HWND);
    DpiForWindow dpiForWindow = reinterpret_cast<DpiForWindow>(
      GetProcAddress(user32, "GetDpiForWindow"));

    if (dpiForWindow) dpi = dpiForWindow(hwnd);

    const int scaledValue = MulDiv(value, dpi, 96);

    return scaledValue > 0 ? scaledValue : value;
}


static bool setWindowsResizeCursor(int hit)
{
    LPCTSTR cursorId = nullptr;
    switch (hit) {
        case HTLEFT:
        case HTRIGHT:
            cursorId = IDC_SIZEWE;
            break;
        case HTTOP:
        case HTBOTTOM:
            cursorId = IDC_SIZENS;
            break;
        case HTTOPLEFT:
        case HTBOTTOMRIGHT:
            cursorId = IDC_SIZENWSE;
            break;
        case HTTOPRIGHT:
        case HTBOTTOMLEFT:
            cursorId = IDC_SIZENESW;
            break;
        default: return false;
    }
    HCURSOR cursor = LoadCursor(nullptr, cursorId);
    if (!cursor) return false;
    SetCursor(cursor);
    return true;
}


static void setWindowsCornerPreference(HWND hwnd, bool rounded)
{
    if (!hwnd) return;

    typedef HRESULT(
      WINAPI * DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);

    static bool                    initialized        = false;
    static DwmSetWindowAttributeFn setWindowAttribute = nullptr;

    if (!initialized) {
        initialized = true;

        HMODULE dwmapi = LoadLibraryW(L"dwmapi.dll");
        if (dwmapi) {
            setWindowAttribute = reinterpret_cast<DwmSetWindowAttributeFn>(
              GetProcAddress(dwmapi, "DwmSetWindowAttribute"));
        }
    }

    if (!setWindowAttribute) return;

    const DWORD preference
      = rounded ? s_dwmWindowCornerRound : s_dwmWindowCornerDefault;

    setWindowAttribute(
      hwnd,
      s_dwmWindowCornerPreference,
      &preference,
      sizeof(preference));
}


// Native child surfaces can cover the resize band. Let hit testing pass through
// those surfaces to the main window without adding visible layout gutters.
class WindowsWindowFrameFilter : public QAbstractNativeEventFilter
{
  public:
    explicit WindowsWindowFrameFilter(MainWindow* window) : m_window(window) {}

#    if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEventFilter(
      const QByteArray& eventType, void* message, qintptr* result) override
#    else
    bool nativeEventFilter(
      const QByteArray& eventType, void* message, long* result) override
#    endif
    {
        if (eventType != "windows_generic_MSG") return false;
        MSG* msg = static_cast<MSG*>(message);
        const HWND hwnd = reinterpret_cast<HWND>(m_window->internalWinId());
        if (!hwnd || GetAncestor(msg->hwnd, GA_ROOT) != hwnd) return false;

        if (msg->message == WM_NCHITTEST && msg->hwnd != hwnd) {
            const QPoint point(GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam));
            if (m_window->windowsResizeHitTest(point) != HTCLIENT) {
                *result = HTTRANSPARENT;
                return true;
            }
        }

        if (msg->message == WM_SETCURSOR && !GetCapture()
            && GetAncestor(reinterpret_cast<HWND>(msg->wParam), GA_ROOT) == hwnd) {
            POINT point;
            if (!GetCursorPos(&point)) return false;
            const int hit = m_window->windowsResizeHitTest(QPoint(point.x, point.y));
            if (setWindowsResizeCursor(hit)) {
                *result = TRUE;
                return true;
            }
        }
        return false;
    }

  private:
    MainWindow* m_window;
};
#endif


MainWindow::MainWindow(QWidget* parent)
  : QMainWindow(parent)
  , ui(new Ui::MainWindow)
  , m_openFileTabs(new QTabWidget(this))
  , m_windowTitleLabel(nullptr)
  , m_titleBar(nullptr)
  , m_minimizeButton(nullptr)
  , m_maximizeButton(nullptr)
  , m_closeButton(nullptr)
  , m_currentTheme(s_darkTheme)
  , m_currentOpenedFolder()
  , m_rgbPreviewMode(RGBFramebufferModel::Preview_Exposure)
  , m_splitterImageState()
  , m_inspectorSplitterState()
  , m_titleDragPosition()
  , m_titleBarDragging(false)
{
    ui->setupUi(this);
#ifdef _WIN32
    const QString shellConfig = QCoreApplication::applicationDirPath() + "/openexr-shell-config.exe";
    if (QFileInfo::exists(shellConfig)) {
        ui->menu_File->addSeparator();
        auto* integration = ui->menu_File->addAction(tr("Windows integration..."));
        connect(integration, &QAction::triggered, this, [this, shellConfig] {
            if (!QProcess::startDetached(shellConfig, QStringList()))
                QMessageBox::warning(this, tr("Windows integration"), tr("Could not open the Windows integration settings."));
        });
    }
#endif
    setAttribute(Qt::WA_StyledBackground, true);
    setupTitleBar();
    setupPreviewModeActions();
    ui->action_ModeHDR->setEnabled(false);
    ui->menu_Mode->setToolTipsVisible(true);
#ifdef Q_OS_WIN
    m_hdrAvailabilityProbe.reset(new HdrRenderer);
    m_hdrAvailabilityTimer.setInterval(1000);
    connect(&m_hdrAvailabilityTimer, &QTimer::timeout, this, &MainWindow::updateHdrAvailability);
    m_hdrAvailabilityTimer.start();
#endif
    setupStereoActions();
    m_projectionMenu = ui->menu_Show->addMenu(tr("Projection"));
    m_projectionMenu->setObjectName("menu_Projection");
    m_projectionMenu->setToolTipsVisible(true);
    m_projectionActions = new QActionGroup(this);
    m_projectionActions->setExclusive(true);
    for (int i = EnvironmentProjection::LatLong; i <= EnvironmentProjection::Sphere; ++i) {
        auto* action = m_projectionMenu->addAction(EnvironmentProjection::name(EnvironmentProjection::Type(i)));
        action->setCheckable(true);
        action->setData(i);
        action->setObjectName(QString("action_Projection%1").arg(i));
        m_projectionActions->addAction(action);
    }
    connect(m_projectionActions, &QActionGroup::triggered, this, [this](QAction* action) {
        auto* document = currentFileWidget();
        auto* model = document ? const_cast<FramebufferModel*>(document->activeFramebufferModel()) : nullptr;
        if (!model) return;
        auto state = model->requestedProjectionState();
        state.type = EnvironmentProjection::Type(action->data().toInt());
        model->setProjectionState(state);
        updateShowActions();
    });
    m_projectionMenu->addSeparator();
    m_resetProjection = m_projectionMenu->addAction(tr("Reset View"));
    m_resetProjection->setObjectName("action_ResetProjectionView");
    connect(m_resetProjection, &QAction::triggered, this, [this] {
        auto* document = currentFileWidget();
        auto* model = document ? const_cast<FramebufferModel*>(document->activeFramebufferModel()) : nullptr;
        if (!model) return;
        model->resetProjectionView();
    });
    m_resolutionMenu = ui->menu_Show->addMenu(tr("Resolution"));
    m_resolutionMenu->setObjectName("menu_ResolutionLevel");
    m_resolutionActions = new QActionGroup(this);
    m_resolutionActions->setExclusive(true);
    connect(m_resolutionActions, &QActionGroup::triggered, this, [this](QAction* action) {
        const QPoint level = action->data().toPoint();
        if (auto* widget = currentFileWidget()) widget->setResolutionLevel({level.x(), level.y()});
        updateShowActions();
    });
    setupThemeActions();
    m_applyCropAction = new QAction(tr("Apply Crop"), this);
    m_applyCropAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_applyCropAction->setShortcuts({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    m_applyCropAction->setEnabled(false);
    connect(m_applyCropAction, &QAction::triggered, this, [this] { finishCropEditing(true); });
    addAction(m_applyCropAction);
    m_cancelCropAction = new QAction(tr("Cancel Crop"), this);
    m_cancelCropAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_cancelCropAction->setShortcut(QKeySequence(Qt::Key_Escape));
    m_cancelCropAction->setEnabled(false);
    connect(m_cancelCropAction, &QAction::triggered, this, [this] { finishCropEditing(); });
    addAction(m_cancelCropAction);
    m_cancelMaskAction = new QAction(tr("Cancel Mask Selection"), this);
    m_cancelMaskAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    m_cancelMaskAction->setShortcut(QKeySequence(Qt::Key_Escape));
    m_cancelMaskAction->setEnabled(false);
    connect(m_cancelMaskAction, &QAction::triggered, this, [this] {
        if (m_maskControls && m_maskControls->picking()) m_maskControls->cancelPicking();
        else finishMaskEditing();
        updateShowActions();
    });
    addAction(m_cancelMaskAction);
    setAcceptDrops(true);

    m_openFileTabs->setMovable(true);
    m_openFileTabs->setTabsClosable(true);
    m_openFileTabs->setTabBarAutoHide(true);
    for (int direction : {-1, 1}) {
        auto* shortcut = new QShortcut(
          QKeySequence(direction == 1 ? "Ctrl+Tab" : "Ctrl+Shift+Tab"),
          this);
        connect(shortcut, &QShortcut::activated, this, [this, direction] {
            const int count = m_openFileTabs->count();
            if (count > 1)
                m_openFileTabs->setCurrentIndex(
                  (m_openFileTabs->currentIndex() + direction + count) % count);
        });
    }

    // clang-format off
    connect(m_openFileTabs, SIGNAL(currentChanged(int)),
            this,           SLOT(onCurrentChanged(int)));
    connect(m_openFileTabs, SIGNAL(tabCloseRequested(int)),
            this,           SLOT(onTabCloseRequested(int)));
    // clang-format on

    setupWorkspace();
    installEmptyOpenEventFilters();
    updateFileTabPresentation();

#ifdef _WIN32
    const QRect initialGeometry = geometry();
    m_windowsWindowFrameFilter.reset(new WindowsWindowFrameFilter(this));
    qApp->installNativeEventFilter(m_windowsWindowFrameFilter.get());
    // Window creation initially uses the system frame. Recalculate the client
    // area once the HWND can deliver WM_NCCALCSIZE to our nativeEvent handler.
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (hwnd) {
        SetWindowPos(
          hwnd, nullptr, 0, 0, 0, 0,
          SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER
            | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    }
    setGeometry(initialGeometry);
#endif
    readSettings();
    updateWindowFrame();
}


MainWindow::~MainWindow()
{
    finishMaskEditing();
    finishCropEditing();
#ifdef _WIN32
    qApp->removeNativeEventFilter(m_windowsWindowFrameFilter.get());
    m_windowsWindowFrameFilter.reset();
#endif
    m_minimalView = false;
    m_rebindingMinimalModel = false;
    for (const auto& connection : m_minimalConnections) disconnect(connection);
    const QSignalBlocker blockTabs(m_openFileTabs);
    while (m_openFileTabs->count()) {
        QWidget* widget = m_openFileTabs->widget(0);
        disconnect(widget, nullptr, this, nullptr);
        m_openFileTabs->removeTab(0);
        delete widget;
    }
    delete ui;
}


void MainWindow::setupWorkspace()
{
    auto* toolbar = new QToolBar(tr("Workspace"), this);
    m_workspaceToolbar = toolbar;
    toolbar->setObjectName("workspaceToolbar");
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolbar->setIconSize(QSize(18, 18));
    const auto decorate = [](QAction* action, ViewerIcons::Kind kind, const QString& name) {
        action->setIcon(ViewerIcons::icon(kind));
        action->setIconText(name);
        const QString shortcut = action->shortcut().toString(QKeySequence::NativeText);
        action->setToolTip(shortcut.isEmpty() ? name : name + " (" + shortcut + ")");
    };
    decorate(ui->action_Open, ViewerIcons::Open, tr("Open Image"));
    decorate(ui->action_Save, ViewerIcons::Export, tr("Export Image"));
    decorate(ui->action_Crop, ViewerIcons::Crop, tr("Crop"));
    decorate(ui->action_ModeExposure, ViewerIcons::Exposure, tr("Exposure"));
    decorate(ui->action_ModeToneMapping, ViewerIcons::ToneMapping, tr("Tone Mapping"));
    decorate(ui->action_ModeScalarMapping, ViewerIcons::ScalarMapping, tr("Scalar Mapping"));
    decorate(ui->action_ModeHDR, ViewerIcons::Hdr, tr("HDR Display"));
    ui->action_ModeHDR->setToolTip(tr("Display linear color on a Windows HDR monitor.\nEnable HDR in Windows Display Settings to make this mode available."));
#ifndef Q_OS_WIN
    ui->action_ModeHDR->setVisible(false);
#endif
    decorate(ui->action_ShowInspector, ViewerIcons::Inspector, tr("Inspector"));
    toolbar->addAction(ui->action_Open);
    toolbar->addAction(ui->action_Save);
    toolbar->addAction(ui->action_Crop);
    m_maskAction = new QAction(tr("Mask"), this);
    m_maskAction->setObjectName("action_Masking");
    m_maskAction->setShortcut(QKeySequence(Qt::Key_M));
    m_maskAction->setCheckable(true);
    decorate(m_maskAction, ViewerIcons::Mask, tr("Mask"));
    toolbar->addAction(m_maskAction);
    ui->menu_View->addAction(m_maskAction);
    connect(m_maskAction, &QAction::triggered, this, [this] {
        updateShowActions();
        if (!m_maskControls) return;
        if (!m_maskControls->isHidden()) { finishMaskEditing(); updateShowActions(); return; }
        finishCropEditing();
        auto* document = currentFileWidget();
        if (!document || document->isRefreshInProgress() || !document->activeFramebufferModel()) return;
        auto* view = m_minimalView && m_minimalPage ? m_minimalPage->view() : document->activeGraphicsView();
        m_maskControls->setContext(document, view);
        m_maskControls->show();
        layout()->activate();
        updateShowActions();
        if (m_minimalView) resizeMinimalView(m_minimalPage->view()->viewState().zoom);
    });
    toolbar->addSeparator();
    toolbar->addAction(ui->action_ModeExposure);
    toolbar->addAction(ui->action_ModeToneMapping);
    toolbar->addAction(ui->action_ModeScalarMapping);
    toolbar->addAction(ui->action_ModeHDR);
    toolbar->addSeparator();
    toolbar->addAction(ui->action_ShowInspector);
    for (QAction* action : toolbar->actions()) {
        auto* button = qobject_cast<QToolButton*>(toolbar->widgetForAction(action));
        if (!button) continue;
        button->setFixedSize(28, 28);
        button->setAccessibleName(action->iconText());
    }
    addToolBar(Qt::TopToolBarArea, toolbar);
    animateToolbarButtons(toolbar);

    m_workspace = new QStackedWidget(this);
    m_workspace->setObjectName("workspace");
    m_welcomePage = createWelcomePage(ui->action_Open, m_workspace);
    m_workspace->addWidget(m_welcomePage);
    m_openFileTabs->setObjectName("fileTabs");
    m_openFileTabs->setDocumentMode(true);
    m_workspace->addWidget(m_openFileTabs);
    setCentralWidget(m_workspace);
    // Menu widgets are hidden in image-window mode; keep their shortcuts on the window.
    for (QAction* action : findChildren<QAction*>()) {
        if (!action->shortcut().isEmpty()) addAction(action);
    }
}


void MainWindow::setupTitleBar()
{
#ifdef _WIN32
    // Keep Qt on the native maximize/restore path. WM_NCCALCSIZE hides the
    // system frame while the standard window flags retain native resizing.
    setWindowFlags(
      (windowFlags() & ~Qt::WindowFlags(Qt::FramelessWindowHint))
      | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
      | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint
      | Qt::WindowCloseButtonHint);
#else
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
#endif

    m_titleBar = new QWidget(this);
    m_titleBar->setObjectName("customTitleBar");
    m_titleBar->setAttribute(Qt::WA_StyledBackground, true);
    m_titleBar->setFixedHeight(36);

    QHBoxLayout* layout = new QHBoxLayout(m_titleBar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    QMenuBar* menuBar = ui->menubar;
    menuBar->setParent(m_titleBar);
    menuBar->setNativeMenuBar(false);
    menuBar->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Expanding);

    m_windowTitleLabel = new QLabel("", m_titleBar);
    m_windowTitleLabel->setAlignment(Qt::AlignCenter);
    m_windowTitleLabel->setContentsMargins(12, 0, 12, 0);
    m_windowTitleLabel->setSizePolicy(
      QSizePolicy::Expanding,
      QSizePolicy::Expanding);

    m_minimizeButton = new QToolButton(m_titleBar);
    m_minimizeButton->setObjectName("titleMinimizeButton");
    m_minimizeButton->setAutoRaise(true);
    m_minimizeButton->setToolTip(tr("Minimize"));
    m_minimizeButton->setFixedSize(46, 36);

    m_maximizeButton = new QToolButton(m_titleBar);
    m_maximizeButton->setObjectName("titleMaximizeButton");
    m_maximizeButton->setAutoRaise(true);
    m_maximizeButton->setToolTip(tr("Maximize"));
    m_maximizeButton->setFixedSize(46, 36);

    m_closeButton = new QToolButton(m_titleBar);
    m_closeButton->setObjectName("titleCloseButton");
    m_closeButton->setAutoRaise(true);
    m_closeButton->setToolTip(tr("Close"));
    m_closeButton->setFixedSize(46, 36);
    for (QToolButton* button : {m_minimizeButton, m_maximizeButton, m_closeButton})
        button->setFocusPolicy(Qt::NoFocus);

    connect(
      m_minimizeButton,
      &QToolButton::clicked,
      this,
      &MainWindow::showMinimized);
    connect(
      m_maximizeButton,
      &QToolButton::clicked,
      this,
      &MainWindow::toggleMaximized);
    connect(m_closeButton, &QToolButton::clicked, this, &MainWindow::close);

    layout->addWidget(menuBar);
    layout->addWidget(m_windowTitleLabel);
    layout->addWidget(m_minimizeButton);
    layout->addWidget(m_maximizeButton);
    layout->addWidget(m_closeButton);

    m_titleBar->installEventFilter(this);
    m_windowTitleLabel->installEventFilter(this);

    updateTitleBarButtons();
    setMenuWidget(m_titleBar);
}


void MainWindow::setupThemeActions()
{
    QActionGroup* themeGroup = new QActionGroup(this);
    themeGroup->setExclusive(true);
    themeGroup->addAction(ui->action_ThemeLight);
    themeGroup->addAction(ui->action_ThemeDark);

    ui->action_ThemeLight->setCheckable(true);
    ui->action_ThemeDark->setCheckable(true);
    ui->action_ThemeDark->setChecked(true);
}


void MainWindow::setupPreviewModeActions()
{
    QActionGroup* modeGroup = new QActionGroup(this);
    modeGroup->setExclusive(true);
    modeGroup->addAction(ui->action_ModeExposure);
    modeGroup->addAction(ui->action_ModeToneMapping);
    modeGroup->addAction(ui->action_ModeScalarMapping);
    modeGroup->addAction(ui->action_ModeHDR);

    ui->action_ModeExposure->setCheckable(true);
    ui->action_ModeToneMapping->setCheckable(true);
    ui->action_ModeScalarMapping->setCheckable(true);
    ui->action_ModeHDR->setCheckable(true);
    ui->action_ModeExposure->setChecked(true);
}


void MainWindow::applyRgbPreviewMode(RGBFramebufferModel::PreviewMode mode)
{
    finishCropEditing();
    m_rgbPreviewMode = mode;
    for (int i = 0; i < m_openFileTabs->count(); i++) {
        ImageFileWidget* widget
          = qobject_cast<ImageFileWidget*>(m_openFileTabs->widget(i));

        if (widget) widget->setRgbPreviewMode(mode);
    }
    syncPreviewModeActions();
}

void MainWindow::syncPreviewModeActions()
{
    const auto* document = currentFileWidget();
    const bool scalar = document
      && qobject_cast<YFramebufferWidget*>(document->activePreviewWidget());
    const auto mode = scalar ? RGBFramebufferModel::Preview_ScalarMapping : m_rgbPreviewMode;
    const QSignalBlocker exposure(ui->action_ModeExposure), tone(ui->action_ModeToneMapping),
      mapping(ui->action_ModeScalarMapping), hdr(ui->action_ModeHDR);
    ui->action_ModeExposure->setEnabled(!scalar);
    ui->action_ModeToneMapping->setEnabled(!scalar);
    ui->action_ModeScalarMapping->setEnabled(true);
    ui->action_ModeExposure->setChecked(mode == RGBFramebufferModel::Preview_Exposure);
    ui->action_ModeToneMapping->setChecked(mode == RGBFramebufferModel::Preview_ToneMapping);
    ui->action_ModeScalarMapping->setChecked(mode == RGBFramebufferModel::Preview_ScalarMapping);
    ui->action_ModeHDR->setChecked(mode == RGBFramebufferModel::Preview_HDR);
    ui->action_ModeScalarMapping->setToolTip(scalar
      ? tr("Scalar Mapping\nMap the original channel values through a range and colormap.")
      : tr("Scalar Mapping\nMap linear RGB luminance through a range and colormap."));
#ifdef Q_OS_WIN
    const bool hdrAvailable = m_hdrAvailabilityProbe && m_hdrAvailabilityProbe->available();
    ui->action_ModeHDR->setEnabled(!scalar && hdrAvailable);
    QString hdrTip;
    if (scalar)
        hdrTip = tr("HDR is available for color framebuffers. Single channels use Scalar Mapping.");
    else if (hdrAvailable)
        hdrTip = tr("Display linear color on the current Windows HDR monitor.");
    else
        hdrTip = tr("HDR unavailable\n%1\nEnable HDR in Windows Display Settings or move to an HDR display.")
          .arg(m_hdrAvailabilityProbe ? m_hdrAvailabilityProbe->statusDetail() : tr("Display not checked."));
    ui->action_ModeHDR->setToolTip(hdrTip);
#else
    ui->action_ModeHDR->setEnabled(false);
#endif
}

void MainWindow::queueHdrAvailabilityProbe()
{
#ifdef Q_OS_WIN
    if (!m_hdrAvailabilityProbe || m_hdrAvailabilityProbePending) return;
    m_hdrAvailabilityProbePending = true;
    QTimer::singleShot(0, this, [this] {
        m_hdrAvailabilityProbePending = false;
        updateHdrAvailability();
    });
#endif
}

void MainWindow::updateHdrAvailability()
{
#ifdef Q_OS_WIN
    if (!m_hdrAvailabilityProbe || !isVisible() || isMinimized()) return;
    GraphicsView* view = m_minimalView ? m_minimalPage->view()
      : currentFileWidget() ? currentFileWidget()->activeGraphicsView() : nullptr;
    const WId target = view && view->isVisible() ? view->hdrOutputWindow() : winId();
    // This probe only enumerates the display. It never creates a GPU device or
    // requires an HDR frame, so a disabled action can become available again.
    m_hdrAvailabilityProbe->refresh(target);
    const bool available = m_hdrAvailabilityProbe->available();
    if (!available && m_rgbPreviewMode == RGBFramebufferModel::Preview_HDR)
        applyRgbPreviewMode(RGBFramebufferModel::Preview_Exposure);
#endif
    syncPreviewModeActions();
}

void MainWindow::setupStereoActions()
{
    auto* menu = ui->menu_Show->addMenu(tr("Stereo"));
    menu->setObjectName("menu_Stereo");
    menu->setToolTipsVisible(true);
    m_stereoActions = new QActionGroup(this);
    m_stereoActions->setExclusive(true);
    const QStringList labels = {tr("Default"), tr("Left Eye"), tr("Right Eye"), tr("Anaglyph 3D")};
    const QStringList names = {"Default", "Left", "Right", "Anaglyph"};
    for (int i = 0; i < labels.size(); ++i) {
        auto* action = menu->addAction(labels[i]);
        action->setObjectName("action_Stereo" + names[i]);
        action->setCheckable(true);
        action->setEnabled(false);
        action->setData(i);
        action->setChecked(i == 0);
        m_stereoActions->addAction(action);
    }
    connect(m_stereoActions, &QActionGroup::triggered, this, [this](QAction* action) {
        if (auto* document = currentFileWidget())
            document->setStereoMode(static_cast<ImageFileWidget::StereoMode>(action->data().toInt()));
        updateShowActions();
    });
}


QString MainWindow::normalizedThemeName(const QString& themeName) const
{
    if (themeName == s_lightTheme) return s_lightTheme;

    return s_darkTheme;
}


QString MainWindow::themeStyleSheetPath(const QString& themeName) const
{
    if (themeName == s_lightTheme) return ":/light_flat/theme.css";

    return ":/dark_flat/theme.css";
}


void MainWindow::applyTheme(const QString& themeName)
{
    const QString normalizedTheme = normalizedThemeName(themeName);
    QFile         stylesheet(themeStyleSheetPath(normalizedTheme));

    if (!stylesheet.open(QFile::ReadOnly | QFile::Text)) {
        qWarning() << "Unable to set stylesheet, file not found";
        return;
    }

    QTextStream stream(&stylesheet);
    const bool light = normalizedTheme == s_lightTheme;
    QPalette palette = qApp->palette();
    palette.setColor(QPalette::Window, QColor(light ? "#f2f3f5" : "#202226"));
    palette.setColor(QPalette::Base, QColor(light ? "#ffffff" : "#26282d"));
    palette.setColor(QPalette::AlternateBase, QColor(light ? "#f7f8fa" : "#2a2d32"));
    palette.setColor(QPalette::Button, QColor(light ? "#ffffff" : "#2b2e34"));
    palette.setColor(QPalette::WindowText, QColor(light ? "#272b32" : "#e2e5ea"));
    palette.setColor(QPalette::Text, palette.color(QPalette::WindowText));
    palette.setColor(QPalette::ButtonText, palette.color(QPalette::WindowText));
    palette.setColor(QPalette::Highlight, QColor(light ? "#507aaa" : "#8baed6"));
    palette.setColor(QPalette::HighlightedText, QColor(light ? "#ffffff" : "#15191f"));
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text,
                                   QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, QColor(light ? "#989da6" : "#747b85"));
    qApp->setPalette(palette);
    qApp->setStyleSheet(stream.readAll());
    for (QMdiArea* area : findChildren<QMdiArea*>())
        area->setBackground(palette.brush(QPalette::Window));

    m_currentTheme = normalizedTheme;

    ui->action_ThemeLight->blockSignals(true);
    ui->action_ThemeDark->blockSignals(true);

    ui->action_ThemeLight->setChecked(m_currentTheme == s_lightTheme);
    ui->action_ThemeDark->setChecked(m_currentTheme == s_darkTheme);

    ui->action_ThemeLight->blockSignals(false);
    ui->action_ThemeDark->blockSignals(false);

    updateTitleBarButtons();
    updateWindowFrame();
}


void MainWindow::updateTitleBarButtons()
{
    if (!m_maximizeButton) return;

    const QColor iconColor = m_currentTheme == s_lightTheme
                               ? QColor(32, 35, 40)
                               : QColor(214, 214, 214);

    const TitleButtonIcon maximizeIcon
      = isMaximized() ? TitleButtonRestore : TitleButtonMaximize;

    m_minimizeButton->setIcon(titleButtonIcon(TitleButtonMinimize, iconColor));
    m_maximizeButton->setIcon(titleButtonIcon(maximizeIcon, iconColor));
    m_closeButton->setIcon(titleButtonIcon(TitleButtonClose, iconColor));
    m_maximizeButton->setToolTip(
      isMaximized() ? tr("Restore") : tr("Maximize"));
}


void MainWindow::updateWindowFrame()
{
    const bool     frameActive    = !m_minimalView && !isMaximized() && !isFullScreen();
    const QVariant oldFrameActive = property("windowFrameActive");

    setContentsMargins(0, 0, 0, 0);

    if (!oldFrameActive.isValid() || oldFrameActive.toBool() != frameActive) {
        setProperty("windowFrameActive", frameActive);
        style()->unpolish(this);
        style()->polish(this);
    }

#ifdef _WIN32
    setWindowsCornerPreference(reinterpret_cast<HWND>(winId()), frameActive);
#endif
}


#ifdef _WIN32
int MainWindow::windowsResizeHitTest(const QPoint& nativeGlobalPos) const
{
    if (m_minimalView || !isVisible() || isMaximized() || isFullScreen()
        || isMinimized())
        return HTCLIENT;
    const HWND hwnd = reinterpret_cast<HWND>(internalWinId());
    RECT windowRect;
    if (!hwnd || !GetWindowRect(hwnd, &windowRect)) return HTCLIENT;
    const LONG x = nativeGlobalPos.x();
    const LONG y = nativeGlobalPos.y();
    if (x < windowRect.left || x >= windowRect.right
        || y < windowRect.top || y >= windowRect.bottom) return HTCLIENT;

    const int border = scaledWindowsMetric(hwnd, s_windowResizeBorder);
    const bool left = x < windowRect.left + border;
    const bool right = x >= windowRect.right - border;
    const bool top = y < windowRect.top + border;
    const bool bottom = y >= windowRect.bottom - border;
    if (top && left) return HTTOPLEFT;
    if (top && right) return HTTOPRIGHT;
    if (bottom && left) return HTBOTTOMLEFT;
    if (bottom && right) return HTBOTTOMRIGHT;
    if (left) return HTLEFT;
    if (right) return HTRIGHT;
    if (top) return HTTOP;
    if (bottom) return HTBOTTOM;
    return HTCLIENT;
}
#endif


bool MainWindow::isTitleBarDragArea(const QPoint& pos) const
{
    if (m_minimalView) return false;
    if (!m_titleBar || !m_titleBar->geometry().contains(pos)) return false;

    QWidget* child = childAt(pos);

    return child == m_titleBar || child == m_windowTitleLabel
           || (child && m_windowTitleLabel->isAncestorOf(child));
}


ImageFileWidget* MainWindow::currentFileWidget() const
{
    return qobject_cast<ImageFileWidget*>(m_openFileTabs->currentWidget());
}


void MainWindow::on_action_Crop_triggered()
{
    finishMaskEditing();
    if (m_cropView) {
        finishCropEditing();
        return;
    }
    auto* document = currentFileWidget();
    const auto* model = document ? document->activeFramebufferModel() : nullptr;
    auto* view = document ? document->activeGraphicsView() : nullptr;
    if (m_minimalView && m_minimalPage) view = m_minimalPage->view();
    if (!document || document->isRefreshInProgress() || !model || !view) {
        updateShowActions();
        return;
    }
    m_cropWindowGeometry = m_minimalView ? saveGeometry() : QByteArray();
    if (!view->beginCropEditing()) {
        updateShowActions();
        return;
    }
    m_cropView = view;
    m_cropDocument = document;
    m_cropModel = model;
    m_cropConnections.append(connect(view, &GraphicsView::cropEditingInvalidated,
                                      this, [this] { finishCropEditing(); }));
    m_cropConnections.append(connect(model, &QObject::destroyed,
                                      this, [this] { finishCropEditing(); }));
    m_cropConnections.append(connect(document, &QObject::destroyed,
                                      this, [this] { finishCropEditing(); }));
    ui->action_Quit->setShortcut(QKeySequence());
    m_applyCropAction->setEnabled(true);
    m_cancelCropAction->setEnabled(true);
    if (m_minimalView) resizeMinimalView(0.);
    updateShowActions();
    view->setFocus(Qt::OtherFocusReason);
}

void MainWindow::finishCropEditing(bool apply)
{
    if (!m_cropView && !m_cropDocument && !m_cropModel) return;
    const auto view = m_cropView;
    const auto document = m_cropDocument;
    const auto model = m_cropModel;
    const QRect crop = view ? view->cropCandidate() : QRect();
    const bool valid = apply && view && document && model
        && !document->isRefreshInProgress() && document == currentFileWidget()
        && document->activeFramebufferModel() == model.data() && !model->isProjected()
        && !crop.isEmpty() && model->getDisplayWindow().contains(crop);
    m_cropView.clear();
    m_cropDocument.clear();
    m_cropModel.clear();
    for (const auto& connection : m_cropConnections) disconnect(connection);
    m_cropConnections.clear();
    m_applyCropAction->setEnabled(false);
    m_cancelCropAction->setEnabled(false);
    ui->action_Quit->setShortcut(QKeySequence(Qt::Key_Escape));
    if (view) view->endCropEditing(!valid);
    if (valid) document->setCropRect(crop);
    if (m_minimalView && m_minimalPage && view == m_minimalPage->view()) {
        if (valid) resizeMinimalView(0.);
        else if (!m_cropWindowGeometry.isEmpty()) restoreGeometry(m_cropWindowGeometry);
    }
    m_cropWindowGeometry.clear();
    if (view) view->setFocus(Qt::OtherFocusReason);
    updateShowActions();
}

void MainWindow::on_action_ResetCrop_triggered()
{
    finishMaskEditing();
    finishCropEditing();
    if (auto* document = currentFileWidget()) document->setCropRect(QRect());
}

void MainWindow::finishMaskEditing()
{
    if (!m_maskControls) return;
    const bool visible = !m_maskControls->isHidden();
    m_maskControls->closeControls();
    m_cancelMaskAction->setEnabled(false);
    m_maskAction->setChecked(false);
    if (!m_cropView) ui->action_Quit->setShortcut(QKeySequence(Qt::Key_Escape));
    if (visible && m_minimalView && m_minimalPage && !m_switchingMinimalView) {
        layout()->activate();
        resizeMinimalView(m_minimalPage->view()->viewState().zoom);
    }
}

void MainWindow::copyActiveImage(bool fullResolution)
{
    if (m_cropView || (m_maskControls && m_maskControls->picking())) return;
    ImageFileWidget*        widget = currentFileWidget();
    const FramebufferModel* model
      = widget ? widget->activeFramebufferModel() : nullptr;

    if (!model || !model->isFullPreviewReady()) return;

    const QImage image = PreviewImage::render(*model, fullResolution ? 0 : s_clipboardMaxWidth);
    if (image.isNull()) {
        QMessageBox::warning(this, tr("Copy Preview"),
                            tr("Unable to allocate the preview image. Try a smaller output size."));
        return;
    }
    QApplication::clipboard()->setImage(image);
}


void MainWindow::applyPanelVisibility(ImageFileWidget* widget) const
{
    if (!widget) return;

    widget->setInspectorVisible(ui->action_ShowInspector->isChecked());
}


void MainWindow::applyPanelVisibilityToAllTabs() const
{
    for (int i = 0; i < m_openFileTabs->count(); i++) {
        ImageFileWidget* widget
          = qobject_cast<ImageFileWidget*>(m_openFileTabs->widget(i));

        applyPanelVisibility(widget);
    }
}


void MainWindow::updateShowActions()
{
    if (m_cropView && (!m_cropDocument || currentFileWidget() != m_cropDocument.data()
        || !m_cropModel || m_cropDocument->activeFramebufferModel() != m_cropModel.data()
        || m_cropDocument->isRefreshInProgress() || m_cropModel->isProjected()))
        finishCropEditing();
    syncPreviewModeActions();
    if (m_minimalView && !m_switchingMinimalView && !m_rebindingMinimalModel) {
        const auto* currentModel = currentFileWidget()
                                     ? currentFileWidget()->activeFramebufferModel() : nullptr;
        if (!m_minimalModel || (currentModel && currentModel != m_minimalModel.data()))
            leaveMinimalView();
        else
            updateMinimalSummary();
    }
    ImageFileWidget*        widget = currentFileWidget();
    const FramebufferModel* model
      = widget ? widget->activeFramebufferModel() : nullptr;
    const bool editingCrop = bool(m_cropView);
    auto* activeView = m_minimalView && m_minimalPage ? m_minimalPage->view()
      : widget ? widget->activeGraphicsView() : nullptr;
    auto* maskControls = activeView ? activeView->parentWidget()->findChild<MaskingControls*>(
      QString(), Qt::FindDirectChildrenOnly) : nullptr;
    if (m_maskControls != maskControls) {
        if (m_maskControls) {
            disconnect(m_maskControls, nullptr, this, nullptr);
            m_maskControls->closeControls();
        }
        m_maskControls = maskControls;
        if (maskControls) {
            connect(maskControls, &MaskingControls::finished, this, [this] {
                finishMaskEditing();
                updateShowActions();
            });
            connect(maskControls, &MaskingControls::interactionChanged, this, &MainWindow::updateShowActions);
        }
    }
    if (m_maskControls) {
        m_maskControls->setContext(widget, activeView);
        if (!model || !widget->isDocumentReady() || widget->isRefreshInProgress()) finishMaskEditing();
    }
    const bool maskOpen = m_maskControls && !m_maskControls->isHidden();
    const bool picking = m_maskControls && m_maskControls->picking();
    if (m_cancelMaskAction) m_cancelMaskAction->setEnabled(maskOpen);
    ui->action_Quit->setShortcut(editingCrop || maskOpen ? QKeySequence() : QKeySequence(Qt::Key_Escape));
    if (m_maskAction) {
        m_maskAction->setEnabled(widget && widget->isDocumentReady()
          && !widget->isRefreshInProgress() && model && model->isImageLoaded());
        m_maskAction->setChecked(maskOpen);
        const QString error = model ? model->maskError() : QString();
        m_maskAction->setToolTip(!error.isEmpty() ? error : widget && widget->maskState().mode != MaskState::Off
          ? tr("Mask enabled — shared by all layers and channels (M)") : tr("Mask (M)"));
        m_maskAction->setIconText(error.isEmpty() ? tr("Mask") : tr("Mask not applied"));
        m_maskAction->setIcon(ViewerIcons::icon(ViewerIcons::Mask, error.isEmpty() ? QColor() : QColor(Qt::red)));
    }
    const bool copyEnabled = !editingCrop && !picking && model && model->isFullPreviewReady();
    ui->action_Refresh->setEnabled(widget && widget->isDocumentReady()
      && !widget->isStream() && !widget->isRefreshInProgress());

    ui->action_Save->setEnabled(!editingCrop && !picking && model && !model->getLoadedImage().isNull());
    ui->action_CopyImage->setEnabled(copyEnabled);
    ui->action_CopyImageFullResolution->setEnabled(copyEnabled);
    ui->action_CopyImageFullResolution->setToolTip(tr("Copy the current preview, including its crop, at full output resolution."));
    ui->action_Crop->setEnabled(editingCrop || (model && model->isFullPreviewReady()
        && !model->isProjected() && !model->getDisplayWindow().isEmpty()
        && widget && !widget->isRefreshInProgress()));
    ui->action_Crop->setChecked(editingCrop);
    ui->action_Crop->setToolTip(model && model->isProjected()
        ? tr("Crop is available in the native view. Return to it to restore the shared crop.")
        : tr("Drag the crop frame to move it, or its edges and corners to resize it. The image stays centered; the wheel zooms. Enter applies; Esc cancels. All layers share the crop. (C)"));
    ui->action_ResetCrop->setEnabled(widget && !widget->isRefreshInProgress() && !widget->cropRect().isEmpty());
    if (m_projectionMenu) {
        const bool enabled = model && model->isImageLoaded() && model->environmentSource().available();
        m_projectionMenu->setEnabled(enabled);
        m_projectionMenu->setToolTip(model ? model->environmentSource().unavailableReason : tr("No image."));
        for (auto* action : m_projectionActions->actions())
            action->setChecked(model && model->rawEnvmap() >= 0 && action->data().toInt() == model->projectionState().type);
    }
    if (m_resolutionMenu) {
        const auto levels = widget ? widget->resolutionLevels() : std::vector<ResolutionLevel>();
        const bool ripmap = widget && widget->hasRipmapLevels();
        // Keep actions alive during asynchronous status updates and rapid selection.
        if (levels != m_menuResolutionLevels || ripmap != m_menuRipmap) {
            qDeleteAll(m_resolutionActions->actions());
            qDeleteAll(m_resolutionMenu->findChildren<QMenu*>(QString(), Qt::FindDirectChildrenOnly));
            m_resolutionMenu->clear();
            QMenu* submenu = m_resolutionMenu;
            int previousX = -1;
            for (const auto level : levels) {
                if (ripmap && level.x != previousX) {
                    submenu = m_resolutionMenu->addMenu(tr("X level %1").arg(level.x));
                    submenu->setObjectName(QString("menu_ResolutionX%1").arg(level.x));
                    previousX = level.x;
                }
                auto* action = submenu->addAction(QString());
                action->setCheckable(true);
                action->setData(QPoint(level.x, level.y));
                action->setObjectName(QString("action_ResolutionLevel%1_%2").arg(level.x).arg(level.y));
                m_resolutionActions->addAction(action);
            }
            m_menuResolutionLevels = levels;
            m_menuRipmap = ripmap;
        }
        for (auto* action : m_resolutionActions->actions()) {
            const QPoint point = action->data().toPoint();
            const ResolutionLevel level(point.x(), point.y());
            action->setText(widget->resolutionLevelLabel(level));
            action->setChecked(level == widget->resolutionLevel());
        }
        m_resolutionMenu->setEnabled(widget && widget->isDocumentReady() && levels.size() > 1);
    }
    if (m_stereoActions) {
        for (auto* action : m_stereoActions->actions()) {
            const auto mode = static_cast<ImageFileWidget::StereoMode>(action->data().toInt());
            const QString reason = widget ? widget->stereoUnavailableReason(mode) : tr("No ready document.");
            action->setEnabled(reason.isEmpty());
            action->setToolTip(reason.isEmpty() ? action->text() : reason);
            action->setChecked(mode == (widget ? widget->stereoMode() : ImageFileWidget::StereoDefault));
        }
    }
}


void MainWindow::updateFileTabPresentation()
{
    const int index = m_openFileTabs->currentIndex();
    m_workspace->setCurrentWidget(index < 0 ? m_welcomePage : m_openFileTabs);
    QString   title;

    if (index >= 0) {
        title = m_openFileTabs->tabText(index).trimmed();
    }

    ImageFileWidget* widget = currentFileWidget();
    const QString layer = widget ? widget->activeLayerTitleText() : QString();
    QString       displayTitle = title;

    if (!displayTitle.isEmpty() && !layer.isEmpty()) {
        displayTitle += " (" + layer + ")";
    }

    if (m_windowTitleLabel) {
        m_windowTitleLabel->setText(displayTitle);
        m_windowTitleLabel->setToolTip(displayTitle);
    }

    setWindowTitle(
      displayTitle.isEmpty() ? tr("OpenEXR Viewer") : displayTitle);
}


void MainWindow::installEmptyOpenEventFilters()
{
    m_welcomePage->installEventFilter(this);
    for (QWidget* widget : m_welcomePage->findChildren<QWidget*>()) {
        if (!qobject_cast<QPushButton*>(widget)) widget->installEventFilter(this);
    }
    m_openFileTabs->installEventFilter(this);

    for (QWidget* widget : m_openFileTabs->findChildren<QWidget*>(
           QString(),
           Qt::FindDirectChildrenOnly)) {
        widget->installEventFilter(this);
    }
}


bool MainWindow::handleEmptyOpenClick(QObject* watched, QEvent* event)
{
    if (m_openFileTabs->count() != 0) return false;
    if (event->type() != QEvent::MouseButtonPress) return false;

    QWidget* watchedWidget = qobject_cast<QWidget*>(watched);
    if (!watchedWidget) return false;
    if (
      watchedWidget != m_openFileTabs
      && !m_openFileTabs->isAncestorOf(watchedWidget)
      && watchedWidget != m_welcomePage
      && !m_welcomePage->isAncestorOf(watchedWidget)) {
        return false;
    }
    if (qobject_cast<QTabBar*>(watchedWidget)) return false;

    QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
    if (mouseEvent->button() != Qt::LeftButton) return false;
    if (mouseEvent->modifiers() != Qt::NoModifier) return false;

    on_action_Open_triggered();
    return true;
}


void MainWindow::addFileTab(ImageFileWidget* fileWidget, const QString& title)
{
    connect(fileWidget, &ImageFileWidget::previewGeometryAboutToChange, this, [this, fileWidget] {
        if (m_cropDocument == fileWidget) finishCropEditing();
    });
    connect(fileWidget, &ImageFileWidget::cropChanged, this, [this, fileWidget] {
        if (currentFileWidget() != fileWidget) return;
        if (m_minimalView) {
            m_completeViewState.fit = true;
            resizeMinimalView(0.);
        }
        updateShowActions();
    });
    connect(fileWidget, &ImageFileWidget::minimalViewRequested,
            this, &MainWindow::toggleMinimalView);
    connect(fileWidget, &ImageFileWidget::maskChanged, this, &MainWindow::updateShowActions);
    applyPanelVisibility(fileWidget);
    fileWidget->setRgbPreviewMode(m_rgbPreviewMode);
    connect(
      fileWidget,
      &ImageFileWidget::openFileOnDropEvent,
      this,
      static_cast<void (MainWindow::*)(const QString&)>(&MainWindow::open));
    connect(
      fileWidget,
      &ImageFileWidget::activeFramebufferChanged,
      this,
      &MainWindow::updateShowActions);
    connect(
      fileWidget,
      &ImageFileWidget::activeFramebufferChanged,
      this,
      &MainWindow::updateFileTabPresentation);
    connect(
      fileWidget,
      &ImageFileWidget::refreshInProgressChanged,
      this,
      &MainWindow::updateShowActions);
    connect(fileWidget, &ImageFileWidget::previewsAboutToBeReplaced, this, [this, fileWidget] {
        if (currentFileWidget() == fileWidget) finishMaskEditing();
        if (!m_minimalView || currentFileWidget() != fileWidget) return;
        m_rebindingMinimalModel = true;
        m_minimalReloadZoom = m_minimalPage->view()->viewState().zoom;
        for (const auto& connection : m_minimalConnections) disconnect(connection);
        m_minimalConnections.clear();
        // Retain the displayed pixmap until the new complete model is bound.
        // In-place level commits keep the old model alive through previewsReplaced().
    });
    connect(fileWidget, &ImageFileWidget::previewsReplaced, this, [this, fileWidget] {
        if (!m_rebindingMinimalModel || currentFileWidget() != fileWidget) return;
        m_rebindingMinimalModel = false;
        const auto* model = fileWidget->activeFramebufferModel();
        if (!m_minimalView || !model) { leaveMinimalView(); return; }
        m_completeView = fileWidget->activeGraphicsView();
        if (m_completeView) m_completeViewState = m_completeView->viewState();
        m_minimalPreview = fileWidget->activePreviewWidget();
        bindMinimalModel(model);
        resizeMinimalView(m_minimalReloadZoom);
        updateShowActions();
    });
    connect(fileWidget, &ImageFileWidget::documentReady, this, &MainWindow::updateShowActions);
    connect(fileWidget, &ImageFileWidget::inspectorCloseRequested, this, [this] {
        ui->action_ShowInspector->setChecked(false);
    });
    connect(fileWidget, &ImageFileWidget::documentLoadFailed, this, &MainWindow::updateShowActions);
    const int index = m_openFileTabs->addTab(fileWidget, title);
    m_openFileTabs->setTabToolTip(
      index,
      fileWidget->isStream() ? tr("Stream") : fileWidget->getOpenedFilename());
    m_openFileTabs->setCurrentWidget(fileWidget);
    updateShowActions();
    updateFileTabPresentation();
}

void MainWindow::queueFileTab(
  ImageFileWidget* fileWidget, const QString& title)
{
    fileWidget->setSplitterImageState(m_splitterImageState);
    fileWidget->setInspectorSplitterState(m_inspectorSplitterState);
    addFileTab(fileWidget, title);
}

QRect MainWindow::availableScreenGeometry(const QPoint& center) const
{
    for (QScreen* screen : QGuiApplication::screens()) {
        if (screen->geometry().contains(center)) return screen->availableGeometry();
    }
    QScreen* screen = windowHandle() ? windowHandle()->screen() : QGuiApplication::primaryScreen();
    return screen ? screen->availableGeometry() : QRect(0, 0, 1024, 768);
}

void MainWindow::toggleMinimalView()
{
    if (m_switchingMinimalView) return;
    finishMaskEditing();
    finishCropEditing();
    if (m_minimalView) {
        leaveMinimalView();
        return;
    }
    ImageFileWidget* document = currentFileWidget();
    const FramebufferModel* model = document ? document->activeFramebufferModel() : nullptr;
    GraphicsView* view = document ? document->activeGraphicsView() : nullptr;
    if (!model || !view || !model->isImageLoaded() || model->getLoadedImage().isNull()
        || model->width() <= 0 || model->height() <= 0
        || !std::isfinite(model->pixelAspectRatio()) || model->pixelAspectRatio() <= 0.)
        return;

    QScopedValueRollback<bool> switching(m_switchingMinimalView, true);
    const QPoint center = frameGeometry().center();
    m_completeGeometry = saveGeometry();
    m_completeMinimumSize = minimumSize();
    m_completeMaximumSize = maximumSize();
    m_completeToolbarVisible = m_workspaceToolbar->isVisible();
    m_completeTitleVisible = m_titleBar->isVisible();
    m_completeView = view;
    m_completeViewState = view->viewState();
    m_minimalPreview = document->activePreviewWidget();
    m_minimalModel = model;
    m_minimalView = true;

    // Keep the original workspace alive, outside the central layout's size constraints.
    QWidget* complete = takeCentralWidget();
    complete->setParent(this);
    complete->hide();
    m_workspaceToolbar->hide();
    m_titleBar->hide();
    m_minimalPage = new MinimalImageWidget(this);
    m_minimalPage->setDocument(document);
    m_minimalPage->setSummary(QString(), model);
    setCentralWidget(m_minimalPage);
    setMinimumSize(1, m_minimalPage->footerHeight() + 1);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    if (isMaximized() || isFullScreen()) showNormal();
    updateWindowFrame();
    connect(m_minimalPage->view(), &GraphicsView::minimalViewRequested,
            this, &MainWindow::toggleMinimalView);
    connect(m_minimalPage->view(), &GraphicsView::imageWindowZoomRequested,
            this, &MainWindow::resizeMinimalView);
    connect(m_minimalPage->view(), &GraphicsView::imageWindowMoveRequested,
            this, &MainWindow::moveMinimalView);
    connect(m_minimalPage->view(), &GraphicsView::resetParametersRequested,
            this, &MainWindow::resetMinimalParameters);
    connect(m_minimalPage->view(), &GraphicsView::controlWheel,
            this, &MainWindow::adjustMinimalParameter);
    connect(m_minimalPage->view(), &GraphicsView::openFileOnDropEvent,
            this, static_cast<void (MainWindow::*)(const QString&)>(&MainWindow::open));
    bindMinimalModel(model);
    move(center - QPoint(width() / 2, height() / 2));
    resizeMinimalView(m_completeViewState.zoom);
    m_minimalPage->view()->setFocus(Qt::OtherFocusReason);
    updateShowActions();
}

void MainWindow::bindMinimalModel(const FramebufferModel* model)
{
    for (const auto& connection : m_minimalConnections) disconnect(connection);
    m_minimalConnections.clear();
    m_minimalModel = model;
    m_minimalPage->view()->setModel(model);
    updateMinimalSummary();
    m_minimalConnections.append(connect(model, &QObject::destroyed, this, [this] {
        leaveMinimalView();
    }));
    m_minimalConnections.append(connect(model, &FramebufferModel::readinessChanged,
                                        this, [this] {
        if (!m_minimalModel || !m_minimalModel->isImageLoaded()) leaveMinimalView();
        else updateMinimalSummary();
    }));
    const auto projectionCanvasSize = std::make_shared<QSize>(PreviewImage::Geometry(*model).outputSize());
    const auto projectionFooterHeight = std::make_shared<int>(m_minimalPage->footerHeight());
    m_minimalConnections.append(connect(model, &FramebufferModel::imageChanged, this,
      [this, projectionCanvasSize, projectionFooterHeight] {
          if (!m_minimalView || !m_minimalModel) return;
          updateMinimalSummary();
          const auto next = PreviewImage::Geometry(*m_minimalModel).outputSize();
          const int footer = m_minimalPage->footerHeight();
          if (next != *projectionCanvasSize || footer != *projectionFooterHeight) {
              *projectionCanvasSize = next; *projectionFooterHeight = footer;
              resizeMinimalView(m_minimalPage->view()->viewState().zoom);
          }
      }));
    m_minimalConnections.append(connect(model, &FramebufferModel::imageLoaded,
                                        this, [this] {
        if (m_minimalView) resizeMinimalView(m_minimalPage->view()->viewState().zoom);
    }));
}

void MainWindow::leaveMinimalView()
{
    if (!m_minimalView || m_switchingMinimalView) return;
    QScopedValueRollback<bool> switching(m_switchingMinimalView, true);
    finishMaskEditing();
    finishCropEditing();
    m_minimalView = false;
    m_rebindingMinimalModel = false;
    for (const auto& connection : m_minimalConnections) disconnect(connection);
    m_minimalConnections.clear();
    m_minimalPage->view()->setModel(nullptr);
    QWidget* page = takeCentralWidget();
    page->setParent(this);
    page->hide();
    page->deleteLater();
    m_minimalPage = nullptr;
    m_minimalModel.clear();
    m_minimalPreview.clear();
    setCentralWidget(m_workspace);
    m_workspace->show();
    m_titleBar->setVisible(m_completeTitleVisible);
    m_workspaceToolbar->setVisible(m_completeToolbarVisible);
    setMinimumSize(m_completeMinimumSize);
    setMaximumSize(m_completeMaximumSize);
    restoreGeometry(m_completeGeometry);
    updateTitleBarButtons();
    updateWindowFrame();
    layout()->activate();
    if (m_completeView) {
        m_completeView->restoreViewState(m_completeViewState);
        m_completeView->setFocus(Qt::OtherFocusReason);
    }
    m_completeView.clear();
    queueHdrAvailabilityProbe();
}

void MainWindow::resizeMinimalView(double zoom)
{
    if (!m_minimalView || !m_minimalModel || m_resizingMinimalView || !std::isfinite(zoom))
        return;
    QScopedValueRollback<bool> resizing(m_resizingMinimalView, true);
    const QPoint center = frameGeometry().center();
    const QRect available = availableScreenGeometry(center);
    const int footer = m_minimalPage->footerHeight()
      + (m_maskControls && !m_maskControls->isHidden() ? m_maskControls->sizeHint().height() : 0);
    auto* view = m_minimalPage->view();
    const QRectF canvas = view->previewGeometry().sceneWindow();
    const double imageWidth = canvas.width();
    const double imageHeight = canvas.height();
    if (imageWidth <= 0. || imageHeight <= 0. || !std::isfinite(imageWidth)) return;
    const double maximum = qMin(available.width() / imageWidth,
                                qMax(1, available.height() - footer) / imageHeight);
    if (maximum <= 0.) return;
    zoom = zoom <= 0. ? maximum : qBound(qMin(0.01, maximum), zoom, maximum);
    const int controlWidth = qMin(available.width(), m_minimalPage->minimumControlWidth());
    setMinimumSize(controlWidth, footer + 1);
    const QSize size(qBound(controlWidth, int(std::ceil(imageWidth * zoom)), available.width()),
                     qBound(1, int(std::ceil(imageHeight * zoom)),
                            qMax(1, available.height() - footer)) + footer);
    QPoint position = center - QPoint(size.width() / 2, size.height() / 2);
    position.setX(qBound(available.left(), position.x(), available.right() - size.width() + 1));
    position.setY(qBound(available.top(), position.y(), available.bottom() - size.height() + 1));
    setGeometry(QRect(position, size));
    layout()->activate();
    m_minimalPage->layout()->activate();
    m_minimalPage->view()->applyImageWindowZoom(zoom);
    updateMinimalSummary();
}

void MainWindow::moveMinimalView(const QPoint& position)
{
    if (!m_minimalView) return;
    // Moving first allows the destination monitor to determine the new zoom limit.
    move(position);
    resizeMinimalView(m_minimalPage->view()->viewState().zoom);
}

void MainWindow::updateMinimalSummary()
{
    if (!m_minimalView || !m_minimalModel || !m_minimalPage) return;
    QString parameter;
    if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(m_minimalPreview.data()))
        parameter = rgb->currentParameterText();
    else if (auto* scalar = qobject_cast<YFramebufferWidget*>(m_minimalPreview.data()))
        parameter = scalar->currentParameterText();
    const QString file = m_openFileTabs->tabText(m_openFileTabs->currentIndex());
    const auto* document = currentFileWidget();
    const QString layer = document && document->sourceImage()
                            && (document->sourceImage()->getLayerModel()->hasViews() || m_minimalModel->resolutionLevelCount() > 1)
                            ? document->activeLayerTitleText() : QString();
    if (m_minimalModel->rawEnvmap() >= 0) {
        parameter += tr(" | %1 → %2")
          .arg(EnvironmentProjection::name(EnvironmentProjection::Type(m_minimalModel->rawEnvmap())))
          .arg(EnvironmentProjection::name(m_minimalModel->projectionState().type));
        if (!m_minimalModel->environmentSource().available())
            parameter += " | " + m_minimalModel->environmentSource().unavailableReason;
    }
    const QSize displaySize = m_minimalModel->isProjected() ? m_minimalModel->projectionCanvasSize()
      : m_minimalPage->view()->previewGeometry().displayPixels.size().toSize();
    const QString detail = tr("%1 | %2×%3 | %4% | %5")
      .arg(layer.isEmpty() ? file : file + " | " + layer)
      .arg(displaySize.width()).arg(displaySize.height())
      .arg(m_minimalPage->view()->viewState().zoom * 100., 0, 'f', 1).arg(parameter);
    m_minimalPage->setSummary(framebufferSummaryText(m_minimalModel), m_minimalModel,
      detail + "\n" + framebufferSummaryToolTip(m_minimalModel));
}

void MainWindow::resetMinimalParameters()
{
    if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(m_minimalPreview.data()))
        rgb->resetCurrentMode();
    else if (auto* scalar = qobject_cast<YFramebufferWidget*>(m_minimalPreview.data()))
        scalar->resetCurrentMode();
    resizeMinimalView(1.);
}

void MainWindow::adjustMinimalParameter(double steps)
{
    if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(m_minimalPreview.data()))
        rgb->onControlWheel(steps);
    else if (auto* scalar = qobject_cast<YFramebufferWidget*>(m_minimalPreview.data()))
        scalar->onControlWheel(steps);
    updateMinimalSummary();
}


void MainWindow::open(std::istream& stream)
{
    leaveMinimalView();
    queueFileTab(
      new ImageFileWidget(stream, m_openFileTabs),
      tr("Stream"));
}

void MainWindow::open(const QString& filename)
{
    leaveMinimalView();
    const QFileInfo info(filename);
    queueFileTab(
      new ImageFileWidget(info.absoluteFilePath(), m_openFileTabs, true),
      info.fileName());
}

void MainWindow::on_action_Open_triggered()
{
    const QStringList filenames = QFileDialog::getOpenFileNames(
      this,
      tr("Open Images"),
      m_currentOpenedFolder,
      tr("OpenEXR / Radiance Images (*.exr *.EXR *.hdr *.HDR)"));
    for (const QString& filename : filenames)
        open(filename);
}

void MainWindow::on_action_Save_triggered()
{
    if (m_cropView || (m_maskControls && m_maskControls->picking())) return;
    ImageFileWidget*        widget = currentFileWidget();
    const FramebufferModel* model
      = widget ? widget->activeFramebufferModel() : nullptr;

    if (!model || !model->isImageLoaded()) return;

    QString folder = m_currentOpenedFolder.isEmpty() ? QDir::homePath()
                                                     : m_currentOpenedFolder;
    QString base   = "image";

    if (widget && !widget->isStream()) {
        QFileInfo info(widget->getOpenedFilename());
        if (!info.completeBaseName().isEmpty()) base = info.completeBaseName();
        if (!info.absolutePath().isEmpty()) folder = info.absolutePath();
    }

    SaveImageDialog dialog(QDir(folder).filePath(base + ".png"), this);

    const QPointer<const FramebufferModel> guardedModel(model);
    const QPointer<OpenEXRImage> guardedImage(widget ? widget->sourceImage() : nullptr);
    const ResolutionLevel savedLevel = widget ? widget->resolutionLevel() : ResolutionLevel();
    const QRect savedCrop = model->previewCrop();
    bool multilevel = false;
    bool deepSource = false;
    if (guardedImage) {
        for (int part = 0; part < guardedImage->parts(); ++part) {
            const auto& header = guardedImage->header(part);
            deepSource |= header.hasType() && header.type() == "deepscanline";
            if (header.hasTileDescription() && header.tileDescription().mode != Imf::ONE_LEVEL)
                multilevel = true; // Also warn when another part restricts the document to level 0.
        }
    }
    const auto environment = std::make_shared<EnvironmentProjection::Snapshot>(model->projectionSnapshot());
    const auto preview = std::make_shared<PreviewImage::Snapshot>(PreviewImage::capture(*model));
    const auto mask = std::make_shared<Masking::Snapshot>();
    mask->state = model->maskState();
    mask->error = model->maskError();
    if (model->isFullPreviewReady() && model->maskSnapshot()) *mask = *model->maskSnapshot();
    dialog.setEnvironmentSource(*environment);
    dialog.setResolutionLevelInfo(savedLevel, multilevel);
    dialog.setDeepSourceInfo(model && bool(model->deepSamples()), deepSource);
    dialog.setHdrDisplayPreview(bool(model->hdrPreview()));
    const auto updateSource = [&dialog, guardedModel, guardedImage, preview, environment, mask] {
        if (guardedModel && guardedModel->isFullPreviewReady() && preview->image.isNull()) {
            *preview = PreviewImage::capture(*guardedModel);
            *environment = guardedModel->projectionSnapshot();
            if (guardedModel->maskSnapshot()) *mask = *guardedModel->maskSnapshot();
            dialog.setEnvironmentSource(*environment);
            dialog.setHdrDisplayPreview(bool(guardedModel->hdrPreview()));
        }
        dialog.setSourceState(
          guardedModel && guardedImage && guardedModel->isImageLoaded(),
          guardedModel && !preview->image.isNull(),
          guardedModel ? guardedModel->errorString() : QString(),
          guardedModel && guardedModel->isDerivedPreview());
        dialog.setMaskInfo(mask->state.mode != MaskState::Off,
          mask->state.mode == MaskState::Off || bool(mask->opacity), mask->error);
    };
    updateSource();
    connect(model, &FramebufferModel::readinessChanged, &dialog, updateSource);
    connect(model, &QObject::destroyed, &dialog, [&dialog] {
        dialog.setSourceState(false, false);
    });
    if (guardedImage) {
        connect(guardedImage.data(), &QObject::destroyed, &dialog, [&dialog] {
            dialog.setSourceState(false, false);
        });
    }

    connect(
      &dialog,
      &SaveImageDialog::saveRequested,
      &dialog,
      [this, &dialog, guardedModel, guardedImage, updateSource, savedLevel, savedCrop, environment, preview, mask]() {
          updateSource();
          if (!guardedModel || !guardedImage || !guardedModel->isImageLoaded()) return;
          ImageSave::Source source;
          source.activeModel = guardedModel.data();
          source.sourceImage = guardedImage.data();
          source.resolutionLevel = savedLevel;
          source.activeCrop = savedCrop;
          source.environment = environment;
          source.preview = preview;
          source.mask = mask;
          ImageSave::Options options    = dialog.options();
          if (options.target == ImageSave::TargetPreview && preview->image.isNull())
              return;
          ImageSave::Result  saveResult = ImageSave::save(source, options);

          if (saveResult.status == ImageSave::StatusConflict) {
              options.conflict = conflictChoice(this, saveResult.paths);
              updateSource();
              if (!guardedModel || !guardedImage || !guardedModel->isImageLoaded()) return;
              if (options.target == ImageSave::TargetPreview && preview->image.isNull())
                  return;
              saveResult       = ImageSave::save(source, options);
          }

          const bool saved = saveResult.status == ImageSave::StatusSaved;
          dialog.setStatus(saveResult.message, !saved);

          if (saved && !saveResult.paths.isEmpty()) {
              m_currentOpenedFolder
                = QFileInfo(saveResult.paths.front()).absolutePath();
          }
      });

    dialog.exec();
}


void MainWindow::on_action_Quit_triggered()
{
    close();
}


void MainWindow::on_action_CopyImage_triggered()
{
    copyActiveImage(false);
}


void MainWindow::on_action_CopyImageFullResolution_triggered()
{
    copyActiveImage(true);
}


void MainWindow::closeEvent(QCloseEvent* event)
{
    finishMaskEditing();
    finishCropEditing();
    leaveMinimalView();
    writeSettings();
    event->accept();
}


void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::ScreenChangeInternal || event->type() == QEvent::WindowStateChange)
        queueHdrAvailabilityProbe();

    if (event->type() == QEvent::WindowStateChange) {
        if (m_minimalView && !m_switchingMinimalView && !isMinimized()) {
            if (isMaximized() || isFullScreen()) showNormal();
            resizeMinimalView(m_minimalPage->view()->viewState().zoom);
        }
        updateTitleBarButtons();
        updateWindowFrame();
    }
}


void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    updateWindowFrame();
}

void MainWindow::moveEvent(QMoveEvent* event)
{
    QMainWindow::moveEvent(event);
    queueHdrAvailabilityProbe();
    if (m_minimalView && !m_switchingMinimalView && !m_resizingMinimalView)
        resizeMinimalView(m_minimalPage->view()->viewState().zoom);
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    queueHdrAvailabilityProbe();
}


bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (handleEmptyOpenClick(watched, event)) return true;

    const bool titleBarTarget
      = watched == m_titleBar || watched == m_windowTitleLabel;

    if (!titleBarTarget) return QMainWindow::eventFilter(watched, event);

    if (event->type() == QEvent::MouseButtonDblClick) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        if (mouseEvent->button() == Qt::LeftButton) {
            toggleMaximized();
            return true;
        }
    }

    if (event->type() == QEvent::MouseButtonPress) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        if (mouseEvent->button() == Qt::LeftButton) {
            m_titleBarDragging = true;
            m_titleDragPosition
              = mouseGlobalPosition(mouseEvent) - frameGeometry().topLeft();
            return true;
        }
    }

    if (event->type() == QEvent::MouseMove && m_titleBarDragging) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        if (!isMaximized()) {
            move(mouseGlobalPosition(mouseEvent) - m_titleDragPosition);
        }

        return true;
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        if (mouseEvent->button() == Qt::LeftButton) {
            m_titleBarDragging = false;
            return true;
        }
    }

    return QMainWindow::eventFilter(watched, event);
}


#ifdef _WIN32
#    if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MainWindow::nativeEvent(
  const QByteArray& eventType, void* message, qintptr* result)
#    else
bool MainWindow::nativeEvent(
  const QByteArray& eventType, void* message, long* result)
#    endif
{
    MSG* msg = static_cast<MSG*>(message);
    if (msg->message == WM_DISPLAYCHANGE || msg->message == WM_SETTINGCHANGE)
        queueHdrAvailabilityProbe();

    if (m_minimalView && msg->message == WM_NCHITTEST) {
        *result = HTCLIENT;
        return true;
    }

    if (msg->message == WM_NCCALCSIZE) {
        // A native maximized window extends beyond the work area for its frame.
        // Keep those margins outside our client area, using native state since
        // Qt's WindowStateChange may not have arrived yet.
        if (IsZoomed(msg->hwnd)) {
            RECT* clientRect = msg->wParam
                                 ? &reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam)->rgrc[0]
                                 : reinterpret_cast<RECT*>(msg->lParam);
            MONITORINFO monitorInfo = {};
            monitorInfo.cbSize = sizeof(monitorInfo);
            const HMONITOR monitor = MonitorFromRect(clientRect, MONITOR_DEFAULTTONEAREST);
            if (GetMonitorInfoW(monitor, &monitorInfo)) {
                clientRect->left = qMax(clientRect->left, monitorInfo.rcWork.left);
                clientRect->top = qMax(clientRect->top, monitorInfo.rcWork.top);
                clientRect->right = qMin(clientRect->right, monitorInfo.rcWork.right);
                clientRect->bottom = qMin(clientRect->bottom, monitorInfo.rcWork.bottom);
            }
        }
        *result = 0;
        return true;
    }

    if (msg->message != WM_NCHITTEST) {
        return QMainWindow::nativeEvent(eventType, message, result);
    }

    RECT windowRect;
    if (!GetWindowRect(msg->hwnd, &windowRect)) {
        return QMainWindow::nativeEvent(eventType, message, result);
    }

    const LONG x = GET_X_LPARAM(msg->lParam);
    const LONG y = GET_Y_LPARAM(msg->lParam);

    const bool insideWindow = x >= windowRect.left && x < windowRect.right
                              && y >= windowRect.top && y < windowRect.bottom;

    if (!insideWindow) {
        return QMainWindow::nativeEvent(eventType, message, result);
    }

    const int resizeHit = windowsResizeHitTest(QPoint(x, y));
    if (resizeHit != HTCLIENT) {
        *result = resizeHit;
        return true;
    }

    // Native messages use physical screen coordinates. Convert to client space
    // before applying Qt's scale, so mixed-DPI and negative screen origins work.
    POINT clientPoint = {x, y};
    if (!ScreenToClient(msg->hwnd, &clientPoint))
        return QMainWindow::nativeEvent(eventType, message, result);
    const qreal dpr = devicePixelRatioF();
    const QPoint pos(static_cast<int>(std::floor(clientPoint.x / dpr)),
                     static_cast<int>(std::floor(clientPoint.y / dpr)));
    const bool onTitleButton
      = containsWindowPoint(m_minimizeButton, this, pos)
        || containsWindowPoint(m_maximizeButton, this, pos)
        || containsWindowPoint(m_closeButton, this, pos);
    if (onTitleButton) {
        *result = HTCLIENT;
        return true;
    }

    if (isTitleBarDragArea(pos)) {
        *result = HTCAPTION;
        return true;
    }

    // The whole custom frame is client space, including maximized/fullscreen
    // edges. Do not let DefWindowProc infer resize borders from WS_THICKFRAME.
    *result = HTCLIENT;
    return true;
}
#endif


void MainWindow::dropEvent(QDropEvent* event)
{
    const QStringList files = localImageFiles(event->mimeData());
    if (files.isEmpty()) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    for (const QString& filename : files)
        open(filename);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (!localImageFiles(event->mimeData()).isEmpty())
        event->acceptProposedAction();
    else
        event->ignore();
}

void MainWindow::writeSettings()
{
    QSettings settings(
      QSettings::IniFormat,
      QSettings::UserScope,
      "afichet",
      "OpenEXR Viewer");

    // A bit hacky...
    QWidget* activeWidget = m_openFileTabs->currentWidget();

    if (activeWidget) {
        ImageFileWidget* widget = (ImageFileWidget*)activeWidget;

        m_currentOpenedFolder     = widget->getOpenedFolder();
        m_splitterImageState      = widget->getSplitterImageState();
        m_inspectorSplitterState = widget->getInspectorSplitterState();
    }

    settings.beginGroup("MainWindow");
    settings.setValue("geometry", saveGeometry());
    settings.setValue("state", saveState());
    settings.setValue("inspectorV1/splitterImage", m_splitterImageState);
    settings.setValue("inspectorV1/splitterDetails", m_inspectorSplitterState);
    settings.setValue("inspectorV1/visible", ui->action_ShowInspector->isChecked());
    settings.setValue("openedFolder", m_currentOpenedFolder);
    settings.setValue("theme", m_currentTheme);
    settings.endGroup();
}


void MainWindow::readSettings()
{
    QSettings settings(
      QSettings::IniFormat,
      QSettings::UserScope,
      "afichet",
      "OpenEXR Viewer");

    settings.beginGroup("MainWindow");
    const QRect defaultGeometry = geometry();
    const bool restored = restoreGeometry(settings.value("geometry").toByteArray());
    QRect startupGeometry = restored ? normalGeometry() : defaultGeometry;
    if (!startupGeometry.isValid()) startupGeometry = defaultGeometry;
    // Capture the saved normal rectangle before clearing all special states;
    // keep the window hidden until main() performs its first show().
    setWindowState(Qt::WindowNoState);
    restoreState(settings.value("state").toByteArray());
    finishMaskEditing();

    m_splitterImageState = settings.value("inspectorV1/splitterImage").toByteArray();
    m_inspectorSplitterState
      = settings.value("inspectorV1/splitterDetails").toByteArray();
    ui->action_ShowInspector->setChecked(settings.value("inspectorV1/visible", false).toBool());

    if (settings.contains("openedFolder")) {
        m_currentOpenedFolder = settings.value("openedFolder").toString();
    } else {
        m_currentOpenedFolder = QDir::homePath();
    }

    applyTheme(settings.value("theme", s_darkTheme).toString());

    settings.endGroup();

    const QRect available = availableScreenGeometry(startupGeometry.center());
    // An exact screen-sized client area can be classified as fullscreen by Qt.
    const QSize maximumNormalSize(
      qMax(1, available.width() - 2), qMax(1, available.height() - 2));
    startupGeometry.setSize(startupGeometry.size().boundedTo(maximumNormalSize));
    startupGeometry.moveLeft(qBound(
      available.left(), startupGeometry.left(),
      available.right() - startupGeometry.width() + 1));
    startupGeometry.moveTop(qBound(
      available.top(), startupGeometry.top(),
      available.bottom() - startupGeometry.height() + 1));
    setGeometry(startupGeometry);
    updateTitleBarButtons();
}


void MainWindow::onTabCloseRequested(int idx)
{
    if (m_openFileTabs->widget(idx) == m_cropDocument.data()) finishCropEditing();
    leaveMinimalView();
    // Saves state in case this is the last opened tab
    auto* widget = qobject_cast<ImageFileWidget*>(m_openFileTabs->widget(idx));
    if (!widget) return;

    m_currentOpenedFolder     = widget->getOpenedFolder();
    m_splitterImageState      = widget->getSplitterImageState();
    m_inspectorSplitterState = widget->getInspectorSplitterState();

    m_openFileTabs->removeTab(idx);
    delete widget;
    updateFileTabPresentation();
    updateShowActions();
}


void MainWindow::on_action_ShowInspector_toggled(bool)
{
    applyPanelVisibilityToAllTabs();
}


void MainWindow::on_action_ModeExposure_triggered()
{
    applyRgbPreviewMode(RGBFramebufferModel::Preview_Exposure);
}


void MainWindow::on_action_ModeToneMapping_triggered()
{
    applyRgbPreviewMode(RGBFramebufferModel::Preview_ToneMapping);
}

void MainWindow::on_action_ModeHDR_triggered()
{
    updateHdrAvailability();
    if (!ui->action_ModeHDR->isEnabled()) {
        // Checkable actions toggle before triggered(), so restore the previous
        // selection if the display changed between the last probe and the click.
        syncPreviewModeActions();
        return;
    }
    applyRgbPreviewMode(RGBFramebufferModel::Preview_HDR);
    for (auto* view : findChildren<GraphicsView*>()) view->retryHdrOutput();
}


void MainWindow::on_action_ModeScalarMapping_triggered()
{
    const auto* document = currentFileWidget();
    if (document && qobject_cast<YFramebufferWidget*>(document->activePreviewWidget())) {
        syncPreviewModeActions();
        return;
    }
    applyRgbPreviewMode(RGBFramebufferModel::Preview_ScalarMapping);
}


void MainWindow::on_action_ThemeLight_triggered()
{
    applyTheme(s_lightTheme);
}


void MainWindow::on_action_ThemeDark_triggered()
{
    applyTheme(s_darkTheme);
}


void MainWindow::on_action_Refresh_triggered()
{
    if (ImageFileWidget* widget = currentFileWidget()) widget->refresh();
}


void MainWindow::onCurrentChanged(int index)
{
    finishMaskEditing();
    finishCropEditing();
    queueHdrAvailabilityProbe();
    if (!m_switchingMinimalView) leaveMinimalView();
    if (index == -1) {
        // deactivate close and refresh functions
        ui->action_Refresh->setEnabled(false);
        ui->action_Close->setEnabled(false);
        updateShowActions();
        updateFileTabPresentation();
        return;
    }

    ui->action_Refresh->setEnabled(
      !currentFileWidget()->isStream()
      && !currentFileWidget()->isRefreshInProgress());
    ui->action_Close->setEnabled(true);

    ImageFileWidget* widget = (ImageFileWidget*)m_openFileTabs->currentWidget();

    m_currentOpenedFolder     = widget->getOpenedFolder();
    m_splitterImageState      = widget->getSplitterImageState();
    m_inspectorSplitterState = widget->getInspectorSplitterState();

    updateShowActions();
    updateFileTabPresentation();
}

void MainWindow::on_action_About_triggered()
{
    About about_window(this);
    about_window.exec();
}


void MainWindow::on_action_Close_triggered()
{
    onTabCloseRequested(m_openFileTabs->currentIndex());
}


void MainWindow::toggleMaximized()
{
    if (isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }

    updateTitleBarButtons();
    updateWindowFrame();
}
