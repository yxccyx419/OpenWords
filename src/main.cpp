#include "files.h"

#include <QFileInfo>
#include <QIcon>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    // Keep the scene and the painted document on the same scale on high-DPI Windows displays.
    if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");
#endif
    QGuiApplication app(argc, argv);
    app.setApplicationName("OpenWords");
    app.setWindowIcon(QIcon(":/qt/qml/OpenWordsApp/openwords.ico"));
    QQuickStyle::setStyle("Basic");
    Files files;
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"files", QVariant::fromValue(&files)}});
    engine.loadFromModule("OpenWordsApp", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    auto window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 1;
    const auto args = app.arguments();
    if (args.size() > 1 && !args[1].startsWith('-')) {
        const auto url = QUrl::fromLocalFile(QFileInfo(args[1]).absoluteFilePath());
        QVariant loaded;
        const bool invoked = QMetaObject::invokeMethod(window, "load", Q_RETURN_ARG(QVariant, loaded),
                                                      Q_ARG(QVariant, QVariant(url)));
        if (args.contains("--smoke-test") && (!invoked || !loaded.toBool())) return 2;
    }
    if (args.contains("--smoke-test"))
        QTimer::singleShot(500, window, [window] {
            const auto capture = qEnvironmentVariable("OPENWORDS_SMOKE_CAPTURE");
            const bool ready = window->property("hasDocument").toBool();
            QCoreApplication::exit(ready && (capture.isEmpty() || window->grabWindow().save(capture)) ? 0 : 3);
        });
    return app.exec();
}
