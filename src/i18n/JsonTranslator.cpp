#include "i18n/JsonTranslator.hpp"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

static void ensureResourcesInitialized() {
    Q_INIT_RESOURCE(resources);
}

namespace rgba {

JsonTranslator::JsonTranslator(QObject* parent) : QTranslator(parent) {}

bool JsonTranslator::loadFromResource(const QString& resourcePath) {
    ensureResourcesInitialized();
    return loadFromFile(resourcePath);
}

bool JsonTranslator::loadFromFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    return loadFromJson(file.readAll());
}

bool JsonTranslator::loadFromJson(const QByteArray& jsonBytes) {
    m_entries.clear();
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject obj = doc.object();
    m_entries.reserve(obj.size());
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (it.value().isString()) {
            m_entries.insert(it.key(), it.value().toString());
        }
    }
    return !m_entries.isEmpty();
}

bool JsonTranslator::isEmpty() const {
    return m_entries.isEmpty();
}

QString JsonTranslator::translate(const char* /*context*/,
                                  const char* sourceText,
                                  const char* /*disambiguation*/,
                                  int /*n*/) const {
    if (sourceText == nullptr) {
        return {};
    }
    return m_entries.value(QString::fromUtf8(sourceText));
}

QString JsonTranslator::resolveEffectiveLanguage(const QString& configuredLanguage,
                                                 const QString& systemLocaleName) {
    const QString cfg = configuredLanguage.trimmed().toLower();
    if (cfg == QStringLiteral("en") || cfg.startsWith(QStringLiteral("en_")) || cfg.startsWith(QStringLiteral("en-"))) {
        return QStringLiteral("en");
    }
    if (cfg == QStringLiteral("pt") || cfg == QStringLiteral("pt_br") || cfg == QStringLiteral("pt-br")) {
        return QStringLiteral("pt_BR");
    }

    // "auto" (default): detect from OS locale, matching mGBA's behavior.
    const QString sys = systemLocaleName.isEmpty() ? QLocale::system().name() : systemLocaleName;
    if (sys.startsWith(QStringLiteral("pt"), Qt::CaseInsensitive)) {
        return QStringLiteral("pt_BR");
    }
    return QStringLiteral("en");
}

int JsonTranslator::retroArchLanguageCode(const QString& effectiveLanguage) {
    // RetroArch RETRO_LANGUAGE_ENGLISH = 0, RETRO_LANGUAGE_PORTUGUESE_BRAZIL = 7
    if (effectiveLanguage.startsWith(QStringLiteral("pt"), Qt::CaseInsensitive)) {
        return 7;
    }
    return 0;
}

} // namespace rgba
