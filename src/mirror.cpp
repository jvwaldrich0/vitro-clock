// SPDX-License-Identifier: GPL-3.0-or-later
#include "mirror.h"

#include <QCollator>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimeZone>
#include <clocale>
#include <ctime>

using namespace Qt::StringLiterals;

namespace
{
const QString Name = QStringLiteral(APP_ID), Path = u"/Clock"_s;
constexpr qint64 Most = 5'000'000; // bytes of a file to import

QJsonObject object(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

QString cityName(const QString &zone)
{
    return zone.section(u'/', -1).replace(u'_', u' ');
}
}

Mirror::Mirror(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(Name, Path, Name, u"Changed"_s, this, SLOT(refresh()));
    auto *watcher = new QDBusServiceWatcher(Name, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &Mirror::refresh);
}

int Mirror::weekStart() const
{
    return QLocale(QString::fromLatin1(std::setlocale(LC_TIME, nullptr))).firstDayOfWeek();
}

qreal Mirror::pace() const
{
    return qBound(0.0, QSettings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kdeglobals"_s, QSettings::IniFormat).value(u"KDE/AnimationDurationFactor"_s, 1.0).toDouble(), 4.0);
}

double Mirror::boot() const
{
    timespec now{};
    clock_gettime(CLOCK_BOOTTIME, &now);
    return double(now.tv_sec) * 1000 + double(now.tv_nsec) / 1e6;
}

void Mirror::ask(const QString &method, const QVariantList &arguments, const std::function<void(const QDBusMessage &)> &then)
{
    auto message = QDBusMessage::createMethodCall(Name, Path, Name, method);
    message.setArguments(arguments);
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 8000), this); // the bus starts the service if it has to
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, watch, then] {
        watch->deleteLater();
        const QDBusMessage reply = watch->reply();
        if (reply.type() == QDBusMessage::ErrorMessage)
            Q_EMIT failed(reply.errorName() == QString(Name + u".Error"_s) ? tr("Nothing was changed: %1").arg(reply.errorMessage()) : tr("The service that keeps the alarms doesn't answer."));
        if (then)
            then(reply);
    });
}

void Mirror::refresh()
{
    ask(u"State"_s, {}, [this](const QDBusMessage &reply) {
        const QString now = reply.arguments().value(0).toString();
        if (reply.type() != QDBusMessage::ReplyMessage || now == m_text)
            return;
        m_text = now;
        m_state = object(now).toVariantMap();
        Q_EMIT changed();
    });
}

void Mirror::act(const QString &method, const QString &what)
{
    ask(method, {what});
}

void Mirror::tell(const QString &method, const QVariantMap &fields)
{
    ask(method, {QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(fields)).toJson(QJsonDocument::Compact))});
}

void Mirror::enable(const QString &alarm, bool on)
{
    ask(u"EnableAlarm"_s, {alarm, on});
}

void Mirror::addTime(const QString &timer, double ms)
{
    ask(u"AddTime"_s, {timer, qlonglong(ms)});
}

void Mirror::setCities(const QStringList &zones)
{
    ask(u"SetCities"_s, {zones});
}

void Mirror::clearNotices()
{
    ask(u"ClearNotices"_s, {});
}

QVariantList Mirror::zones() const
{
    static const QStringList places{u"Africa"_s, u"America"_s, u"Antarctica"_s, u"Arctic"_s, u"Asia"_s, u"Atlantic"_s, u"Australia"_s, u"Europe"_s, u"Indian"_s, u"Pacific"_s};
    QList<QPair<QString, QVariantMap>> found;
    const auto ids = QTimeZone::availableTimeZoneIds();
    for (const QByteArray &id : ids) {
        const QString zone = QString::fromLatin1(id);
        if (!places.contains(zone.section(u'/', 0, 0)))
            continue;
        const QLocale::Territory land = QTimeZone(id).territory();
        found.append({cityName(zone), {{u"zone"_s, zone}, {u"name"_s, cityName(zone)}, {u"symbol"_s, land == QLocale::AnyTerritory ? QString() : QLocale::territoryToString(land)}}});
    }
    std::sort(found.begin(), found.end(), [order = QCollator()](const auto &a, const auto &b) { return order(a.first, b.first); });
    QVariantList out;
    for (const auto &one : std::as_const(found))
        out << one.second;
    return out;
}

QVariantMap Mirror::city(const QString &zone, double wall) const
{
    const QTimeZone there(zone.toLatin1());
    const QDateTime here = QDateTime::fromMSecsSinceEpoch(qint64(wall)), then = here.toTimeZone(there);
    return {{u"name"_s, cityName(zone)}, {u"land"_s, there.territory() == QLocale::AnyTerritory ? QString() : QLocale::territoryToString(there.territory())}, {u"hour"_s, then.time().hour()}, {u"minute"_s, then.time().minute()},
            {u"day"_s, here.date().daysTo(then.date())}, {u"ahead"_s, (then.offsetFromUtc() - here.offsetFromUtc()) / 60}};
}

void Mirror::exportTo(const QUrl &to)
{
    ask(u"Export"_s, {}, [this, path = to.toLocalFile()](const QDBusMessage &reply) {
        const QByteArray all = reply.arguments().value(0).toString().toUtf8();
        if (reply.type() != QDBusMessage::ReplyMessage || all.isEmpty())
            return;
        QSaveFile file(path);
        const bool ok = file.open(QIODevice::WriteOnly) && file.write(all) == all.size() && file.commit();
        Q_EMIT exported(ok ? QString() : tr("The file couldn't be written: %1").arg(file.errorString()));
    });
}

QVariantMap Mirror::look(const QUrl &from)
{
    m_file.clear();
    QFile file(from.toLocalFile());
    if (!file.open(QIODevice::ReadOnly))
        return {{u"problem"_s, tr("The file couldn't be read: %1").arg(file.errorString())}};
    const QByteArray all = file.read(Most + 1);
    const QJsonObject what = all.size() > Most ? QJsonObject() : QJsonDocument::fromJson(all).object();
    if (what.value("app"_L1).toString() != "vitro-clock"_L1)
        return {{u"problem"_s, tr("This isn't a file of Vitro Clock.")}};
    m_file = QString::fromUtf8(all);
    return {{u"alarms"_s, what.value("alarms"_L1).toArray().size()}, {u"timers"_s, what.value("timers"_L1).toArray().size()}, {u"cities"_s, what.value("cities"_L1).toArray().size()}};
}

void Mirror::bring(bool replace)
{
    ask(u"Import"_s, {std::exchange(m_file, {}), replace}, [this](const QDBusMessage &reply) {
        QVariantMap what = object(reply.arguments().value(0).toString()).toVariantMap();
        if (reply.type() != QDBusMessage::ReplyMessage)
            return;
        if (what.contains(u"problem"_s))
            what[u"problem"_s] = what[u"problem"_s] == u"disk"_s ? tr("Nothing was changed: it couldn't be saved.") : tr("This isn't a whole file of Vitro Clock. Nothing was changed.");
        Q_EMIT imported(what);
    });
}
