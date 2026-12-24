// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "clock.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <functional>

struct Alarm {
    QString id, label, sound;
    QString time; // HH:mm, on the clock of wherever the computer is
    QList<int> days; // 1 is Monday; without any it rings once
    QString date; // YYYY-MM-DD, of one that rings once
    bool on = true;
    qint64 after = 0; // what was due until this moment is dealt with (wall clock)
    QString rang; // the last day and time it rang for: never again for this one, whatever the clock does
    bool lost = false; // it rings once and was missed: it comes back if the clock is set back
};

// The moments of what counts time are of the clock that nobody can change (Clock::boot).
struct Countdown {
    QString id, label, sound;
    qint64 length = 0, total = 0; // ms: as it was set, and with what was added
    QString state = QStringLiteral("idle"); // running, paused
    qint64 end = 0, left = 0; // while it runs, while it is paused
    bool once = false; // it goes away when it is over
    // Pomodoro: the phases follow each other by themselves
    QString phase; // work, break, longBreak; empty for a usual timer
    int round = 0, work = 25, rest = 5, longRest = 15, every = 4; // minutes, and rounds until the long one
};

// Something that rings, or was told to ring again in a while.
struct Ring {
    QString id; // of the alarm or of the timer
    QString kind; // alarm, timer
    QString label, sound;
    qint64 due = 0; // when it should have started (wall clock)
    qint64 until = 0; // it gives up, or rings again
    bool snoozed = false;
};

struct Watch {
    bool running = false;
    qint64 start = 0, sum = 0; // it shows sum, and since start when it runs
    QList<qint64> laps; // what it showed at each
};

// What happened while nobody saw it.
struct Notice {
    QString id, kind; // missed: the computer slept or was off; unanswered; recovered: from a copy; reset: there was no copy
    QString label;
    qint64 at = 0;
};

struct Data {
    QList<Alarm> alarms;
    QList<Countdown> timers;
    QList<Ring> rings;
    Watch watch;
    QStringList cities; // time zones
    QList<Notice> notices;
    int snooze = 10; // minutes
    bool wake = true; // the computer from sleep
};

// The alarms, the timers and the rest, in a file. It knows what is due and what rings, and nothing of sound or screens.
class Keeper : public QObject
{
    Q_OBJECT

public:
    static constexpr qint64 Late = 10 * 60'000; // it still rings when it couldn't at its time; after that it only tells
    static constexpr qint64 Lasts = 10 * 60'000; // a ring that nobody answers
    static constexpr int Copies = 14; // days
    static const QStringList Sounds;

    Keeper(Clock *clock, const QString &file, QObject *parent = nullptr); // without a file it is only in memory
    void start(); // reads the file and looks at the clock

    const Data &data() const { return m; }
    qint64 next(const Alarm &alarm) const; // when it rings, 0 when it doesn't
    qint64 nextWake() const; // the first moment at which something rings (wall clock), 0 without any
    QJsonObject state() const; // for the window and other programs

    // Changes are on the disk when these return. If they can't be, nothing changed: what is returned is why, in problem().
    QString setAlarm(const QJsonObject &fields); // its id
    void enableAlarm(const QString &id, bool on);
    void removeAlarm(const QString &id);
    QString setTimer(const QJsonObject &fields); // its id
    QString startPomodoro(const QJsonObject &fields);
    void startTimer(const QString &id); // or go on
    void pauseTimer(const QString &id);
    void resetTimer(const QString &id);
    void addTime(const QString &id, qint64 ms);
    void skipPhase(const QString &id);
    void removeTimer(const QString &id);
    void stopwatch(const QString &action); // start, pause, lap, reset
    void setCities(const QStringList &cities);
    void setSettings(const QJsonObject &fields);
    void clearNotices();
    QJsonObject exported() const;
    QJsonObject import(const QJsonObject &file, bool replace); // {alarms, timers, cities, problem}
    // These always work, also with a full disk: a ring has to stop.
    void stop(const QString &id); // all of them without an id
    void snooze(const QString &id); // a timer gets one more minute
    QString problem(); // of the last change, and forgets it

    void look(); // at the clock: what is due rings

Q_SIGNALS:
    void changed();
    void phaseEnded(const QString &ended, const QString &next, int minutes);
    void noticed(const Notice &notice);
    void failed(const QString &text);

private:
    struct Due {
        qint64 at = 0; // 0 when there is none
        QString key;
    };
    Due due(const Alarm &alarm, const QDate &day) const { return due(alarm, day, m_clock->zone()); }
    static Due due(const Alarm &alarm, const QDate &day, const QTimeZone &zone);
    void travelled();
    QDate today() const;
    bool change(const std::function<void()> &what);
    bool save();
    void after(); // a change: sets the clock, tells
    void load();
    void backup();
    void ring(const Ring &ring);
    void notice(const QString &id, const QString &kind, const QString &label, qint64 at);
    void over(const QString &id); // a ring ended
    void advance(Countdown &timer, qint64 from);
    void refuse(const QString &why) { m_problem = why; }
    static QJsonObject pack(const Data &data);
    static bool unpack(const QJsonObject &from, Data &data);

    Clock *m_clock;
    QString m_file, m_problem;
    Data m;
    QTimeZone m_zone;
    qint64 m_offset = 0; // of the wall clock to the other one
    qint64 m_retry = 0; // when to try to save again, after what couldn't be
};
