// SPDX-License-Identifier: GPL-3.0-or-later
#include "mirror.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QIcon>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTranslator>

using namespace Qt::StringLiterals;

// There is one window. The service and a second start ask it to show itself.
class Door : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.jvwaldrich0.VitroClock.Window")

public:
    using QObject::QObject;

public Q_SLOTS:
    Q_SCRIPTABLE void Show() { Q_EMIT asked(); }

Q_SIGNALS:
    void asked();
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv); // the file dialog of KDE is only for programs with widgets
    app.setOrganizationName(u"vitro-clock"_s);
    app.setApplicationName(u"vitro-clock"_s);
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setDesktopFileName(QStringLiteral(APP_ID));
    app.setApplicationDisplayName(u"Vitro Clock"_s);
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral(APP_ID), QIcon(u":/icon.svg"_s)));

    QTranslator plurals, translator;
    if (plurals.load(u":/i18n/vitro-clock_en.qm"_s)) // "1 lap", "2 laps"
        app.installTranslator(&plurals);
    if (translator.load(QLocale(), u"vitro-clock"_s, u"_"_s, u":/i18n"_s))
        app.installTranslator(&translator);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    const QString name = QStringLiteral(APP_ID) + u".Window"_s;
    Door door;
    auto bus = QDBusConnection::sessionBus();
    bus.registerObject(u"/Window"_s, &door, QDBusConnection::ExportScriptableContents);
    if (bus.isConnected() && !bus.registerService(name)) {
        bus.call(QDBusMessage::createMethodCall(name, u"/Window"_s, name, u"Show"_s));
        return 0;
    }
    Mirror clock;
    clock.refresh(); // it is asked while the window is made

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{u"clock"_s, QVariant::fromValue(&clock)}});
    engine.loadFromModule("VitroClock", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    QObject::connect(&door, &Door::asked, &app, [&] { QMetaObject::invokeMethod(engine.rootObjects().constFirst(), "come"); });
    return app.exec();
}

#include "main.moc"
