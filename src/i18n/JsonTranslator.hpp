#pragma once

#include <QHash>
#include <QString>
#include <QTranslator>

namespace rgba {

// Lightweight QTranslator backed by a flat UTF-8 JSON catalog embedded in Qt resources.
// Avoids extra build-time dependencies (qt6-qttools / lrelease) across Linux and Windows CI.
class JsonTranslator final : public QTranslator {
    Q_OBJECT

public:
    explicit JsonTranslator(QObject* parent = nullptr);

    bool loadFromResource(const QString& resourcePath);
    bool loadFromFile(const QString& filePath);
    bool loadFromJson(const QByteArray& jsonBytes);

    bool isEmpty() const override;
    QString translate(const char* context,
                      const char* sourceText,
                      const char* disambiguation = nullptr,
                      int n = -1) const override;

    // Resolves "auto" against QLocale::system() into either "pt_BR" or "en".
    static QString resolveEffectiveLanguage(const QString& configuredLanguage,
                                            const QString& systemLocaleName = QString());

    // Maps effective language ("pt_BR" / "en") to RetroArch's user_language integer code.
    static int retroArchLanguageCode(const QString& effectiveLanguage);

private:
    QHash<QString, QString> m_entries;
};

} // namespace rgba
