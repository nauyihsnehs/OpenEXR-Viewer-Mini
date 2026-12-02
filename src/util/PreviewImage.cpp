#include "PreviewImage.h"
#include "AnomalyMarkers.h"
#include "Masking.h"
#include <model/framebuffer/FramebufferModel.h>
#include <QPainter>
#include <QObject>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

PreviewImage::Geometry::Geometry(const QRect& data, const QRect& display, double aspect)
    : displayPixels(double(display.x()) - data.x(), double(display.y()) - data.y(),
                    display.width(), display.height()),
      visiblePixels(displayPixels.intersected(QRectF(0., 0., data.width(), data.height()))),
      imageToScene(QTransform::fromScale(aspect, 1.))
{}

PreviewImage::Geometry::Geometry(const FramebufferModel& model, bool applyCrop)
    : Geometry(model.previewDataWindow(), model.previewDisplayWindow(), model.previewPixelAspect())
{
    if (applyCrop && !model.isProjected() && !model.previewCrop().isEmpty()) {
        const QRect crop = model.previewCrop();
        const QPoint origin = model.previewDataWindow().topLeft();
        displayPixels = QRectF(double(crop.x()) - origin.x(), double(crop.y()) - origin.y(),
                               crop.width(), crop.height());
        // A common canvas never reveals data outside a part's original display
        // window. Missing areas remain transparent across layers and parts.
        visiblePixels = visiblePixels.intersected(displayPixels);
    }
    if (model.isProjected() && !displayPixels.isEmpty()) {
        const QSize canvas = model.projectionCanvasSize();
        imageToScene = QTransform::fromScale(canvas.width() / displayPixels.width(),
                                            canvas.height() / displayPixels.height());
    }
}

QRectF PreviewImage::Geometry::sceneWindow() const
{
    return imageToScene.mapRect(displayPixels);
}

QSize PreviewImage::Geometry::outputSize(int maxWidth) const
{
    const double aspect = imageToScene.m11();
    if (displayPixels.isEmpty() || !std::isfinite(aspect) || aspect <= 0.) return {};
    double width = std::max(1., std::round(displayPixels.width() * aspect));
    double height = std::max(1., std::round(displayPixels.height() * imageToScene.m22()));
    if (!std::isfinite(width)) return {};
    if (maxWidth > 0 && width > maxWidth) {
        height = std::max(1., std::round(height * (maxWidth / width)));
        width = maxWidth;
    }
    // Match the loader's Qt image/stride limit, checking before integer conversion.
    if (width * height > double(std::numeric_limits<int>::max()) / 4.) return {};
    return QSize(int(width), int(height));
}

QTransform PreviewImage::Geometry::imageToOutput(const QSize& size) const
{
    const double sx = size.width() / displayPixels.width();
    const double sy = size.height() / displayPixels.height();
    return QTransform(sx, 0., 0., sy, -displayPixels.x() * sx, -displayPixels.y() * sy);
}

QImage PreviewImage::render(const FramebufferModel& model, int maxWidth, const QColor& background)
{
    if (!model.isFullPreviewReady()) return {};
    return render(capture(model), maxWidth, background);
}

PreviewImage::Snapshot PreviewImage::capture(const FramebufferModel& model)
{
    Snapshot snapshot;
    if (model.isFullPreviewReady()) {
        snapshot.image = model.getLoadedImage();
        snapshot.linear = model.linearPreviewSnapshot();
    }
    snapshot.geometry = Geometry(model);
    snapshot.projected = model.isProjected();
    snapshot.coverage = model.pixelCoverage();
    if (model.highlightNonFinite()) snapshot.anomalies = model.anomalyRegions();
    return snapshot;
}

QString PreviewImage::linearError(const Snapshot& snapshot)
{
    const auto& linear = snapshot.linear;
    if (!linear.data || snapshot.image.isNull()) return QObject::tr("Waiting for the full-quality linear preview…");
    const auto validFrame = [](const FramebufferData& data, int stride, bool stereo) {
        if (data.width <= 0 || data.height <= 0 || data.dataWindow.size() != QSize(data.width, data.height)) return false;
        const uint64_t count = uint64_t(data.width) * uint64_t(data.height);
        if (count > std::numeric_limits<int>::max() / 4) return false;
        return (stereo || data.pixels.size() == count * stride)
          && (data.deepCoverage.empty() || data.deepCoverage.size() == count);
    };
    const auto& data = *linear.data;
    const bool stereo = bool(data.stereo[0]);
    if ((linear.stride != 1 && linear.stride != 4) || (linear.stride == 1 && linear.names.size() != 1)
        || !validFrame(data, linear.stride, stereo) || stereo != bool(data.stereo[1])
        || snapshot.image.size() != QSize(data.width, data.height))
        return QObject::tr("The linear preview buffer is incomplete.");
    if (stereo && (linear.stride != 4 || !validFrame(*data.stereo[0], 4, false)
        || !validFrame(*data.stereo[1], 4, false)))
        return QObject::tr("The stereo linear preview is incomplete.");
    for (int component : linear.rgb)
        if (component < -1 || component >= linear.stride) return QObject::tr("Invalid linear preview channels.");
    if (!std::isfinite(linear.exposure) || !std::isfinite(std::exp2(linear.exposure)))
        return QObject::tr("Invalid linear preview exposure.");
    if (linear.opacity && (linear.opacity->window != data.dataWindow
        || linear.opacity->values.size() != uint64_t(data.width) * data.height))
        return QObject::tr("The linear preview mask does not match the canvas.");
    const auto finiteRect = [](const QRectF& rect) {
        return std::isfinite(rect.x()) && std::isfinite(rect.y())
          && std::isfinite(rect.width()) && std::isfinite(rect.height())
          && std::isfinite(rect.x() + rect.width()) && std::isfinite(rect.y() + rect.height());
    };
    const auto& geometry = snapshot.geometry;
    if (!finiteRect(geometry.displayPixels) || geometry.displayPixels.isEmpty()
        || !finiteRect(geometry.visiblePixels)
        || (!geometry.visiblePixels.isEmpty()
            && !QRectF(0., 0., data.width, data.height).contains(geometry.visiblePixels)))
        return QObject::tr("Invalid linear preview canvas geometry.");
    return {};
}

QImage PreviewImage::render(const Snapshot& snapshot, int maxWidth, const QColor& background)
{
    return render(snapshot, snapshot.geometry.outputSize(maxWidth), Qt::SmoothTransformation, background);
}

QImage PreviewImage::render(const Snapshot& snapshot, const QSize& size,
                            Qt::TransformationMode transformation, const QColor& background)
{
    const QImage& source = snapshot.image;
    if (source.isNull()) return {};
    const Geometry& geometry = snapshot.geometry;
    if (size.isEmpty() || geometry.displayPixels.isEmpty()
        || int64_t(size.width()) * size.height() > std::numeric_limits<int>::max() / 4) return {};
    QImage output(size, QImage::Format_ARGB32_Premultiplied);
    if (output.isNull()) return {};
    output.fill(background);
    if (!geometry.visiblePixels.isEmpty()) {
        QPainter painter(&output);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, transformation == Qt::SmoothTransformation);
        painter.setTransform(geometry.imageToOutput(size));
        painter.setClipRect(geometry.visiblePixels);
        painter.drawImage(geometry.visiblePixels, source, geometry.visiblePixels);
    }
    {
        QPainter painter(&output);
        const auto transform = geometry.imageToOutput(size);
        AnomalyMarkers::draw(painter, snapshot.anomalies, geometry.visiblePixels,
          snapshot.coverage, transform, transform.mapRect(geometry.visiblePixels).intersected(output.rect()));
    }
    return output;
}
