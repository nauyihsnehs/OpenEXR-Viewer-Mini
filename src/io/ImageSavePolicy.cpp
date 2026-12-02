#include "ImageSave.h"

#include <model/OpenEXRImage.h>
#include <model/framebuffer/FramebufferModel.h>
#include <OpenEXR/ImfPartType.h>
#include <OpenEXR/ImfTileDescription.h>
#include <QObject>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>

namespace ImageSave
{
Capabilities capabilities(const Source& source, Content content, Processing processing, Format format)
{
    Capabilities caps;
    if (content < CurrentView || content > AllLayers || processing < NoProcessing || processing > ExposureBracket
        || (content != ActiveLayer && processing != NoProcessing)) {
        caps.unavailableReason = QObject::tr("Unsupported content and processing combination.");
        return caps;
    }
    if (content == CurrentView || processing == Projection) caps.formats = {FormatPng, FormatJpeg, FormatExr, FormatHdr};
    else if (processing == ExposureBracket) caps.formats = {FormatPng, FormatJpeg};
    else if (content == ActiveLayer) caps.formats = {FormatExr, FormatHdr};
    else caps.formats = {FormatExr};

    const auto* model = source.activeModel;
    caps.deep = content == ActiveLayer && model && model->hasDeepSamples();
    bool flat = model && (content == CurrentView || (content == ActiveLayer && !caps.deep));
    if (source.sourceImage) {
        for (int i = 0; i < source.sourceImage->parts(); ++i) {
            const auto& header = source.sourceImage->header(i);
            const bool deep = header.hasType() && (header.type() == Imf::DEEPSCANLINE || header.type() == Imf::DEEPTILE);
            if (content == AllLayers) {
                caps.deep |= deep;
                flat |= !deep;
                caps.preserveParts |= deep || ViewMetadata::read(header).present();
            }
            caps.multilevel |= header.hasTileDescription() && header.tileDescription().mode != Imf::ONE_LEVEL;
        }
    }
    caps.flatExr = format == FormatExr && flat;
    caps.colorProcessing = caps.flatExr || format == FormatHdr;
    caps.resize = content == CurrentView || processing == ExposureBracket
      || (content == ActiveLayer && processing == NoProcessing && !caps.deep);
    caps.crop = content == CurrentView || (content == ActiveLayer && processing == NoProcessing);
    caps.mask = content == CurrentView || (content == ActiveLayer && processing == NoProcessing && format == FormatExr);
    const bool available = content == AllLayers ? source.sourceImage != nullptr : model && model->isImageLoaded();
    if (!available)
        caps.unavailableReason = QObject::tr("Image is no longer available.");
    else if (content == ActiveLayer && model->isDerivedPreview())
        caps.unavailableReason = QObject::tr("Anaglyph is a derived view. Select a left/right source layer for Active Layer export.");
    else if (processing == Projection) {
        const auto environment = source.environment ? *source.environment : model->projectionSnapshot();
        if (!environment.source)
            caps.unavailableReason = QObject::tr("Projection requires a complete LatLong or Cube environment source.");
        else caps.unavailableReason = EnvironmentProjection::describe(*environment.source).unavailableReason;
    }
    return caps;
}

bool validOutputSize(const QSize& size)
{
    return size.width() > 0 && size.height() > 0
      && int64_t(size.width()) * size.height() <= std::numeric_limits<int>::max() / 4;
}

QSize baseSize(const Source& source, const Options& options)
{
    const auto* model = source.activeModel;
    if (!model) return {};
    if (options.content == CurrentView) {
        const auto geometry = source.preview ? source.preview->geometry : PreviewImage::Geometry(*model);
        const auto scene = geometry.sceneWindow();
        const double width = std::round(scene.width()), height = std::round(scene.height());
        if (scene.isEmpty() || !std::isfinite(width) || !std::isfinite(height)
            || width > std::numeric_limits<int>::max() || height > std::numeric_limits<int>::max()) return {};
        return QSize(int(std::max(1., width)), int(std::max(1., height)));
    }
    if (options.content != ActiveLayer) return {};
    if (options.processing == ExposureBracket) return QSize(model->width(), model->height());
    if (options.processing == Projection) {
        const auto environment = source.environment ? *source.environment : model->projectionSnapshot();
        if (!environment.source) return {};
        const auto state = options.projection.type == EnvironmentProjection::Source ? environment.state : options.projection;
        return EnvironmentProjection::defaultSize(*environment.source, state.type);
    }
    if (!source.activeCrop.isEmpty()) return source.activeCrop.size();
    return options.format == FormatExr ? model->getDisplayWindow().size() : model->getDataWindow().size();
}

QString validate(const Source& source, const Options& options)
{
    const auto caps = capabilities(source, options.content, options.processing, options.format);
    if (!caps.unavailableReason.isEmpty()) return caps.unavailableReason;
    if (!caps.formats.contains(options.format)) return QObject::tr("Unsupported format for this content and processing combination.");
    if (options.resampling < Smooth || options.resampling > Nearest
        || options.jpegBackground < BackgroundBlack || options.jpegBackground > BackgroundWhite
        || options.compression < CompressionNone || options.compression > CompressionDwab
        || options.pixelType < PixelFloat || options.pixelType > PixelHalf
        || options.channelScope < ChannelsAll || options.channelScope > ChannelsRgb
        || options.metadata < MetadataBasic || options.metadata > MetadataNone
        || options.multipart < MultipartPreserve || options.multipart > MultipartFlatten
        || options.conflict < ConflictAsk || options.conflict > ConflictCancel)
        return QObject::tr("Unknown export option.");
    if (options.path.trimmed().isEmpty()) return QObject::tr("Choose an export path.");
    if (options.format == FormatJpeg && (options.quality < 1 || options.quality > 100))
        return QObject::tr("JPEG quality must be between 1 and 100.");
    if (options.outputSize != QSize()) {
        if (!caps.resize) return QObject::tr("Resizing is unavailable for this export. Use Original size.");
        if (!validOutputSize(options.outputSize) || baseSize(source, options).isEmpty())
            return QObject::tr("Invalid or excessive output dimensions. Choose a smaller size.");
    }
    if (caps.preserveParts && options.multipart != MultipartPreserve)
        return QObject::tr("Deep and multiview exports require Preserve multipart.");
    if (options.clampHalfRange && (!caps.flatExr || options.pixelType != PixelHalf))
        return QObject::tr("HALF range clamping requires a flat EXR Part exported as Half.");
    if (options.clampNegativeColors && !caps.flatExr)
        return QObject::tr("Optional negative color clamping requires a flat EXR Part. HDR always clamps negative values.");
    if (options.repairNonFiniteColors && !caps.colorProcessing)
        return QObject::tr("NaN/Inf color repair requires a flat EXR Part or HDR output. Native Deep samples are unchanged.");

    const auto* model = source.activeModel;
    if (options.content == CurrentView) {
        if (source.preview ? source.preview->image.isNull() : !model->isFullPreviewReady())
            return model->errorString().isEmpty() ? QObject::tr("Waiting for the full-quality preview…") : model->errorString();
        if (options.outputSize == QSize() && !validOutputSize(baseSize(source, options)))
            return QObject::tr("Invalid or excessive output dimensions. Choose a smaller size.");
        if (options.format == FormatExr || options.format == FormatHdr) {
            PreviewImage::Snapshot captured;
            const auto* preview = source.preview.get();
            if (!preview) {
                captured = PreviewImage::capture(*model);
                preview = &captured;
            }
            const auto error = PreviewImage::linearError(*preview);
            if (!error.isEmpty()) return error;
        }
    }
    if (options.processing == Projection) {
        const auto environment = source.environment ? *source.environment : model->projectionSnapshot();
        if (!environment.complete || environment.interactive || !environment.mapColors)
            return model->errorString().isEmpty() ? QObject::tr("Waiting for the full-quality environment preview…") : model->errorString();
        const auto state = options.projection.type == EnvironmentProjection::Source ? environment.state : options.projection;
        if (!std::isfinite(state.yaw) || !std::isfinite(state.pitch) || !std::isfinite(state.fieldOfView)
            || state.pitch < -90. || state.pitch > 90. || state.fieldOfView < 10. || state.fieldOfView > 150.)
            return QObject::tr("Invalid projection orientation or field of view.");
        try {
            EnvironmentProjection::validateSize(options.projectionSize == QSize() ? baseSize(source, options) : options.projectionSize, state.type);
        } catch (const std::exception& error) { return QString::fromUtf8(error.what()); }
    }
    if (options.processing == ExposureBracket
        && ((options.bracketCount != 3 && options.bracketCount != 5 && options.bracketCount != 7 && options.bracketCount != 9)
            || !std::isfinite(options.bracketStepEv) || options.bracketStepEv < 0.5 || options.bracketStepEv > 4.
            || !std::isfinite(options.bracketCenterEv) || options.bracketCenterEv < -20. || options.bracketCenterEv > 20.))
        return QObject::tr("Invalid exposure bracket count, step or center.");

    const auto mask = source.mask ? source.mask : model ? model->maskSnapshot() : nullptr;
    const bool masking = source.mask ? source.mask->state.mode != MaskState::Off : model && model->maskState().mode != MaskState::Off;
    if (caps.mask && masking) {
        if (options.content == ActiveLayer && caps.deep)
            return QObject::tr("Masked Deep EXR export is unsupported. Turn masking off or export Current View.");
        if (!source.mask && model && !model->isFullPreviewReady())
            return QObject::tr("Waiting for the masked preview…");
        if (mask && !mask->error.isEmpty()) return mask->error;
        if (!mask || !mask->opacity || (model
            && (mask->opacity->window != model->getDataWindow()
                || mask->opacity->values.size() != size_t(model->width()) * model->height())))
            return QObject::tr("The mask snapshot is not ready for this source.");
    }
    return {};
}
}
