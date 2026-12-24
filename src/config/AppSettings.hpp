#pragma once

#include "input/InputConfig.hpp"

#include <QString>
#include <QStringList>

namespace rgba {

struct AppSettings {
    int schemaVersion = 1;

    // Preferencias transferiveis
    QString videoDriver;
    int defaultScale = 0; // 0 = automatico (5x se couber, senao 3x), 1..5 = fixo
    bool muteAudioOnStart = true;
    bool showFpsCounter = true;
    bool enableCheevos = true;
    bool hardcoreMode = true;

    // BIOS e opcoes do nucleo mGBA
    bool useBios = true;
    bool skipBiosIntro = false;
    // Fragmentos de nome de ROM que exigem mgba_use_bios=ON + mgba_skip_bios=ON
    QStringList skipBiosRomPatterns = {QStringLiteral("Professor Oak")};

    // Velocidade:
    // useCustomBaseFps == false -> velocidade base nativa 1x (~59.73 FPS)
    // useCustomBaseFps == true  -> velocidade base no FPS alvo personalizado (ex.: 90, 120, 180 FPS)
    //                              mantendo Espaco/Tab livres para avanco rapido ilimitado!
    bool useCustomBaseFps = false;
    int targetBaseFps = 120;
    // Limite do avanco rapido: 0 = ilimitado, >0 = FPS maximo durante avanco rapido
    int fastForwardLimitFps = 0;

    // Controles de teclado e controle fisico
    InputConfig input = InputConfig::defaults();

    // Caminhos locais (nao transferidos automaticamente entre SOs diferentes)
    QString retroArchBinary;
    QString mgbaCorePath;
    QString romDir;
    QString biosDir;
    QString savesDir;
    bool useIsolatedPocSaves = true;
    bool autoBackupSaves = true;
    QStringList recentRoms;

    // Credenciais armazenadas separadamente em credentials.json (somente usuario + token)
    QString cheevosUsername;
    QString cheevosToken;

    bool hasCheevosCredentials() const {
        return !cheevosUsername.trimmed().isEmpty() && !cheevosToken.trimmed().isEmpty();
    }

    QString effectiveSavesDir() const;
    bool shouldSkipBiosForRom(const QString& romPath, bool* matchedException = nullptr) const;
    void addRecentRom(const QString& romPath, int maxItems = 10);
    void clearRecentRoms();

    static AppSettings load(const QString& configDir = QString());
    bool save(const QString& configDir = QString(), QString* errorReason = nullptr) const;
    bool clearCredentials(const QString& configDir = QString(), QString* errorReason = nullptr);

    // Verifica se gba_bios.bin oficial (16.384 bytes, MD5 conhecido) existe em biosDir
    static bool verifyOfficialGbaBios(const QString& biosDir, QString* statusMessage = nullptr);
};

} // namespace rgba
