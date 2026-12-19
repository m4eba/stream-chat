#ifndef LANGUAGE_SETTINGS_PAGE_H
#define LANGUAGE_SETTINGS_PAGE_H

#include <QColor>
#include <QScrollArea>
#include "services/settings_manager.h"

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;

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

    void addColorChoice(QFormLayout* layout, const QString& label, const QString& name, ColorChoice& choice,
                        bool transparent);
    void setColor(ColorChoice& choice, const QColor& color);
    void updateSpeechModel();
    void toggleDownload();
    void showBackend(TranslationBackend backend);
    void rememberBackend();

    QComboBox* m_modeCombo;
    QComboBox* m_sizeCombo;
    ColorChoice m_color;
    ColorChoice m_translationColor;
    ColorChoice m_background;

    QComboBox* m_speechModelCombo;
    QPushButton* m_downloadButton;
    QProgressBar* m_downloadProgress;
    QLabel* m_downloadError;
    QComboBox* m_speechLanguageCombo;
    QCheckBox* m_gpuCheck;

    QComboBox* m_backendCombo;
    QComboBox* m_modelCombo;
    QLabel* m_keyLabel;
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
