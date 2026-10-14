/**
 * Copyright (c) 2021 - 2023 Alban Fichet <alban dot fichet at gmx dot fr>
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

#include "ImageFileWidget.h"
#include "LoadProgressWidget.h"
#include <QtConcurrent/QtConcurrentRun>
#include <util/ResolutionLevels.h>
#include "ResolutionLevelWidget.h"
#include "InspectorWidget.h"
#include <util/PreviewImage.h>

#include <QAbstractItemModel>
#include <QEvent>
#include <QFileInfo>
#include <QList>
#include <QVBoxLayout>
#include <QDir>
#include <QDataStream>
#include <QIODevice>
#include <QMdiSubWindow>
#include <QMessageBox>
#include <QMouseEvent>
#include <QString>
#include <QStringList>
#include <QTabBar>
#include <QTimer>
#include <QToolTip>
#include <QApplication>
#include <QScrollArea>
#include <QScrollBar>

#include <model/OpenEXRImage.h>
#include <model/attribute/LayerItem.h>
#include <model/attribute/LayerModel.h>
#include <model/framebuffer/FramebufferModel.h>

#include <OpenEXR/ImfHeader.h>

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <vector>

#include "GraphicsView.h"
#include "FramebufferInfo.h"
#include "PixelReadoutLabel.h"
#include <QPointer>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include "RGBFramebufferWidget.h"
#include "YFramebufferWidget.h"

static void setSubWindowFrameVisible(QMdiSubWindow* subWindow, bool visible)
{
    if (!subWindow) return;

    Qt::WindowFlags flags   = subWindow->windowFlags();
    Qt::WindowFlags updated = flags;

    if (visible) {
        updated &= ~Qt::FramelessWindowHint;
    } else {
        updated |= Qt::FramelessWindowHint;
    }

    if (flags == updated) return;

    subWindow->setWindowFlags(updated);
}


static QString cleanLayerTitle(QString title)
{
    title = title.trimmed();

    const QString prefix      = "Layer:";
    const int     prefixIndex = title.indexOf(prefix);
    if (prefixIndex >= 0) title.remove(prefixIndex, prefix.size());

    return title.simplified();
}


static QString pixelTypeName(Imf::PixelType type)
{
    switch (type) {
        case Imf::PixelType::UINT:
            return "uint32";
        case Imf::PixelType::HALF:
            return "half";
        case Imf::PixelType::FLOAT:
            return "float";
        default:
            return "unknown";
    }
}


static void
collectPixelTypes(const LayerItem* item, std::vector<Imf::PixelType>& types)
{
    if (!item) return;

    Imf::PixelType type = item->getPixelType();

    if (type != Imf::PixelType::NUM_PIXELTYPES) {
        types.push_back(type);
        return;
    }

    for (LayerItem* child : item->children()) {
        collectPixelTypes(child, types);
    }
}


static QString pixelTypeName(const LayerItem* item)
{
    std::vector<Imf::PixelType> types;
    collectPixelTypes(item, types);

    if (types.empty()) return "unknown";

    const Imf::PixelType firstType = types.front();

    for (Imf::PixelType type : types) {
        if (type != firstType) return "mixed";
    }

    return pixelTypeName(firstType);
}


static QString compressionShortName(Imf::Compression compression)
{
    switch (compression) {
        case Imf::Compression::NO_COMPRESSION:
            return "No compression";
        case Imf::Compression::RLE_COMPRESSION:
            return "RLE";
        case Imf::Compression::ZIPS_COMPRESSION:
            return "ZIPS";
        case Imf::Compression::ZIP_COMPRESSION:
            return "ZIP";
        case Imf::Compression::PIZ_COMPRESSION:
            return "PIZ";
        case Imf::Compression::PXR24_COMPRESSION:
            return "PXR24";
        case Imf::Compression::B44_COMPRESSION:
            return "B44";
        case Imf::Compression::B44A_COMPRESSION:
            return "B44A";
        case Imf::Compression::DWAA_COMPRESSION:
            return "DWAA";
        case Imf::Compression::DWAB_COMPRESSION:
            return "DWAB";
        default:
            return QString("unknown compression type: %1")
              .arg(static_cast<int>(compression));
    }
}


static QString compressionDescription(Imf::Compression compression)
{
    switch (compression) {
        case Imf::Compression::NO_COMPRESSION:
            return "No compression";
        case Imf::Compression::RLE_COMPRESSION:
            return "RLE (lossless - run length encoding)";
        case Imf::Compression::ZIPS_COMPRESSION:
            return "ZIPS (lossless - zlib compression, one scan line at a "
                   "time)";
        case Imf::Compression::ZIP_COMPRESSION:
            return "ZIP (lossless - zlib compression, in blocks of 16 scan "
                   "lines)";
        case Imf::Compression::PIZ_COMPRESSION:
            return "PIZ (lossless - piz-based wavelet compression)";
        case Imf::Compression::PXR24_COMPRESSION:
            return "PXR24 (lossy - 24-bit float compression)";
        case Imf::Compression::B44_COMPRESSION:
            return "B44 (lossy - 4-by-4 pixel block compression)";
        case Imf::Compression::B44A_COMPRESSION:
            return "B44A (lossy - 4-by-4 pixel block compression)";
        case Imf::Compression::DWAA_COMPRESSION:
            return "DWAA (lossy - DCT based compression, in blocks of 32 "
                   "scanlines)";
        case Imf::Compression::DWAB_COMPRESSION:
            return "DWAB (lossy - DCT based compression, in blocks of 256 "
                   "scanlines)";
        default:
            return QString("unknown compression type: %1")
              .arg(static_cast<int>(compression));
    }
}


struct ImageFileWidget::PreparedPreview {
    QWidget*          widget = nullptr;
    FramebufferModel* model  = nullptr;
    QString           key;
    QString           title;
    QString           pixelType;
    QString           compressionShort;
    QString           compression;
    QStringList       stereoKeys;
    bool stateApplied = false;
};

struct ImageFileWidget::SavedPreview {
    QString                 key;
    PreviewState            preview;
    GraphicsView::ViewState view;
    QStringList             stereoKeys;
    QRectF canvas;
};

struct ImageFileWidget::SavedDocument {
    std::vector<SavedPreview> previews;
    QString                   activeKey;
    StereoMode                stereoMode = StereoDefault;
    ResolutionLevel level;
};

struct ImageFileWidget::RefreshTransaction {
    ~RefreshTransaction() { for (auto& preview : prepared) delete preview.widget; }
    std::unique_ptr<OpenEXRImage> image; // Empty when changing levels on the current source.
    SavedDocument saved;
    std::vector<PreparedPreview> prepared;
    std::vector<ResolutionLevel> levels;
};

template<typename Widget, typename Model>
void configureFramebuffer(
  Widget* widget, Model* model, ImageFileWidget* receiver)
{
    QObject::connect(
      model,
      SIGNAL(loadFailed(QString)),
      receiver,
      SLOT(onLoadFailed(QString)));
    QObject::connect(
      model,
      SIGNAL(imageLoaded()),
      receiver,
      SIGNAL(activeFramebufferChanged()));
    QObject::connect(
      widget,
      SIGNAL(openFileOnDropEvent(QString)),
      receiver,
      SLOT(onOpenFileDropEvent(QString)));
    QObject::connect(
      widget,
      SIGNAL(fileInfoHoverRequested(QWidget*, QPoint)),
      receiver,
      SLOT(onFileInfoHoverRequested(QWidget*, QPoint)));
    QObject::connect(
      widget,
      SIGNAL(fileInfoHoverLeft()),
      receiver,
      SLOT(onFileInfoHoverLeft()));

    QObject::connect(
      model,
      &FramebufferModel::readinessChanged,
      receiver,
      &ImageFileWidget::activeFramebufferChanged);
    QObject::connect(widget, &Widget::minimalViewRequested,
                     receiver, &ImageFileWidget::minimalViewRequested);
    widget->setModel(model);
}


ImageFileWidget::ImageFileWidget(const QString& filename, QWidget* parent, bool asynchronous)
  : QWidget(parent)
  , m_img(nullptr)
  , m_openedFolder(QDir::homePath())
  , m_rgbPreviewMode(RGBFramebufferModel::Preview_Exposure)
  , m_isStream(false)
{
    setupLayout();

    // Open the file
    if (asynchronous) {
        m_openedFilename = filename;
        m_openedFolder = QFileInfo(filename).absolutePath();
        startInputOpen(false, {});
    } else open(filename);
}


ImageFileWidget::ImageFileWidget(std::istream& stream, QWidget* parent)
  : QWidget(parent)
  , m_img(nullptr)
  , m_openedFolder(QDir::homePath())
  , m_rgbPreviewMode(RGBFramebufferModel::Preview_Exposure)
  , m_isStream(true)
{
    setupLayout();


    // Open the file
    open(stream);
}


ImageFileWidget::~ImageFileWidget()
{
    cancelMaskLoad();
    cancelInputOpen();
    m_refresh.reset();
    disconnect(m_mdiArea, nullptr, this, nullptr);
    clearImage();
}


bool ImageFileWidget::isDocumentReady() const
{
    return m_documentState == DocumentReady;
}


bool ImageFileWidget::hasDocumentLoadFailed() const
{
    return m_documentState == DocumentFailed;
}


bool ImageFileWidget::isRefreshInProgress() const
{
    return bool(m_refresh);
}

bool ImageFileWidget::loadingProgress(LoadProgress::Snapshot& snapshot) const
{
    if (m_opening && m_openProgress) {
        snapshot = m_openProgress->snapshot();
        return true;
    }
    const FramebufferModel* model = nullptr;
    if (m_refresh) {
        for (const auto& preview : m_refresh->prepared)
            if (!preview.model->isPreviewReady()) { model = preview.model; break; }
    } else if (m_documentState == DocumentPending) model = m_initialPreview;
    else if (m_pendingStereo) model = m_pendingStereo->model;
    else model = activeFramebufferModel();
    if (!model || model->isPreviewReady() || !model->errorString().isEmpty()) return false;
    const auto progress = model->loadProgress();
    if (!progress) return false;
    snapshot = progress->snapshot();
    return true;
}

void ImageFileWidget::cancelInputOpen()
{
    ++m_inputGeneration;
    if (m_openCancel) m_openCancel->store(true);
    if (m_openProgress) m_openProgress->stop();
    m_opening = false;
    m_openProgress.reset();
}

void ImageFileWidget::startInputOpen(bool reopen, ResolutionLevel level)
{
    cancelInputOpen();
    m_openError.clear();
    m_opening = true;
    const unsigned generation = m_inputGeneration;
    const unsigned preparation = m_preparationGeneration;
    m_openCancel = std::make_shared<std::atomic_bool>(false);
    m_openProgress = std::make_shared<LoadProgress>(generation);
    struct InputResult { std::shared_ptr<ExrInput> input; QString error; };
    auto* watcher = new QFutureWatcher<InputResult>(this);
    connect(watcher, &QFutureWatcher<InputResult>::finished, this,
      [this, watcher, generation, preparation, reopen, level] {
        const auto result = watcher->result();
        watcher->deleteLater();
        if (generation != m_inputGeneration || preparation != m_preparationGeneration) return;
        m_opening = false;
        m_openProgress->stop();
        try {
            if (!result.error.isEmpty()) throw std::runtime_error(result.error.toStdString());
            if (!result.input) return;
            if (reopen) prepareDocument(level, true, result.input);
            else {
                m_img = new OpenEXRImage(m_openedFilename, result.input, this);
                afterOpen();
            }
        } catch (const std::exception& error) {
            if (reopen) abortRefresh(QString::fromUtf8(error.what()));
            else onLoadFailed(QString::fromUtf8(error.what()));
        }
      });
    const QString filename = m_openedFilename;
    const auto cancel = m_openCancel;
    watcher->setFuture(QtConcurrent::run(imageLoadPool(), [filename, cancel] {
        InputResult result;
        try {
            if (!cancel->load()) result.input = OpenEXRImage::prepareInput(filename, cancel);
            if (cancel->load()) result.input.reset();
        } catch (const std::exception& error) {
            result.error = QString::fromUtf8(error.what());
        } catch (...) { result.error = QObject::tr("Unable to open image."); }
        return result;
    }));
    emit activeFramebufferChanged();
}


void ImageFileWidget::clearImage(bool keepSource)
{
    cancelStereoPreview();
    if (m_initialPrepared) {
        delete m_initialPrepared->widget;
        m_initialPrepared->widget = nullptr;
        m_initialPrepared.reset();
        m_initialPreview.clear();
    }
    const QSignalBlocker        blockActivation(m_mdiArea);
    const QList<QMdiSubWindow*> windows = m_mdiArea->subWindowList();

    for (QMdiSubWindow* window : windows) {
        disconnect(window, nullptr, this, nullptr);
        m_mdiArea->removeSubWindow(window);
        delete window;
    }

    m_inspector->setDocument(nullptr);

    if (!keepSource) {
        delete m_img;
        m_img = nullptr;
    }
    m_previewOrder.clear();
}



QString ImageFileWidget::layerKey(const LayerItem* item)
{
    return LayerModel::previewKey(item);
}


ImageFileWidget::SavedDocument ImageFileWidget::captureDocumentState() const
{
    SavedDocument state;
    state.stereoMode = m_stereoMode;
    state.level = m_resolutionLevel;
    const QMdiSubWindow* active = m_mdiArea->activeSubWindow();
    state.activeKey
      = active ? active->property("layerKey").toString() : QString();
    auto windows = m_mdiArea->subWindowList();
    std::stable_sort(
      windows.begin(),
      windows.end(),
      [this](QMdiSubWindow* a, QMdiSubWindow* b) {
          return m_previewOrder.indexOf(a->property("layerKey").toString())
                 < m_previewOrder.indexOf(b->property("layerKey").toString());
      });
    for (auto* window : windows) {
        SavedPreview preview;
        preview.key = window->property("layerKey").toString();
        preview.stereoKeys = window->property("stereoKeys").toStringList();
        if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(window->widget()))
            preview.preview = rgb->previewState();
        if (
          auto* scalar
          = qobject_cast<YFramebufferWidget*>(window->widget()))
            preview.preview = scalar->previewState();
        if (auto* view = window->findChild<GraphicsView*>())
            preview.view = view->viewState();
        const auto* model = framebufferModel(window);
        if (model && model->isImageLoaded())
            preview.canvas = PreviewImage::Geometry(*model).sceneWindow();
        state.previews.push_back(preview);
    }
    return state;
}


void ImageFileWidget::restorePreview(
  QWidget* widget, const SavedPreview& state) const
{
    if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(widget))
        rgb->restorePreviewState(state.preview);
    if (auto* scalar = qobject_cast<YFramebufferWidget*>(widget))
        scalar->restorePreviewState(state.preview);
    if (auto* view = widget->findChild<GraphicsView*>())
        view->restoreViewState(state.view);
}


void ImageFileWidget::refresh()
{
    if (m_isStream || m_documentState != DocumentReady) return;
    prepareDocument(m_resolutionLevel, true);
}

void ImageFileWidget::setCropRect(const QRect& crop)
{
    if (isRefreshInProgress()) return;
    const QRect next = crop.isEmpty() ? QRect() : crop;
    if (m_cropRect == next) return;
    m_cropRect = next;
    for (auto* window : m_mdiArea->subWindowList()) {
        auto* model = const_cast<FramebufferModel*>(framebufferModel(window));
        if (model) model->setPreviewCrop(next);
    }
    if (m_pendingStereo) m_pendingStereo->model->setPreviewCrop(next);
    emit cropChanged();
}

void ImageFileWidget::setMaskState(const MaskState& state)
{
    if (!isDocumentReady() || isRefreshInProgress()) return;
    cancelMaskLoad();
    m_maskState = state;
    for (auto* window : m_mdiArea->subWindowList()) {
        auto* model = const_cast<FramebufferModel*>(framebufferModel(window));
        if (model) model->setMaskState(state);
    }
    if (m_pendingStereo) m_pendingStereo->model->setMaskState(state);
    emit maskChanged();
}

void ImageFileWidget::cancelMaskLoad()
{
    ++m_maskGeneration;
    if (m_maskCancel) m_maskCancel->store(true);
    const bool changed = m_maskCancel || m_maskCandidate || !m_maskLoadStatus.isEmpty();
    m_maskCancel.reset();
    m_maskCandidate.reset();
    m_maskLoadStatus.clear();
    if (changed) emit maskLoadChanged();
}

void ImageFileWidget::loadMaskFile(const QString& path, int part, const QString& channel)
{
    if (!isDocumentReady() || isRefreshInProgress() || path.isEmpty()) return;
    cancelMaskLoad();
    const unsigned generation = m_maskGeneration;
    m_maskCancel = std::make_shared<std::atomic_bool>(false);
    const auto cancel = m_maskCancel;
    m_maskLoadStatus = tr("Loading mask…");
    emit maskLoadChanged();
    auto* watcher = new QFutureWatcher<Masking::LoadResult>(this);
    connect(watcher, &QFutureWatcher<Masking::LoadResult>::finished, this, [this, watcher, generation] {
        const auto result = watcher->result();
        watcher->deleteLater();
        if (generation != m_maskGeneration) return;
        m_maskCancel.reset();
        if (!isDocumentReady() || isRefreshInProgress()) { cancelMaskLoad(); return; }
        m_maskCandidate = result.file ? result.file : result.candidate;
        m_maskLoadStatus = result.error;
        if (result.file) {
            auto state = m_maskState;
            state.file = result.file;
            state.mode = MaskState::File;
            state.inverted = false;
            const auto* model = activeFramebufferModel();
            m_maskLoadStatus = Masking::unavailable(state, model ? model->maskReferenceSize() : QSize());
            if (m_maskLoadStatus.isEmpty()) { setMaskState(state); return; }
        }
        if (m_maskLoadStatus.isEmpty()) m_maskLoadStatus = tr("Unable to load mask.");
        m_maskLoadStatus = tr("Mask unchanged: %1").arg(m_maskLoadStatus);
        emit maskLoadChanged();
    });
    watcher->setFuture(QtConcurrent::run(imageLoadPool(), [path, part, channel, cancel] {
        return Masking::load(path, part, channel, cancel);
    }));
}

bool ImageFileWidget::pickMaskColor(const FramebufferModel* model, int x, int y)
{
    if (!model || model != activeFramebufferModel() || isRefreshInProgress()) return false;
    const auto sample = model->maskSample(x, y);
    if (!sample.valid) return false;
    auto state = m_maskState;
    state.mode = MaskState::ColorKey;
    state.inverted = false;
    if (sample.scalar) state.scalar = sample.values[0];
    else state.color = sample.values;
    setMaskState(state);
    return true;
}

ResolutionLevel ImageFileWidget::requestedResolutionLevel() const
{
    return m_refresh ? m_refresh->saved.level : m_resolutionLevel;
}

bool ImageFileWidget::hasRipmapLevels() const
{
    if (!m_img) return false;
    for (int part = 0; part < m_img->parts(); ++part) {
        const auto& header = m_img->header(part);
        if (header.hasTileDescription() && header.tileDescription().mode == Imf::RIPMAP_LEVELS)
            return true;
    }
    return false;
}

QString ImageFileWidget::resolutionLevelLabel(ResolutionLevel level) const
{
    if (!m_img) return {};
    const LayerItem* item = nullptr;
    const auto index = activeLayerIndex();
    if (index.isValid()) item = static_cast<LayerItem*>(index.internalPointer());
    if (!item) item = m_img->getLayerModel()->defaultDisplayLayer();
    if (!item) return {};
    const auto& header = m_img->header(item->getPart());
    const auto window = ResolutionLevels::displayWindow(header, level);
    return tr("Level %1 — %2 × %3").arg(QString::fromStdString(level.toString()))
      .arg(int64_t(window.max.x) - window.min.x + 1)
      .arg(int64_t(window.max.y) - window.min.y + 1);
}

void ImageFileWidget::setResolutionLevel(ResolutionLevel level)
{
    if (!isDocumentReady() || !std::binary_search(m_resolutionLevels.begin(), m_resolutionLevels.end(), level)) return;
    if (level == m_resolutionLevel) {
        ++m_preparationGeneration;
        cancelInputOpen();
        m_refresh.reset();
        emit refreshInProgressChanged(false);
        return;
    }
    prepareDocument(level, false);
}

void ImageFileWidget::prepareDocument(ResolutionLevel level, bool reopen, std::shared_ptr<ExrInput> input)
{
    cancelMaskLoad();
    emit previewGeometryAboutToChange();
    cancelInputOpen();
    for (auto* model : findChildren<FramebufferModel*>()) model->endProjectionInteraction();
    cancelStereoPreview();
    const unsigned generation = ++m_preparationGeneration;
    m_refresh.reset();
    std::unique_ptr<RefreshTransaction> transaction(new RefreshTransaction);
    try {
        if (reopen && !input) {
            transaction->saved = captureDocumentState();
            transaction->saved.level = level;
            m_refresh = std::move(transaction);
            startInputOpen(true, level);
            emit refreshInProgressChanged(true);
            return;
        }
        if (reopen) transaction->image.reset(new OpenEXRImage(m_openedFilename, std::move(input), nullptr));
        auto* source = reopen ? transaction->image.get() : m_img;
        transaction->levels = ResolutionLevels::commonLevels(source->sharedEXR());
        if (!std::binary_search(transaction->levels.begin(), transaction->levels.end(), level))
            throw std::runtime_error("The selected resolution level is no longer available; previous previews retained.");
        transaction->saved = captureDocumentState();
        transaction->saved.level = level;
        const auto mode = transaction->saved.stereoMode;
        if (mode == StereoLeft || mode == StereoRight) {
            const int eye = mode == StereoLeft ? 0 : 1;
            const auto oldPair = m_img->getLayerModel()->stereoLayers(m_resolutionLevel);
            const auto newPair = source->getLayerModel()->stereoLayers(level);
            if (!oldPair.eyes[eye] || !newPair.eyes[eye]
                || layerKey(oldPair.eyes[eye]) != layerKey(newPair.eyes[eye]))
                throw std::runtime_error("The selected stereo eye is no longer available; previous previews retained.");
        }
        for (const auto& state : transaction->saved.previews) {
            if (!state.stereoKeys.isEmpty()) {
                const auto pair = source->getLayerModel()->stereoLayers(level);
                if (!pair.anaglyphError.isEmpty()) throw std::runtime_error(pair.anaglyphError.toStdString());
                if (QStringList({layerKey(pair.eyes[0]), layerKey(pair.eyes[1])}) != state.stereoKeys)
                    throw std::runtime_error("The stereo pair has changed; previous previews retained.");
                transaction->prepared.push_back(createStereoPreview(source, level));
            } else {
                const auto index = findLayerIndexByKey(source->getLayerModel(), {}, state.key);
                if (!index.isValid()) throw std::runtime_error("An open source layer is no longer available; previous previews retained.");
                transaction->prepared.push_back(createPreview(static_cast<LayerItem*>(index.internalPointer()), source, level));
            }
        }
    } catch (const std::exception& error) {
        transaction.reset();
        emit refreshInProgressChanged(false);
        showLoadError(QString::fromUtf8(error.what()));
        return;
    }
    m_refresh = std::move(transaction);
    for (size_t i = 0; i < m_refresh->prepared.size(); ++i) {
        auto* model = m_refresh->prepared[i].model;
        connect(model, &FramebufferModel::imageLoaded, this, [this, generation, i] {
            if (!m_refresh || generation != m_preparationGeneration) return;
            auto& preview = m_refresh->prepared[i];
            auto state = m_refresh->saved.previews[i];
            auto canvas = PreviewImage::Geometry(*preview.model).sceneWindow();
            const auto environment = preview.model->projectionSnapshot();
            const auto projection = EnvironmentProjection::resolve(state.preview.projection, *environment.source);
            if (preview.model->environmentSource().available() && projection.type != preview.model->rawEnvmap())
                canvas = QRectF(QPointF(), EnvironmentProjection::defaultSize(*environment.source, projection.type));
            if (!state.view.fit && !state.canvas.isEmpty()) {
                const QPointF relative((state.view.center.x() - state.canvas.x()) / state.canvas.width(),
                                       (state.view.center.y() - state.canvas.y()) / state.canvas.height());
                state.view.center = canvas.topLeft() + QPointF(relative.x() * canvas.width(), relative.y() * canvas.height());
            }
            m_refresh->saved.previews[i].view = state.view;
            restorePreview(preview.widget, state);
            preview.stateApplied = true;
        });
        connect(model, &FramebufferModel::imageChanged, this, [this, generation] {
            if (!m_refresh || generation != m_preparationGeneration) return;
            for (const auto& preview : m_refresh->prepared)
                if (!preview.stateApplied || !preview.model->isPreviewReady()) return;
            // Leave the emitting model's signal stack before replacing widgets.
            QTimer::singleShot(0, this, [this, generation] {
                if (!m_refresh || generation != m_preparationGeneration) return;
                for (const auto& preview : m_refresh->prepared)
                    if (!preview.stateApplied || !preview.model->isPreviewReady()) return;
                commitRefresh();
            });
        });
    }
    emit refreshInProgressChanged(true);
    if (m_refresh->prepared.empty()) commitRefresh();
}

void ImageFileWidget::commitRefresh()
{
    if (!m_refresh) return;
    if (!m_refresh->image) { commitResolutionLevel(); return; }
    const auto inspection = m_inspector->navigationState();
    const QScopedValueRollback<bool> preserveInspection(m_followInspectorSelection, false);
    emit previewsAboutToBeReplaced();
    auto transaction = std::move(m_refresh);
    clearImage(!transaction->image);
    if (transaction->image) {
        m_img = transaction->image.release();
        m_img->setParent(this);
    }
    const bool levelChanged = m_resolutionLevel != transaction->saved.level;
    if (levelChanged) m_cropRect = QRect();
    m_resolutionLevel = transaction->saved.level;
    m_resolutionLevels = transaction->levels;
    afterOpen(false);
    QPointer<QMdiSubWindow> active;
    for (auto& preview : transaction->prepared) {
        auto* window = installPreview(preview);
        if (preview.key == transaction->saved.activeKey) active = window;
    }
    if (active) m_mdiArea->setActiveSubWindow(active);
    for (size_t i = 0; i < transaction->prepared.size(); ++i) {
        auto* view = transaction->prepared[i].model->parent()->findChild<GraphicsView*>();
        if (view) view->restoreViewState(transaction->saved.previews[i].view);
    }
    m_stereoMode = transaction->saved.stereoMode;
    syncInspector();
    m_inspector->restoreNavigationState(inspection);
    emit activeFramebufferChanged();
    emit refreshInProgressChanged(false);
    emit previewsReplaced();
    if (levelChanged) emit cropChanged();
}


void ImageFileWidget::commitResolutionLevel()
{
    // Validate every destination before touching any visible page.
    const auto windows = m_mdiArea->subWindowList();
    std::vector<QMdiSubWindow*> destinations;
    for (const auto& prepared : m_refresh->prepared) {
        auto it = std::find_if(windows.begin(), windows.end(), [&prepared](QMdiSubWindow* window) {
            return window->property("layerKey").toString() == prepared.key;
        });
        if (it == windows.end() ||
            bool(qobject_cast<RGBFramebufferWidget*>((*it)->widget())) !=
            bool(qobject_cast<RGBFramebufferWidget*>(prepared.widget))) {
            abortRefresh(tr("The open previews changed during the level switch; previous images retained."));
            return;
        }
        destinations.push_back(*it);
    }
    emit previewsAboutToBeReplaced();
    auto transaction = std::move(m_refresh);
    const bool updates = updatesEnabled();
    setUpdatesEnabled(false);
    const QPointer<QWidget> focus = QApplication::focusWidget();
    std::vector<FramebufferModel*> previous;
    const bool levelChanged = m_resolutionLevel != transaction->saved.level;
    if (levelChanged) m_cropRect = QRect();
    m_resolutionLevel = transaction->saved.level;
    m_resolutionLevels = transaction->levels;
    for (size_t i = 0; i < destinations.size(); ++i) {
        auto* window = destinations[i];
        auto* page = window->widget();
        auto& prepared = transaction->prepared[i];
        auto* old = const_cast<FramebufferModel*>(framebufferModel(window));
        previous.push_back(old);
        disconnect(old, nullptr, this, nullptr);
        disconnect(old, nullptr, window, nullptr);
        auto* controls = page->findChild<QScrollArea*>("previewControlsScroll");
        const int scroll = controls ? controls->horizontalScrollBar()->value() : 0;
        if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(page)) {
            const auto state = qobject_cast<RGBFramebufferWidget*>(prepared.widget)->previewState();
            rgb->adoptPreparedModel(static_cast<RGBFramebufferModel*>(prepared.model), state);
        } else {
            const auto state = qobject_cast<YFramebufferWidget*>(prepared.widget)->previewState();
            qobject_cast<YFramebufferWidget*>(page)->adoptPreparedModel(static_cast<YFramebufferModel*>(prepared.model), state);
        }
        page->findChild<GraphicsView*>()->restoreViewState(transaction->saved.previews[i].view);
        window->setWindowTitle(prepared.model->resolutionLevelCount() > 1
          ? prepared.title + tr(" — Level %1 (%2 × %3)")
              .arg(QString::fromStdString(m_resolutionLevel.toString()))
              .arg(prepared.model->width()).arg(prepared.model->height()) : prepared.title);
        if (controls) {
            controls->widget()->layout()->activate();
            controls->horizontalScrollBar()->setValue(scroll);
        }
        // The new model now belongs to the retained page, not its temporary controls.
        delete prepared.widget;
        prepared.widget = nullptr;
    }
    m_stereoMode = transaction->saved.stereoMode;
    if (focus && focus->isEnabled() && !focus->hasFocus()) focus->setFocus(Qt::OtherFocusReason);
    emit activeFramebufferChanged();
    emit refreshInProgressChanged(false);
    emit previewsReplaced(); // Minimal view rebinds before any old model is destroyed.
    if (levelChanged) emit cropChanged();
    for (auto* old : previous) delete old;
    setUpdatesEnabled(updates);
}


void ImageFileWidget::abortRefresh(const QString& message)
{
    if (!m_refresh) return;
    m_refresh.reset();
    emit refreshInProgressChanged(false);
    showLoadError(message);
}


void ImageFileWidget::setupLayout()
{
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_splitterImageView  = new QSplitter(this);
    m_splitterImageView->setChildrenCollapsible(false);
    m_splitterImageView->setHandleWidth(5);
    m_inspector = new InspectorWidget(m_splitterImageView);
    connect(m_inspector, &InspectorWidget::layerActivated, this, &ImageFileWidget::onLayerDoubleClicked);
    connect(m_inspector, &InspectorWidget::closeRequested, this, &ImageFileWidget::inspectorCloseRequested);

    m_mdiArea = new QMdiArea(m_splitterImageView);
    m_mdiArea->setViewMode(QMdiArea::TabbedView);
    m_mdiArea->setTabsMovable(true);
    m_mdiArea->setTabsClosable(true);
    m_mdiArea->setDocumentMode(true);
    m_mdiArea->setBackground(palette().brush(QPalette::Window));
    auto* loading = new LoadProgressWidget(m_mdiArea->viewport());
    loading->setDocument(this);
    syncTabbedPreviewPresentation();

    connect(
      m_mdiArea,
      SIGNAL(subWindowActivated(QMdiSubWindow*)),
      this,
      SLOT(onActiveSubWindowChanged(QMdiSubWindow*)));

    m_splitterImageView->addWidget(m_mdiArea);
    m_splitterImageView->addWidget(m_inspector);
    m_splitterImageView->setStretchFactor(0, 1);
    m_splitterImageView->setStretchFactor(1, 0);
    m_splitterImageView->setSizes({700, m_propertiesWidth});
    m_splitterImageView->installEventFilter(this);
    connect(m_splitterImageView, &QSplitter::splitterMoved, this, [this] {
        if (m_inspector->isVisible())
            m_propertiesWidth = m_inspector->width();
    });

    layout->addWidget(m_splitterImageView);

    setLayout(layout);
}


bool ImageFileWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_splitterImageView && event->type() == QEvent::Show
        && !m_inspector->isHidden()) {
        const int available = m_splitterImageView->width()
                              - m_splitterImageView->handleWidth();
        m_splitterImageView->setSizes(
          {qMax(1, available - m_propertiesWidth), m_propertiesWidth});
    }
    QTabBar*   tabBar = qobject_cast<QTabBar*>(watched);
    const bool previewTabRelease
      = tabBar && m_mdiArea->isAncestorOf(tabBar)
        && event->type() == QEvent::MouseButtonRelease;

    if (previewTabRelease) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);

        if (mouseEvent->button() == Qt::MiddleButton) return true;
    }

    return QWidget::eventFilter(watched, event);
}


void ImageFileWidget::configurePreviewTabBar()
{
    QTabBar* tabBar = m_mdiArea->findChild<QTabBar*>();

    if (!tabBar) return;

    tabBar->installEventFilter(this);
    if (!tabBar->property("orderConnected").toBool()) {
        tabBar->setProperty("orderConnected", true);
        connect(tabBar, &QTabBar::tabMoved, this, [this](int from, int to) {
            if (
              from >= 0 && to >= 0 && from < m_previewOrder.size()
              && to < m_previewOrder.size())
                m_previewOrder.move(from, to);
        });
    }
}


void ImageFileWidget::syncTabbedPreviewPresentation()
{
    QPointer<QMdiSubWindow> active     = m_mdiArea->activeSubWindow();
    QList<QMdiSubWindow*>   subWindows = m_mdiArea->subWindowList();

    if (subWindows.size() > 1) {
        for (QMdiSubWindow* subWindow : subWindows) {
            setSubWindowFrameVisible(subWindow, true);
        }

        if (m_mdiArea->viewMode() != QMdiArea::TabbedView) {
            m_mdiArea->setViewMode(QMdiArea::TabbedView);
        }

        m_mdiArea->setTabsMovable(true);
        m_mdiArea->setTabsClosable(true);
        configurePreviewTabBar();

        for (QMdiSubWindow* subWindow : subWindows) {
            subWindow->showMaximized();
        }
        if (active) m_mdiArea->setActiveSubWindow(active);
        return;
    }

    if (m_mdiArea->viewMode() != QMdiArea::SubWindowView) {
        m_mdiArea->setViewMode(QMdiArea::SubWindowView);
    }

    for (QMdiSubWindow* subWindow : subWindows) {
        setSubWindowFrameVisible(subWindow, false);
        subWindow->showMaximized();
    }
}


QString ImageFileWidget::getTitle(const LayerItem* item)
{
    QString layerName;

    switch (item->getType()) {
        // Color layer groups
        case LayerItem::RGB:
            layerName
              = "Layer: " + QString::fromStdString(item->getOriginalFullName())
                + "RGB";
            break;

        case LayerItem::RGBA:
            layerName
              = "Layer: " + QString::fromStdString(item->getOriginalFullName())
                + "RGBA";
            break;

        case LayerItem::YC:
            layerName
              = "Layer: " + QString::fromStdString(item->getOriginalFullName())
                + "YC";
            break;

        case LayerItem::YCA:
            layerName
              = "Layer: " + QString::fromStdString(item->getOriginalFullName())
                + "YCA";
            break;

        case LayerItem::YA:
            layerName
              = "Layer: " + QString::fromStdString(item->getOriginalFullName())
                + "YA";
            break;

        // Individual layers
        case LayerItem::R:
        case LayerItem::G:
        case LayerItem::B:
        case LayerItem::A:
        case LayerItem::Y:
        case LayerItem::RY:
        case LayerItem::BY:
        case LayerItem::GENERAL:
            layerName
              = "Layer: " + QString::fromStdString(item->getOriginalFullName());
            break;

        case LayerItem::GROUP:
        case LayerItem::PART:
            layerName = "";
            break;

        // This shall never happen
        case LayerItem::N_LAYERTYPES:
            assert(0);
            break;
    }


    // check if there is a part name

    QString partName;

    if (item->getPart() >= 0) {
        partName += tr("Part:") + " " + QString::number(item->getPart());

        if (item->hasPartName()) {
            partName
              += " (" + QString::fromStdString(item->getPartName()) + ")";
        }
    } else {
        // Single part file
        if (item->hasPartName()) {
            partName += QString::fromStdString(item->getPartName());
        }
    }

    return partName + " " + layerName;
}


static RGBFramebufferModel::Input colorInput(const LayerItem* item)
{
    RGBFramebufferModel::Input input;
    input.part = item->getPart();
    const auto type = item->getType();
    input.layout = type == LayerItem::RGB || type == LayerItem::RGBA
                     ? RGBFramebufferModel::Layer_RGB
                   : type == LayerItem::YC || type == LayerItem::YCA
                     ? RGBFramebufferModel::Layer_YC : RGBFramebufferModel::Layer_Y;
    const auto name = [item](LayerItem::LayerType channel) {
        const auto* child = item->getType() == channel ? item : item->child(channel);
        return child ? child->getOriginalFullName() : std::string();
    };
    if (input.layout == RGBFramebufferModel::Layer_RGB)
        input.channels = {{name(LayerItem::R), name(LayerItem::G), name(LayerItem::B), name(LayerItem::A)}};
    else if (input.layout == RGBFramebufferModel::Layer_YC)
        input.channels = {{name(LayerItem::Y), name(LayerItem::RY), name(LayerItem::BY), name(LayerItem::A)}};
    else
        input.channels = {{name(LayerItem::Y), "", "", name(LayerItem::A)}};
    return input;
}

static QSize maskReferenceSize(const Imf::Header& header)
{
    const auto window = header.displayWindow();
    const int64_t width = int64_t(window.max.x) - window.min.x + 1;
    const int64_t height = int64_t(window.max.y) - window.min.y + 1;
    return width > 0 && height > 0 && width <= std::numeric_limits<int>::max()
      && height <= std::numeric_limits<int>::max() ? QSize(int(width), int(height)) : QSize();
}

ImageFileWidget::PreparedPreview ImageFileWidget::createStereoPreview(OpenEXRImage* source, ResolutionLevel level)
{
    const auto pair = source->getLayerModel()->stereoLayers(level);
    if (!pair.anaglyphError.isEmpty()) throw std::runtime_error(pair.anaglyphError.toStdString());
    PreparedPreview preview;
    preview.stereoKeys = {layerKey(pair.eyes[0]), layerKey(pair.eyes[1])};
    preview.key = QString("stereo:%1:%2%3").arg(preview.stereoKeys[0].size())
                    .arg(preview.stereoKeys[0], preview.stereoKeys[1]);
    preview.title = tr("Anaglyph 3D — Left red / Right cyan");
    preview.pixelType = tr("Derived preview; two-eye source statistics");
    preview.compression = tr("Left: %1; Right: %2")
      .arg(compressionDescription(source->header(pair.eyes[0]->getPart()).compression()),
           compressionDescription(source->header(pair.eyes[1]->getPart()).compression()));
    std::unique_ptr<RGBFramebufferWidget> widget(new RGBFramebufferWidget(this));
    auto* model = new RGBFramebufferModel("", RGBFramebufferModel::Layer_RGB, widget.get());
    model->setMaskReferenceSize(maskReferenceSize(source->header(pair.eyes[0]->getPart())));
    model->setMaskState(m_maskState);
    if (level == m_resolutionLevel) model->setPreviewCrop(m_cropRect);
    widget->setPreviewMode(m_rgbPreviewMode);
    configureFramebuffer(widget.get(), model, this);
    model->loadStereo(source->sharedEXR(), {{colorInput(pair.eyes[0]), colorInput(pair.eyes[1])}}, level);
    preview.widget = widget.release();
    preview.model = model;
    return preview;
}

ImageFileWidget::PreparedPreview ImageFileWidget::createPreview(
  const LayerItem* item, OpenEXRImage* source, ResolutionLevel level)
{
    if (
      !item || !source || item->getType() == LayerItem::GROUP
      || item->getType() == LayerItem::PART
      || item->getType() == LayerItem::N_LAYERTYPES) {
        throw std::runtime_error("The selected layer cannot be displayed.");
    }

    PreparedPreview preview;
    preview.title     = getTitle(item) + source->getLayerModel()->viewLabel(item);
    preview.key       = layerKey(item);
    preview.pixelType = pixelTypeName(item);
    const int partId  = item->getPart();
    if (source->isRadiance()) {
        preview.compressionShort = QStringLiteral("RGBE");
        preview.compression = QStringLiteral("Radiance RGBE");
    } else {
        const Imf::Compression compression = source->header(partId).compression();
        preview.compressionShort = compressionShortName(compression);
        preview.compression = compressionDescription(compression);
    }

    const auto type   = item->getType();
    const bool scalar = type == LayerItem::R || type == LayerItem::G
                        || type == LayerItem::B || type == LayerItem::A
                        || type == LayerItem::Y || type == LayerItem::RY
                        || type == LayerItem::BY || type == LayerItem::GENERAL;
    if (scalar) {
        std::unique_ptr<YFramebufferWidget> widget(
          new YFramebufferWidget(this));
        auto* model
          = new YFramebufferModel(item->getOriginalFullName(), widget.get());
        model->setMaskReferenceSize(maskReferenceSize(source->header(partId)));
        model->setMaskState(m_maskState);
        if (level == m_resolutionLevel) model->setPreviewCrop(m_cropRect);
        configureFramebuffer(widget.get(), model, this);
        model->load(source->sharedEXR(), partId, level);
        preview.widget = widget.release();
        preview.model  = model;
        return preview;
    }

    const auto input = colorInput(item);
    std::unique_ptr<RGBFramebufferWidget> widget(
      new RGBFramebufferWidget(this));
    auto* model = new RGBFramebufferModel(
      item->getOriginalFullName(),
      input.layout,
      widget.get());
    model->setMaskReferenceSize(maskReferenceSize(source->header(partId)));
    model->setMaskState(m_maskState);
    if (level == m_resolutionLevel) model->setPreviewCrop(m_cropRect);
    widget->setPreviewMode(m_rgbPreviewMode);
    configureFramebuffer(widget.get(), model, this);
    model->load(source->sharedEXR(), partId, input.channels, level);
    preview.widget = widget.release();
    preview.model  = model;
    return preview;
}


QMdiSubWindow* ImageFileWidget::installPreview(PreparedPreview& preview, bool followSelection)
{
    if (!preview.widget || !preview.model) return nullptr;
    preview.model->setPreviewCrop(m_cropRect);
    const QScopedValueRollback<bool> follow(m_followInspectorSelection,
      followSelection && m_followInspectorSelection);
    QWidget*       widget    = preview.widget;
    widget->findChild<ResolutionLevelWidget*>()->setDocument(this);
    QMdiSubWindow* subWindow = m_mdiArea->addSubWindow(widget);
    preview.widget           = nullptr;
    m_previewOrder.removeAll(preview.key);
    m_previewOrder.append(preview.key);
    subWindow->setAttribute(Qt::WA_DeleteOnClose);
    subWindow->setWindowTitle(preview.title);
    const auto* model = preview.model;
    const QString title = preview.title;
    const auto updateTitle = [subWindow, model, title] {
        subWindow->setWindowTitle(model->resolutionLevelCount() > 1
          ? title + tr(" — Level %1 (%2 × %3)").arg(QString::fromStdString(model->resolutionLevel().toString())).arg(model->width()).arg(model->height()) : title);
    };
    connect(preview.model, &FramebufferModel::imageLoaded, subWindow, updateTitle);
    if (preview.model->isImageLoaded()) updateTitle();
    subWindow->setProperty("layerKey", preview.key);
    subWindow->setProperty("stereoKeys", preview.stereoKeys);
    subWindow->setProperty("pixelType", preview.pixelType);
    subWindow->setProperty("compressionShort", preview.compressionShort);
    subWindow->setProperty("compression", preview.compression);
    const QString key = preview.key;
    connect(subWindow, &QObject::destroyed, this, [this, key] {
        m_previewOrder.removeAll(key);
        onSubWindowDestroyed();
    });
    subWindow->showMaximized();
    m_mdiArea->setActiveSubWindow(subWindow);
    syncTabbedPreviewPresentation();
    syncInspector();
    if (!preview.stereoKeys.isEmpty()) m_stereoMode = StereoAnaglyph;
    emit activeFramebufferChanged();
    return subWindow;
}


FramebufferModel* ImageFileWidget::openLayer(const LayerItem* item)
{
    if (m_refresh) return nullptr;
    if (
      !item || item->getType() == LayerItem::GROUP
      || item->getType() == LayerItem::PART
      || item->getType() == LayerItem::N_LAYERTYPES)
        return nullptr;

    cancelStereoPreview();
    if (!m_selectingStereo) m_stereoMode = StereoDefault;

    const QString key = layerKey(item);

    // Check if the window already exists
    for (auto& w : m_mdiArea->subWindowList()) {
        if (w->property("layerKey").toString() == key) {
            const FramebufferModel* existing = framebufferModel(w);
            if (
              existing && !existing->isLoading()
              && !existing->isImageLoaded()) {
                m_mdiArea->removeSubWindow(w);
                delete w;
                break;
            }
            m_mdiArea->setActiveSubWindow(w);
            w->setFocus();
            syncTabbedPreviewPresentation();
            syncInspector(true);
            emit activeFramebufferChanged();
            return const_cast<FramebufferModel*>(existing);
        }
    }

    PreparedPreview preview = createPreview(item, m_img, m_resolutionLevel);
    FramebufferModel* model = preview.model;
    installPreview(preview);
    return model;
}


GraphicsView* ImageFileWidget::activeGraphicsView() const
{
    QMdiSubWindow* subWindow = m_mdiArea->activeSubWindow();

    if (!subWindow) return nullptr;

    return subWindow->findChild<GraphicsView*>("graphicsView");
}


const FramebufferModel*
ImageFileWidget::framebufferModel(QMdiSubWindow* subWindow) const
{
    if (!subWindow) return nullptr;

    RGBFramebufferWidget* rgbWidget
      = qobject_cast<RGBFramebufferWidget*>(subWindow->widget());

    if (rgbWidget) return rgbWidget->framebufferModel();

    YFramebufferWidget* yWidget
      = qobject_cast<YFramebufferWidget*>(subWindow->widget());

    if (yWidget) return yWidget->framebufferModel();

    return nullptr;
}


const FramebufferModel* ImageFileWidget::activeFramebufferModel() const
{
    return framebufferModel(m_mdiArea->activeSubWindow());
}

void ImageFileWidget::cancelStereoPreview()
{
    if (!m_pendingStereo) return;
    disconnect(m_pendingStereo->model, nullptr, this, nullptr);
    delete m_pendingStereo->widget;
    m_pendingStereo.reset();
}

QString ImageFileWidget::stereoUnavailableReason(StereoMode mode) const
{
    if (!m_img || !isDocumentReady() || m_refresh) return tr("No ready document.");
    if (mode == StereoDefault) return {};
    const auto pair = m_img->getLayerModel()->stereoLayers(m_resolutionLevel);
    if (mode == StereoAnaglyph) return pair.anaglyphError;
    return pair.eyeErrors[mode == StereoLeft ? 0 : 1];
}

void ImageFileWidget::setStereoMode(StereoMode mode)
{
    if (!stereoUnavailableReason(mode).isEmpty()) return;
    cancelStereoPreview();
    const QScopedValueRollback<bool> selecting(m_selectingStereo, true);
    if (mode != StereoAnaglyph) {
        const auto pair = m_img->getLayerModel()->stereoLayers(m_resolutionLevel);
        const auto* layer = mode == StereoDefault ? m_img->getLayerModel()->defaultDisplayLayer()
                                                 : pair.eyes[mode == StereoLeft ? 0 : 1];
        openLayer(layer);
        m_stereoMode = mode;
        emit activeFramebufferChanged();
        return;
    }
    for (auto* window : m_mdiArea->subWindowList()) {
        if (window->property("stereoKeys").toStringList().isEmpty()) continue;
        m_mdiArea->setActiveSubWindow(window);
        m_stereoMode = StereoAnaglyph;
        emit activeFramebufferChanged();
        return;
    }
    try {
        m_pendingStereo.reset(new PreparedPreview(createStereoPreview(m_img, m_resolutionLevel)));
    } catch (const std::exception& error) {
        showLoadError(QString::fromUtf8(error.what()));
        return;
    }
    auto* model = m_pendingStereo->model;
    auto* page = qobject_cast<RGBFramebufferWidget*>(m_pendingStereo->widget);
    const auto* current = qobject_cast<RGBFramebufferWidget*>(activePreviewWidget());
    const bool inheritParameters = current != nullptr;
    PreviewState parameters = current ? current->previewState() : PreviewState();
    if (activeFramebufferModel()) parameters.depth = activeFramebufferModel()->depthRange();
    const auto* oldModel = activeFramebufferModel();
    const QPoint oldOrigin = oldModel ? oldModel->getDataWindow().topLeft() : QPoint();
    const auto viewState = activeGraphicsView() ? activeGraphicsView()->viewState() : GraphicsView::ViewState();
    connect(model, &FramebufferModel::imageLoaded, this,
      [this, page, model, parameters, inheritParameters, oldOrigin, viewState] {
        model->setDepthRange(parameters.depth);
        if (inheritParameters) {
            auto state = parameters;
            state.mode = int(m_rgbPreviewMode);
            page->restorePreviewState(state);
        }
        auto state = viewState;
        const QPointF offset = QPointF(oldOrigin) - QPointF(model->getDataWindow().topLeft());
        state.center += QPointF(offset.x() * model->pixelAspectRatio(), offset.y());
        page->findChild<GraphicsView*>()->restoreViewState(state);
    });
    connect(model, &FramebufferModel::imageChanged, this, [this, model] {
        if (!m_pendingStereo || m_pendingStereo->model != model || !model->isPreviewReady()) return;
        auto prepared = std::move(m_pendingStereo);
        m_stereoMode = StereoAnaglyph;
        installPreview(*prepared, false);
    });
    connect(model, &FramebufferModel::loadFailed, this, [this, model] {
        // Defer destruction until all failure observers have finished.
        const QPointer<FramebufferModel> guarded(model);
        QTimer::singleShot(0, this, [this, guarded] {
            if (m_pendingStereo && m_pendingStereo->model == guarded.data()) cancelStereoPreview();
        });
    });
}


void ImageFileWidget::setRgbPreviewMode(RGBFramebufferModel::PreviewMode mode)
{
    m_rgbPreviewMode = mode;

    const auto applyMode = [mode](QWidget* widget) {
        if (auto* rgb = qobject_cast<RGBFramebufferWidget*>(widget))
            rgb->setPreviewMode(mode);
    };
    if (m_initialPrepared) applyMode(m_initialPrepared->widget);
    if (m_refresh) {
        for (auto& state : m_refresh->saved.previews) state.preview.mode = int(mode);
        for (auto& preview : m_refresh->prepared) applyMode(preview.widget);
    }
    if (m_pendingStereo) applyMode(m_pendingStereo->widget);

    for (QMdiSubWindow* subWindow : m_mdiArea->subWindowList()) {
        applyMode(subWindow->widget());
    }
}

QWidget* ImageFileWidget::activePreviewWidget() const
{
    QMdiSubWindow* subWindow = m_mdiArea->activeSubWindow();
    return subWindow ? subWindow->widget() : nullptr;
}


QString ImageFileWidget::framebufferStatusText(QMdiSubWindow* subWindow) const
{
    const QString path = m_isStream ? tr("Stream") : m_openedFilename;

    if (!subWindow) return path;

    const FramebufferModel* model = framebufferModel(subWindow);
    const QString           layer = subWindow->windowTitle().trimmed();

    QStringList fields;
    fields << path;
    if (!layer.isEmpty()) fields << layer;
    fields << subWindow->property("pixelType").toString();
    fields << subWindow->property("compressionShort").toString();
    fields << framebufferSizeText(model);
    if (model && m_maskState.mode != MaskState::Off)
        fields << (model->maskError().isEmpty() ? tr("Masking enabled") : tr("Mask not applied"));
    fields << "min " + framebufferDatasetValueText(model, true);
    fields << "max " + framebufferDatasetValueText(model, false);

    return fields.join(" | ");
}


QString ImageFileWidget::activeFramebufferStatusText() const
{
    return framebufferStatusText(m_mdiArea->activeSubWindow());
}


QString
ImageFileWidget::framebufferStatusToolTip(QMdiSubWindow* subWindow) const
{
    const QString path = m_isStream ? tr("Stream") : m_openedFilename;

    if (!subWindow) return path;

    const FramebufferModel* model  = framebufferModel(subWindow);
    const bool              loaded = model && model->isImageLoaded();
    const QString           layer  = subWindow->windowTitle().trimmed();

    QStringList lines;
    lines << "File path: " + path;
    if (!layer.isEmpty()) lines << "Layer info: " + layer;
    lines << "Pixel type: " + subWindow->property("pixelType").toString();
    lines << "Compression: " + subWindow->property("compression").toString();
    lines << "Size: " + framebufferSizeText(model);
    if (model && m_maskState.mode != MaskState::Off)
        lines << (model->maskError().isEmpty() ? tr("Masking enabled (source statistics unchanged).") : model->maskError());
    lines << "Source finite min: " + framebufferDatasetValueText(model, true);
    lines << "Source finite max: " + framebufferDatasetValueText(model, false);

    if (loaded) {
        if (model->hasDeepSamples())
            lines << "Deep statistics include all stored samples and channels of the source part(s), before Depth Range filtering.";
        lines << (model->isDerivedPreview() ? "Two-eye source channel samples (not pixels):"
                                           : "Source channel samples (not pixels):");
        lines << "NaN count: " + QString::number(model->getDatasetNaNCount());
        lines << "+Inf count: " + QString::number(model->getDatasetPositiveInfCount());
        lines << "-Inf count: " + QString::number(model->getDatasetNegativeInfCount());
    } else {
        lines << "NaN count: n/a";
        lines << "+Inf count: n/a";
        lines << "-Inf count: n/a";
    }

    return lines.join("\n");
}


QString ImageFileWidget::activeFramebufferStatusToolTip() const
{
    return framebufferStatusToolTip(m_mdiArea->activeSubWindow());
}


QString ImageFileWidget::activeLayerTitleText() const
{
    const auto* window = m_mdiArea->activeSubWindow();
    const auto* model = activeFramebufferModel();
    if (window && model && model->resolutionLevelCount() > 1)
        return window->windowTitle().trimmed();
    QString title = layerTitleText(activeLayerIndex()).trimmed();
    if (title.isEmpty() && window) title = cleanLayerTitle(window->windowTitle());
    return title == "RGB" ? QString() : title;
}


QByteArray ImageFileWidget::getSplitterImageState() const
{
    QByteArray state;
    QDataStream stream(&state, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_5_0);
    const int width = m_inspector->isVisible()
                        ? m_inspector->width() : m_propertiesWidth;
    // QSplitter's hidden pane size is not its last expanded width.
    stream << m_splitterImageView->saveState() << qint32(width);
    return state;
}

void ImageFileWidget::setSplitterImageState(const QByteArray& state)
{
    if (state.isEmpty()) return;
    QDataStream stream(state);
    stream.setVersion(QDataStream::Qt_5_0);
    QByteArray splitterState;
    qint32 width = 0;
    stream >> splitterState >> width;
    if (stream.status() != QDataStream::Ok || width < 280 || width > QWIDGETSIZE_MAX)
        return;
    if (m_splitterImageView->restoreState(splitterState)) m_propertiesWidth = width;
}

QByteArray ImageFileWidget::getInspectorSplitterState() const
{
    return m_inspector->splitterState();
}

void ImageFileWidget::setInspectorSplitterState(const QByteArray& state)
{
    m_inspector->restoreSplitterState(state);
}

void ImageFileWidget::setInspectorVisible(bool visible)
{
    if (visible == !m_inspector->isHidden()) return;
    if (!visible && m_inspector->isVisible()) {
        const QList<int> sizes = m_splitterImageView->sizes();
        if (sizes.size() == 2 && sizes[1] > 0) m_propertiesWidth = sizes[1];
    }

    m_inspector->setVisible(visible);
    if (visible) {
        const int available = m_splitterImageView->width()
                              - m_splitterImageView->handleWidth();
        m_splitterImageView->setSizes(
          {qMax(1, available - m_propertiesWidth), m_propertiesWidth});
    }
}


QModelIndex ImageFileWidget::activeLayerIndex() const
{
    QMdiSubWindow* subWindow = m_mdiArea->activeSubWindow();

    if (!subWindow) return QModelIndex();

    return findLayerIndexByKey(
      m_img ? m_img->getLayerModel() : nullptr,
      QModelIndex(),
      subWindow->property("layerKey").toString());
}


QModelIndex ImageFileWidget::findLayerIndexByKey(
  QAbstractItemModel* model,
  const QModelIndex&  parent,
  const QString&      key) const
{
    if (!model) return QModelIndex();

    for (int row = 0; row < model->rowCount(parent); row++) {
        QModelIndex index = model->index(row, LayerModel::LAYER, parent);
        LayerItem*  item  = static_cast<LayerItem*>(index.internalPointer());

        if (item && layerKey(item) == key) return index;

        QModelIndex child = findLayerIndexByKey(model, index, key);
        if (child.isValid()) return child;
    }

    return QModelIndex();
}


QString ImageFileWidget::layerTitleText(const QModelIndex& index) const
{
    if (!index.isValid()) return QString();

    const QAbstractItemModel* model  = index.model();
    const QModelIndex         parent = index.parent();
    const QString             layer
      = model->data(model->index(index.row(), LayerModel::LAYER, parent))
          .toString()
          .trimmed();
    const QString type
      = model->data(model->index(index.row(), LayerModel::TYPE, parent))
          .toString()
          .trimmed();

    if (layer.isEmpty()) return type;
    if (type.isEmpty() || type == layer) return layer;

    return layer + " " + type;
}


void ImageFileWidget::syncInspector(bool followSelection)
{
    const auto* window = m_mdiArea->activeSubWindow();
    QStringList keys;
    if (window) {
        keys = window->property("stereoKeys").toStringList();
        if (keys.isEmpty()) keys << window->property("layerKey").toString();
    }
    m_inspector->setActivePreviews(keys, followSelection);
}


void ImageFileWidget::open(const QString& filename)
{
    assert(!m_isStream);

    // Open the file
    m_openedFilename = filename;
    m_openedFolder   = QFileInfo(m_openedFilename).absolutePath();

    // Attempt opening the image
    OpenEXRImage* imageLoaded = nullptr;

    try {
        imageLoaded = new OpenEXRImage(m_openedFilename, this);
    } catch (std::exception& e) {
        onLoadFailed(e.what());

        delete imageLoaded;

        return;
    }

    // No error so far, continue normal execution
    if (m_img) clearImage();

    m_img = imageLoaded;

    afterOpen();
}


void ImageFileWidget::open(std::istream& stream)
{
    assert(m_isStream);

    // Attempt opening the image
    OpenEXRImage* imageLoaded = nullptr;

    try {
        imageLoaded = new OpenEXRImage(stream, this);
    } catch (std::exception& e) {
        onLoadFailed(e.what());

        delete imageLoaded;

        return;
    }

    // No error so far, continue normal execution
    if (m_img) clearImage();

    m_img = imageLoaded;

    afterOpen();
}


void ImageFileWidget::afterOpen(bool defaultLayer)
{
    try { m_resolutionLevels = ResolutionLevels::commonLevels(m_img->sharedEXR()); }
    catch (const std::exception&) { m_resolutionLevels = {{0, 0}}; }
    m_inspector->setDocument(m_img);

    if (!defaultLayer) return;
    const LayerItem* layer = m_img->getLayerModel()->defaultDisplayLayer();
    if (!layer) {
        onLoadFailed(tr("The file has no displayable layers."));
        return;
    }
    m_inspector->inspectLayer(findLayerIndexByKey(m_img->getLayerModel(), {}, layerKey(layer)));
    try {
        m_initialPrepared.reset(new PreparedPreview(createPreview(layer, m_img, m_resolutionLevel)));
        trackInitialPreview(m_initialPrepared->model);
    } catch (const std::exception& error) {
        onLoadFailed(QString::fromUtf8(error.what()));
    }
}


void ImageFileWidget::trackInitialPreview(FramebufferModel* model)
{
    m_initialPreview = model;
    connect(
      model,
      &FramebufferModel::imageChanged,
      this,
      [this, model] {
          if (
            m_documentState != DocumentPending || m_initialPreview != model
            || !model->isPreviewReady())
              return;
          installPreview(*m_initialPrepared, false);
          m_initialPrepared.reset();
          m_initialPreview.clear();
          m_documentState = DocumentReady;
          emit documentReady();
          emit activeFramebufferChanged();
      });
}


void ImageFileWidget::onLayerDoubleClicked(const QModelIndex& index)
{
    if (!isDocumentReady() || !index.isValid()) return;
    LayerItem* item = static_cast<LayerItem*>(index.internalPointer());
    openLayer(item);
}


void ImageFileWidget::onLoadFailed(const QString& msg)
{
    std::cerr << "Loading error: " << msg.toStdString() << std::endl;
    FramebufferModel* failedModel
      = qobject_cast<FramebufferModel*>(sender());
    if (
      m_refresh && failedModel
      && std::any_of(m_refresh->prepared.begin(), m_refresh->prepared.end(),
           [failedModel](const PreparedPreview& preview) { return preview.model == failedModel; })) {
        const QString message = msg;
        const unsigned generation = m_preparationGeneration;
        QTimer::singleShot(0, this, [this, message, generation] {
            if (m_refresh && generation == m_preparationGeneration) abortRefresh(message);
        });
        return;
    }
    if (m_documentState != DocumentPending) showLoadError(msg);
    if (
      m_documentState == DocumentPending
      && (!failedModel || m_initialPreview == failedModel)) {
        m_initialPreview.clear();
        m_openError = msg;
        m_documentState = DocumentFailed;
        emit activeFramebufferChanged();
        emit documentLoadFailed(msg);
    }
}


void ImageFileWidget::showLoadError(const QString& msg) const
{
    QMessageBox msgBox;
    msgBox.setText(tr("Error while loading the framebuffer."));
    msgBox.setInformativeText(
      tr("The loading process ended with the following error:") + " " + msg);
    msgBox.exec();
}


void ImageFileWidget::onOpenFileDropEvent(const QString& filename)
{
    emit openFileOnDropEvent(filename);
}


void ImageFileWidget::onFileInfoHoverRequested(
  QWidget* widget, const QPoint& position)
{
    if (!widget) return;

    for (QMdiSubWindow* subWindow : m_mdiArea->subWindowList()) {
        if (subWindow->widget() != widget) continue;

        QToolTip::showText(
          position,
          framebufferStatusToolTip(subWindow),
          widget);
        return;
    }
}


void ImageFileWidget::onFileInfoHoverLeft()
{
    QToolTip::hideText();
}


void ImageFileWidget::onActiveSubWindowChanged(QMdiSubWindow* window)
{
    for (auto* readout : findChildren<PixelReadoutLabel*>()) readout->clearSample();
    if (!m_selectingStereo) {
        cancelStereoPreview();
        m_stereoMode = window && !window->property("stereoKeys").toStringList().isEmpty()
                         ? StereoAnaglyph : StereoDefault;
    }
    syncInspector(m_followInspectorSelection);
    emit activeFramebufferChanged();
}


void ImageFileWidget::onSubWindowDestroyed()
{
    QTimer::singleShot(0, this, SLOT(syncAfterSubWindowDestroyed()));
}


void ImageFileWidget::syncAfterSubWindowDestroyed()
{
    syncTabbedPreviewPresentation();
    syncInspector();
    emit activeFramebufferChanged();
}
