// SPDX-License-Identifier: GPL-3.0-or-later
#include "ringer.h"

#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace
{
const QString Name = u"org.freedesktop.Notifications"_s, Path = u"/org/freedesktop/Notifications"_s;

void close(uint number)
{
    if (number)
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(Name, Path, Name, u"CloseNotification"_s) << number);
}
}

Ringer::Ringer(Keeper *keeper, QObject *parent)
    : QObject(parent)
    , m_keeper(keeper)
{
    auto bus = QDBusConnection::sessionBus();
    bus.connect(Name, Path, Name, u"ActionInvoked"_s, this, SLOT(acted(uint, QString)));
    bus.connect(Name, Path, Name, u"NotificationClosed"_s, this, SLOT(closed(uint, uint)));
    // the desktop started again and has forgotten them
    auto *watcher = new QDBusServiceWatcher(Name, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        m_shown.clear();
        update();
    });
    connect(keeper, &Keeper::changed, this, &Ringer::update);
    connect(keeper, &Keeper::phaseEnded, this, [this](const QString &ended, const QString &next, int minutes) {
        if (!m_ringing)
            m_sound.start(u"bell"_s, true);
        tell(ended == "work"_L1 ? tr("Time for a break") : tr("Back to focus"), next == "longBreak"_L1 ? tr("A long break of %n minute(s).", nullptr, minutes) : next == "break"_L1 ? tr("A break of %n minute(s).", nullptr, minutes) : tr("%n minute(s) of focus.", nullptr, minutes));
    });
    connect(keeper, &Keeper::noticed, this, [this](const Notice &notice) {
        const QDateTime when = QDateTime::fromMSecsSinceEpoch(notice.at);
        const QString time = when.date() == QDate::currentDate() ? QLocale().toString(when.time(), QLocale::ShortFormat) : QLocale().toString(when, QLocale::ShortFormat);
        if (notice.kind == "missed"_L1)
            tell(notice.label.isEmpty() ? tr("Missed at %1").arg(time) : tr("Missed at %1: %2").arg(time, notice.label), tr("The computer was asleep or off, so it didn't ring."));
        else if (notice.kind == "unanswered"_L1)
            tell(notice.label.isEmpty() ? tr("Nobody stopped what rang at %1").arg(time) : tr("Nobody stopped what rang at %1: %2").arg(time, notice.label), tr("It rang for 10 minutes."));
        else if (notice.kind == "recovered"_L1)
            tell(tr("Your alarms come from a copy"), tr("The file was damaged. The copy is of %1: see if all of them are there.").arg(QLocale().toString(when, QLocale::ShortFormat)));
        else
            tell(tr("Your alarms were lost"), tr("The file was damaged and there was no copy yet. It is still in the folder of Vitro Clock."));
    });
}

void Ringer::preview(const QString &sound)
{
    if (!m_ringing)
        m_sound.start(sound, true);
}

void Ringer::update()
{
    QHash<QString, const Ring *> now;
    const Ring *first = nullptr;
    for (const Ring &ring : m_keeper->data().rings) {
        if (ring.snoozed)
            continue;
        if (!first)
            first = &ring;
        now.insert(ring.id, &ring);
    }
    if (first && !m_ringing)
        m_sound.start(first->sound); // several at once are one sound
    else if (!first && m_ringing)
        m_sound.stop();
    m_ringing = first;

    for (auto it = m_shown.begin(); it != m_shown.end();) {
        if (now.contains(it.key())) {
            ++it;
            continue;
        }
        close(it.value());
        it = m_shown.erase(it);
    }
    for (auto it = now.cbegin(); it != now.cend(); ++it)
        if (!m_shown.contains(it.key())) {
            m_shown.insert(it.key(), 0);
            show(*it.value());
        }
}

void Ringer::show(const Ring &ring)
{
    const bool timer = ring.kind == "timer"_L1;
    const QString time = QLocale().toString(QDateTime::fromMSecsSinceEpoch(ring.due).time(), QLocale::ShortFormat);
    send(!ring.label.isEmpty() ? ring.label : timer ? tr("Timer") : tr("Alarm"), timer ? tr("The time is up.") : time,
         {u"snooze/"_s + ring.id, timer ? tr("1 more minute") : tr("Snooze"), u"stop/"_s + ring.id, tr("Stop"), u"default"_s, tr("Open")}, true, ring.id);
}

void Ringer::tell(const QString &title, const QString &text)
{
    send(title, text, {u"default"_s, tr("Open")}, false, {});
}

void Ringer::send(const QString &title, const QString &text, const QStringList &actions, bool urgent, const QString &id)
{
    // urgent ones are shown with Do Not Disturb too, and stay until they are answered
    auto call = QDBusMessage::createMethodCall(Name, Path, Name, u"Notify"_s);
    const QVariantMap hints{{u"desktop-entry"_s, QStringLiteral(APP_ID)}, {u"urgency"_s, QVariant::fromValue(uchar(urgent ? 2 : 1))}, {u"suppress-sound"_s, true}, {u"resident"_s, urgent}, {u"category"_s, u"x-vitro.clock"_s}};
    call << u"Vitro Clock"_s << 0u << QStringLiteral(APP_ID) << title << text.toHtmlEscaped() << actions << hints << (urgent ? 0 : -1);
    auto *watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
    connect(watch, &QDBusPendingCallWatcher::finished, this, [this, watch, id, urgent] {
        const QDBusPendingReply<uint> reply = *watch;
        watch->deleteLater();
        if (reply.isError()) {
            if (urgent)
                Q_EMIT wanted();
        } else if (urgent) {
            if (m_shown.contains(id))
                m_shown[id] = reply.value();
            else // stopped in the meantime
                close(reply.value());
        } else {
            m_told << reply.value();
        }
    });
}

void Ringer::acted(uint number, const QString &action)
{
    // the id is in the action, so the buttons of before a crash of this service work too
    const QString id = action.section(u'/', 1);
    if (action.startsWith("snooze/"_L1)) {
        m_keeper->snooze(id);
    } else if (action.startsWith("stop/"_L1)) {
        m_keeper->stop(id);
    } else if (action == "default"_L1) {
        if (const QString shown = m_shown.key(number); number && !shown.isEmpty())
            m_shown[shown] = 0; // the desktop may close it now, which isn't an answer
        else if (!m_told.contains(number))
            return;
        Q_EMIT wanted();
    }
}

void Ringer::closed(uint number, uint reason)
{
    m_told.remove(number);
    const QString id = m_shown.key(number);
    if (!number || id.isEmpty())
        return;
    if (reason == 2) // by the person
        m_keeper->stop(id);
    else
        m_shown[id] = 0;
}
