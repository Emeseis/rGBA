#pragma once

#include <QString>

namespace rgba {

struct AppSettings {
    int schemaVersion = 1;

    // Preferencias transferiveis
    QString videoDriver;
    int defaultScale = 0; // 0 = automatico (5x se couber, senao 3x), 1..5 = fixo
    bool muteAudioOnStart = true;
    bool enableCheevos = true;
    bool hardcoreMode = true;

    // Caminhos locais (nao transferidos automaticamente entre SOs diferentes)
    QString retroArchBinary;
    QString mgbaCorePath;
    QString romDir;
    QString biosDir;
    QString savesDir;
    bool useIsolatedPocSaves = true;

    // Credenciais armazenadas separadamente em credentials.json (somente usuario + token)
    QString cheevosUsername;
    QString cheevosToken;

    bool hasCheevosCredentials() const {
        return !cheevosUsername.trimmed().isEmpty() && !cheevosToken.trimmed().isEmpty();
    }

    QString effectiveSavesDir() const;

    static AppSettings load(const QString& configDir = QString());
    bool save(const QString& configDir = QString(), QString* errorReason = nullptr) const;
    bool clearCredentials(const QString& configDir = QString(), QString* errorReason = nullptr);

    // Verifica se gba_bios.bin oficial (16.384 bytes, MD5 conhecido) existe em biosDir
    static bool verifyOfficialGbaBios(const QString& biosDir, QString* statusMessage = nullptr);
};

} // namespace rgba
