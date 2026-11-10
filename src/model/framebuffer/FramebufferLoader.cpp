#include "FramebufferLoader.h"
#include <model/RadianceInput.h>
#include <OpenEXR/ImfEnvmapAttribute.h>
#include <util/ResolutionLevels.h>
#include "ToneMapping.h"
#include "PixelDiagnostics.h"
#include "DeepPreview.h"

#include <OpenEXR/ImfChannelList.h>
#include <OpenEXR/ImfChromaticitiesAttribute.h>
#include <OpenEXR/ImfFrameBuffer.h>
#include <OpenEXR/ImfHeader.h>
#include <OpenEXR/ImfInputPart.h>
#include <OpenEXR/ImfPartType.h>
#include <OpenEXR/ImfRgbaYca.h>
#include <OpenEXR/ImfTiledInputPart.h>
#include <OpenEXR/ImfTileDescription.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace
{
    int dimension(int minimum, int maximum)
    {
        const int64_t size = int64_t(maximum) - minimum + 1;
        if (size <= 0 || size > std::numeric_limits<int>::max())
            throw std::runtime_error("Invalid image dimensions.");
        return static_cast<int>(size);
    }

    int64_t floorDivide(int64_t value, int divisor)
    {
        const int64_t quotient = value / divisor;
        return quotient - (value % divisor < 0 ? 1 : 0);
    }

    struct Channel {
        int                samplingX = 1;
        int                samplingY = 1;
        int64_t            firstX    = 0;
        int64_t            firstY    = 0;
        int                width     = 0;
        int                height    = 0;
        std::vector<float> pixels;

        float at(int64_t x, int64_t y) const
        {
            const int sx = static_cast<int>(std::max<int64_t>(
              0,
              std::min<int64_t>(
                width - 1,
                floorDivide(x, samplingX) - firstX)));
            const int sy = static_cast<int>(std::max<int64_t>(
              0,
              std::min<int64_t>(
                height - 1,
                floorDivide(y, samplingY) - firstY)));
            return pixels[size_t(sy) * width + sx];
        }
    };

    Channel allocateChannel(
      const Imf::Header&  header,
      const std::string&  name,
      const Imath::Box2i& window,
      Imf::FrameBuffer&   buffer)
    {
        const Imf::Channel* metadata = header.channels().findChannel(name);
        if (!metadata) throw std::runtime_error("Missing channel: " + name);
        Channel channel;
        channel.samplingX = metadata->xSampling;
        channel.samplingY = metadata->ySampling;
        if (channel.samplingX <= 0 || channel.samplingY <= 0)
            throw std::runtime_error("Invalid channel sampling.");
        channel.firstX
          = -floorDivide(-int64_t(window.min.x), channel.samplingX);
        channel.firstY
          = -floorDivide(-int64_t(window.min.y), channel.samplingY);
        const int64_t width
          = floorDivide(window.max.x, channel.samplingX) - channel.firstX + 1;
        const int64_t height
          = floorDivide(window.max.y, channel.samplingY) - channel.firstY + 1;
        if (width <= 0 || height <= 0)
            throw std::runtime_error(
              "Channel has no samples in the data window.");
        channel.width  = static_cast<int>(width);
        channel.height = static_cast<int>(height);
        channel.pixels.resize(size_t(width) * size_t(height));
        // Slice::Make uses the first sampled coordinate as its buffer origin.
        const Imath::V2i origin(
          static_cast<int>(channel.firstX * channel.samplingX),
          static_cast<int>(channel.firstY * channel.samplingY));
        buffer.insert(
          name,
          Imf::Slice::Make(
            Imf::FLOAT,
            channel.pixels.data(),
            origin,
            int64_t(window.max.x) - origin.x + 1,
            int64_t(window.max.y) - origin.y + 1,
            sizeof(float),
            size_t(channel.width) * sizeof(float),
            channel.samplingX,
            channel.samplingY));
        return channel;
    }

    void collect(double value, double& minimum, double& maximum, bool& finite)
    {
        if (!std::isfinite(value)) return;
        if (!finite) minimum = maximum = value;
        minimum = std::min(minimum, value);
        maximum = std::max(maximum, value);
        finite  = true;
    }
}   // namespace

DecodeResult FramebufferLoader::decode(
  const std::shared_ptr<ExrInput>& source,
  int                                             partId,
  Layout                                          layout,
  const std::array<std::string, 4>&               names,
  const Cancellation&                             cancel, ResolutionLevel level, const Progress& progress)
{
    const auto file = source ? source->file : nullptr;
    if (!source || partId < 0 || partId >= source->parts())
        throw std::runtime_error("Invalid image part.");
    const Imf::Header& header = source->header(partId);
    if (
      names[0].empty()
      || ((layout == RGB || layout == Chroma) && (names[1].empty() || names[2].empty())))
        throw std::runtime_error("Missing image channels.");
    const auto geometry = ResolutionLevels::query(source, partId, level);
    const bool tiled = geometry.tiled;
    bool subsampledChroma = false;
    if (layout == Chroma) {
        const auto* y = header.channels().findChannel(names[0]);
        const auto* ry = header.channels().findChannel(names[1]);
        const auto* by = header.channels().findChannel(names[2]);
        const auto* a = names[3].empty() ? nullptr : header.channels().findChannel(names[3]);
        if (!y || !ry || !by || (!names[3].empty() && !a))
            throw std::runtime_error("Missing YC channels.");
        const bool full = ry->xSampling == 1 && ry->ySampling == 1
                          && by->xSampling == 1 && by->ySampling == 1;
        subsampledChroma = ry->xSampling == 2 && ry->ySampling == 2
                           && by->xSampling == 2 && by->ySampling == 2;
        if (y->xSampling != 1 || y->ySampling != 1
            || (a && (a->xSampling != 1 || a->ySampling != 1))
            || (!full && !subsampledChroma))
            throw std::runtime_error("Unsupported YC sampling: use full-resolution Y/A and matching 1x1 or 2x2 RY/BY.");
    }
    const Imath::Box2i window  = geometry.data;
    const Imath::Box2i display = geometry.display;
    auto               data    = std::make_shared<FramebufferData>();
    for (auto channel = header.channels().begin(); channel != header.channels().end(); ++channel)
        data->sourceChannelNames.push_back(channel.name());
    data->resolutionLevel = level;
    data->resolutionLevels = geometry.levels;
    data->rawViews             = ViewMetadata::read(header);
    if (const auto* env = header.findTypedAttribute<Imf::EnvmapAttribute>("envmap")) {
        data->envmap = int(env->value());
        const auto base = header.dataWindow();
        const int64_t w = int64_t(base.max.x) - base.min.x + 1;
        const int64_t h = int64_t(base.max.y) - base.min.y + 1;
        data->completeEnvironment = w > 0 && h > 0 &&
          ((data->envmap == Imf::ENVMAP_LATLONG && w == 2 * h)
           || (data->envmap == Imf::ENVMAP_CUBE && h == 6 * w));
    } else if (layout != Scalar
               && (!header.hasType() || (header.type() != Imf::DEEPSCANLINE && header.type() != Imf::DEEPTILE))
               && header.pixelAspectRatio() == 1.f
               && header.dataWindow() == header.displayWindow()) {
        // Infer only from the complete base image, not a crop or a mip/ripmap shape.
        // Stereo composites start with separate metadata and do not inherit this.
        const auto& base = header.dataWindow();
        const int64_t w = int64_t(base.max.x) - base.min.x + 1;
        const int64_t h = int64_t(base.max.y) - base.min.y + 1;
        if (w > 0 && h > 0 && w == 2 * h) {
            data->envmap = Imf::ENVMAP_LATLONG;
            data->completeEnvironment = true;
        }
    }
    data->width                = dimension(window.min.x, window.max.x);
    data->height               = dimension(window.min.y, window.max.y);
    data->pixelAspect          = header.pixelAspectRatio();
    if (!std::isfinite(data->pixelAspect) || data->pixelAspect <= 0.f)
        throw std::runtime_error("Invalid pixel aspect ratio.");
    const size_t count = size_t(data->width) * size_t(data->height);
    // Keep dimensions representable by Qt image strides and existing consumers.
    if (count > size_t(std::numeric_limits<int>::max()) / 4)
        throw std::runtime_error("The image is too large to display safely.");
    data->dataWindow
      = QRect(window.min.x, window.min.y, data->width, data->height);
    data->displayWindow = QRect(
      display.min.x,
      display.min.y,
      dimension(display.min.x, display.max.x),
      dimension(display.min.y, display.max.y));

    if (header.hasType() && header.type() == Imf::DEEPSCANLINE) {
        if (layout != Scalar && layout != RGB)
            throw std::runtime_error("Deep color previews currently support RGB/RGBA only.");
        return DeepPreview::decode(data, source, partId, names, layout == Scalar, cancel, progress);
    }
    std::array<Channel, 4> channels;
    Imf::FrameBuffer       buffer;
    for (size_t i = 0; i < names.size(); ++i) {
        if (!names[i].empty()) {
            channels[i] = allocateChannel(header, names[i], window, buffer);
            data->sourceSampling[i] = QPoint(channels[i].samplingX, channels[i].samplingY);
        }
        if (cancel->load()) return DecodeResult();
    }
    if (progress) progress->begin(LoadProgress::Decoding);
    if (source->radiance) {
        const auto rgb = source->radiance->pixels(cancel, progress);
        if (!rgb) return {};
        if (progress) progress->begin(LoadProgress::Processing, data->height, QObject::tr("Channels"));
        for (int y = 0; y < data->height; ++y) {
            if (cancel->load()) return {};
            for (size_t c = 0; c < names.size(); ++c) {
                if (names[c].empty()) continue;
                const int component = names[c] == "R" ? 0 : names[c] == "G" ? 1 : 2;
                for (int x = 0; x < data->width; ++x) {
                    const size_t index = size_t(y) * data->width + x;
                    channels[c].pixels[index] = (*rgb)[3 * index + component];
                }
            }
            if (progress) progress->advance();
        }
    } else if (tiled) {
        const auto makePart = [&] {
            const std::lock_guard<std::mutex> lock(source->mutex);
            return Imf::TiledInputPart(*file, partId);
        };
        Imf::TiledInputPart part = makePart();
        const int tileRows = part.numYTiles(level.y);
        if (progress) progress->begin(LoadProgress::Decoding, tileRows);
        for (int y = 0; y < tileRows; y += 4) {
            const int last = std::min(tileRows - 1, y + 3);
            if (cancel->load()) return DecodeResult();
            {
                const std::lock_guard<std::mutex> lock(source->mutex);
                part.setFrameBuffer(buffer);
                part.readTiles(0, part.numXTiles(level.x) - 1, y, last, level.x, level.y);
                if (progress) progress->advance(last - y + 1);
            }
            if (cancel->load()) return DecodeResult();
        }
    } else {
        const auto makePart = [&] {
            const std::lock_guard<std::mutex> lock(source->mutex);
            return Imf::InputPart(*file, partId);
        };
        Imf::InputPart part = makePart();
        if (progress) progress->begin(LoadProgress::Decoding, data->height);
        for (int64_t y = window.min.y; y <= window.max.y; y += 256) {
            if (cancel->load()) return DecodeResult();
            const std::lock_guard<std::mutex> lock(source->mutex);
            part.setFrameBuffer(buffer);
            part.readPixels(
              static_cast<int>(y),
              static_cast<int>(std::min<int64_t>(window.max.y, y + 255)));
            if (progress) progress->advance(std::min<int64_t>(window.max.y, y + 255) - y + 1);
        }
    }
    uint64_t sampleRows = 0;
    for (const auto& channel : channels) sampleRows += channel.height;
    if (progress) progress->begin(LoadProgress::Processing, sampleRows, QObject::tr("Statistics"));
    // Count stored channel samples, not resampled pixels or synthesized RGBA.
    for (const Channel& channel : channels) {
        if (channel.pixels.empty()) continue;
        for (size_t i = 0; i < channel.pixels.size(); ++i) {
            if (i % size_t(channel.width) == 0 && cancel->load())
                return DecodeResult();
            if (progress && i && i % size_t(channel.width) == 0) progress->advance();
            const float value = channel.pixels[i];
            switch (PixelDiagnostics::classify(value)) {
                case FramebufferData::NaN: ++data->nanCount; break;
                case FramebufferData::PositiveInf:
                    ++data->positiveInfCount;
                    ++data->infCount;
                    break;
                case FramebufferData::NegativeInf:
                    ++data->negativeInfCount;
                    ++data->infCount;
                    break;
                default:
                    collect(value, data->minimum, data->maximum,
                            data->hasFiniteSamples);
                    break;
            }
        }
        if (progress) progress->advance();
    }
    Imf::Chromaticities chromaticities;
    const auto*         attribute
      = header.findTypedAttribute<Imf::ChromaticitiesAttribute>(
        "chromaticities");
    if (attribute) {
        chromaticities = attribute->value();
        data->hasRawChromaticities = true;
        data->rawChromaticities = chromaticities;
    }
    const Imf::Chromaticities standard;
    const bool standardChromaticities
      = chromaticities.red == standard.red && chromaticities.green == standard.green
        && chromaticities.blue == standard.blue && chromaticities.white == standard.white;
    const bool packLuminance = layout == Luminance || (layout == RGB && standardChromaticities);
    const int components = layout == Scalar ? 1 : 4;
    data->pixels.resize(count * components);
    std::vector<uint8_t> nonFiniteFlags;
    if (data->nanCount || data->infCount) nonFiniteFlags.resize(count, 0);
    if (progress) progress->begin(LoadProgress::Processing, data->height, QObject::tr("Pixels"));
    for (int y = 0; y < data->height; ++y) {
        if (cancel->load()) return DecodeResult();
        for (int x = 0; x < data->width; ++x) {
            float* pixel
              = &data->pixels[(size_t(y) * data->width + x) * components];
            const int64_t sx = int64_t(window.min.x) + x;
            const int64_t sy = int64_t(window.min.y) + y;
            const size_t index = size_t(y) * data->width + x;
            const auto sample = [&](size_t c) {
                return channels[c].samplingX == 1 && channels[c].samplingY == 1
                  ? channels[c].pixels[index] : channels[c].at(sx, sy);
            };
            if (!nonFiniteFlags.empty()) {
                uint8_t& flags = nonFiniteFlags[size_t(y) * data->width + x];
                for (size_t c = 0; c < channels.size(); ++c)
                    if (!names[c].empty())
                        flags |= PixelDiagnostics::classify(sample(c));
            }
            pixel[0]         = sample(0);
            if (layout == Scalar) continue;
            pixel[1] = layout == Luminance ? pixel[0] : sample(1);
            pixel[2] = layout == Luminance ? pixel[0] : sample(2);
            pixel[3] = names[3].empty() ? 1.f : sample(3);
            if (packLuminance) {
                for (int c = 0; c < 3; ++c) data->includeLinearRgb(pixel[c]);
                collect(ToneMapping::luminance(pixel[0], pixel[1], pixel[2]),
                        data->luminanceMin, data->luminanceMax, data->hasFiniteLuminance);
            }
        }
        if (progress) progress->advance();
    }

    // YC reconstruction below only needs channel geometry, not the planar samples.
    for (auto& channel : channels) std::vector<float>().swap(channel.pixels);
    if (progress) progress->begin(LoadProgress::Processing, 0, QObject::tr("Anomaly regions"));
    data->anomalyRegions = PixelDiagnostics::connectedRegions(
      nonFiniteFlags, data->width, data->height, cancel, progress);
    if (cancel->load()) return DecodeResult();
    std::vector<uint8_t>().swap(nonFiniteFlags);

    if (layout == Chroma) {
        if (progress) progress->begin(LoadProgress::Processing, data->height, QObject::tr("YC preparation"));
        data->sourcePixels = data->pixels;
        const Imath::V3f weights = Imf::RgbaYca::computeYw(chromaticities);
        std::vector<Imf::Rgba> rgba(count);
        for (size_t i = 0; i < count; ++i) {
            if (i % size_t(data->width) == 0 && cancel->load()) return DecodeResult();
            if (progress && i && i % size_t(data->width) == 0) progress->advance();
            rgba[i].r = data->pixels[4 * i + 1];   // RY
            rgba[i].g = data->pixels[4 * i];       // Y
            rgba[i].b = data->pixels[4 * i + 2];   // BY
            rgba[i].a = data->pixels[4 * i + 3];
        }
        if (progress) progress->advance();
        // Match RgbaInputFile's separable reconstruction and edge extension.
        const int padding = Imf::RgbaYca::N2;
        std::vector<Imf::Rgba> lineBuffer(data->width + 2 * padding);
        if (subsampledChroma) {
            if (progress) progress->begin(LoadProgress::Processing, data->height, QObject::tr("Chroma rows"));
            const int lastSampleX = int((channels[1].firstX + channels[1].width - 1) * 2 - window.min.x);
            for (int y = 0; y < data->height; ++y) {
                if (cancel->load()) return DecodeResult();
                if (progress && y) progress->advance();
                if ((int64_t(window.min.y) + y) % 2 != 0) continue;
                Imf::Rgba* line = rgba.data() + size_t(y) * data->width;
                std::copy(line, line + data->width, lineBuffer.begin() + padding);
                std::fill(lineBuffer.begin(), lineBuffer.begin() + padding, line[0]);
                std::fill(lineBuffer.begin() + padding + data->width, lineBuffer.end(), line[lastSampleX]);
                Imf::RgbaYca::reconstructChromaHoriz(data->width, lineBuffer.data(), line);
            }
        }
        if (progress && subsampledChroma) progress->advance();
        // Saturation correction also needs reconstructed RGB just outside the image.
        std::vector<Imf::Rgba> converted(count + 2 * size_t(data->width));
        const int lastSampleY = int((channels[1].firstY + channels[1].height - 1)
                                   * channels[1].samplingY - window.min.y);
        if (progress) progress->begin(LoadProgress::Processing, data->height + (subsampledChroma ? 2 : 0), QObject::tr("YC conversion"));
        for (int y = subsampledChroma ? -1 : 0;
             y < data->height + (subsampledChroma ? 1 : 0); ++y) {
            if (cancel->load()) return DecodeResult();
            const int sourceY = y < 0 ? 0 : y >= data->height ? lastSampleY : y;
            const Imf::Rgba* line = rgba.data() + size_t(sourceY) * data->width;
            if (subsampledChroma && (int64_t(window.min.y) + y) % 2 != 0) {
                const Imf::Rgba* lines[Imf::RgbaYca::N];
                for (int i = 0; i < Imf::RgbaYca::N; ++i) {
                    const int row = y + i - padding;
                    const int clamped = row < 0 ? 0 : row >= data->height ? lastSampleY : row;
                    lines[i] = rgba.data() + size_t(clamped) * data->width;
                }
                Imf::RgbaYca::reconstructChromaVert(data->width, lines, lineBuffer.data());
                line = lineBuffer.data();
            }
            Imf::RgbaYca::YCAtoRGBA(weights, data->width, line,
                                   converted.data() + size_t(y + 1) * data->width);
            if (progress) progress->advance();
        }
        std::vector<Imf::Rgba> corrected(data->width);
        if (progress) progress->begin(LoadProgress::Processing, data->height, QObject::tr("YC saturation"));
        for (int y = 0; y < data->height; ++y) {
            if (cancel->load()) return DecodeResult();
            const Imf::Rgba* lines[] = {
              converted.data() + size_t(y) * data->width,
              converted.data() + size_t(y + 1) * data->width,
              converted.data() + size_t(y + 2) * data->width};
            if (subsampledChroma)
                Imf::RgbaYca::fixSaturation(weights, data->width, lines, corrected.data());
            const Imf::Rgba* output = subsampledChroma ? corrected.data() : lines[1];
            for (int x = 0; x < data->width; ++x) {
                float* pixel = &data->pixels[4 * (size_t(y) * data->width + x)];
                pixel[0]     = output[x].r;
                pixel[1]     = output[x].g;
                pixel[2]     = output[x].b;
            }
            if (progress) progress->advance();
        }
    }
    // An approximate identity matrix still mixes NaN/Inf into other channels.
    if ((layout == RGB || layout == Chroma) && !standardChromaticities) {
        if (layout == Chroma) data->sourceRgbPixels = data->pixels;
        if (progress) progress->begin(LoadProgress::Processing, data->height, QObject::tr("Color conversion"));
        if (layout == RGB) data->sourcePixels = data->pixels;
        const Imath::M44d conversion
          = Imath::M44d(Imf::RGBtoXYZ(chromaticities, 1.f))
            * Imath::M44d(Imf::XYZtoRGB(standard, 1.f));
        for (size_t i = 0; i < count; ++i) {
            if (i % size_t(data->width) == 0 && cancel->load())
                return DecodeResult();
            if (progress && i && i % size_t(data->width) == 0) progress->advance();
            float*           pixel = &data->pixels[4 * i];
            const Imath::V3d rgb
              = Imath::V3d(pixel[0], pixel[1], pixel[2]) * conversion;
            pixel[0] = static_cast<float>(rgb.x);
            pixel[1] = static_cast<float>(rgb.y);
            pixel[2] = static_cast<float>(rgb.z);
        }
        if (progress) progress->advance();
    }
    if (progress && layout != Scalar && !packLuminance)
        progress->begin(LoadProgress::Processing, data->height, QObject::tr("Luminance"));
    for (size_t i = 0; layout != Scalar && !packLuminance && i < count; ++i) {
        if (i % size_t(data->width) == 0 && cancel->load())
            return DecodeResult();
        if (progress && i && i % size_t(data->width) == 0) progress->advance();
        const float* pixel = &data->pixels[components * i];
        for (int c = 0; c < 3; ++c) data->includeLinearRgb(pixel[c]);
        if (layout != Scalar)
            collect(
              ToneMapping::luminance(pixel[0], pixel[1], pixel[2]),
              data->luminanceMin,
              data->luminanceMax,
              data->hasFiniteLuminance);
    }
    if (progress && layout != Scalar && !packLuminance) progress->advance();
    DecodeResult result;
    result.data = data;
    return result;
}
