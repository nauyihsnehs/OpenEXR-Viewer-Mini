#include "about.h"
#include "ui_about.h"

About::About(QWidget* parent): QDialog(parent), ui(new Ui::About)
{
    ui->setupUi(this);
    setWindowTitle(tr("Help"));
    ui->textBrowser->setOpenExternalLinks(true);

    ui->textBrowser->setHtml(QStringLiteral(
      "<h1>OpenEXR Viewer Mini</h1>"
      "<h2>Open and inspect</h2>"
      "<p>File &gt; Open, drag and drop, or command-line paths open EXR and RGBE HDR. "
      "View &gt; Show &gt; Inspector shows layers, channels and metadata. Select to inspect; "
      "double-click a layer/channel to preview. Hover over the image for source values. "
      "Closing cancels pending work; failed refreshes retain the previous image.</p>"
      "<h2>Controls</h2><ul>"
      "<li>Wheel or +/-: zoom. 0: fit. 1: 100%. Drag: pan.</li>"
      "<li>Ctrl+wheel: adjust the current display parameter. Right-click: reset; minimal view also returns to 100%.</li>"
      "<li>Double-click: switch workspace/minimal view. Drag moves the minimal window.</li>"
      "<li>C: crop. Drag the frame or handles; Enter applies, Esc cancels.</li>"
      "<li>M: Mask controls. Load PNG/EXR, or pick a transparent color and set tolerance. "
      "Done keeps the effect; Clear removes it. Esc cancels a pick or closes controls.</li>"
      "<li>View &gt; Mode: Exposure, Tone Mapping, Scalar Mapping or Windows HDR. "
      "Single channels use Scalar Mapping.</li>"
      "<li>View &gt; Show: stored resolution levels, stereo and environment projections. "
      "Deep Scanline has a Depth Range control. Perspective/sphere left-drag rotates; "
      "wheel over perspective changes FOV; middle-drag pans.</li></ul>"
      "<h2>Output</h2>"
      "<p>Ctrl+C copies up to 1024 pixels wide; Ctrl+Shift+C copies full size. "
      "Ctrl+S exports. Preview PNG/JPEG uses display colors; HDR display copies remain SDR. "
      "Active Source follows the native crop; Layered Source retains full windows. "
      "Masking applies to previews and flat Active Source EXR. Source export does not "
      "preserve every attribute, tile layout or resolution level.</p>"
      "<p>Ctrl+O opens; Ctrl+W closes; F5 refreshes; Ctrl+Tab / Ctrl+Shift+Tab switch files. "
      "Esc quits outside crop/mask editing. Deep Tiled, ZBack volumes, XYZE, sequences, "
      "stdin and full OCIO color management are unsupported.</p>"
      "<p>Windows integration is optional. Use Undo all before moving or deleting a "
      "registered portable copy; keep its rollback journal until undo succeeds.</p>"
      "<p>See the <a href=\"https://github.com/nauyihsnehs/OpenEXR-Viewer-Mini/blob/main/docs/user-guide.md\">"
      "User Guide</a> and <a href=\"https://github.com/nauyihsnehs/OpenEXR-Viewer-Mini/blob/main/docs/release-readiness.md\">"
      "Chinese feature assessment</a>.</p>"));
}

About::~About()
{
    delete ui;
}

void About::on_pushButton_clicked()
{
    close();
}
