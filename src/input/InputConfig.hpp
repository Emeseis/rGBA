#pragma once

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <Qt>

namespace rgba {

enum class InputAction {
    Up,
    Down,
    Left,
    Right,
    ButtonA,
    ButtonB,
    ButtonL,
    ButtonR,
    Start,
    Select,
    FastForwardHold,
    FastForwardToggle,
};

struct InputConfig {
    // Valores no formato de tecla do RetroArch ("up", "z", "backspace", "space", "tab", ...)
    QMap<InputAction, QString> bindings;
    bool gamepadEnabled = true;
    int gamepadIndex = 0;

    static InputConfig defaults();
    static QList<InputAction> allActions();
    static QString actionLabel(InputAction action);
    static QString actionJsonKey(InputAction action);
    static QString retroArchConfigKey(InputAction action);

    static QString qtKeyToRetroArchName(int qtKey);
    static QString displayNameForRetroArchKey(const QString& raKey);
    static bool isReservedHostKey(const QString& raKey);

    QString keyFor(InputAction action) const;
    void setKey(InputAction action, const QString& raKey);

    // Retorna lista de pares de acoes em conflito (mesma tecla atribuida a mais de uma acao)
    QMap<QString, QList<InputAction>> findConflicts() const;

    QJsonObject toJson() const;
    static InputConfig fromJson(const QJsonObject& obj);
};

} // namespace rgba
