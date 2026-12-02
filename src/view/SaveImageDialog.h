#pragma once

#include <io/ImageSave.h>
#include <QDialog>
#include <map>
#include <utility>

class ExportChoiceGroup;
class QSpinBox;
class QDoubleSpinBox;
class QCheckBox;
namespace Ui { class SaveImageDialog; }

class SaveImageDialog: public QDialog
{
    Q_OBJECT
  public:
    explicit SaveImageDialog(const QString& path, QWidget* parent = nullptr);
    ~SaveImageDialog();

    ImageSave::Options options() const;
    void setSource(const ImageSave::Source& source);
    void setStatus(const QString& message, bool error);

  public slots:
    void reject() override;

  signals:
    void saveRequested();

  private:
    void setupOptions();
    void setupPresentation();
    void changeSelection(bool contentChanged);
    void restorePreset();
    void rememberPreset();
    void rememberOptions();
    void updateOptions();
    void updateAvailability();
    void updateSummary();
    void updateAdvanced();
    void updatePathExtension();
    void requestSave();
    void browse();
    void updateProjectionControls(bool defaults);
    void updateSizeControls(bool heightEdited = false);
    QSize baseSize() const;
    QSize outputSize() const;
    int sizeMode() const;
    ImageSave::Format format() const;

    Ui::SaveImageDialog* ui;
    ImageSave::Source m_source;
    ImageSave::Content m_content = ImageSave::CurrentView;
    ImageSave::Processing m_processing = ImageSave::NoProcessing;
    ImageSave::Processing m_activeProcessing = ImageSave::NoProcessing;
    ImageSave::Capabilities m_capabilities;
    std::map<std::pair<ImageSave::Content, ImageSave::Processing>, ImageSave::Options> m_presets;
    bool m_projectionInitialized = false;
    bool m_projectionEdited = false;
    bool m_resultStatus = false;
    bool m_updating = false;
    QSize m_customSize;
    QWidget* m_projectionPanel = nullptr;
    ExportChoiceGroup* m_contentChoices = nullptr;
    ExportChoiceGroup* m_processingChoices = nullptr;
    ExportChoiceGroup* m_formatChoices = nullptr;
    ExportChoiceGroup* m_sizeChoices = nullptr;
    ExportChoiceGroup* m_resamplingChoices = nullptr;
    ExportChoiceGroup* m_jpegBackgroundChoices = nullptr;
    ExportChoiceGroup* m_compressionChoices = nullptr;
    ExportChoiceGroup* m_pixelTypeChoices = nullptr;
    ExportChoiceGroup* m_channelScopeChoices = nullptr;
    ExportChoiceGroup* m_multipartChoices = nullptr;
    ExportChoiceGroup* m_bracketCountChoices = nullptr;
    ExportChoiceGroup* m_projectionType = nullptr;
    QSpinBox* m_projectionWidth = nullptr;
    QSpinBox* m_projectionHeight = nullptr;
    QDoubleSpinBox* m_yaw = nullptr;
    QDoubleSpinBox* m_pitch = nullptr;
    QDoubleSpinBox* m_fov = nullptr;
    QCheckBox* m_flipHorizontal = nullptr;
};
