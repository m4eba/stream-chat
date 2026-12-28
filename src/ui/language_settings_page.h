#ifndef LANGUAGE_SETTINGS_PAGE_H
#define LANGUAGE_SETTINGS_PAGE_H

#include <QColor>
#include <QScrollArea>
#include "services/settings_manager.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class ModelDownloadWidget;
class TranslationModels;

// Settings for captions and translation
class LanguageSettingsPage : public QScrollArea {
    Q_OBJECT

public:
    explicit LanguageSettingsPage(QWidget* parent = nullptr);

    void load();
    void save();

private:
    // Button that shows a color, and opens a dialog to change it
    struct ColorChoice {
        QPushButton* button = nullptr;
        QColor color;
    };

    QWidget* createCaptionGroup();
    QWidget* createSpeechGroup();
    QWidget* createTranslationGroup();
    QWidget* createLogGroup();
    QWidget* createStatusGroup();

    void addColorChoice(QFormLayout* layout, const QString& label, const QString& name, ColorChoice& choice,
                        QWidget* beside = nullptr);
    QWidget* createOpacitySlider();
    void setColor(ColorChoice& choice, const QColor& color);
    void showSpeechModel();
    void showSpeakers();
    void showBackend(TranslationBackend backend);
    void showModels(const QString& chosen);
    void showHint();
    void rememberBackend();

    QComboBox* m_modeCombo;
    QComboBox* m_sizeCombo;
    QDoubleSpinBox* m_lingerSpin;
    ColorChoice m_color;
    ColorChoice m_translationColor;
    ColorChoice m_background;
    QSlider* m_opacitySlider;

    QComboBox* m_speechModelCombo;
    ModelDownloadWidget* m_speechDownload;
    QComboBox* m_streamingCombo;
    QComboBox* m_speechLanguageCombo;
    QComboBox* m_detectionCombo;
    QCheckBox* m_gpuCheck;
    QCheckBox* m_speakersCheck;
    ModelDownloadWidget* m_speakersDownload;

    QComboBox* m_backendCombo;
    QFormLayout* m_translationLayout;
    QComboBox* m_modelCombo;
    TranslationModels* m_translationModels;
    ModelDownloadWidget* m_translationDownload;
    QCheckBox* m_translationGpuCheck;
    QLineEdit* m_keyEdit;
    QLabel* m_backendHint;
    QComboBox* m_languageCombo;
    TranslationBackend m_shownBackend = TranslationBackend::OpenAiApi;
    QHash<TranslationBackend, QString> m_models;  // Edited, also of backends that aren't shown
    QHash<TranslationBackend, QString> m_keys;

    QCheckBox* m_logCheck;
    QLineEdit* m_logPathEdit;
};

#endif // LANGUAGE_SETTINGS_PAGE_H
