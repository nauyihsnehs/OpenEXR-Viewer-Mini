#pragma once

#include <QDoubleSpinBox>
#include <QDoubleValidator>
#include <QDynamicPropertyChangeEvent>
#include <QLineEdit>
#include <QLocale>
#include <QSignalBlocker>
#include <QVariant>
#include <cmath>
#include <limits>

// Keep the QDoubleSpinBox API without rounding small FLOAT samples to zero.
class ScientificDoubleSpinBox: public QDoubleSpinBox
{
  public:
    explicit ScientificDoubleSpinBox(QWidget* parent = nullptr)
      : QDoubleSpinBox(parent)
    {
        setLocale(QLocale::c());
        setDecimals(100);
        setRange(-sampleLimit(), sampleLimit());
        setSingleStep(0.01);
        setKeyboardTracking(false);
        setProperty("scientificRange", true);
        connect(lineEdit(), &QLineEdit::textEdited, this, [this] {
            m_textEdited = true;
        });
        connect(this, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, [this] { m_textEdited = false; });
    }

    static double sampleLimit() { return std::numeric_limits<float>::max(); }

    // Opt in only for toolbar fields. Display precision never changes decimals()
    // or the stored double, including when Qt interprets an untouched readout.
    void setToolbarCompact(bool enabled)
    {
        m_toolbarCompact = enabled;
        m_textEdited = false;
        refreshDisplay();
    }

    void setScientificMode(bool enabled)
    {
        setProperty("scientificRange", enabled);
        setDecimals(enabled ? 100 : 2);
        if (m_toolbarCompact) refreshDisplay();
    }

  protected:
    QString textFromValue(double value) const override
    {
        if (!property("scientificRange").toBool()) return QDoubleSpinBox::textFromValue(value);
        const int precision = m_toolbarCompact && !property("numericEditing").toBool()
          ? 6 : std::numeric_limits<double>::max_digits10;
        return locale().toString(value, 'g', precision);
    }

    double valueFromText(const QString& text) const override
    {
        if (isUnchangedReadout(text)) return value();
        if (!property("scientificRange").toBool()) return QDoubleSpinBox::valueFromText(text);
        bool valid = false;
        const double parsed = locale().toDouble(text.trimmed(), &valid);
        return valid && std::isfinite(parsed) ? parsed : value();
    }

    QValidator::State validate(QString& text, int& position) const override
    {
        // A rounded readout can lie just outside a boundary. It is a display of
        // the current valid value, not a newly entered out-of-range number.
        if (isUnchangedReadout(text)) return QValidator::Acceptable;
        if (!property("scientificRange").toBool()) return QDoubleSpinBox::validate(text, position);
        QDoubleValidator validator(minimum(), maximum(), decimals());
        validator.setLocale(locale());
        validator.setNotation(QDoubleValidator::ScientificNotation);
        return validator.validate(text, position);
    }

    bool event(QEvent* event) override
    {
        const bool handled = QDoubleSpinBox::event(event);
        if (m_toolbarCompact && event->type() == QEvent::DynamicPropertyChange) {
            const auto* change = static_cast<QDynamicPropertyChangeEvent*>(event);
            if (change->propertyName() == "numericEditing") {
                // The shared presentation helper changes back to browse only
                // after Qt has interpreted any full-precision pending input.
                m_textEdited = false;
                refreshDisplay();
            }
        }
        return handled;
    }

  private:
    bool isUnchangedReadout(const QString& text) const
    {
        return m_toolbarCompact && !m_textEdited
          && text.trimmed() == prefix() + textFromValue(value()) + suffix();
    }

    void refreshDisplay()
    {
        const QSignalBlocker blocker(lineEdit());
        const QString display = value() == minimum() && !specialValueText().isEmpty()
          ? specialValueText() : prefix() + textFromValue(value()) + suffix();
        lineEdit()->setText(display);
        lineEdit()->setCursorPosition(prefix().size());
    }

    bool m_toolbarCompact = false;
    bool m_textEdited = false;
};
