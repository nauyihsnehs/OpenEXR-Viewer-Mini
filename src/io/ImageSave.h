#pragma once

#include <QString>
#include <util/ResolutionLevel.h>
#include <QStringList>
#include <QRect>
#include <util/EnvironmentProjection.h>
#include <util/PreviewImage.h>
#include <util/Masking.h>

class FramebufferModel;
class OpenEXRImage;

namespace ImageSave
{
    enum Target
    {
        TargetPreview,
        TargetActiveOriginal,
        TargetLayeredOriginal,
        TargetHdrBracketedImages,
        TargetProjectionConversion,
    };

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
        Target  target = TargetPreview;
        Format  format = FormatPng;
        QString path;
        EnvironmentProjection::State projection;
        QSize projectionSize; // Empty selects defaults from the captured source level.

        QSize outputSize; // Default QSize() keeps the original size and windows.
        Resampling resampling = Smooth;
        int quality  = 90;
        JpegBackground jpegBackground = BackgroundBlack;

        ExrCompression  compression  = CompressionZip;
        ExrPixelType    pixelType    = PixelHalf;
        ChannelScope    channelScope = ChannelsAll;
        MetadataPolicy  metadata     = MetadataBasic;
        MultipartPolicy multipart    = MultipartPreserve;
        ConflictPolicy  conflict     = ConflictAsk;

        int    bracketCount    = 3;
        double bracketStepEv   = 2.;
        double bracketCenterEv = 0.;
    };

    struct Source {
        const FramebufferModel* activeModel = nullptr;
        OpenEXRImage*           sourceImage = nullptr;
        ResolutionLevel resolutionLevel;
        QRect activeCrop; // Captured absolute pixels; applies only to Active Source.
        std::shared_ptr<const EnvironmentProjection::Snapshot> environment;
        std::shared_ptr<const PreviewImage::Snapshot> preview;
        std::shared_ptr<const Masking::Snapshot> mask;
    };

    struct Result {
        Status      status = StatusFailed;
        QString     message;
        QStringList paths;
    };

    QString     extension(Format format);
    QString     filter(Format format);
    QSize       baseSize(const Source& source, Target target, Format format);
    bool        validOutputSize(const QSize& size);
    QStringList outputPaths(const Source& source, const Options& options);
    Result      save(const Source& source, const Options& options);
}   // namespace ImageSave
