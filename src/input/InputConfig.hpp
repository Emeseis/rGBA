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
    // Values in RetroArch key naming format ("up", "z", "backspace", "space", "tab", ...)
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

    // Returns keys bound to more than one action
    QMap<QString, QList<InputAction>> findConflicts() const;

    QJsonObject toJson() const;
    static InputConfig fromJson(const QJsonObject& obj);
};

} // namespace rgba
