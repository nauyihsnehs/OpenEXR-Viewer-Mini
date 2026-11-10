#include "SaveImageDialog.h"
#include "ui_SaveImageDialog.h"

#include "WorkspaceWidgets.h"
#include "ViewerIcons.h"

#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <algorithm>
#include <cmath>
#include <limits>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QPushButton>
#include <QStandardItemModel>

namespace
{
    bool s_hasLastOptions = false;
    ImageSave::Options s_lastOptions;
    int s_lastSizeMode = 0;
    QSize s_lastCustomSize;
    bool s_lastAspectLocked = true;


    void setComboData(QComboBox* combo, int data)
    {
        const int index = combo->findData(data);
        if (index >= 0) combo->setCurrentIndex(index);
    }
}


SaveImageDialog::SaveImageDialog(const QString& path, QWidget* parent)
  : QDialog(parent)
  , ui(new Ui::SaveImageDialog)
{
    ui->setupUi(this);
    setWindowTitle(tr("Export"));
    ViewerIcons::setupButton(ui->browseButton, ViewerIcons::Open,
      tr("Choose Export Path"), tr("Choose export path"));
    setFixedWidth(520);

    ui->resolutionLevelLabel->hide();
    m_maskNotice = new QLabel(this);
    m_maskNotice->setTextFormat(Qt::PlainText);
    m_maskNotice->setWordWrap(true);
    ui->verticalLayout->insertWidget(1, m_maskNotice);
    setupOptions();
    applyComboBoxBehavior(this);
    ui->pathEdit->setText(path);
    restoreLastOptions();
    updateOptions();
    updatePathExtension();

    connect(
      ui->targetCombo,
      static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
      this,
      [this](int) {
          if (target() == ImageSave::TargetProjectionConversion) {
              setComboData(ui->pixelTypeCombo, ImageSave::PixelFloat);
              setComboData(ui->compressionCombo, ImageSave::CompressionZip);
          }
          updateOptions();
          updatePathExtension();
      });
    connect(
      ui->formatCombo,
      static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
      this,
      [this](int) {
          updateOptions();
          updatePathExtension();
      });
    connect(ui->browseButton, &QPushButton::clicked, this, &SaveImageDialog::browse);
    connect(
      ui->buttonBox,
      &QDialogButtonBox::accepted,
      this,
      &SaveImageDialog::requestSave);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &SaveImageDialog::reject);
}


SaveImageDialog::~SaveImageDialog()
{
    delete ui;
}


ImageSave::Options SaveImageDialog::options() const
{
    ImageSave::Options options;
    options.target = target();
    options.format = format();
    options.path = ui->pathEdit->text().trimmed();
    options.outputSize = outputSize();
    options.resampling = static_cast<ImageSave::Resampling>(ui->resamplingCombo->currentData().toInt());
    options.quality = ui->qualitySpinBox->value();
    options.jpegBackground = static_cast<ImageSave::JpegBackground>(
      ui->jpegBackgroundCombo->currentData().toInt());
    options.compression =
      static_cast<ImageSave::ExrCompression>(ui->compressionCombo->currentData().toInt());
    options.pixelType =
      static_cast<ImageSave::ExrPixelType>(ui->pixelTypeCombo->currentData().toInt());
    options.channelScope =
      static_cast<ImageSave::ChannelScope>(ui->channelScopeCombo->currentData().toInt());
    options.metadata =
      static_cast<ImageSave::MetadataPolicy>(ui->metadataCombo->currentData().toInt());
    options.multipart =
      static_cast<ImageSave::MultipartPolicy>(ui->multipartCombo->currentData().toInt());
    if (m_fileDeep && options.target == ImageSave::TargetLayeredOriginal)
        options.multipart = ImageSave::MultipartPreserve;
    options.conflict = ImageSave::ConflictAsk;
    options.bracketCount = ui->bracketCountCombo->currentData().toInt();
    options.bracketStepEv = ui->bracketStepSpinBox->value();
    options.bracketCenterEv = ui->bracketCenterSpinBox->value();

    options.projection.type = EnvironmentProjection::Type(m_projectionType->currentData().toInt());
    options.projection.yaw = m_yaw->value(); options.projection.pitch = m_pitch->value();
    options.projection.fieldOfView = m_fov->value();
    options.projectionSize = QSize(m_projectionWidth->value(), m_projectionHeight->value());
    return options;
}


void SaveImageDialog::setStatus(const QString& message, bool error)
{
    m_readinessStatus = false;
    ui->statusLabel->setText(message);
    ui->statusLabel->setStyleSheet(
      error ? "color: rgb(220, 80, 80);" : "color: rgb(80, 170, 80);");
}


void SaveImageDialog::setResolutionLevelInfo(ResolutionLevel level, bool multilevel)
{
    ui->resolutionLevelLabel->setVisible(multilevel);
    ui->resolutionLevelLabel->setText(tr("Level %1 — selected level only").arg(QString::fromStdString(level.toString())));
    ui->resolutionLevelLabel->setToolTip(tr("Only the selected resolution level is exported. EXR output uses scanline storage."));
}


void SaveImageDialog::setSourceSizes(const ImageSave::Source& source)
{
    const QSize preview = ImageSave::baseSize(source, ImageSave::TargetPreview, ImageSave::FormatPng);
    const QSize exr = ImageSave::baseSize(source, ImageSave::TargetActiveOriginal, ImageSave::FormatExr);
    const QSize hdr = ImageSave::baseSize(source, ImageSave::TargetActiveOriginal, ImageSave::FormatHdr);
    const QSize bracket = ImageSave::baseSize(source, ImageSave::TargetHdrBracketedImages, ImageSave::FormatPng);
    if (preview == m_previewSize && exr == m_exrSize && hdr == m_hdrSize && bracket == m_bracketSize) return;
    m_previewSize = preview; m_exrSize = exr;
    m_hdrSize = hdr; m_bracketSize = bracket;
    updateSizeControls();
}

bool SaveImageDialog::canResize() const
{
    return target() == ImageSave::TargetPreview || target() == ImageSave::TargetHdrBracketedImages
      || (target() == ImageSave::TargetActiveOriginal && !m_activeDeep);
}

QSize SaveImageDialog::baseSize() const
{
    if (target() == ImageSave::TargetPreview) return m_previewSize;
    if (target() == ImageSave::TargetHdrBracketedImages) return m_bracketSize;
    if (target() == ImageSave::TargetActiveOriginal) return format() == ImageSave::FormatExr ? m_exrSize : m_hdrSize;
    return {};
}

QSize SaveImageDialog::outputSize() const
{
    const int mode = ui->sizeCombo->currentData().toInt();
    if (!canResize() || mode == 0) return {};
    if (mode < 0) return m_customSize.isEmpty() ? QSize(0, 0) : m_customSize;
    const QSize base = baseSize();
    if (base.isEmpty()) return QSize(0, 0);
    if (base.width() <= mode) return {};
    return QSize(mode, std::max(1, int(std::round(double(base.height()) * mode / base.width()))));
}

void SaveImageDialog::updateSizeControls(bool heightEdited)
{
    const bool supported = canResize();
    const int mode = ui->sizeCombo->currentData().toInt();
    const bool custom = supported && mode < 0;
    const QSize base = baseSize();
    ui->sizePanel->setVisible(target() != ImageSave::TargetProjectionConversion);
    ui->sizeLabel->setVisible(supported);
    ui->sizeCombo->setVisible(supported);
    ui->sizeWidthLabel->setVisible(custom); ui->sizeWidth->setVisible(custom);
    ui->sizeHeightLabel->setVisible(custom); ui->sizeHeight->setVisible(custom);
    ui->lockAspectCheckBox->setVisible(custom);
    ui->resamplingLabel->setVisible(supported && mode != 0);
    ui->resamplingCombo->setVisible(supported && mode != 0);
    if (custom && !base.isEmpty()) {
        if (m_customSize.isEmpty()) m_customSize = base;
        if (ui->lockAspectCheckBox->isChecked()) {
            const double value = heightEdited
              ? double(m_customSize.height()) * base.width() / base.height()
              : double(m_customSize.width()) * base.height() / base.width();
            const int rounded = int(std::max(1., std::min(double(std::numeric_limits<int>::max()), std::round(value))));
            if (heightEdited) m_customSize.setWidth(rounded);
            else m_customSize.setHeight(rounded);
        }
        const QSignalBlocker widthBlock(ui->sizeWidth), heightBlock(ui->sizeHeight);
        ui->sizeWidth->setValue(m_customSize.width()); ui->sizeHeight->setValue(m_customSize.height());
    }
    const QSize requested = outputSize();
    const QSize output = requested == QSize() ? base : requested;
    QString info = base.isEmpty() ? tr("Dimensions unavailable.")
      : tr("Base: %1 × %2 px → Output: %3 × %4 px")
          .arg(base.width()).arg(base.height()).arg(output.width()).arg(output.height());
    if (target() == ImageSave::TargetLayeredOriginal)
        info = tr("Original size: each source part keeps its own windows.");
    else if (target() == ImageSave::TargetActiveOriginal && m_activeDeep)
        info += tr("\nDeep sources keep their original size. Export a Preview to resize.");
    else if (target() == ImageSave::TargetActiveOriginal && format() == ImageSave::FormatExr && requested != QSize())
        info += tr("\nSize refers to the display canvas or applied crop; the output canvas starts at (0, 0).");
    ui->sizeInfoLabel->setText(info);
    m_readinessStatus = true;
    updateSaveAvailability();
}

void SaveImageDialog::setEnvironmentSource(const EnvironmentProjection::Snapshot& source)
{
    m_environment = source;
    if (source.source && EnvironmentProjection::describe(*source.source).available()) {
        setComboData(m_projectionType, int(source.state.type));
        m_yaw->setValue(source.state.yaw); m_pitch->setValue(source.state.pitch);
        m_fov->setValue(source.state.fieldOfView);
        updateProjectionControls(true);
        if (target() == ImageSave::TargetProjectionConversion) {
            setComboData(ui->pixelTypeCombo, ImageSave::PixelFloat);
            setComboData(ui->compressionCombo, ImageSave::CompressionZip);
        }
    } else if (target() == ImageSave::TargetProjectionConversion)
        setComboData(ui->targetCombo, ImageSave::TargetPreview);
    setSourceState(m_sourceAvailable, m_previewReady, m_previewError, m_derived);
}

void SaveImageDialog::updateProjectionControls(bool defaults)
{
    using namespace EnvironmentProjection;
    const auto type = Type(m_projectionType->currentData().toInt());
    const QSignalBlocker widthBlock(m_projectionWidth), heightBlock(m_projectionHeight);
    if (defaults && m_environment.source) {
        const auto size = defaultSize(*m_environment.source, type);
        m_projectionWidth->setValue(size.width()); m_projectionHeight->setValue(size.height());
    }
    int width = m_projectionWidth->value();
    if (type == LatLong) {
        width = std::max(2, width - width % 2);
        m_projectionWidth->setValue(width); m_projectionHeight->setValue(width / 2);
    } else if (type == Cube) {
        width = std::min(width, m_projectionHeight->maximum() / 6);
        m_projectionWidth->setValue(width); m_projectionHeight->setValue(width * 6);
    } else if (type == Sphere) m_projectionHeight->setValue(width);
    m_projectionWidth->setSingleStep(type == LatLong ? 2 : 1);
    m_projectionHeight->setEnabled(type == Perspective);
    const bool camera = type == Perspective || type == Sphere;
    for (auto* control : {m_yaw, m_pitch, m_fov}) {
        const bool visible = control == m_yaw || (control == m_fov ? type == Perspective : camera);
        control->setVisible(visible);
        static_cast<QFormLayout*>(m_projectionPanel->layout())->labelForField(control)->setVisible(visible);
    }
}

void SaveImageDialog::setDeepSourceInfo(bool activeDeep, bool fileDeep)
{
    m_activeDeep = activeDeep;
    m_fileDeep = fileDeep;
    updateOptions();
}

void SaveImageDialog::setHdrDisplayPreview(bool enabled)
{
    m_hdrDisplayPreview = enabled;
    updateOptions();
}

void SaveImageDialog::setSourceState(bool available, bool previewReady, const QString& error, bool derived)
{
    m_sourceAvailable = available;
    m_previewReady = previewReady;
    m_previewError = error;
    m_derived = derived;
    auto* items = qobject_cast<QStandardItemModel*>(ui->targetCombo->model());
    for (int i = 0; i < ui->targetCombo->count(); ++i) {
        const int value = ui->targetCombo->itemData(i).toInt();
        const bool enabled = (!derived || value == ImageSave::TargetPreview || value == ImageSave::TargetLayeredOriginal)
          && (value != ImageSave::TargetProjectionConversion || (m_environment.source
              && EnvironmentProjection::describe(*m_environment.source).available() && bool(m_environment.mapColors) && m_environment.complete));
        if (items) items->item(i)->setEnabled(enabled);
        const QString reason = value == ImageSave::TargetProjectionConversion
          ? tr("Requires a completed preview from a complete LatLong or Cube source at this level.")
          : tr("Anaglyph is a derived preview. Select an eye layer for source/HDR export.");
        const QString range = value == ImageSave::TargetActiveOriginal
          ? tr("Export source pixels inside the applied native crop. Reset Crop to export the full source.")
          : value == ImageSave::TargetLayeredOriginal
            ? tr("Export full source parts and windows. The preview crop does not limit Layered Source.")
            : QString();
        ui->targetCombo->setItemData(i, enabled ? range : reason, Qt::ToolTipRole);
    }
    if (derived && target() != ImageSave::TargetPreview && target() != ImageSave::TargetLayeredOriginal)
        setComboData(ui->targetCombo, ImageSave::TargetPreview);
    updateSaveAvailability();
}


void SaveImageDialog::updateSaveAvailability()
{
    const bool conversion = target() == ImageSave::TargetProjectionConversion;
    const bool maskedTarget = target() == ImageSave::TargetPreview
      || (target() == ImageSave::TargetActiveOriginal && format() == ImageSave::FormatExr);
    const bool maskedDeep = m_maskActive && target() == ImageSave::TargetActiveOriginal
      && format() == ImageSave::FormatExr && m_activeDeep;
    const bool maskInvalid = m_maskActive && maskedTarget && !m_maskError.isEmpty();
    const bool waiting = (target() == ImageSave::TargetPreview && !m_previewReady)
      || (m_maskActive && maskedTarget && !m_maskReady && !maskedDeep && !maskInvalid);
    m_maskNotice->setVisible(m_maskActive);
    m_maskNotice->setText(maskedDeep
      ? tr("Masked Deep EXR export is unsupported. Turn masking off to preserve the original samples, or export a Preview.")
      : maskInvalid ? m_maskError : waiting ? tr("Waiting for the masked preview…")
      : maskedTarget ? tr("Masking is applied to this export.")
      : tr("This export target does not apply masking."));
    const bool environmentMissing = conversion && (!m_environment.complete || !m_environment.source || !m_environment.mapColors
      || !EnvironmentProjection::describe(*m_environment.source).available());
    const bool unsupported = m_derived && target() != ImageSave::TargetPreview && target() != ImageSave::TargetLayeredOriginal;
    const QSize requested = outputSize();
    const bool invalidSize = canResize() && (requested != QSize()
      ? baseSize().isEmpty() || !ImageSave::validOutputSize(requested)
      : target() == ImageSave::TargetPreview && !ImageSave::validOutputSize(baseSize()));
    ui->buttonBox->button(QDialogButtonBox::Save)->setEnabled(m_sourceAvailable && !waiting && !unsupported
      && !environmentMissing && !maskedDeep && !maskInvalid && !invalidSize);
    if (!m_sourceAvailable || waiting) {
        const QString message = !m_sourceAvailable ? tr("Image is no longer available.")
                                  : !m_previewError.isEmpty() ? m_previewError
                                  : tr("Updating preview...");
        setStatus(message, !m_sourceAvailable || !m_previewError.isEmpty());
        m_readinessStatus = true;
    } else if (maskedDeep || maskInvalid) {
        setStatus(tr("Masking is unavailable for this export."), true);
        m_readinessStatus = true;
    } else if (environmentMissing) {
        setStatus(tr("Projection conversion requires a completed, complete environment source at this level."), true);
        m_readinessStatus = true;
    } else if (invalidSize) {
        setStatus(tr("Invalid or excessive output dimensions. Choose a smaller size."), true);
        m_readinessStatus = true;
    } else if (m_readinessStatus) {
        setStatus(tr("Ready"), false);
    }
}

void SaveImageDialog::setMaskInfo(bool active, bool ready, const QString& error)
{
    m_maskActive = active;
    m_maskReady = ready;
    m_maskError = error;
    updateSaveAvailability();
}


void SaveImageDialog::reject()
{
    rememberOptions();
    QDialog::reject();
}


void SaveImageDialog::setupOptions()
{
    ui->targetCombo->addItem(tr("Preview"), ImageSave::TargetPreview);
    ui->targetCombo->addItem(
      tr("Active Source"),
      ImageSave::TargetActiveOriginal);
    ui->targetCombo->addItem(
      tr("Layered Source"),
      ImageSave::TargetLayeredOriginal);
    ui->targetCombo->addItem(
      tr("Exposure Bracket"),
      ImageSave::TargetHdrBracketedImages);

    ui->targetCombo->addItem(tr("Projection"), ImageSave::TargetProjectionConversion);
    m_projectionPanel = new QWidget(this);
    m_projectionPanel->setObjectName("projectionPanel");
    auto* form = new QFormLayout(m_projectionPanel);
    form->setContentsMargins(0, 0, 0, 0);
    m_projectionType = new QComboBox(m_projectionPanel);
    m_projectionType->setObjectName("projectionTypeCombo");
    for (int i = EnvironmentProjection::LatLong; i <= EnvironmentProjection::Sphere; ++i)
        m_projectionType->addItem(EnvironmentProjection::name(EnvironmentProjection::Type(i)), i);
    form->addRow(tr("Projection"), m_projectionType);
    m_projectionWidth = new QSpinBox(m_projectionPanel);
    m_projectionHeight = new QSpinBox(m_projectionPanel);
    m_projectionWidth->setObjectName("projectionWidth");
    m_projectionHeight->setObjectName("projectionHeight");
    for (auto* spin : {m_projectionWidth, m_projectionHeight}) {
        spin->setRange(1, 1000000);
        spin->setSuffix(tr(" px"));
    }
    form->addRow(tr("Width"), m_projectionWidth);
    form->addRow(tr("Height"), m_projectionHeight);
    m_projectionWidth->setAccessibleDescription(tr("Cube: width is the face edge; the strip is six faces high."));
    m_yaw = new QDoubleSpinBox(m_projectionPanel);
    m_pitch = new QDoubleSpinBox(m_projectionPanel);
    m_fov = new QDoubleSpinBox(m_projectionPanel);
    m_yaw->setObjectName("projectionYaw"); m_pitch->setObjectName("projectionPitch");
    m_fov->setObjectName("projectionFov");
    m_yaw->setRange(-180., 180.); m_pitch->setRange(-90., 90.);
    m_fov->setRange(10., 150.); m_fov->setValue(90.);
    for (auto* spin : {m_yaw, m_pitch, m_fov}) { spin->setDecimals(2); spin->setSuffix(QString::fromUtf8("°")); }
    m_yaw->setDecimals(1);
    m_yaw->setKeyboardTracking(false);
    form->addRow(tr("Yaw"), m_yaw);
    form->addRow(tr("Pitch"), m_pitch);
    form->addRow(tr("FOV"), m_fov);
    m_yaw->setAccessibleDescription(tr("Yaw: 0° faces +Z; positive angles turn toward +X. Applies to every projection."));
    m_pitch->setAccessibleDescription(tr("Pitch: +Y is up."));
    m_fov->setAccessibleDescription(tr("Horizontal field of view"));
    auto* note = new QLabel(tr("Selected level only. EXR/HDR: linear. PNG/JPEG: display colors."), m_projectionPanel);
    note->setToolTip(tr("EXR stores linear values in one scanline part. HDR stores linear RGB radiance without alpha. PNG/JPEG uses the current display parameters. Only the selected resolution level is exported."));
    note->setWordWrap(true); form->addRow(note);
    ui->verticalLayout->insertWidget(1, m_projectionPanel);
    connect(m_projectionType, static_cast<void(QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
      this, [this] { updateProjectionControls(true); });
    connect(m_projectionWidth, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged),
      this, [this] { updateProjectionControls(false); });

    ui->sizeCombo->addItem(tr("Original"), 0);
    ui->sizeCombo->addItem(tr("2048w"), 2048);
    ui->sizeCombo->addItem(tr("1024w"), 1024);
    ui->sizeCombo->addItem(tr("512w"), 512);
    ui->sizeCombo->addItem(tr("Custom"), -1);
    ui->resamplingCombo->addItem(tr("Smooth"), ImageSave::Smooth);
    ui->resamplingCombo->addItem(tr("Nearest neighbor"), ImageSave::Nearest);
    ui->resamplingCombo->setToolTip(tr("Smooth interpolates values. Nearest neighbor selects existing values for depth, IDs and other numeric channels."));
    connect(ui->sizeCombo, static_cast<void(QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
      this, [this] { updateSizeControls(); });
    connect(ui->sizeWidth, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int value) {
        m_customSize.setWidth(value);
        updateSizeControls();
    });
    connect(ui->sizeHeight, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int value) {
        m_customSize.setHeight(value);
        updateSizeControls(true);
    });
    connect(ui->lockAspectCheckBox, &QCheckBox::toggled, this, [this] { updateSizeControls(); });

    ui->qualitySpinBox->setRange(1, 100);
    ui->qualitySpinBox->setValue(90);
    ui->jpegBackgroundCombo->addItem(tr("Black"), ImageSave::BackgroundBlack);
    ui->jpegBackgroundCombo->addItem(tr("White"), ImageSave::BackgroundWhite);

    ui->bracketCountCombo->addItem(tr("3"), 3);
    ui->bracketCountCombo->addItem(tr("5"), 5);
    ui->bracketCountCombo->addItem(tr("7"), 7);
    ui->bracketCountCombo->addItem(tr("9"), 9);
    ui->bracketCountCombo->setCurrentIndex(1);

    ui->bracketStepSpinBox->setRange(0.5, 4.);
    ui->bracketStepSpinBox->setSingleStep(0.5);
    ui->bracketStepSpinBox->setDecimals(1);
    ui->bracketStepSpinBox->setValue(2.);
    ui->bracketStepSpinBox->setSuffix(tr(" EV"));

    ui->bracketCenterSpinBox->setRange(-20., 20.);
    ui->bracketCenterSpinBox->setSingleStep(0.5);
    ui->bracketCenterSpinBox->setDecimals(1);
    ui->bracketCenterSpinBox->setValue(0.);
    ui->bracketCenterSpinBox->setSuffix(tr(" EV"));

    ui->compressionCombo->addItem(tr("ZIP"), ImageSave::CompressionZip);
    ui->compressionCombo->addItem(tr("None"), ImageSave::CompressionNone);
    ui->compressionCombo->addItem(tr("RLE"), ImageSave::CompressionRle);
    ui->compressionCombo->addItem(tr("PIZ"), ImageSave::CompressionPiz);
    ui->compressionCombo->addItem(tr("DWAA"), ImageSave::CompressionDwaa);
    ui->compressionCombo->addItem(tr("DWAB"), ImageSave::CompressionDwab);

    ui->pixelTypeCombo->addItem(tr("Float"), ImageSave::PixelFloat);
    ui->pixelTypeCombo->addItem(tr("Half"), ImageSave::PixelHalf);

    ui->channelScopeCombo->addItem(tr("All"), ImageSave::ChannelsAll);
    ui->channelScopeCombo->addItem(tr("RGB/YC"), ImageSave::ChannelsRgb);
    ui->channelScopeCombo->setToolTip(tr("Export all channels or color channels (RGB/YC). Deep output also includes A and Z."));

    ui->metadataCombo->addItem(tr("Basic"), ImageSave::MetadataBasic);
    ui->metadataCombo->addItem(tr("None"), ImageSave::MetadataNone);
    ui->metadataCombo->setToolTip(tr("Basic: preserve source-safe metadata."));

    ui->multipartCombo->addItem(tr("Preserve"), ImageSave::MultipartPreserve);
    ui->multipartCombo->addItem(tr("Flatten"), ImageSave::MultipartFlatten);
    ui->multipartCombo->setToolTip(tr("Preserve source parts or flatten to a single part."));

    QPushButton* saveButton = ui->buttonBox->button(QDialogButtonBox::Save);
    if (saveButton) saveButton->setText(tr("Export"));
}


void SaveImageDialog::restoreLastOptions()
{
    if (!s_hasLastOptions) return;

    setComboData(ui->targetCombo, s_lastOptions.target);
    updateOptions();
    setComboData(ui->formatCombo, s_lastOptions.format);

    m_customSize = s_lastCustomSize;
    ui->lockAspectCheckBox->setChecked(s_lastAspectLocked);
    setComboData(ui->sizeCombo, s_lastSizeMode);
    setComboData(ui->resamplingCombo, s_lastOptions.resampling);
    ui->qualitySpinBox->setValue(s_lastOptions.quality);
    setComboData(ui->jpegBackgroundCombo, s_lastOptions.jpegBackground);

    setComboData(ui->compressionCombo, s_lastOptions.compression);
    setComboData(ui->pixelTypeCombo, s_lastOptions.pixelType);
    setComboData(ui->channelScopeCombo, s_lastOptions.channelScope);
    setComboData(ui->metadataCombo, s_lastOptions.metadata);
    setComboData(ui->multipartCombo, s_lastOptions.multipart);

    setComboData(ui->bracketCountCombo, s_lastOptions.bracketCount);
    ui->bracketStepSpinBox->setValue(s_lastOptions.bracketStepEv);
    ui->bracketCenterSpinBox->setValue(s_lastOptions.bracketCenterEv);
}


void SaveImageDialog::rememberOptions()
{
    s_lastOptions = options();
    s_lastOptions.path.clear();
    s_lastOptions.conflict = ImageSave::ConflictAsk;
    s_lastSizeMode = ui->sizeCombo->currentData().toInt();
    s_lastCustomSize = m_customSize;
    s_lastAspectLocked = ui->lockAspectCheckBox->isChecked();
    s_hasLastOptions = true;
}


void SaveImageDialog::updateOptions()
{
    const ImageSave::Format currentFormat = format();

    ui->formatCombo->blockSignals(true);
    ui->formatCombo->clear();

    if (
      target() == ImageSave::TargetPreview
      || target() == ImageSave::TargetHdrBracketedImages || target() == ImageSave::TargetProjectionConversion) {
        ui->formatCombo->addItem(tr("PNG"), ImageSave::FormatPng);
        ui->formatCombo->addItem(tr("JPEG"), ImageSave::FormatJpeg);
    }

    if (target() == ImageSave::TargetActiveOriginal) {
        ui->formatCombo->addItem(tr("EXR"), ImageSave::FormatExr);
        ui->formatCombo->addItem(tr("HDR"), ImageSave::FormatHdr);
    }

    if (target() == ImageSave::TargetLayeredOriginal || target() == ImageSave::TargetProjectionConversion) {
        ui->formatCombo->addItem(tr("EXR"), ImageSave::FormatExr);
    }
    if (target() == ImageSave::TargetProjectionConversion)
        ui->formatCombo->addItem(tr("HDR"), ImageSave::FormatHdr);

    const int index = ui->formatCombo->findData(currentFormat);
    if (index >= 0) ui->formatCombo->setCurrentIndex(index);

    ui->formatCombo->blockSignals(false);

    const bool conversion = target() == ImageSave::TargetProjectionConversion;
    const bool preview = target() == ImageSave::TargetPreview
      || (conversion && (format() == ImageSave::FormatPng || format() == ImageSave::FormatJpeg));
    m_projectionPanel->setVisible(conversion);
    ui->channelScopeLabel->setVisible(!conversion); ui->channelScopeCombo->setVisible(!conversion);
    ui->metadataLabel->setVisible(!conversion); ui->metadataCombo->setVisible(!conversion);
    const bool bracket = target() == ImageSave::TargetHdrBracketedImages;
    const bool jpeg = format() == ImageSave::FormatJpeg;
    const bool exr = format() == ImageSave::FormatExr;
    const bool hdr = format() == ImageSave::FormatHdr;
    const bool layered = target() == ImageSave::TargetLayeredOriginal;

    ui->parameterStack->setCurrentWidget(
      preview || bracket ? ui->previewPage : exr ? ui->exrPage : ui->hdrPage);
    ui->qualityLabel->setEnabled(jpeg);
    ui->qualitySpinBox->setEnabled(jpeg);
    ui->jpegBackgroundLabel->setVisible(preview && jpeg);
    ui->jpegBackgroundCombo->setVisible(preview && jpeg);
    ui->bracketCountLabel->setVisible(bracket);
    ui->bracketCountCombo->setVisible(bracket);
    ui->bracketStepLabel->setVisible(bracket);
    ui->bracketStepSpinBox->setVisible(bracket);
    ui->bracketCenterLabel->setVisible(bracket);
    ui->bracketCenterSpinBox->setVisible(bracket);
    ui->multipartCombo->setEnabled(layered);
    ui->multipartLabel->setVisible(layered);
    ui->multipartCombo->setVisible(layered);
    const bool deep = exr && !conversion && (layered ? m_fileDeep : m_activeDeep);
    ui->deepInfoLabel->setVisible(deep);
    ui->compressionCombo->setVisible(!deep);
    ui->pixelTypeCombo->setVisible(!deep);
    ui->compressionLabel->setVisible(!deep);
    ui->pixelTypeLabel->setVisible(!deep);
    ui->deepMultipartLabel->setVisible(layered && deep);
    ui->multipartCombo->setVisible(layered && !deep);
    ui->hdrInfoLabel->setVisible(hdr);
    ui->hdrDisplayNotice->setVisible(m_hdrDisplayPreview && preview);
    updateSizeControls();
}


void SaveImageDialog::updatePathExtension()
{
    const QString currentPath = ui->pathEdit->text().trimmed();
    if (currentPath.isEmpty()) return;

    QFileInfo info(currentPath);
    const QString path =
      info.path()
      + "/"
      + info.completeBaseName()
      + "."
      + ImageSave::extension(format());

    ui->pathEdit->setText(path);
}


void SaveImageDialog::requestSave()
{
    updateSaveAvailability();
    if (!ui->buttonBox->button(QDialogButtonBox::Save)->isEnabled()) return;
    if (!m_sourceAvailable || (target() == ImageSave::TargetPreview && !m_previewReady))
        return;
    if (m_derived && target() != ImageSave::TargetPreview && target() != ImageSave::TargetLayeredOriginal) return;
    updatePathExtension();

    if (ui->pathEdit->text().trimmed().isEmpty()) {
        setStatus(tr("Choose a save path."), true);
        return;
    }

    rememberOptions();
    emit saveRequested();
}


void SaveImageDialog::browse()
{
    const QString filename = QFileDialog::getSaveFileName(
      this,
      tr("Export"),
      ui->pathEdit->text().trimmed(),
      ImageSave::filter(format()));

    if (filename.isEmpty()) return;

    ui->pathEdit->setText(filename);
    updatePathExtension();
}


ImageSave::Target SaveImageDialog::target() const
{
    return static_cast<ImageSave::Target>(
      ui->targetCombo->currentData().toInt());
}


ImageSave::Format SaveImageDialog::format() const
{
    return static_cast<ImageSave::Format>(
      ui->formatCombo->currentData().toInt());
}
