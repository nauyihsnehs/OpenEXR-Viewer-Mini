#pragma once

#include <QString>
#include <util/ResolutionLevel.h>
#include <QStringList>
#include <QList>
#include <QRect>
#include <util/EnvironmentProjection.h>
#include <util/PreviewImage.h>
#include <util/Masking.h>

class FramebufferModel;
class OpenEXRImage;

namespace ImageSave
{
    enum Content { CurrentView, ActiveLayer, AllLayers };
    enum Processing { NoProcessing, Projection, ExposureBracket };

    enum Format
    {
        FormatPng,
        FormatJpeg,
        FormatExr,
        FormatHdr,
    };

    enum ExrCompression
    {
        CompressionNone,
        CompressionRle,
        CompressionZip,
        CompressionPiz,
        CompressionDwaa,
        CompressionDwab,
    };

    enum ExrPixelType
    {
        PixelFloat,
        PixelHalf,
    };

    enum ChannelScope
    {
        ChannelsAll,
        ChannelsRgb,
    };

    enum MetadataPolicy
    {
        MetadataBasic,
        MetadataNone,
    };

    enum MultipartPolicy
    {
        MultipartPreserve,
        MultipartFlatten,
    };

    enum ConflictPolicy
    {
        ConflictAsk,
        ConflictOverwrite,
        ConflictRename,
        ConflictCancel,
    };

    enum Status
    {
        StatusSaved,
        StatusFailed,
        StatusConflict,
        StatusCancelled,
    };

    enum JpegBackground { BackgroundBlack, BackgroundWhite };
    enum Resampling { Smooth, Nearest };

    struct Options {
        Content content = CurrentView;
        Processing processing = NoProcessing;
        Format  format = FormatPng;
        QString path;
        EnvironmentProjection::State projection;
        QSize projectionSize; // Empty selects defaults from the captured source level.

        QSize outputSize; // Default QSize() keeps the original size and windows.
        Resampling resampling = Smooth;
        int quality  = 90;
        JpegBackground jpegBackground = BackgroundBlack;

        ExrCompression  compression  = CompressionZip;
        ExrPixelType    pixelType    = PixelFloat;
        ChannelScope    channelScope = ChannelsAll;
        MetadataPolicy  metadata     = MetadataBasic;
        MultipartPolicy multipart    = MultipartPreserve;
        ConflictPolicy  conflict     = ConflictAsk;

        bool clampHalfRange = false;
        bool clampNegativeColors = false;
        bool repairNonFiniteColors = false;

        int    bracketCount    = 5;
        double bracketStepEv   = 2.;
        double bracketCenterEv = 0.;
    };

    struct Source {
        const FramebufferModel* activeModel = nullptr;
        OpenEXRImage*           sourceImage = nullptr;
        ResolutionLevel resolutionLevel;
        QRect activeCrop; // Captured native crop; direct Active Layer exports only.
        std::shared_ptr<const EnvironmentProjection::Snapshot> environment;
        std::shared_ptr<const PreviewImage::Snapshot> preview;
        std::shared_ptr<const Masking::Snapshot> mask;
    };

    struct Result {
        Status      status = StatusFailed;
        QString     message;
        QStringList paths;
    };

    struct Capabilities {
        QList<Format> formats;
        QString unavailableReason;
        bool resize = false;
        bool crop = false;
        bool mask = false;
        bool deep = false;
        bool flatExr = false;
        bool colorProcessing = false;
        bool preserveParts = false;
        bool multilevel = false;
    };

    Capabilities capabilities(const Source& source, Content content, Processing processing, Format format);
    QString     validate(const Source& source, const Options& options);
    QString     extension(Format format);
    QString     filter(Format format);
    QSize       baseSize(const Source& source, const Options& options);
    bool        validOutputSize(const QSize& size);
    QStringList outputPaths(const Source& source, const Options& options);
    Result      save(const Source& source, const Options& options);
}   // namespace ImageSave
