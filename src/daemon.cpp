// SPDX-License-Identifier: GPL-3.0-or-later
// The service that keeps the alarms and the timers and rings: it is there from login on, with or without the window.
#include "mcp.h"
#include "service.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QLocale>
#include <QLockFile>
#include <QStandardPaths>
#include <QTranslator>
#include <unistd.h>

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(u"vitro-clock"_s);
    app.setApplicationName(u"vitro-clock"_s);
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    QTranslator plurals, translator;
    if (plurals.load(u":/i18n/vitro-clock_en.qm"_s)) // "1 minute", "2 minutes"
        app.installTranslator(&plurals);
    if (translator.load(QLocale(), u"vitro-clock"_s, u"_"_s, u":/i18n"_s))
        app.installTranslator(&translator);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"Keeps the alarms and the timers of Vitro Clock"_s);
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption mcp(u"mcp"_s, u"Let an assistant read them, over the Model Context Protocol"_s);
    parser.addOption(mcp);
    parser.process(app);
    if (parser.isSet(mcp))
        return Mcp::serve();

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/vitro-clock/"_s;
    QDir().mkpath(folder);
    QLockFile lock(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + u"/vitro-clock.lock"_s); // two of them would write the same file and ring twice; not in the folder, where a full disk would stop it
    lock.setStaleLockTime(0); // only the end of the one that has it lets it go
    if (!lock.tryLock(3000)) {
        qWarning("The service is already running");
        return 1;
    }
    SystemClock clock;
    Keeper keeper(&clock, folder + u"clock.json"_s);
    Ringer ringer(&keeper);
    Waker waker;
    Service service(&keeper, &ringer, &waker);
    keeper.start(); // what is due rings even without a bus
    if (!service.claim()) {
        qWarning("There is no session bus, or another program has the name " APP_ID);
        return 1;
    }
    // everything that was answered is on the disk already, so there is nothing to do when it is told to end
    return app.exec();
}
