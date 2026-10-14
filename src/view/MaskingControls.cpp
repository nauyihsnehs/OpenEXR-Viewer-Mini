#include "MaskingControls.h"
#include "ComboBoxBehavior.h"
#include "GraphicsView.h"
#include "ImageFileWidget.h"
#include "ScientificDoubleSpinBox.h"
#include "WorkspaceWidgets.h"
#include <QAction>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QSignalBlocker>
#include <QTimer>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QToolButton>
#include <QScrollArea>

MaskingControls::MaskingControls(QWidget* parent) : QWidget(parent)
{
    setObjectName("maskingControls");
    setAccessibleName(tr("Mask"));
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto* items = new QVBoxLayout(this);
    auto* row = new QHBoxLayout;
    row->setSpacing(6);
    items->addLayout(row);
    const auto button = [this, row](const QString& text) {
        auto* action = new QAction(text, this);
        auto* control = new QToolButton(this);
        control->setAutoRaise(true);
        control->setToolButtonStyle(Qt::ToolButtonTextOnly);
        control->setDefaultAction(action);
        row->addWidget(control);
        return action;
    };
    m_load = button(tr("Load Mask"));
    m_pick = button(tr("Pick Transparent Color"));
    m_pick->setCheckable(true);
    auto* toleranceLabel = new QLabel(tr("Tolerance"), this);
    m_tolerance = new ScientificDoubleSpinBox(this);
    m_tolerance->setObjectName("maskTolerance");
    m_tolerance->setAccessibleName(tr("Color tolerance"));
    m_tolerance->setToolbarCompact(true);
    m_tolerance->setMinimum(0.);
    toleranceLabel->setBuddy(m_tolerance);
    toleranceLabel->setToolTip(tr("Absolute difference in linear RGB or the source scalar value. Zero matches exactly."));
    row->addWidget(toleranceLabel);
    row->addWidget(m_tolerance);
    m_invert = button(tr("Invert"));
    m_invert->setCheckable(true);
    m_clear = button(tr("Clear"));
    auto* done = button(tr("Done"));
    m_load->setToolTip(tr("Load or replace a PNG/EXR mask with the same aspect ratio."));
    m_pick->setToolTip(tr("Click an image pixel to make matching values transparent. Esc or right-click cancels."));
    m_clear->setToolTip(tr("Remove masking from this file."));
    done->setToolTip(tr("Close these controls and keep the applied mask."));
    m_part = new QComboBox(this);
    m_part->setAccessibleName(tr("Mask Part"));
    m_part->setMaximumWidth(150);
    row->addWidget(m_part);
    m_channel = new QComboBox(this);
    m_channel->setAccessibleName(tr("Mask channel"));
    m_channel->setMaximumWidth(120);
    row->addWidget(m_channel);
    m_status = new QLabel(this);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setContentsMargins(6, 0, 6, 0);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(0);
    row->addWidget(m_status, 1);
    wrapPreviewControls(items);
    items->setContentsMargins(0, 0, 0, 0);
    findChild<QScrollArea*>()->setObjectName("maskControlsScroll");
    connect(m_load, &QAction::triggered, this, &MaskingControls::browse);
    connect(m_pick, &QAction::triggered, this, [this] {
        if (!m_view) return;
        if (picking()) cancelPicking();
        else {
            m_pickPending = true;
            const auto document = m_document;
            const auto view = m_view;
            QTimer::singleShot(0, this, [this, document, view] {
                const bool requested = m_pickPending;
                m_pickPending = false;
                if (requested && !isHidden() && document && document == m_document && view && view == m_view)
                    view->beginMaskPicking();
                sync();
            });
        }
        sync();
    });
    connect(m_tolerance, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double tolerance) {
        if (!m_document) return;
        auto state = m_document->maskState();
        if (state.tolerance == tolerance) return;
        cancelPicking();
        state.tolerance = tolerance;
        m_document->setMaskState(state);
    });
    connect(m_invert, &QAction::triggered, this, [this](bool inverted) {
        cancelPicking();
        if (!m_document) return;
        auto state = m_document->maskState();
        state.inverted = inverted;
        m_document->setMaskState(state);
    });
    connect(m_clear, &QAction::triggered, this, [this] {
        cancelPicking();
        if (m_document) m_document->setMaskState({});
    });
    connect(done, &QAction::triggered, this, &MaskingControls::finished);
    connect(m_part, QOverload<int>::of(&QComboBox::activated), this, [this](int part) {
        if (!m_document) return;
        const auto file = m_document->maskFileSelection();
        if (file) { cancelPicking(); m_document->loadMaskFile(file->path, part); }
    });
    connect(m_channel, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        if (!m_document) return;
        const auto file = m_document->maskFileSelection();
        if (file) { cancelPicking(); m_document->loadMaskFile(file->path, file->part, m_channel->itemText(index)); }
    });
    applyComboBoxBehavior(this);
    sync();
    hide();
}

void MaskingControls::setContext(ImageFileWidget* document, GraphicsView* view)
{
    if (m_document == document && m_view == view) { sync(); return; }
    m_pickPending = false;
    if (m_view) {
        disconnect(m_view, nullptr, this, nullptr);
        m_view->endMaskPicking();
    }
    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
        m_document->cancelMaskLoad();
    }
    m_document = document;
    m_view = view;
    if (document) {
        connect(document, &ImageFileWidget::maskChanged, this, &MaskingControls::sync);
        connect(document, &ImageFileWidget::maskLoadChanged, this, &MaskingControls::sync);
        connect(document, &ImageFileWidget::activeFramebufferChanged, this, [this] { cancelPicking(); sync(); });
        connect(document, &ImageFileWidget::previewGeometryAboutToChange, this, &MaskingControls::cancelPicking);
        connect(document, &ImageFileWidget::refreshInProgressChanged, this, [this] { cancelPicking(); sync(); });
        connect(document, &QObject::destroyed, this, [this] { setContext(nullptr, nullptr); });
    }
    if (view) {
        connect(view, &GraphicsView::maskPickingChanged, this, [this] { sync(); emit interactionChanged(); });
        connect(view, &GraphicsView::maskPixelPicked, this, [this](int x, int y) {
            if (!m_document || !m_view) return;
            const auto* model = m_view->framebufferModel();
            cancelPicking();
            m_document->pickMaskColor(model, x, y);
        });
        connect(view, &QObject::destroyed, this, [this] { m_view.clear(); sync(); });
    }
    sync();
}

bool MaskingControls::picking() const { return m_pickPending || (m_view && m_view->maskPicking()); }

void MaskingControls::cancelPicking()
{
    m_pickPending = false;
    if (m_view) m_view->endMaskPicking();
    sync();
}

void MaskingControls::closeControls()
{
    cancelPicking();
    if (m_document) m_document->cancelMaskLoad();
    hide();
}

void MaskingControls::hideEvent(QHideEvent* event)
{
    if (isHidden()) {
        cancelPicking();
        if (m_document) m_document->cancelMaskLoad();
        emit interactionChanged();
    }
    QWidget::hideEvent(event);
}

void MaskingControls::browse()
{
    if (!m_document) return;
    cancelPicking();
    const auto document = m_document;
    const auto file = document->maskFileSelection();
    const QString path = QFileDialog::getOpenFileName(this, tr("Load Mask"),
      file ? file->path : document->getOpenedFolder(), tr("Masks (*.png *.exr *.PNG *.EXR)"));
    if (document && document == m_document && !isHidden() && !path.isEmpty()) document->loadMaskFile(path);
}

void MaskingControls::sync()
{
    const auto* model = m_document ? m_document->activeFramebufferModel() : nullptr;
    const bool available = model && m_document->isDocumentReady() && !m_document->isRefreshInProgress();
    const bool loading = m_document && m_document->isMaskLoading();
    const auto state = m_document ? m_document->maskState() : MaskState();
    m_load->setEnabled(available);
    m_pick->setEnabled(available && m_view && model == m_view->framebufferModel() && model->isFullPreviewReady() && !loading);
    m_pick->setChecked(picking());
    m_tolerance->setEnabled(available && !loading && state.mode != MaskState::File);
    if (m_tolerance->value() != state.tolerance) {
        const QSignalBlocker blocker(m_tolerance);
        m_tolerance->setValue(state.tolerance);
    }
    m_invert->setEnabled(available && state.mode != MaskState::Off);
    m_invert->setChecked(state.inverted);
    const auto file = m_document ? m_document->maskFileSelection() : nullptr;
    m_clear->setEnabled(available && (state.mode != MaskState::Off || state.tolerance != 0. || file || loading
      || !m_document->maskLoadStatus().isEmpty()));
    if (file != m_displayedFile) {
        m_displayedFile = file;
        const QSignalBlocker partBlock(m_part), channelBlock(m_channel);
        m_part->clear(); m_channel->clear();
        if (file) {
            m_part->addItems(file->parts); m_part->setCurrentIndex(file->part);
            m_channel->addItems(file->channels); m_channel->setCurrentText(file->channel);
        }
    }
    const bool fileOptions = file && (state.mode == MaskState::File || !m_document->maskLoadStatus().isEmpty());
    m_part->setVisible(fileOptions && file->parts.size() > 1);
    m_channel->setVisible(fileOptions && file->channels.size() > 1);
    m_part->setEnabled(available && !loading);
    m_channel->setEnabled(available && !loading);
    QString text = m_document ? m_document->maskLoadStatus() : QString();
    if (text.isEmpty() && model) text = model->maskError();
    if (picking()) text = tr("Click a pixel · Esc cancels");
    if (text.isEmpty()) {
        if (state.mode == MaskState::File && state.file)
            text = QFileInfo(state.file->path).fileName();
        else if (state.mode == MaskState::ColorKey) {
            const auto number = [](float value) { return QString::number(double(value), 'g', 6); };
            text = model && model->rawPixelStride() == 1 ? tr("Value %1").arg(number(state.scalar))
              : tr("RGB (%1, %2, %3)").arg(number(state.color[0]), number(state.color[1]), number(state.color[2]));
        } else text = tr("No mask");
    }
    m_status->setText(text);
    m_status->setToolTip(text + (file ? tr("\n%1\n%2 × %3 · %4").arg(file->path)
      .arg(file->displaySize.width()).arg(file->displaySize.height()).arg(file->channel) : QString()));
}
