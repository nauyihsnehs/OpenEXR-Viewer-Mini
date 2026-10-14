#include "Masking.h"
#include <model/OpenEXRImage.h>
#include <model/framebuffer/FramebufferLoader.h>
#include <OpenEXR/ImfChannelList.h>
#include <OpenEXR/ImfPartType.h>
#include <QFileInfo>
#include <QImageReader>
#include <QRgba64>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
float normalized(double value)
{
    if (std::isnan(value) || value <= 0.) return 0.f;
    return float(std::min(1., value));
}

QRect rectangle(const Imath::Box2i& box)
{
    const int64_t width = int64_t(box.max.x) - box.min.x + 1;
    const int64_t height = int64_t(box.max.y) - box.min.y + 1;
    if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max()
        || height > std::numeric_limits<int>::max())
        throw std::runtime_error("Invalid mask display window.");
    return QRect(box.min.x, box.min.y, int(width), int(height));
}

float sample(const MaskFile& mask, double x, double y)
{
    x = std::max(double(mask.displayWindow.left()), std::min(double(mask.displayWindow.right()), x));
    y = std::max(double(mask.displayWindow.top()), std::min(double(mask.displayWindow.bottom()), y));
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const double fx = x - x0, fy = y - y0;
    const auto tap = [&](int64_t px, int64_t py) {
        if (px < mask.plane.window.left() || px > mask.plane.window.right()
            || py < mask.plane.window.top() || py > mask.plane.window.bottom()) return 0.f;
        return mask.plane.values[size_t(py - mask.plane.window.y()) * mask.plane.window.width()
                                 + size_t(px - mask.plane.window.x())];
    };
    return float(tap(x0, y0) * (1-fx) * (1-fy)
      + tap(std::min(int64_t(x0)+1, int64_t(mask.displayWindow.right())), y0) * fx * (1-fy)
      + tap(x0, std::min(int64_t(y0)+1, int64_t(mask.displayWindow.bottom()))) * (1-fx) * fy
      + tap(std::min(int64_t(x0)+1, int64_t(mask.displayWindow.right())),
            std::min(int64_t(y0)+1, int64_t(mask.displayWindow.bottom()))) * fx * fy);
}
}

bool Masking::sameAspect(QSize first, QSize second)
{
    return first.width() > 0 && first.height() > 0 && second.width() > 0 && second.height() > 0
        && int64_t(first.width()) * second.height() == int64_t(second.width()) * first.height();
}

Masking::Sample Masking::sampleKey(const FramebufferData& data, int stride, int x, int y)
{
    Sample result;
    if ((stride != 1 && stride != 4) || x < 0 || y < 0 || x >= data.width || y >= data.height)
        return result;
    const size_t p = size_t(y) * data.width + x;
    if (!data.covers(p)) return result;
    result.position = data.dataWindow.topLeft() + QPoint(x, y);
    result.scalar = stride == 1;
    if (data.stereo[0]) {
        bool covered = false;
        for (int c = 0; c < 3; ++c) {
            const auto& eye = *data.stereo[c == 0 ? 0 : 1];
            if (!eye.dataWindow.contains(result.position)) continue;
            const QPoint local = result.position - eye.dataWindow.topLeft();
            const size_t ep = size_t(local.y()) * eye.width + local.x();
            if (!eye.covers(ep)) continue;
            result.values[c] = eye.pixels[4 * ep + c];
            covered = true;
        }
        if (!covered) return result;
    } else {
        for (int c = 0; c < (result.scalar ? 1 : 3); ++c)
            result.values[c] = data.pixels[p * stride + c];
    }
    result.valid = std::all_of(result.values.begin(), result.values.end(),
      [](float value) { return std::isfinite(value); });
    return result;
}

QString Masking::unavailable(const MaskState& state, QSize referenceSize)
{
    if (state.mode != MaskState::File) return {};
    if (!state.file) return QObject::tr("Import a PNG or EXR mask first.");
    if (!sameAspect(state.file->displaySize, referenceSize))
        return QObject::tr("Mask not applied: %1 × %2 does not match this Part's original aspect ratio (%3 × %4).")
          .arg(state.file->displaySize.width()).arg(state.file->displaySize.height())
          .arg(referenceSize.width()).arg(referenceSize.height());
    return {};
}

Masking::LoadResult Masking::load(const QString& path, int part, const QString& channel,
                                const Cancellation& cancel)
{
    auto mask = std::make_shared<MaskFile>();
    try {
        if (cancel->load()) return {};
        mask->path = path;
        if (QFileInfo(path).suffix().compare("png", Qt::CaseInsensitive) == 0) {
            QImageReader reader(path, "png");
            const QSize size = reader.size();
            if (size.width() <= 0 || size.height() <= 0
                || uint64_t(size.width()) * size.height() > uint64_t(std::numeric_limits<int>::max()) / 8)
                return {{}, QObject::tr("Invalid or excessive PNG mask dimensions.")};
            QImage image = reader.read();
            if (image.isNull()) return {{}, reader.errorString()};
            if (cancel->load()) return {};
            image = image.convertToFormat(QImage::Format_RGBA64);
            if (image.isNull()) return {{}, QObject::tr("Unable to allocate mask image.")};
            mask->parts = QStringList{QObject::tr("PNG")};
            mask->channels = QStringList{"Luminance", "R", "G", "B", "A"};
            mask->channel = channel.isEmpty() ? "Luminance" : channel;
            if (!mask->channels.contains(mask->channel)) return {{}, QObject::tr("Unknown PNG mask channel.")};
            mask->displaySize = image.size();
            mask->displayWindow = mask->plane.window = image.rect();
            mask->plane.values.resize(size_t(image.width()) * image.height());
            for (int y = 0; y < image.height(); ++y) {
                if (cancel->load()) return {};
                const auto* row = reinterpret_cast<const QRgba64*>(image.constScanLine(y));
                for (int x = 0; x < image.width(); ++x) {
                    const auto p = row[x];
                    const double value = mask->channel == "R" ? p.red() : mask->channel == "G" ? p.green()
                      : mask->channel == "B" ? p.blue() : mask->channel == "A" ? p.alpha()
                      : .2126 * p.red() + .7152 * p.green() + .0722 * p.blue();
                    mask->plane.values[size_t(y) * image.width() + x] = normalized(value / 65535.);
                }
            }
        } else if (QFileInfo(path).suffix().compare("exr", Qt::CaseInsensitive) == 0) {
            const auto input = OpenEXRImage::prepareInput(path, cancel);
            if (cancel->load()) return {};
            if (!input || input->radiance) return {{}, QObject::tr("The mask must be an EXR image.")};
            for (int i = 0; i < input->parts(); ++i) {
                const auto& header = input->header(i);
                mask->parts.append(header.hasName() ? QString::fromStdString(header.name())
                                                   : QObject::tr("Part %1").arg(i));
            }
            if (part < 0 || part >= input->parts()) return {{}, QObject::tr("Invalid mask Part.")};
            mask->part = part;
            const auto& header = input->header(part);
            for (auto it = header.channels().begin(); it != header.channels().end(); ++it)
                mask->channels.append(QString::fromStdString(it.name()));
            mask->displayWindow = rectangle(header.displayWindow());
            mask->displaySize = mask->displayWindow.size();
            if (header.type() != Imf::SCANLINEIMAGE && header.type() != Imf::TILEDIMAGE)
                return {{}, QObject::tr("Deep EXR masks are unsupported. Select a flat Part or another mask."), mask};
            if (mask->channels.isEmpty()) return {{}, QObject::tr("The mask has no channels.")};
            mask->channel = channel;
            if (mask->channel.isEmpty()) {
                for (const QString candidate : {QString("Y"), QString("A"), QString("R")})
                    if (mask->channels.contains(candidate)) { mask->channel = candidate; break; }
                if (mask->channel.isEmpty()) mask->channel = mask->channels.first();
            }
            if (!mask->channels.contains(mask->channel)) return {{}, QObject::tr("The mask channel no longer exists.")};
            const auto decoded = FramebufferLoader::decode(input, part, FramebufferLoader::Scalar,
              {{mask->channel.toStdString(), "", "", ""}}, cancel);
            if (!decoded.data) return {{}, decoded.error, mask};
            mask->plane.window = decoded.data->dataWindow;
            mask->plane.values = decoded.data->pixels;
            for (size_t i = 0; i < mask->plane.values.size(); ++i) {
                if ((i & 4095) == 0 && cancel->load()) return {};
                mask->plane.values[i] = normalized(mask->plane.values[i]);
            }
        } else return {{}, QObject::tr("Choose a PNG or EXR mask.")};
        return cancel->load() ? LoadResult() : LoadResult{mask, {}};
    } catch (const std::exception& error) {
        return {{}, QString::fromUtf8(error.what()), mask->parts.isEmpty() ? nullptr : mask};
    }
}

std::shared_ptr<const Masking::Snapshot> Masking::evaluate(const MaskState& state,
    QSize referenceSize, const FramebufferData& data, int stride, const Cancellation& cancel)
{
    auto result = std::make_shared<Snapshot>();
    result->state = state;
    result->error = unavailable(state, referenceSize);
    if (state.mode == MaskState::Off || !result->error.isEmpty()) return result;
    auto plane = std::make_shared<MaskPlane>();
    plane->window = data.dataWindow;
    plane->values.resize(size_t(data.width) * data.height, 0.f);
    for (int y = 0; y < data.height; ++y) {
        if (cancel->load()) return {};
        for (int x = 0; x < data.width; ++x) {
            const size_t p = size_t(y) * data.width + x;
            if (!data.covers(p)) continue;
            float value;
            if (state.mode == MaskState::File) {
                const auto& file = *state.file;
                const double u = (double(data.dataWindow.x()) + x - data.displayWindow.x() + .5) / data.displayWindow.width();
                const double v = (double(data.dataWindow.y()) + y - data.displayWindow.y() + .5) / data.displayWindow.height();
                if (u < 0. || u >= 1. || v < 0. || v >= 1.) continue;
                value = sample(file, file.displayWindow.x() + u * file.displaySize.width() - .5,
                                     file.displayWindow.y() + v * file.displaySize.height() - .5);
            } else {
                const auto sample = sampleKey(data, stride, x, y);
                bool match = sample.valid;
                for (int c = 0; match && c < (sample.scalar ? 1 : 3); ++c) {
                    const double target = sample.scalar ? state.scalar : state.color[c];
                    match = std::abs(double(sample.values[c]) - target) <= state.tolerance;
                }
                value = match ? 0.f : 1.f;
            }
            plane->values[p] = state.inverted ? 1.f - value : value;
        }
    }
    result->opacity = plane;
    return result;
}

void Masking::apply(QImage& image, const MaskPlane& opacity, const Cancellation& cancel)
{
    if (image.isNull() || image.size() != opacity.window.size()) return;
    image = image.convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull()) return;
    for (int y = 0; y < image.height(); ++y) {
        if (cancel->load()) return;
        uchar* row = image.scanLine(y);
        for (int x = 0; x < image.width(); ++x) {
            const float value = opacity.values[size_t(y) * image.width() + x];
            row[4*x+3] = uchar(std::round(row[4*x+3] * value));
            if (!row[4*x+3]) std::fill(row + 4*x, row + 4*x+3, 0);
        }
    }
}
