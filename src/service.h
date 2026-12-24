// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "keeper.h"
#include "ringer.h"
#include "waker.h"

#include <QDBusContext>

// The clock on the session bus, for the window and for other programs, like Dynamic Island.
// What it answers to a change is already on the disk; if it couldn't be written it answers with an error, and nothing changed.
// Moments of what counts time are ms of CLOCK_BOOTTIME, the others are ms since 1970.
class Service : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.jvwaldrich0.VitroClock")

public:
    Service(Keeper *keeper, Ringer *ringer, Waker *waker, QObject *parent = nullptr);
    bool claim(); // false when it is already running

public Q_SLOTS:
    Q_SCRIPTABLE QString State() const; // {alarms: [{id, label, sound, time, days, date, on, next}], timers: [{id, label, sound, length, total, state, end, left, once, pomodoro}], rings: [{id, kind, label, due, until, snoozed}], stopwatch: {running, start, sum, laps}, cities, notices, settings, wake, zone}
    Q_SCRIPTABLE QString SetAlarm(const QString &fields); // {time, days, label, sound, on, id}: without an id it is a new one
    Q_SCRIPTABLE void EnableAlarm(const QString &id, bool on);
    Q_SCRIPTABLE void RemoveAlarm(const QString &id);
    Q_SCRIPTABLE QString SetTimer(const QString &fields); // {length, label, sound, start, once, id}
    Q_SCRIPTABLE QString StartPomodoro(const QString &fields); // {work, break, longBreak, every}
    Q_SCRIPTABLE void StartTimer(const QString &id);
    Q_SCRIPTABLE void PauseTimer(const QString &id);
    Q_SCRIPTABLE void ResetTimer(const QString &id);
    Q_SCRIPTABLE void AddTime(const QString &id, qlonglong ms);
    Q_SCRIPTABLE void SkipPhase(const QString &id);
    Q_SCRIPTABLE void RemoveTimer(const QString &id);
    Q_SCRIPTABLE void Stopwatch(const QString &action); // start, pause, lap, reset
    Q_SCRIPTABLE void Stop(const QString &id); // everything that rings, without an id
    Q_SCRIPTABLE void Snooze(const QString &id); // a timer gets one more minute
    Q_SCRIPTABLE void SetCities(const QStringList &zones);
    Q_SCRIPTABLE void SetSettings(const QString &fields); // {snooze, wake}
    Q_SCRIPTABLE void ClearNotices();
    Q_SCRIPTABLE void Preview(const QString &sound);
    Q_SCRIPTABLE QString Export() const;
    Q_SCRIPTABLE QString Import(const QString &file, bool replace); // {alarms, timers, cities, problem}
    Q_SCRIPTABLE void Show(); // the window

Q_SIGNALS:
    Q_SCRIPTABLE void Changed();

private:
    void answer(); // with an error, when there was one
    void tell();
    Keeper *m_keeper;
    Ringer *m_ringer;
    Waker *m_waker;
    QString m_told;
};
