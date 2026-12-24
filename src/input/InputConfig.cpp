#include "input/InputConfig.hpp"

#include <QKeySequence>

namespace rgba {

InputConfig InputConfig::defaults() {
    InputConfig cfg;
    cfg.bindings.insert(InputAction::Up, QStringLiteral("up"));
    cfg.bindings.insert(InputAction::Down, QStringLiteral("down"));
    cfg.bindings.insert(InputAction::Left, QStringLiteral("left"));
    cfg.bindings.insert(InputAction::Right, QStringLiteral("right"));
    cfg.bindings.insert(InputAction::ButtonA, QStringLiteral("z"));
    cfg.bindings.insert(InputAction::ButtonB, QStringLiteral("x"));
    cfg.bindings.insert(InputAction::ButtonL, QStringLiteral("a"));
    cfg.bindings.insert(InputAction::ButtonR, QStringLiteral("s"));
    cfg.bindings.insert(InputAction::Start, QStringLiteral("enter"));
    cfg.bindings.insert(InputAction::Select, QStringLiteral("backspace"));
    cfg.bindings.insert(InputAction::FastForwardHold, QStringLiteral("space"));
    cfg.bindings.insert(InputAction::FastForwardToggle, QStringLiteral("tab"));
    cfg.gamepadEnabled = true;
    cfg.gamepadIndex = 0;
    return cfg;
}

QList<InputAction> InputConfig::allActions() {
    return {
        InputAction::Up,
        InputAction::Down,
        InputAction::Left,
        InputAction::Right,
        InputAction::ButtonA,
        InputAction::ButtonB,
        InputAction::ButtonL,
        InputAction::ButtonR,
        InputAction::Start,
        InputAction::Select,
        InputAction::FastForwardHold,
        InputAction::FastForwardToggle,
    };
}

QString InputConfig::actionLabel(InputAction action) {
    switch (action) {
    case InputAction::Up:
        return QStringLiteral("Direcional Cima");
    case InputAction::Down:
        return QStringLiteral("Direcional Baixo");
    case InputAction::Left:
        return QStringLiteral("Direcional Esquerda");
    case InputAction::Right:
        return QStringLiteral("Direcional Direita");
    case InputAction::ButtonA:
        return QStringLiteral("Botão A");
    case InputAction::ButtonB:
        return QStringLiteral("Botão B");
    case InputAction::ButtonL:
        return QStringLiteral("Botão L");
    case InputAction::ButtonR:
        return QStringLiteral("Botão R");
    case InputAction::Start:
        return QStringLiteral("Start");
    case InputAction::Select:
        return QStringLiteral("Select");
    case InputAction::FastForwardHold:
        return QStringLiteral("Avanço rápido (segurar)");
    case InputAction::FastForwardToggle:
        return QStringLiteral("Avanço rápido (alternar)");
    }
    return {};
}

QString InputConfig::actionJsonKey(InputAction action) {
    switch (action) {
    case InputAction::Up:
        return QStringLiteral("up");
    case InputAction::Down:
        return QStringLiteral("down");
    case InputAction::Left:
        return QStringLiteral("left");
    case InputAction::Right:
        return QStringLiteral("right");
    case InputAction::ButtonA:
        return QStringLiteral("a");
    case InputAction::ButtonB:
        return QStringLiteral("b");
    case InputAction::ButtonL:
        return QStringLiteral("l");
    case InputAction::ButtonR:
        return QStringLiteral("r");
    case InputAction::Start:
        return QStringLiteral("start");
    case InputAction::Select:
        return QStringLiteral("select");
    case InputAction::FastForwardHold:
        return QStringLiteral("fastForwardHold");
    case InputAction::FastForwardToggle:
        return QStringLiteral("fastForwardToggle");
    }
    return {};
}

QString InputConfig::retroArchConfigKey(InputAction action) {
    switch (action) {
    case InputAction::Up:
        return QStringLiteral("input_player1_up");
    case InputAction::Down:
        return QStringLiteral("input_player1_down");
    case InputAction::Left:
        return QStringLiteral("input_player1_left");
    case InputAction::Right:
        return QStringLiteral("input_player1_right");
    case InputAction::ButtonA:
        return QStringLiteral("input_player1_a");
    case InputAction::ButtonB:
        return QStringLiteral("input_player1_b");
    case InputAction::ButtonL:
        return QStringLiteral("input_player1_l");
    case InputAction::ButtonR:
        return QStringLiteral("input_player1_r");
    case InputAction::Start:
        return QStringLiteral("input_player1_start");
    case InputAction::Select:
        return QStringLiteral("input_player1_select");
    case InputAction::FastForwardHold:
        return QStringLiteral("input_hold_fast_forward");
    case InputAction::FastForwardToggle:
        return QStringLiteral("input_toggle_fast_forward");
    }
    return {};
}

QString InputConfig::qtKeyToRetroArchName(int qtKey) {
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return QString(QChar::fromLatin1(static_cast<char>('a' + (qtKey - Qt::Key_A))));
    }
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        return QStringLiteral("num%1").arg(qtKey - Qt::Key_0);
    }

    switch (qtKey) {
    case Qt::Key_Up:
        return QStringLiteral("up");
    case Qt::Key_Down:
        return QStringLiteral("down");
    case Qt::Key_Left:
        return QStringLiteral("left");
    case Qt::Key_Right:
        return QStringLiteral("right");
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return QStringLiteral("enter");
    case Qt::Key_Backspace:
        return QStringLiteral("backspace");
    case Qt::Key_Space:
        return QStringLiteral("space");
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return QStringLiteral("tab");
    case Qt::Key_Shift:
        return QStringLiteral("shift");
    case Qt::Key_Control:
        return QStringLiteral("ctrl");
    case Qt::Key_Alt:
        return QStringLiteral("alt");
    case Qt::Key_Comma:
        return QStringLiteral("comma");
    case Qt::Key_Period:
        return QStringLiteral("period");
    case Qt::Key_Slash:
        return QStringLiteral("slash");
    case Qt::Key_Semicolon:
        return QStringLiteral("semicolon");
    case Qt::Key_Apostrophe:
        return QStringLiteral("quote");
    case Qt::Key_BracketLeft:
        return QStringLiteral("leftbracket");
    case Qt::Key_BracketRight:
        return QStringLiteral("rightbracket");
    case Qt::Key_Minus:
        return QStringLiteral("minus");
    case Qt::Key_Equal:
        return QStringLiteral("equals");
    case Qt::Key_F1:
        return QStringLiteral("f1");
    case Qt::Key_F2:
        return QStringLiteral("f2");
    case Qt::Key_F3:
        return QStringLiteral("f3");
    case Qt::Key_F4:
        return QStringLiteral("f4");
    case Qt::Key_F5:
        return QStringLiteral("f5");
    case Qt::Key_F6:
        return QStringLiteral("f6");
    case Qt::Key_F7:
        return QStringLiteral("f7");
    case Qt::Key_F8:
        return QStringLiteral("f8");
    case Qt::Key_F9:
        return QStringLiteral("f9");
    case Qt::Key_F10:
        return QStringLiteral("f10");
    case Qt::Key_F11:
        return QStringLiteral("f11");
    case Qt::Key_F12:
        return QStringLiteral("f12");
    default:
        return {};
    }
}

QString InputConfig::displayNameForRetroArchKey(const QString& raKey) {
    const QString k = raKey.trimmed().toLower();
    if (k.isEmpty() || k == QStringLiteral("nul")) {
        return QStringLiteral("(Nenhuma)");
    }
    if (k == QStringLiteral("up")) {
        return QStringLiteral("Seta ↑");
    }
    if (k == QStringLiteral("down")) {
        return QStringLiteral("Seta ↓");
    }
    if (k == QStringLiteral("left")) {
        return QStringLiteral("Seta ←");
    }
    if (k == QStringLiteral("right")) {
        return QStringLiteral("Seta →");
    }
    if (k == QStringLiteral("enter")) {
        return QStringLiteral("Enter");
    }
    if (k == QStringLiteral("backspace")) {
        return QStringLiteral("Backspace");
    }
    if (k == QStringLiteral("space")) {
        return QStringLiteral("Espaço");
    }
    if (k == QStringLiteral("tab")) {
        return QStringLiteral("Tab");
    }
    if (k == QStringLiteral("shift") || k == QStringLiteral("rshift")) {
        return QStringLiteral("Shift");
    }
    if (k == QStringLiteral("ctrl") || k == QStringLiteral("rctrl")) {
        return QStringLiteral("Ctrl");
    }
    if (k == QStringLiteral("alt") || k == QStringLiteral("ralt")) {
        return QStringLiteral("Alt");
    }
    if (k.startsWith(QStringLiteral("num")) && k.size() == 4) {
        return k.right(1);
    }
    return k.toUpper();
}

bool InputConfig::isReservedHostKey(const QString& raKey) {
    const QString k = raKey.trimmed().toLower();
    return k == QStringLiteral("f1") || k == QStringLiteral("f2") || k == QStringLiteral("f11");
}

QString InputConfig::keyFor(InputAction action) const {
    const QString val = bindings.value(action);
    return val.isEmpty() ? QStringLiteral("nul") : val;
}

void InputConfig::setKey(InputAction action, const QString& raKey) {
    const QString normalized = raKey.trimmed().toLower();
    bindings.insert(action, normalized.isEmpty() ? QStringLiteral("nul") : normalized);
}

QMap<QString, QList<InputAction>> InputConfig::findConflicts() const {
    QMap<QString, QList<InputAction>> byKey;
    for (InputAction action : allActions()) {
        const QString k = keyFor(action).toLower();
        if (k.isEmpty() || k == QStringLiteral("nul")) {
            continue;
        }
        byKey[k].append(action);
    }

    QMap<QString, QList<InputAction>> conflicts;
    for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
        if (it.value().size() > 1) {
            conflicts.insert(it.key(), it.value());
        }
    }
    return conflicts;
}

QJsonObject InputConfig::toJson() const {
    QJsonObject keysObj;
    for (InputAction action : allActions()) {
        keysObj.insert(actionJsonKey(action), keyFor(action));
    }

    QJsonObject root;
    root.insert(QStringLiteral("keys"), keysObj);
    root.insert(QStringLiteral("gamepadEnabled"), gamepadEnabled);
    root.insert(QStringLiteral("gamepadIndex"), gamepadIndex);
    return root;
}

InputConfig InputConfig::fromJson(const QJsonObject& obj) {
    InputConfig cfg = defaults();
    if (obj.isEmpty()) {
        return cfg;
    }

    const QJsonObject keysObj = obj.value(QStringLiteral("keys")).toObject();
    for (InputAction action : allActions()) {
        const QString jsonKey = actionJsonKey(action);
        if (keysObj.contains(jsonKey)) {
            const QString val = keysObj.value(jsonKey).toString().trimmed().toLower();
            if (!val.isEmpty()) {
                cfg.bindings.insert(action, val);
            }
        }
    }

    cfg.gamepadEnabled = obj.value(QStringLiteral("gamepadEnabled")).toBool(true);
    cfg.gamepadIndex = qBound(0, obj.value(QStringLiteral("gamepadIndex")).toInt(0), 7);
    return cfg;
}

} // namespace rgba
