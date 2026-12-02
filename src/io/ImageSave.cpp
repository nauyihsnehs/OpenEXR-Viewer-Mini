#include "ImageSave.h"
#include <model/RadianceInput.h>
#include <util/ResolutionLevels.h>
#include <limits>
#include <util/PreviewImage.h>
#include <util/AnomalyMarkers.h>
#include <QPainter>
#include <OpenEXR/ImfEnvmapAttribute.h>

#include <model/OpenEXRImage.h>
#include <model/framebuffer/FramebufferModel.h>
#include <model/framebuffer/ToneMapping.h>
#include <util/ColorTransform.h>

#include <OpenEXR/ImfChannelList.h>
#include <OpenEXR/ImfDeepFrameBuffer.h>
#include <OpenEXR/ImfDeepScanLineOutputFile.h>
#include <OpenEXR/ImfDeepScanLineOutputPart.h>
#include <OpenEXR/ImfChromaticitiesAttribute.h>
#include <OpenEXR/ImfFrameBuffer.h>
#include <OpenEXR/ImfHeader.h>
#include <OpenEXR/ImfInputPart.h>
#include <OpenEXR/ImfMultiPartOutputFile.h>
#include <OpenEXR/ImfOutputFile.h>
#include <OpenEXR/ImfOutputPart.h>
#include <OpenEXR/ImfPartType.h>
#include <OpenEXR/ImfTiledInputPart.h>
#include <OpenEXR/ImfTileDescription.h>

#include <Imath/ImathBox.h>
#include <Imath/half.h>

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <OpenEXR/ImfIO.h>
#include <QImage>
#include <model/framebuffer/FramebufferLoader.h>
#include <QImageWriter>
#include <QObject>
#include <QRect>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <new>
#include <stdexcept>
#include <vector>
#include <utility>

namespace
{
    struct ChannelData {
        std::string        name;
        std::string        sourceName;
        int                xSampling;
        int                ySampling;
        int                width;
        int                height;
        bool               color = false;
        std::vector<float> pixels;
    };

    struct PartData {
        std::string              name;
        int                      width;
        int                      height;
        float                    pixelAspect;
        Imath::Box2i             dataWindow;
        Imath::Box2i             displayWindow;
        bool                     hasChromaticities = false;
        Imf::Chromaticities       chromaticities;
        ViewMetadata             views;
        int envmap = -1;
        std::vector<ChannelData> channels;
        std::shared_ptr<const DeepSamples> deep;
    };

    Qt::TransformationMode transformation(const ImageSave::Options& options)
    {
        return options.resampling == ImageSave::Nearest ? Qt::FastTransformation : Qt::SmoothTransformation;
    }

    template<class Sample>
    float resample(double x, double y, int width, int height,
                   ImageSave::Resampling filter, const Sample& sample)
    {
        x = std::max(0., std::min(double(width - 1), x));
        y = std::max(0., std::min(double(height - 1), y));
        if (filter == ImageSave::Nearest)
            return sample(int(std::floor(x + .5)), int(std::floor(y + .5)));
        const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
        const int x1 = std::min(x0 + 1, width - 1), y1 = std::min(y0 + 1, height - 1);
        const double dx = x - x0, dy = y - y0;
        if (dx == 0. && dy == 0.) return sample(x0, y0);
        double value = 0.;
        const auto tap = [&](int sx, int sy, double weight) {
            if (weight > 0.) value += weight * sample(sx, sy);
        };
        tap(x0, y0, (1. - dx) * (1. - dy));
        tap(x1, y0, dx * (1. - dy));
        tap(x0, y1, (1. - dx) * dy);
        tap(x1, y1, dx * dy);
        const double limit = std::numeric_limits<float>::max();
        return float(std::isfinite(value) ? std::max(-limit, std::min(limit, value)) : value);
    }

    QSize windowSize(const Imath::Box2i& window)
    {
        const int64_t width = int64_t(window.max.x) - window.min.x + 1;
        const int64_t height = int64_t(window.max.y) - window.min.y + 1;
        if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max()
            || height > std::numeric_limits<int>::max())
            throw std::runtime_error("Invalid or excessive source window dimensions.");
        return QSize(int(width), int(height));
    }

    int64_t scaledBoundary(int64_t position, int origin, int inputSize, int outputSize, bool upper)
    {
        const int64_t value = (position - origin) * outputSize;
        const int64_t quotient = value / inputSize, remainder = value % inputSize;
        return quotient + (upper ? int(remainder > 0) : -int(remainder < 0));
    }

    void resizePart(PartData& part, const ImageSave::Options& options)
    {
        const QSize canvas = windowSize(part.displayWindow);
        const auto data = part.dataWindow;
        const auto display = part.displayWindow;
        const QSize size = options.outputSize;
        const int64_t left = scaledBoundary(data.min.x, display.min.x, canvas.width(), size.width(), false);
        const int64_t top = scaledBoundary(data.min.y, display.min.y, canvas.height(), size.height(), false);
        const int64_t right = scaledBoundary(int64_t(data.max.x) + 1, display.min.x, canvas.width(), size.width(), true);
        const int64_t bottom = scaledBoundary(int64_t(data.max.y) + 1, display.min.y, canvas.height(), size.height(), true);
        const int64_t width = right - left, height = bottom - top;
        const int minimum = std::numeric_limits<int>::min(), maximum = std::numeric_limits<int>::max();
        if (left < minimum || top < minimum || right - 1 > maximum || bottom - 1 > maximum
            || width <= 0 || height <= 0 || width > maximum || height > maximum
            || !ImageSave::validOutputSize(QSize(int(width), int(height))))
            throw std::runtime_error("The resized EXR data window is too large.");
        const size_t count = size_t(width) * size_t(height);
        if (part.channels.size() > std::numeric_limits<size_t>::max() / sizeof(float) / count)
            throw std::runtime_error("The resized EXR channel allocation is too large.");
        const double sx = double(canvas.width()) / size.width();
        const double sy = double(canvas.height()) / size.height();
        for (auto& channel : part.channels) {
            std::vector<float> pixels(count);
            const auto sample = [&](int x, int y) { return channel.pixels[size_t(y) * channel.width + x]; };
            for (int y = 0; y < int(height); ++y) {
                const double sourceY = (top + y + .5) * sy - .5 + double(display.min.y) - data.min.y;
                for (int x = 0; x < int(width); ++x) {
                    const double sourceX = (left + x + .5) * sx - .5 + double(display.min.x) - data.min.x;
                    pixels[size_t(y) * size_t(width) + x] = resample(
                      sourceX, sourceY, channel.width, channel.height, options.resampling, sample);
                }
            }
            channel.pixels = std::move(pixels);
            channel.width = int(width); channel.height = int(height);
            channel.xSampling = channel.ySampling = 1;
        }
        part.width = int(width); part.height = int(height);
        part.dataWindow = Imath::Box2i(Imath::V2i(int(left), int(top)), Imath::V2i(int(right - 1), int(bottom - 1)));
        part.displayWindow = Imath::Box2i(Imath::V2i(0, 0), Imath::V2i(size.width() - 1, size.height() - 1));
        part.envmap = -1;
    }

    ImageSave::Result result(
      ImageSave::Status  status,
      const QString&     message,
      const QStringList& paths = QStringList())
    {
        ImageSave::Result r;
        r.status  = status;
        r.message = message;
        r.paths   = paths;
        return r;
    }

    // Qt owns the path and the temporary file, so all OpenEXR writers support Unicode.
    class QtOutputStream : public Imf::OStream {
      public:
        explicit QtOutputStream(const QString& path)
          : Imf::OStream(path.toUtf8().constData()), file(path)
        {
            file.setDirectWriteFallback(false);
            if (!file.open(QIODevice::WriteOnly)) fail();
        }
        void write(const char bytes[], int count) override
        {
            if (count < 0) fail(QStringLiteral("Invalid EXR write size."));
            if (file.write(bytes, count) != count) fail();
        }
        uint64_t tellp() override
        {
            const qint64 position = file.pos();
            if (position < 0) fail();
            return uint64_t(position);
        }
        void seekp(uint64_t position) override
        {
            if (position > uint64_t(std::numeric_limits<qint64>::max()))
                fail(QStringLiteral("EXR output offset exceeds the file size limit."));
            if (!file.seek(qint64(position))) fail();
        }
        void commit()
        {
            if (!file.commit()) fail();
        }
      private:
        void fail(const QString& reason = QString())
        {
            const QString error = reason.isEmpty() ? file.errorString() : reason;
            // Some OpenEXR destructors absorb stream errors. Never commit after one.
            file.cancelWriting();
            throw std::runtime_error(error.toUtf8().constData());
        }
        QSaveFile file;
    };

    QString normalizedPath(const QString& path, ImageSave::Format format)
    {
        const QFileInfo info(path);
        return info.path() + "/" + info.completeBaseName() + "." + ImageSave::extension(format);
    }

    std::vector<double> bracketExposureValues(const ImageSave::Options& options)
    {
        int count = std::max(3, std::min(9, options.bracketCount));
        if (count % 2 == 0) ++count;
        const double step = options.bracketStepEv <= 0. ? 2. : options.bracketStepEv;
        const double start = options.bracketCenterEv - step * (count / 2);
        std::vector<double> values;
        for (int i = 0; i < count; ++i) values.push_back(start + step * i);
        return values;
    }

    QStringList plannedPaths(const ImageSave::Options& options)
    {
        const QString path = normalizedPath(options.path, options.format);
        if (options.processing != ImageSave::ExposureBracket) return {path};
        const QFileInfo info(path);
        QStringList paths;
        for (double ev : bracketExposureValues(options)) {
            QString token = QString::number(std::fabs(ev), 'f', 3);
            while (token.contains('.') && token.endsWith('0')) token.chop(1);
            if (token.endsWith('.')) token.chop(1);
            token.replace('.', 'p');
            paths << info.path() + "/" + info.completeBaseName() + "_ev"
              + (ev < -0.0005 ? "-" : "+") + token + "." + info.suffix();
        }
        return paths;
    }

    QStringList existingPaths(const ImageSave::Options& options)
    {
        QStringList conflicts;
        for (const auto& path : plannedPaths(options))
            if (QFileInfo::exists(path)) conflicts << path;
        return conflicts;
    }

    QString uniqueOutputPath(const ImageSave::Options& options)
    {
        const QFileInfo info(normalizedPath(options.path, options.format));
        const QString base = info.path() + "/" + info.completeBaseName();
        for (int i = 1; i < 10000; ++i) {
            auto candidate = options;
            candidate.path = QString("%1_%2.%3").arg(base).arg(i, 3, 10, QChar('0')).arg(info.suffix());
            if (existingPaths(candidate).isEmpty()) return candidate.path;
        }
        return {}; // Exhaustion must never turn Auto Rename into Overwrite.
    }

    QByteArray writerFormat(ImageSave::Format format)
    {
        if (format == ImageSave::FormatJpeg) return "jpg";
        if (format == ImageSave::FormatPng) return "png";
        return {};
    }

    ImageSave::Result writeImage(const QImage& image, const ImageSave::Options& options,
                                 const QString& path)
    {
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly)) return result(ImageSave::StatusFailed, file.errorString());
        {
            QImageWriter writer(&file, writerFormat(options.format));
            if (options.format == ImageSave::FormatJpeg) writer.setQuality(options.quality);
            if (!writer.write(image)) return result(ImageSave::StatusFailed, writer.errorString());
        }
        if (!file.commit()) return result(ImageSave::StatusFailed, file.errorString());
        return result(ImageSave::StatusSaved, QObject::tr("Saved %1").arg(path), {path});
    }

    Imf::Compression exrCompression(ImageSave::ExrCompression compression)
    {
        switch (compression) {
            case ImageSave::CompressionNone:
                return Imf::Compression::NO_COMPRESSION;
            case ImageSave::CompressionRle:
                return Imf::Compression::RLE_COMPRESSION;
            case ImageSave::CompressionPiz:
                return Imf::Compression::PIZ_COMPRESSION;
            case ImageSave::CompressionDwaa:
                return Imf::Compression::DWAA_COMPRESSION;
            case ImageSave::CompressionDwab:
                return Imf::Compression::DWAB_COMPRESSION;
            case ImageSave::CompressionZip:
            default:
                return Imf::Compression::ZIP_COMPRESSION;
        }
    }

    Imf::PixelType exrPixelType(ImageSave::ExrPixelType type)
    {
        if (type == ImageSave::PixelHalf) return Imf::PixelType::HALF;
        return Imf::PixelType::FLOAT;
    }

    bool colorChannelName(const std::string& name)
    {
        std::string  leaf = name;
        const size_t dot  = leaf.find_last_of('.');
        if (dot != std::string::npos) leaf = leaf.substr(dot + 1);

        return leaf == "R" || leaf == "G" || leaf == "B" || leaf == "A"
               || leaf == "Y" || leaf == "RY" || leaf == "BY";
    }

    bool colorValueChannel(const std::string& name, const std::vector<std::string>& sourceNames)
    {
        const auto dot = name.find_last_of('.');
        const auto prefix = dot == std::string::npos ? std::string() : name.substr(0, dot + 1);
        const auto leaf = name.substr(prefix.size());
        if (leaf == "R" || leaf == "G" || leaf == "B" || leaf == "RY" || leaf == "BY") return true;
        if (leaf != "Y") return false;
        // A selected Y can belong to a vector whose X/Z were not selected.
        return std::find(sourceNames.begin(), sourceNames.end(), prefix + "X") == sourceNames.end()
          || std::find(sourceNames.begin(), sourceNames.end(), prefix + "Z") == sourceNames.end();
    }

    size_t checkedSampleCount(int width, int height)
    {
        if (width <= 0 || height <= 0)
            throw std::runtime_error("Invalid dimensions for export pixel processing.");
        const uint64_t count = uint64_t(width) * uint64_t(height);
        if (count > std::numeric_limits<size_t>::max() / sizeof(float)
            || count > std::vector<float>().max_size())
            throw std::runtime_error("The export pixel processing buffer is too large.");
        return size_t(count);
    }

    template<class Sample>
    float repairSample(float value, int x, int y, int width, int height, const Sample& sample)
    {
        if (std::isfinite(value)) return value;
        double sum = 0.;
        int count = 0;
        for (int ny = std::max(0, y - 1); ny <= std::min(height - 1, y + 1); ++ny) {
            for (int nx = std::max(0, x - 1); nx <= std::min(width - 1, x + 1); ++nx) {
                if (nx == x && ny == y) continue;
                const float neighbor = sample(nx, ny);
                if (std::isfinite(neighbor)) { sum += neighbor; ++count; }
            }
        }
        return count ? float(sum / count) : 0.f;
    }

    std::vector<float> processedColorPixels(const ChannelData& channel, const ImageSave::Options& options)
    {
        const size_t count = checkedSampleCount(channel.width, channel.height);
        if (channel.pixels.size() != count)
            throw std::runtime_error("The EXR channel buffer is incomplete.");
        std::vector<float> pixels(count);
        const auto sample = [&](int x, int y) { return channel.pixels[size_t(y) * channel.width + x]; };
        for (int y = 0; y < channel.height; ++y) {
            for (int x = 0; x < channel.width; ++x) {
                float value = sample(x, y);
                if (options.repairNonFiniteColors)
                    value = repairSample(value, x, y, channel.width, channel.height, sample);
                if (options.clampNegativeColors && std::isfinite(value) && value < 0.f) value = 0.f;
                pixels[size_t(y) * channel.width + x] = value;
            }
        }
        return pixels;
    }

    std::vector<int> selectedChannelIndexes(
      const std::vector<std::string>& names, ImageSave::ChannelScope scope)
    {
        std::vector<int> indexes;

        for (int i = 0; i < static_cast<int>(names.size()); i++) {
            if (scope == ImageSave::ChannelsAll || colorChannelName(names[i])) {
                indexes.push_back(i);
            }
        }

        return indexes;
    }

    int sampledSize(int size, int sampling)
    {
        return (size + sampling - 1) / sampling;
    }

    Imath::Box2i boxForSize(int width, int height)
    {
        return Imath::Box2i(
          Imath::V2i(0, 0),
          Imath::V2i(width - 1, height - 1));
    }

    Imath::Box2i boxFromRect(const QRect& rect, int width, int height)
    {
        if (!rect.isValid()) return boxForSize(width, height);

        return Imath::Box2i(
          Imath::V2i(rect.x(), rect.y()),
          Imath::V2i(
            int(int64_t(rect.x()) + rect.width() - 1),
            int(int64_t(rect.y()) + rect.height() - 1)));
    }

    QString safeName(const std::string& name)
    {
        QString result = QString::fromStdString(name);
        result.replace(" ", "_");
        result.replace("/", "_");
        result.replace("\\", "_");
        if (result.isEmpty()) result = "part";
        return result;
    }

    void selectDeepChannels(PartData& part, std::vector<std::string> names,
                            ImageSave::ChannelScope scope)
    {
        const auto selected = selectedChannelIndexes(names, scope);
        if (selected.empty()) return;
        std::vector<std::string> output;
        for (int i : selected) output.push_back(names[i]);
        for (const std::string dependency : {std::string("Z"), std::string("A")})
            if (std::find(output.begin(), output.end(), dependency) == output.end())
                output.push_back(dependency);
        for (const auto& name : output) {
            if (!part.deep->find(name)) throw std::runtime_error("Missing deep channel: " + name);
            ChannelData channel;
            channel.name = channel.sourceName = name;
            channel.xSampling = channel.ySampling = 1;
            channel.width = part.width; channel.height = part.height;
            part.channels.push_back(std::move(channel));
        }
    }

    PartData
    activePart(const FramebufferModel* model, ImageSave::ChannelScope scope, const QRect& crop,
               const Masking::Snapshot* mask, bool fullSampling)
    {
        PartData part;
        part.name        = "active";
        part.views       = model->rawViews();
        part.envmap      = model->rawEnvmap();
        part.width       = model->width();
        part.height      = model->height();
        part.pixelAspect = model->pixelAspectRatio();
        part.dataWindow
          = boxFromRect(model->getDataWindow(), part.width, part.height);
        part.displayWindow
          = boxFromRect(model->getDisplayWindow(), part.width, part.height);
        if (!crop.isEmpty()) {
            // The display canvas is the common crop; the data window retains
            // only existing source pixels, leaving missing areas transparent.
            const QRect data = crop.intersected(model->getDataWindow()).intersected(model->getDisplayWindow());
            if (data.isEmpty())
                throw std::runtime_error("The crop contains no active source pixels to export. Use Current View for an empty transparent crop.");
            part.width = data.width(); part.height = data.height();
            part.dataWindow = boxFromRect(data, part.width, part.height);
            part.displayWindow = boxFromRect(crop, crop.width(), crop.height());
            if (crop != model->getDisplayWindow()) part.envmap = -1;
        }
        if (const auto* chromaticities = model->rawChromaticities()) {
            part.hasChromaticities = true;
            part.chromaticities = *chromaticities;
        }

        const std::vector<std::string> names = model->rawChannelNames();
        if (model->deepSamples()) {
            part.deep = model->deepSamples();
            if (part.deep->header.hasName()) part.name = part.deep->header.name();
            selectDeepChannels(part, names, scope);
            return part;
        }
        const std::vector<int> indexes = selectedChannelIndexes(names, scope);
        const std::vector<int> components = model->rawChannelComponents();
        const auto sampling = model->rawChannelSampling();
        const std::vector<float>& raw  = model->getRawPixels();
        const int rawCount = model->rawPixelStride();
        const auto opacity = mask && mask->state.mode != MaskState::Off ? mask->opacity : nullptr;
        const auto leafName = [](const std::string& name) {
            const auto dot = name.find_last_of('.');
            return name.substr(dot == std::string::npos ? 0 : dot + 1);
        };
        const bool chroma = opacity && rawCount == 4 && std::any_of(names.begin(), names.end(),
          [&](const std::string& name) { return leafName(name) == "RY"; });
        const auto& sourceRgb = model->getSourceRgbPixels();
        const auto alphaAt = [&](size_t localX, size_t localY) {
            return opacity ? opacity->values[localY * model->width() + localX] : 1.f;
        };
        bool hasAlpha = false;

        part.channels.reserve(indexes.size());

        for (int srcIndex : indexes) {
            ChannelData channel;
            channel.name       = names[srcIndex];
            if (chroma && components[srcIndex] < 3) {
                const auto dot = channel.name.find_last_of('.');
                const auto prefix = dot == std::string::npos ? std::string() : channel.name.substr(0, dot + 1);
                channel.name = prefix + std::string(1, "RGB"[components[srcIndex]]);
            }
            channel.sourceName = channel.name;
            channel.color = (chroma && components[srcIndex] < 3)
              || colorValueChannel(names[srcIndex], model->sourceChannelNames());
            channel.xSampling = sampling[srcIndex].x();
            channel.ySampling = sampling[srcIndex].y();
            const auto leaf = leafName(channel.name);
            hasAlpha = hasAlpha || leaf == "A";
            const bool multiply = opacity && (leaf == "R" || leaf == "G" || leaf == "B" || leaf == "Y" || leaf == "A");
            if (multiply || fullSampling) channel.xSampling = channel.ySampling = 1;
            if (!crop.isEmpty() && (part.dataWindow.min.x % channel.xSampling != 0
                || part.dataWindow.min.y % channel.ySampling != 0
                || part.width % channel.xSampling != 0 || part.height % channel.ySampling != 0)) {
                // OpenEXR requires aligned sampled windows. Arbitrary pixel
                // crops use the loader's expanded source samples at 1x1.
                channel.xSampling = channel.ySampling = 1;
            }
            const auto firstSample = [](int minimum, int step) {
                return (int64_t(minimum) / step + (minimum % step > 0 ? 1 : 0)) * step;
            };
            const int64_t firstX = firstSample(part.dataWindow.min.x, channel.xSampling);
            const int64_t firstY = firstSample(part.dataWindow.min.y, channel.ySampling);
            channel.width = int((int64_t(part.dataWindow.max.x) - firstX) / channel.xSampling + 1);
            channel.height = int((int64_t(part.dataWindow.max.y) - firstY) / channel.ySampling + 1);
            channel.pixels.resize(size_t(channel.width) * channel.height);
            for (int y = 0; y < channel.height; ++y)
                for (int x = 0; x < channel.width; ++x) {
                    const size_t localX = size_t(firstX + int64_t(x) * channel.xSampling - model->getDataWindow().x());
                    const size_t localY = size_t(firstY + int64_t(y) * channel.ySampling - model->getDataWindow().y());
                    const size_t component = (localY * model->width() + localX) * rawCount + components[srcIndex];
                    const float original = chroma && components[srcIndex] < 3 ? sourceRgb[component] : raw[component];
                    const float weight = multiply ? alphaAt(localX, localY) : 1.f;
                    channel.pixels[size_t(y) * channel.width + x] = weight == 0.f ? 0.f : original * weight;
                }

            part.channels.push_back(channel);
        }

        if (opacity && !hasAlpha) {
            if (part.channels.empty()) throw std::runtime_error("No selected source channels to mask.");
            ChannelData alpha;
            const auto dot = names.front().find_last_of('.');
            alpha.name = (dot == std::string::npos ? std::string() : names.front().substr(0, dot + 1)) + "A";
            alpha.sourceName = alpha.name;
            alpha.xSampling = alpha.ySampling = 1;
            alpha.width = part.width; alpha.height = part.height;
            alpha.pixels.resize(size_t(part.width) * part.height);
            for (int y = 0; y < part.height; ++y)
                for (int x = 0; x < part.width; ++x) {
                    const size_t localX = size_t(int64_t(part.dataWindow.min.x) + x - model->getDataWindow().x());
                    const size_t localY = size_t(int64_t(part.dataWindow.min.y) + y - model->getDataWindow().y());
                    alpha.pixels[size_t(y) * part.width + x] = alphaAt(localX, localY);
                }
            part.channels.push_back(std::move(alpha));
        }

        return part;
    }

    PartData readSourcePart(
      OpenEXRImage*           image,
      int                     partIndex,
      ImageSave::ChannelScope scope,
      bool                    prefixNames, ResolutionLevel level)
    {
        const Imf::Header& header = image->header(partIndex);
        const auto geometry = ResolutionLevels::query(image->sharedEXR(), partIndex, level);
        const auto dataWindow = geometry.data;
        const bool tiled = geometry.tiled;

        PartData part;
        const int64_t width = int64_t(dataWindow.max.x) - dataWindow.min.x + 1;
        const int64_t height = int64_t(dataWindow.max.y) - dataWindow.min.y + 1;
        if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / 4
            || height > std::numeric_limits<int>::max() / 4
            || width * height > std::numeric_limits<int>::max() / 4)
            throw std::runtime_error("The selected resolution level is too large to export safely.");
        part.width = int(width);
        part.views         = ViewMetadata::read(header);
        if (const auto* env = header.findTypedAttribute<Imf::EnvmapAttribute>("envmap"))
            part.envmap = int(env->value());
        part.height = int(height);
        part.pixelAspect   = header.pixelAspectRatio();
        part.dataWindow    = dataWindow;
        part.displayWindow = geometry.display;
        if (const auto* attribute
            = header.findTypedAttribute<Imf::ChromaticitiesAttribute>("chromaticities")) {
            part.hasChromaticities = true;
            part.chromaticities = attribute->value();
        }

        if (header.hasName()) {
            part.name = header.name();
        } else {
            part.name = QString("part_%1").arg(partIndex).toStdString();
        }

        const Imf::ChannelList& channels     = header.channels();
        std::vector<std::string> sourceNames;
        for (auto channel = channels.begin(); channel != channels.end(); ++channel)
            sourceNames.push_back(channel.name());
        if (header.type() == Imf::DEEPSCANLINE) {
            part.deep = readDeepSamples(image->sharedEXR(), partIndex, std::make_shared<std::atomic_bool>(false));
            std::vector<std::string> names;
            for (auto it = channels.begin(); it != channels.end(); ++it) names.push_back(it.name());
            selectDeepChannels(part, names, scope);
            return part;
        }
        int                     channelCount = 0;

        for (Imf::ChannelList::ConstIterator it = channels.begin();
             it != channels.end();
             it++) {
            if (scope == ImageSave::ChannelsAll || colorChannelName(it.name())) {
                channelCount++;
            }
        }

        part.channels.reserve(channelCount);

        for (Imf::ChannelList::ConstIterator it = channels.begin();
             it != channels.end();
             it++) {
            if (scope == ImageSave::ChannelsRgb && !colorChannelName(it.name())) {
                continue;
            }

            const Imf::Channel& sourceChannel = it.channel();

            ChannelData channel;
            channel.name       = it.name();
            channel.sourceName = channel.name;
            channel.color = colorValueChannel(channel.sourceName, sourceNames);
            if (prefixNames) {
                const QString prefix = QString("part_%1_%2")
                                         .arg(partIndex)
                                         .arg(safeName(part.name));
                channel.name = prefix.toStdString() + "." + channel.name;
            }
            channel.xSampling = sourceChannel.xSampling;
            channel.ySampling = sourceChannel.ySampling;
            channel.width     = sampledSize(part.width, channel.xSampling);
            channel.height    = sampledSize(part.height, channel.ySampling);
            channel.pixels.resize(channel.width * channel.height);

            part.channels.push_back(channel);
        }

        if (part.channels.empty()) return part;

        if (image->isRadiance()) {
            const auto pixels = image->sharedEXR()->radiance->pixels({});
            for (ChannelData& channel : part.channels) {
                const int component = channel.sourceName == "R" ? 0 : channel.sourceName == "G" ? 1 : 2;
                for (size_t i = 0; i < channel.pixels.size(); ++i)
                    channel.pixels[i] = (*pixels)[3 * i + component];
            }
            return part;
        }
        Imf::MultiPartInputFile& file = image->getEXR();
        Imf::FrameBuffer framebuffer;

        for (ChannelData& channel : part.channels) {
            framebuffer.insert(
              channel.sourceName.c_str(),
              Imf::Slice::Make(
                Imf::PixelType::FLOAT,
                channel.pixels.data(),
                dataWindow,
                sizeof(float),
                channel.width * sizeof(float),
                channel.xSampling,
                channel.ySampling));
        }

        if (tiled) {
            const auto makePart = [&] {
                const std::lock_guard<std::mutex> lock(image->sharedEXR()->mutex);
                return Imf::TiledInputPart(file, partIndex);
            };
            Imf::TiledInputPart input = makePart();
            for (int y = 0; y < input.numYTiles(level.y); ++y) {
                const std::lock_guard<std::mutex> lock(image->sharedEXR()->mutex);
                input.setFrameBuffer(framebuffer);
                input.readTiles(0, input.numXTiles(level.x) - 1, y, y, level.x, level.y);
            }
        } else {
            const std::lock_guard<std::mutex> lock(
              image->sharedEXR()->mutex);
            Imf::InputPart input(file, partIndex);
            input.setFrameBuffer(framebuffer);
            input.readPixels(dataWindow.min.y, dataWindow.max.y);
        }

        return part;
    }

    Imf::Header
    exrHeader(const PartData& part, const ImageSave::Options& options)
    {
        const float pixelAspect = options.metadata == ImageSave::MetadataBasic
                                    ? part.pixelAspect
                                    : 1.f;
        Imf::Header header(part.displayWindow, part.dataWindow, pixelAspect);
        if (!part.name.empty()) header.setName(part.name);
        header.compression() = exrCompression(options.compression);
        header.setType(part.deep ? Imf::DEEPSCANLINE : Imf::SCANLINEIMAGE);
        if (part.deep) {
            header.compression() = Imf::ZIPS_COMPRESSION;
            header.setVersion(1);
        }
        if (options.metadata == ImageSave::MetadataBasic) part.views.write(header);
        if (options.metadata == ImageSave::MetadataBasic && part.envmap >= 0)
            header.insert("envmap", Imf::EnvmapAttribute(Imf::Envmap(part.envmap)));
        if (options.metadata == ImageSave::MetadataBasic && part.hasChromaticities)
            header.insert("chromaticities", Imf::ChromaticitiesAttribute(part.chromaticities));

        for (const ChannelData& channel : part.channels) {
            header.channels().insert(
              channel.name.c_str(),
              Imf::Channel(
                part.deep ? part.deep->find(channel.sourceName)->type : exrPixelType(options.pixelType),
                channel.xSampling,
                channel.ySampling));
        }

        return header;
    }

    // OutputFile requires the slice type to match the header channel type.
    // Own processed FLOAT and converted HALF samples until writing finishes.
    class ExrFrameBuffer {
      public:
        ExrFrameBuffer(const PartData& part, const ImageSave::Options& options)
        {
            const Imf::PixelType type = exrPixelType(options.pixelType);
            const size_t stride = type == Imf::HALF ? sizeof(half) : sizeof(float);
            if (type == Imf::HALF) halves.resize(part.channels.size());
            if (options.clampNegativeColors || options.repairNonFiniteColors)
                processed.resize(part.channels.size());
            for (size_t c = 0; c < part.channels.size(); ++c) {
                const ChannelData& channel = part.channels[c];
                const auto* values = &channel.pixels;
                if (channel.color && !processed.empty()) {
                    processed[c] = processedColorPixels(channel, options);
                    values = &processed[c];
                }
                void* pixels = const_cast<float*>(values->data());
                if (type == Imf::HALF) {
                    halves[c].resize(values->size());
                    std::transform(values->begin(), values->end(), halves[c].begin(),
                      [&](float value) {
                          if (options.clampHalfRange && std::isfinite(value))
                              value = std::max(-65504.f, std::min(65504.f, value));
                          return half(value);
                      });
                    pixels = halves[c].data();
                }
                buffer.insert(channel.name.c_str(), Imf::Slice::Make(type, pixels,
                  part.dataWindow, stride, size_t(channel.width) * stride,
                  channel.xSampling, channel.ySampling));
            }
        }
        ExrFrameBuffer(const ExrFrameBuffer&) = delete;
        ExrFrameBuffer& operator=(const ExrFrameBuffer&) = delete;
        Imf::FrameBuffer buffer;
      private:
        std::vector<std::vector<float>> processed;
        std::vector<std::vector<half>> halves;
    };

    template<class Output>
    void writeDeepPixels(Output& output, const PartData& part)
    {
        const auto& deep = *part.deep;
        const auto sourceWindow = deep.header.dataWindow();
        const size_t firstX = size_t(int64_t(part.dataWindow.min.x) - sourceWindow.min.x);
        const size_t firstY = size_t(int64_t(part.dataWindow.min.y) - sourceWindow.min.y);
        std::vector<uint32_t> counts(part.width);
        std::vector<std::vector<char*>> pointers(part.channels.size(), std::vector<char*>(part.width));
        for (int row = 0; row < part.height; ++row) {
            const size_t sourceRow = (firstY + size_t(row)) * deep.width + firstX;
            std::copy_n(deep.counts.data() + sourceRow, part.width, counts.data());
            Imf::DeepFrameBuffer buffer;
            auto countSlice = Imf::Slice::Make(Imf::UINT, counts.data(),
              Imath::V2i(part.dataWindow.min.x, 0), part.width, 1,
              sizeof(uint32_t), size_t(part.width) * sizeof(uint32_t));
            countSlice.yStride = 0; // Each writePixels(1) consumes this packed row.
            buffer.insertSampleCountSlice(countSlice);
            for (size_t c = 0; c < part.channels.size(); ++c) {
                const auto& channel = *deep.find(part.channels[c].sourceName);
                for (int x = 0; x < part.width; ++x) {
                    const size_t p = sourceRow + size_t(x);
                    pointers[c][x] = deep.counts[p]
                      ? const_cast<char*>(static_cast<const char*>(channel.buffer())) + deep.offsets[p] * channel.stride()
                      : nullptr;
                }
                const auto slice = Imf::Slice::Make(Imf::FLOAT, pointers[c].data(),
                  Imath::V2i(part.dataWindow.min.x, 0), part.width, 1,
                  sizeof(char*), size_t(part.width) * sizeof(char*));
                buffer.insert(part.channels[c].name, Imf::DeepSlice(channel.type, slice.base,
                  slice.xStride, 0, channel.stride()));
            }
            output.setFrameBuffer(buffer);
            output.writePixels(1);
        }
    }

    ImageSave::Result
    writeSinglePartExr(const PartData& part, const ImageSave::Options& options)
    {
        if (part.channels.empty())
            return result(ImageSave::StatusFailed,
                          QObject::tr("No channels match the selected channel filter."));
        try {
            QtOutputStream stream(options.path);
            Imf::Header      header   = exrHeader(part, options);
            if (part.deep) {
                Imf::DeepScanLineOutputFile file(stream, header);
                writeDeepPixels(file, part);
            } else {
                ExrFrameBuffer framebuffer(part, options);
                Imf::OutputFile file(stream, header);
                file.setFrameBuffer(framebuffer.buffer);
                file.writePixels(part.height);
            }
            stream.commit(); // All OpenEXR objects have finished updating chunk offsets.
        } catch (const std::bad_alloc&) {
            return result(ImageSave::StatusFailed, QObject::tr("Unable to allocate the EXR export buffers."));
        } catch (const std::exception& e) {
            return result(
              ImageSave::StatusFailed,
              QString::fromUtf8(e.what()));
        }

        return result(
          ImageSave::StatusSaved,
          QObject::tr("Saved %1").arg(options.path),
          QStringList() << options.path);
    }

    ImageSave::Result writeMultipartExr(
      const std::vector<PartData>& parts, const ImageSave::Options& options)
    {
        if (parts.empty()) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("No channels match the selected channel filter."));
        }

        if (parts.size() == 1) return writeSinglePartExr(parts[0], options);

        try {
            std::vector<Imf::Header> headers;
            headers.reserve(parts.size());

            for (const PartData& part : parts) {
                headers.push_back(exrHeader(part, options));
            }

            QtOutputStream stream(options.path);
            {
                Imf::MultiPartOutputFile file(
                  stream,
                  headers.data(),
                  static_cast<int>(headers.size()));

                for (int i = 0; i < static_cast<int>(parts.size()); i++) {
                    if (parts[i].deep) {
                        Imf::DeepScanLineOutputPart output(file, i);
                        writeDeepPixels(output, parts[i]);
                        continue;
                    }
                    ExrFrameBuffer framebuffer(parts[i], options);
                    Imf::OutputPart output(file, i);
                    output.setFrameBuffer(framebuffer.buffer);
                    output.writePixels(parts[i].height);
                }
            }
            stream.commit();
        } catch (const std::bad_alloc&) {
            return result(ImageSave::StatusFailed, QObject::tr("Unable to allocate the EXR export buffers."));
        } catch (const std::exception& e) {
            return result(
              ImageSave::StatusFailed,
              QString::fromUtf8(e.what()));
        }

        return result(
          ImageSave::StatusSaved,
          QObject::tr("Saved %1").arg(options.path),
          QStringList() << options.path);
    }

    ImageSave::Result writeFlattenedExr(
      const std::vector<PartData>& parts, const ImageSave::Options& options)
    {
        if (parts.empty()) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("No channels match the selected channel filter."));
        }

        PartData flattened;
        flattened.name          = "flattened";
        flattened.width         = parts[0].width;
        flattened.height        = parts[0].height;
        flattened.pixelAspect   = parts[0].pixelAspect;
        flattened.dataWindow    = parts[0].dataWindow;
        flattened.displayWindow = parts[0].displayWindow;
        flattened.hasChromaticities = parts[0].hasChromaticities;
        flattened.chromaticities = parts[0].chromaticities;
        flattened.envmap = parts[0].envmap;

        for (const PartData& part : parts) {
            // A single output header cannot describe different source gamuts.
            if (options.metadata == ImageSave::MetadataBasic
                && part.chromaticities != flattened.chromaticities) {
                return result(
                  ImageSave::StatusFailed,
                  QObject::tr("Cannot flatten parts with different chromaticities. Preserve parts instead."));
            }
            if (options.metadata == ImageSave::MetadataBasic && part.envmap != flattened.envmap)
                return result(ImageSave::StatusFailed, QObject::tr("Cannot flatten parts with different environment projections. Preserve parts instead."));
            flattened.hasChromaticities |= part.hasChromaticities;
            if (part.dataWindow != flattened.dataWindow
                || part.displayWindow != flattened.displayWindow
                || part.pixelAspect != flattened.pixelAspect) {
                return result(
                  ImageSave::StatusFailed,
                  QObject::tr(
                    "Cannot flatten parts with different windows or pixel aspect ratios. Preserve parts instead."));
            }

            for (const ChannelData& channel : part.channels) {
                flattened.channels.push_back(channel);
            }
        }

        return writeSinglePartExr(flattened, options);
    }

    float saneHdrValue(float value)
    {
        if (!std::isfinite(value) || value < 0.f) return 0.f;
        return value;
    }

    void rgbe(float r, float g, float b, char bytes[4])
    {
        const float maxValue = std::max(r, std::max(g, b));

        if (maxValue < 1e-32f) {
            bytes[0] = 0;
            bytes[1] = 0;
            bytes[2] = 0;
            bytes[3] = 0;
            return;
        }

        int         exponent = 0;
        const float scale = std::frexp(maxValue, &exponent) * 256.f / maxValue;

        bytes[0] = static_cast<char>(std::min(255, int(r * scale)));
        bytes[1] = static_cast<char>(std::min(255, int(g * scale)));
        bytes[2] = static_cast<char>(std::min(255, int(b * scale)));
        bytes[3] = static_cast<char>(exponent + 128);
    }

    float rgbSample(const std::vector<float>& pixels, size_t offset, int component)
    {
        return component < 0 ? 0.f : pixels[offset + component];
    }

    template<class Sample>
    ImageSave::Result writeHdrPixels(const ImageSave::Options& options, QSize size, const Sample& sample)
    {
        const QString& path = options.path;
        const int width = size.width(), height = size.height();
        if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / 4)
            return result(ImageSave::StatusFailed, QObject::tr("The selected HDR output window is too large or empty."));
        QSaveFile file(path);
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly))
            return result(ImageSave::StatusFailed, file.errorString());

        QByteArray header("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n");
        header += QString("-Y %1 +X %2\n").arg(height).arg(width).toLatin1();
        if (file.write(header) != header.size())
            return result(ImageSave::StatusFailed, file.errorString());

        QByteArray line;
        line.resize(4 * width);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                std::array<float, 3> rgb;
                for (int c = 0; c < 3; ++c) {
                    float value = sample(x, y, c);
                    if (options.repairNonFiniteColors)
                        value = repairSample(value, x, y, width, height,
                          [&](int nx, int ny) { return sample(nx, ny, c); });
                    rgb[c] = saneHdrValue(value);
                }
                rgbe(rgb[0], rgb[1], rgb[2], line.data() + 4 * x);
            }
            if (file.write(line) != line.size())
                return result(ImageSave::StatusFailed, file.errorString());
        }
        if (!file.commit()) return result(ImageSave::StatusFailed, file.errorString());
        return result(ImageSave::StatusSaved, QObject::tr("Saved %1").arg(path), QStringList() << path);
    }

    ImageSave::Result
    writeHdr(const FramebufferModel* model, const ImageSave::Options& options, const QRect& crop)
    {
        const std::vector<std::string> names  = model->rawChannelNames();
        const std::vector<float>&      pixels = model->getDisplayPixels();
        const int channelCount                = static_cast<int>(names.size());
        const int sourceWidth = model->width(), sourceHeight = model->height();
        const QRect sourceWindow = model->getDataWindow();
        const QRect outputWindow = crop.isEmpty() ? sourceWindow : crop;
        const QRect available = crop.isEmpty() ? sourceWindow
          : sourceWindow.intersected(model->getDisplayWindow());
        const bool resized = options.outputSize != QSize();
        const QSize size = resized ? options.outputSize : outputWindow.size();
        const int width = size.width(), height = size.height();

        if (channelCount == 0 || pixels.empty()) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("No raw data to save."));
        }

        const uint64_t expected
          = uint64_t(sourceWidth) * uint64_t(sourceHeight) * uint64_t(model->rawPixelStride());
        if (pixels.size() < expected) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("The raw framebuffer data is incomplete."));
        }
        if (outputWindow.isEmpty() || width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / 4)
            return result(ImageSave::StatusFailed, QObject::tr("The selected HDR output window is too large or empty."));

        const auto rgb = model->displayRgbComponents();
        const auto sample = [&](int x, int y, int component) {
            const QPoint pixel(int(int64_t(outputWindow.x()) + x), int(int64_t(outputWindow.y()) + y));
            if (!available.contains(pixel)) return 0.f;
            const size_t localX = size_t(int64_t(pixel.x()) - sourceWindow.x());
            const size_t localY = size_t(int64_t(pixel.y()) - sourceWindow.y());
            const size_t offset = model->rawPixelStride() * (localY * sourceWidth + localX);
            return rgbSample(pixels, offset, component);
        };
        const double sx = double(outputWindow.width()) / width;
        const double sy = double(outputWindow.height()) / height;
        return writeHdrPixels(options, size, [&](int x, int y, int c) {
            return resized ? resample((x + .5) * sx - .5, (y + .5) * sy - .5,
              outputWindow.width(), outputWindow.height(), options.resampling,
              [&](int px, int py) { return sample(px, py, rgb[c]); }) : sample(x, y, rgb[c]);
        });
    }

    // Samples the committed view in float, without display mapping or source-alpha
    // multiplication. Scalar EXR keeps values; RGB/HDR bakes opacity over black.
    class LinearViewSampler {
      public:
        LinearViewSampler(const PreviewImage::Snapshot& snapshot, QSize size, ImageSave::Resampling filter)
          : view(snapshot), frame(*snapshot.linear.data), size(size), filter(filter),
            gain(std::exp2(snapshot.linear.exposure)) {}

        float sample(int x, int y, int component, bool premultiply) const
        {
            const auto& canvas = view.geometry.displayPixels;
            const double px = canvas.x() + (x + .5) * canvas.width() / size.width();
            const double py = canvas.y() + (y + .5) * canvas.height() / size.height();
            if (!visible(px, py)) return 0.f;
            // Extend the crop's edge samples, without revealing pixels outside it
            // or introducing a transparent fringe when enlarging an opaque crop.
            const auto& area = view.geometry.visiblePixels;
            const double sx = std::max(area.x(), std::min(area.x() + area.width() - 1., px - .5));
            const double sy = std::max(area.y(), std::min(area.y() + area.height() - 1., py - .5));
            return resample(sx, sy, frame.width, frame.height, filter,
              [&](int sx, int sy) { return tap(sx, sy, component, premultiply); });
        }

      private:
        bool visible(double x, double y) const
        {
            const auto& area = view.geometry.visiblePixels;
            return x >= area.x() && x < area.x() + area.width()
              && y >= area.y() && y < area.y() + area.height();
        }

        bool eyePixel(const FramebufferData& eye, int x, int y, size_t& offset) const
        {
            const int64_t ex = int64_t(frame.dataWindow.x()) + x - eye.dataWindow.x();
            const int64_t ey = int64_t(frame.dataWindow.y()) + y - eye.dataWindow.y();
            if (ex < 0 || ey < 0 || ex >= eye.width || ey >= eye.height) return false;
            offset = size_t(ey) * eye.width + size_t(ex);
            return eye.covers(offset);
        }

        float tap(int x, int y, int component, bool premultiply) const
        {
            if (!visible(x + .5, y + .5)) return 0.f;
            const size_t p = size_t(y) * frame.width + x;
            size_t eyes[2] = {};
            bool covered[2] = {};
            if (frame.stereo[0]) {
                for (int i = 0; i < 2; ++i) covered[i] = eyePixel(*frame.stereo[i], x, y, eyes[i]);
                if (!covered[0] && !covered[1]) return 0.f;
            } else if (!frame.covers(p)) return 0.f;
            const double opacity = view.linear.opacity ? view.linear.opacity->values[p] : 1.;
            if (opacity <= 0.) return 0.f; // Never multiply hidden NaN/Inf by zero.
            if (component < 0) return float(opacity);
            double value;
            if (frame.stereo[0]) {
                const int eye = component == 0 ? 0 : 1;
                value = covered[eye] ? frame.stereo[eye]->pixels[4 * eyes[eye] + component] : 0.;
            } else value = frame.pixels[p * view.linear.stride + component];
            const bool finiteSource = std::isfinite(value);
            value *= gain;
            if (premultiply) value *= opacity;
            const double limit = std::numeric_limits<float>::max();
            return float(finiteSource ? std::max(-limit, std::min(limit, value)) : value);
        }

        const PreviewImage::Snapshot& view;
        const FramebufferData& frame;
        QSize size;
        ImageSave::Resampling filter;
        double gain;
    };

    ImageSave::Result saveLinearPreview(const PreviewImage::Snapshot& snapshot, const ImageSave::Options& options)
    {
        const QString error = PreviewImage::linearError(snapshot);
        if (!error.isEmpty()) return result(ImageSave::StatusFailed, error);
        const QSize size = options.outputSize == QSize() ? snapshot.geometry.outputSize() : options.outputSize;
        if (!ImageSave::validOutputSize(size))
            throw std::runtime_error("Invalid or excessive linear preview output dimensions.");
        const LinearViewSampler sampler(snapshot, size, options.resampling);
        if (options.format == ImageSave::FormatHdr) {
            return writeHdrPixels(options, size, [&](int x, int y, int c) {
                const int component = snapshot.linear.rgb[c];
                return component < 0 ? 0.f : sampler.sample(x, y, component, true);
            });
        }
        if (options.format != ImageSave::FormatExr)
            throw std::runtime_error("Linear Current View export requires EXR or HDR.");
        const bool color = snapshot.linear.stride == 4;
        std::vector<std::string> names = color ? std::vector<std::string>{"R", "G", "B"} : snapshot.linear.names;
        names.push_back(!color && names[0] == "A" ? "coverage.A" : "A");
        const size_t count = checkedSampleCount(size.width(), size.height());
        if (count > std::numeric_limits<size_t>::max() / sizeof(float) / names.size())
            throw std::runtime_error("The linear preview export allocation is too large.");
        PartData part;
        part.name = "current_view";
        part.width = size.width(); part.height = size.height(); part.pixelAspect = 1.f;
        part.dataWindow = part.displayWindow = Imath::Box2i(Imath::V2i(0, 0),
          Imath::V2i(part.width - 1, part.height - 1));
        part.hasChromaticities = color;
        part.chromaticities = Imf::Chromaticities();
        bool alphaNeeded = bool(snapshot.linear.opacity);
        for (size_t c = 0; c < names.size(); ++c) {
            const bool alpha = c == names.size() - 1;
            ChannelData channel;
            channel.name = channel.sourceName = names[c];
            channel.color = !alpha && (color || colorValueChannel(names[c], snapshot.linear.sourceNames));
            channel.xSampling = channel.ySampling = 1;
            channel.width = part.width; channel.height = part.height;
            channel.pixels.resize(count);
            for (int y = 0; y < part.height; ++y) {
                for (int x = 0; x < part.width; ++x) {
                    const float value = sampler.sample(x, y, alpha ? -1 : int(c), color);
                    channel.pixels[size_t(y) * part.width + x] = value;
                    if (alpha && value != 1.f) alphaNeeded = true;
                }
            }
            if (!alpha || alphaNeeded) part.channels.push_back(std::move(channel));
        }
        auto convertedOptions = options;
        convertedOptions.metadata = ImageSave::MetadataBasic; // Describe the derived linear encoding, not source metadata.
        return writeSinglePartExr(part, convertedOptions);
    }

    ImageSave::Result savePreview(
      const FramebufferModel* model, const ImageSave::Options& options, const PreviewImage::Snapshot* snapshot = nullptr)
    {
        if (!snapshot && (!model || !model->isFullPreviewReady()))
            return result(
              ImageSave::StatusFailed,
              "The current preview is still rendering.");
        const QColor background = options.format != ImageSave::FormatJpeg ? Qt::transparent
          : options.jpegBackground == ImageSave::BackgroundWhite ? Qt::white : Qt::black;
        PreviewImage::Snapshot captured;
        if (!snapshot) {
            captured = PreviewImage::capture(*model);
            snapshot = &captured;
        }
        if (options.format == ImageSave::FormatExr || options.format == ImageSave::FormatHdr)
            return saveLinearPreview(*snapshot, options);
        if (options.format != ImageSave::FormatPng && options.format != ImageSave::FormatJpeg)
            throw std::runtime_error("Unsupported Current View format.");
        const QSize size = options.outputSize == QSize() ? snapshot->geometry.outputSize() : options.outputSize;
        QImage image = PreviewImage::render(*snapshot, size,
          options.outputSize == QSize() ? Qt::SmoothTransformation : transformation(options), background);
        if (image.isNull()) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("Unable to create the preview image. Try a smaller output size."));
        }

        if (
          options.format == ImageSave::FormatJpeg && image.hasAlphaChannel()) {
            image = image.convertToFormat(QImage::Format_RGB888);
        }

        return writeImage(image, options, options.path);
    }

    unsigned char bracketByte(float value, double exposureMul)
    {
        return ToneMapping::toByte(ColorTransform::to_sRGB(exposureMul * value));
    }

    ImageSave::Result saveBracketedImages(
      const FramebufferModel* model, const ImageSave::Options& options)
    {
        if (
          options.format != ImageSave::FormatPng
          && options.format != ImageSave::FormatJpeg) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("Exposure Bracket only supports PNG and JPEG."));
        }

        const std::vector<std::string> names  = model->rawChannelNames();
        const std::vector<float>&      pixels = model->getDisplayPixels();
        const int channelCount                = static_cast<int>(names.size());
        const int width                       = model->width();
        const int height                      = model->height();

        if (channelCount == 0 || pixels.empty() || width <= 0 || height <= 0) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("No raw data to save."));
        }

        const uint64_t expected
          = uint64_t(width) * uint64_t(height) * uint64_t(model->rawPixelStride());
        if (pixels.size() < expected) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("The raw framebuffer data is incomplete."));
        }

        const auto rgb = model->displayRgbComponents();

        const QStringList         paths = plannedPaths(options);
        const std::vector<double> values
          = bracketExposureValues(options);

        QStringList completed;
        const auto failed = [&completed](const QString& path, const QString& error) {
            QString message = QObject::tr("Could not save %1: %2").arg(path, error);
            if (!completed.isEmpty()) message += QObject::tr("\nAlready saved:\n%1").arg(completed.join("\n"));
            return result(ImageSave::StatusFailed, message, completed);
        };
        for (int i = 0; i < static_cast<int>(values.size()); i++) {
            try {
                QImage      image(width, height, QImage::Format_RGB888);
                if (image.isNull()) return failed(paths[i], QObject::tr("Unable to allocate the output image."));
                const double exposureMul = std::exp2(values[i]);

                for (int y = 0; y < height; y++) {
                    unsigned char* line = image.scanLine(y);

                    for (int x = 0; x < width; x++) {
                        const size_t offset = model->rawPixelStride() * (size_t(y) * width + x);
                        line[3 * x + 0]
                          = bracketByte(rgbSample(pixels, offset, rgb[0]), exposureMul);
                        line[3 * x + 1]
                          = bracketByte(rgbSample(pixels, offset, rgb[1]), exposureMul);
                        line[3 * x + 2]
                          = bracketByte(rgbSample(pixels, offset, rgb[2]), exposureMul);
                    }
                }

                if (options.outputSize != QSize() && options.outputSize != image.size())
                    image = image.scaled(options.outputSize, Qt::IgnoreAspectRatio, transformation(options));
                if (image.isNull()) return failed(paths[i], QObject::tr("Unable to allocate the resized output image."));

                const auto saved = writeImage(image, options, paths[i]);
                if (saved.status != ImageSave::StatusSaved) return failed(paths[i], saved.message);
                completed << paths[i];
            } catch (const std::exception& error) {
                return failed(paths[i], QString::fromUtf8(error.what()));
            }
        }

        return result(
          ImageSave::StatusSaved,
          QObject::tr("Saved %1 images.").arg(paths.size()),
          paths);
    }

    ImageSave::Result saveActiveOriginal(
      const FramebufferModel* model, const ImageSave::Options& options, const QRect& crop,
      const Masking::Snapshot* mask)
    {
        if (model->width() <= 0 || model->height() <= 0) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("The active framebuffer is empty."));
        }
        if (model->rawChannelNames().empty()) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("The active framebuffer has no channels."));
        }

        const uint64_t expected = uint64_t(model->width())
                                  * uint64_t(model->height())
                                  * uint64_t(model->rawPixelStride());

        if (model->getRawPixels().size() < expected) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("The raw framebuffer data is incomplete."));
        }

        if (options.format == ImageSave::FormatHdr)
            return writeHdr(model, options, crop);
        if (options.format != ImageSave::FormatExr)
            return result(ImageSave::StatusFailed, QObject::tr("Direct Active Layer export requires EXR or HDR."));

        const bool resized = options.outputSize != QSize();
        auto part = activePart(model, options.channelScope, crop, mask, resized);
        if (resized) resizePart(part, options);
        return writeSinglePartExr(part, options);
    }

    std::vector<PartData>
    readLayeredParts(OpenEXRImage* image, const ImageSave::Options& options, ResolutionLevel level)
    {
        std::vector<PartData> parts;
        if (!image) return parts;

        const int partCount = image->parts();
        parts.reserve(partCount);
        const bool prefix = partCount > 1 && options.multipart == ImageSave::MultipartFlatten;
        if (prefix) {
            for (int i = 0; i < partCount; ++i) {
                if (image->header(i).type() == Imf::DEEPSCANLINE)
                    throw std::runtime_error("Deep multipart export requires Preserve multipart.");
                if (ViewMetadata::read(image->header(i)).present())
                    throw std::runtime_error(
                      "Flattening multiview parts is not supported. Use Preserve multipart instead.");
            }
        }

        for (int i = 0; i < partCount; i++) {
            PartData part = readSourcePart(image, i, options.channelScope, prefix, level);
            if (!part.channels.empty()) parts.push_back(std::move(part));
        }

        return parts;
    }

    ImageSave::Result
    saveLayeredOriginal(OpenEXRImage* image, const ImageSave::Options& options, ResolutionLevel level)
    {
        if (options.format != ImageSave::FormatExr) {
            return result(
              ImageSave::StatusFailed,
              QObject::tr("All Layers only supports EXR."));
        }

        std::vector<PartData> parts;

        try {
            parts = readLayeredParts(image, options, level);
        } catch (const std::exception& e) {
            return result(
              ImageSave::StatusFailed,
              QString::fromUtf8(e.what()));
        }

        if (options.multipart == ImageSave::MultipartFlatten && image->parts() > 1) {
            return writeFlattenedExr(parts, options);
        }

        return writeMultipartExr(parts, options);
    }

    ImageSave::Result saveProjection(const ImageSave::Source& source, const ImageSave::Options& options)
    {
        const auto snapshot = source.environment ? *source.environment
          : source.activeModel ? source.activeModel->projectionSnapshot() : EnvironmentProjection::Snapshot();
        if (!snapshot.complete || !snapshot.source || !snapshot.mapColors)
            throw std::runtime_error("A completed environment preview is required for projection conversion.");
        auto state = options.projection;
        if (state.type == EnvironmentProjection::Source) state = snapshot.state;
        const auto size = options.projectionSize.isEmpty()
          ? EnvironmentProjection::defaultSize(*snapshot.source, state.type) : options.projectionSize;
        const auto cancel = std::make_shared<std::atomic_bool>(false);
        const auto projected = EnvironmentProjection::project(snapshot, state, size, cancel);
        if (options.format == ImageSave::FormatHdr) {
            std::array<int, 3> rgb {{0, 1, 2}};
            if (snapshot.stride == 1) {
                rgb = {{0, 0, 0}};
                const auto& name = snapshot.names.front();
                const auto dot = name.find_last_of('.');
                const auto leaf = name.substr(dot == std::string::npos ? 0 : dot + 1);
                if (leaf == "R") rgb = {{0, -1, -1}};
                else if (leaf == "G") rgb = {{-1, 0, -1}};
                else if (leaf == "B") rgb = {{-1, -1, 0}};
            }
            return writeHdrPixels(options, size, [&](int x, int y, int c) {
                const size_t p = size_t(y) * size.width() + x;
                return projected->covers(p) ? rgbSample(projected->pixels, p * snapshot.stride, rgb[c]) : 0.f;
            });
        }
        if (options.format == ImageSave::FormatExr) {
            PartData part;
            part.name = "projection";
            part.width = size.width(); part.height = size.height(); part.pixelAspect = 1.f;
            part.dataWindow = part.displayWindow = Imath::Box2i(Imath::V2i(0, 0),
              Imath::V2i(part.width - 1, part.height - 1));
            if (state.type == EnvironmentProjection::LatLong || state.type == EnvironmentProjection::Cube)
                part.envmap = int(state.type);
            const bool color = snapshot.stride == 4;
            part.hasChromaticities = color;
            part.chromaticities = Imf::Chromaticities(); // Display-linear RGB is Rec.709.
            const bool sourceAlpha = std::find(snapshot.components.begin(), snapshot.components.end(), 3) != snapshot.components.end();
            std::vector<std::string> names = color ? std::vector<std::string>{"R", "G", "B"} : snapshot.names;
            const bool coverageAlpha = state.type == EnvironmentProjection::Sphere;
            if (color && (sourceAlpha || coverageAlpha)) names.push_back("A");
            if (!color && coverageAlpha) names.push_back(names[0] == "A" ? "coverage.A" : "A");
            const size_t count = size_t(part.width) * part.height;
            for (size_t c = 0; c < names.size(); ++c) {
                ChannelData channel;
                channel.name = channel.sourceName = names[c];
                channel.color = color ? c < 3 : (c == 0
                  && colorValueChannel(names[c], snapshot.source->sourceChannelNames));
                channel.xSampling = channel.ySampling = 1;
                channel.width = part.width; channel.height = part.height;
                channel.pixels.resize(count);
                for (size_t p = 0; p < count; ++p) {
                    const bool alpha = (color && c == 3) || (!color && c == 1);
                    channel.pixels[p] = !projected->covers(p) ? 0.f
                      : alpha && (!color || !sourceAlpha) ? 1.f
                      : projected->pixels[p * snapshot.stride + c];
                }
                part.channels.push_back(std::move(channel));
            }
            auto convertedOptions = options;
            // Target projection and color encoding describe converted values, not optional source metadata.
            convertedOptions.metadata = ImageSave::MetadataBasic;
            return writeSinglePartExr(part, convertedOptions);
        }
        if (options.format != ImageSave::FormatPng && options.format != ImageSave::FormatJpeg)
            throw std::runtime_error("Projection Conversion supports PNG, JPEG, EXR or HDR.");
        QImage image = snapshot.mapColors(*projected, cancel);
        if (image.isNull()) throw std::runtime_error("Unable to allocate converted preview.");
        if (options.format == ImageSave::FormatJpeg) {
            QImage background(image.size(), QImage::Format_RGB888);
            if (background.isNull()) throw std::runtime_error("Unable to allocate JPEG background.");
            background.fill(options.jpegBackground == ImageSave::BackgroundWhite ? Qt::white : Qt::black);
            { QPainter painter(&background); painter.drawImage(0, 0, image); }
            image = background;
        }
        if (snapshot.markers) {
            QPainter painter(&image);
            AnomalyMarkers::draw(painter, projected->anomalyRegions, image.rect(),
              EnvironmentProjection::coverage(*projected), QTransform(), image.rect());
        }
        return writeImage(image, options, options.path);
    }

    ImageSave::Result saveResolved(
      const ImageSave::Source& source, const ImageSave::Options& options)
    {
        if (options.content == ImageSave::CurrentView)
            return savePreview(source.activeModel, options, source.preview.get());
        if (options.content == ImageSave::AllLayers)
            return saveLayeredOriginal(source.sourceImage, options, source.resolutionLevel);
        if (options.content == ImageSave::ActiveLayer) {
            switch (options.processing) {
            case ImageSave::Projection:
                return saveProjection(source, options);
            case ImageSave::ExposureBracket:
                return saveBracketedImages(source.activeModel, options);
            case ImageSave::NoProcessing: {
                const auto mask = source.mask ? source.mask : source.activeModel->maskState().mode != MaskState::Off
                  ? source.activeModel->maskSnapshot() : nullptr;
                return saveActiveOriginal(source.activeModel, options, source.activeCrop, mask.get());
            }
            }
        }
        return result(ImageSave::StatusFailed, QObject::tr("Unsupported content and processing combination."));
    }
}   // namespace

namespace ImageSave
{
    QString extension(Format format)
    {
        switch (format) {
            case FormatJpeg:
                return "jpg";
            case FormatExr:
                return "exr";
            case FormatHdr:
                return "hdr";
            case FormatPng:
                return "png";
        }
        return {};
    }

    QString filter(Format format)
    {
        switch (format) {
            case FormatJpeg:
                return QObject::tr("JPEG Image (*.jpg *.jpeg)");
            case FormatExr:
                return QObject::tr("OpenEXR Image (*.exr)");
            case FormatHdr:
                return QObject::tr("Radiance HDR Image (*.hdr)");
            case FormatPng:
                return QObject::tr("PNG Image (*.png)");
        }
        return {};
    }

    QStringList outputPaths(const Source&, const Options& options)
    {
        return plannedPaths(options);
    }

    Result save(const Source& source, const Options& options) try
    {
        const QString error = validate(source, options);
        if (!error.isEmpty()) return result(StatusFailed, error);
        if (options.conflict == ConflictCancel) {
            return result(StatusCancelled, QObject::tr("Save cancelled."));
        }

        Options resolved = options;
        resolved.path
          = normalizedPath(resolved.path, resolved.format);
        const QStringList conflicts = existingPaths(resolved);

        if (!conflicts.isEmpty() && options.conflict == ConflictAsk) {
            return result(
              StatusConflict,
              QObject::tr("File already exists."),
              conflicts);
        }

        if (!conflicts.isEmpty() && options.conflict == ConflictRename) {
            resolved.path = uniqueOutputPath(resolved);
            if (resolved.path.isEmpty())
                return result(StatusFailed, QObject::tr("No unused output name is available. Choose another name or folder."));
        }

        return saveResolved(source, resolved);
    } catch (const std::bad_alloc&) {
        return result(StatusFailed, QObject::tr("Unable to allocate the export image. Choose a smaller output size."));
    } catch (const std::exception& error) {
        return result(StatusFailed, QString::fromUtf8(error.what()));
    }
}   // namespace ImageSave
