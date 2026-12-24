#include "config/AppSettings.hpp"
#include "i18n/JsonTranslator.hpp"
#include "ui/MainWindow.hpp"

#if defined(Q_OS_LINUX)
#include "platform/linux/X11WindowHost.hpp"
#elif defined(Q_OS_WIN)
#include "platform/windows/StubWin32WindowHost.hpp"
#endif

#include <QApplication>
#include <QByteArray>
#include <QFileInfo>
#include <QIcon>
#include <QTimer>

int main(int argc, char* argv[]) {
#if defined(Q_OS_LINUX)
    // Embedding RetroArch's video surface requires X11/XWayland (xcb) on Linux.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("xcb"));
    }
#endif

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("rGBA"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/rgba.png")));
#if defined(Q_OS_LINUX)
    app.setDesktopFileName(QStringLiteral("rgba"));
#endif

    // Detect OS language automatically (or apply explicit user override) before creating UI widgets.
    const rgba::AppSettings bootSettings = rgba::AppSettings::load();
    rgba::JsonTranslator translator;
    if (bootSettings.effectiveLanguage() == QStringLiteral("pt_BR")) {
        if (translator.loadFromResource(QStringLiteral(":/translations/pt_BR.json"))) {
            app.installTranslator(&translator);
        }
    }

#if defined(Q_OS_LINUX)
    rgba::X11WindowHost windowHost;
#elif defined(Q_OS_WIN)
    rgba::StubWin32WindowHost windowHost;
#endif

    rgba::MainWindow window(&windowHost);
    window.show();

    const QStringList cliArgs = app.arguments();
    if (cliArgs.size() >= 2) {
        const QString candidateRom = QFileInfo(cliArgs.at(1)).absoluteFilePath();
        QTimer::singleShot(0, &window, [&window, candidateRom]() {
            window.openRomPath(candidateRom);
        });
    }

    return app.exec();
}
