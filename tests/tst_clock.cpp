// SPDX-License-Identifier: GPL-3.0-or-later
// The rules of what rings and when, on a clock that the test moves. Nothing here waits, makes a sound or asks the real clock.
#include "disk.h"
#include "keeper.h"
#include "mcp.h"
#include "sound.h"

#include <QDir>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <csignal>
#include <sys/resource.h>

using namespace Qt::StringLiterals;

class FakeClock : public Clock
{
    Q_OBJECT

public:
    explicit FakeClock(const QString &local, const QByteArray &zone = "America/Sao_Paulo")
        : m_zone(QTimeZone(zone))
    {
        m_boot = 5'000'000;
        m_wall = at(local);
    }
    qint64 at(const QString &local) const { return QDateTime(QDate::fromString(local.left(10), Qt::ISODate), QTime::fromString(local.mid(11), local.size() > 16 ? u"HH:mm:ss"_s : u"HH:mm"_s), m_zone).toMSecsSinceEpoch(); }
    qint64 wall() const override { return m_wall; }
    qint64 boot() const override { return m_boot; }
    QString bootId() const override { return m_id; }
    QTimeZone zone() const override { return m_zone; }
    void wake(qint64 wall, qint64 boot) override
    {
        m_wakeWall = wall;
        m_wakeBoot = boot;
        ++sets;
    }

    // Time goes by, as the kernel does it: it wakes at the moments that were asked for, and only then.
    void pass(qint64 ms)
    {
        for (qint64 end = m_boot + ms;;) {
            qint64 step = end - m_boot;
            if (m_wakeWall)
                step = qMin(step, qMax<qint64>(0, m_wakeWall - m_wall));
            if (m_wakeBoot)
                step = qMin(step, qMax<qint64>(0, m_wakeBoot - m_boot));
            const bool due = (m_wakeWall && m_wakeWall - m_wall <= step) || (m_wakeBoot && m_wakeBoot - m_boot <= step);
            m_wall += step;
            m_boot += step;
            if (due) {
                ++wakes;
                m_wakeWall = m_wakeWall && m_wakeWall <= m_wall ? 0 : m_wakeWall;
                m_wakeBoot = m_wakeBoot && m_wakeBoot <= m_boot ? 0 : m_wakeBoot;
                Q_EMIT woke();
            }
            if (m_boot >= end)
                return;
        }
    }
    void until(const QString &local) { pass(at(local) - m_wall); }
    void sleep(qint64 ms) // nothing runs; the kernel wakes it once at the end
    {
        m_wall += ms;
        m_boot += ms;
        Q_EMIT woke();
    }
    void set(qint64 wall) // by a person or by NTP
    {
        m_wall = wall;
        Q_EMIT woke();
    }
    void travel(const QByteArray &zone)
    {
        m_zone = QTimeZone(zone);
        Q_EMIT woke();
    }
    void restart(qint64 off) // of the computer, which was off for so long
    {
        m_wall += off;
        m_boot = 20'000;
        m_id = u"boot-"_s + QString::number(++m_boots);
    }
    int wakes = 0, sets = 0;

private:
    QTimeZone m_zone;
    qint64 m_wall, m_boot, m_wakeWall = 0, m_wakeBoot = 0;
    int m_boots = 1;
    QString m_id = u"boot-1"_s;
};

namespace
{
constexpr qint64 Second = 1000, Minute = 60 * Second, Hour = 60 * Minute, Day = 24 * Hour;

QJsonObject alarm(const QString &time, const QList<int> &days = {}, const QString &label = {})
{
    QJsonArray list;
    for (int day : days)
        list << day;
    return {{u"time"_s, time}, {u"days"_s, list}, {u"label"_s, label}};
}
const QList<int> Daily{1, 2, 3, 4, 5, 6, 7};

// The keeper, and every start of a ring that somebody would hear.
struct Rig {
    FakeClock clock;
    QTemporaryDir folder;
    std::unique_ptr<Keeper> keeper;
    QStringList rang; // the day and time at which each one began to ring, in local time
    QSet<QString> ringing;
    QStringList missed;

    explicit Rig(const QString &local, const QByteArray &zone = "America/Sao_Paulo")
        : clock(local, zone)
    {
        start();
    }
    QString file() const { return folder.path() + u"/data/clock.json"_s; }
    QString now() const { return QDateTime::fromMSecsSinceEpoch(clock.wall(), clock.zone()).toString(u"yyyy-MM-dd HH:mm:ss"_s); }
    void start()
    {
        keeper = std::make_unique<Keeper>(&clock, file());
        QObject::connect(keeper.get(), &Keeper::changed, keeper.get(), [this] {
            QSet<QString> is;
            for (const Ring &ring : keeper->data().rings)
                if (!ring.snoozed)
                    is << ring.id;
            const QSet<QString> fresh = is - ringing;
            for (qsizetype i = 0; i < fresh.size(); ++i)
                rang << now();
            ringing = is;
        });
        QObject::connect(keeper.get(), &Keeper::noticed, keeper.get(), [this](const Notice &notice) { missed << notice.kind; });
        keeper->start();
    }
    void kill() // -9: what is only in memory is gone
    {
        keeper.reset();
        ringing.clear();
    }
    QString add(const QJsonObject &fields) { return keeper->setAlarm(fields); }
    QString timer(qint64 length, bool once = false) { return keeper->setTimer({{u"length"_s, length}, {u"start"_s, true}, {u"once"_s, once}}); }
    const Data &data() const { return keeper->data(); }
    QString next(int i = 0) const
    {
        const qint64 at = keeper->next(data().alarms[i]);
        return at ? QDateTime::fromMSecsSinceEpoch(at, clock.zone()).toString(u"yyyy-MM-dd HH:mm"_s) : QString();
    }
};
}

class TestClock : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void onceTodayOrTomorrow();
    void byWeekday();
    void onceIsOnce();
    void sameMinute();
    void nobodyAnswers();
    void midnight();
    void leapDay();
    void newYear();
    void springForward_data();
    void springForward();
    void fallBack_data();
    void fallBack();
    void aDayThatNeverWas();
    void everyZoneEveryDay_data();
    void everyZoneEveryDay();
    void travelling();
    void clockForward();
    void clockBack();
    void clockWrongForAWhile();
    void clockAYearAhead();
    void sleeping();
    void sleptTooLong();
    void off();
    void offForWeeks();
    void snooze();
    void snoozeAcrossMidnight();
    void snoozeAndRestart();
    void timers();
    void timerAndClock();
    void timerAndRestart();
    void timerAndReboot();
    void timerMissed();
    void timerOnce();
    void pomodoro();
    void stopwatch();
    void killedAnywhere();
    void damaged_data();
    void damaged();
    void damagedBoth();
    void damagedAll();
    void copies();
    void copyAfterItRang();
    void fullDisk();
    void fullDiskWhileItRings();
    void private_();
    void exportImport();
    void importRubbish_data();
    void importRubbish();
    void rubbishFields();
    void neverPolls();
    void nextWake();
    void sounds();
    void assistant();
};

void TestClock::onceTodayOrTomorrow()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s));
    QCOMPARE(rig.next(), u"2026-03-10 07:00"_s);
    rig.add(alarm(u"05:00"_s));
    QCOMPARE(rig.next(0), u"2026-03-11 05:00"_s); // sorted by time
    rig.add(alarm(u"06:00"_s)); // this very minute is past
    QCOMPARE(rig.next(1), u"2026-03-11 06:00"_s);
}

void TestClock::byWeekday()
{
    Rig rig(u"2026-03-10 08:00"_s); // a Tuesday
    rig.add(alarm(u"07:00"_s, {1, 2, 3, 4, 5}));
    rig.clock.pass(14 * Day);
    QCOMPARE(rig.rang, (QStringList{u"2026-03-11 07:00:00"_s, u"2026-03-12 07:00:00"_s, u"2026-03-13 07:00:00"_s, u"2026-03-16 07:00:00"_s, u"2026-03-17 07:00:00"_s, u"2026-03-18 07:00:00"_s, u"2026-03-19 07:00:00"_s, u"2026-03-20 07:00:00"_s, u"2026-03-23 07:00:00"_s, u"2026-03-24 07:00:00"_s}));
}

void TestClock::onceIsOnce()
{
    Rig rig(u"2026-03-10 06:59:59"_s);
    const QString id = rig.add(alarm(u"07:00"_s, {}, u"Wake up"_s));
    rig.clock.pass(999);
    QVERIFY(rig.rang.isEmpty());
    rig.clock.pass(1);
    QCOMPARE(rig.rang, QStringList{u"2026-03-10 07:00:00"_s});
    QVERIFY(!rig.data().alarms[0].on);
    rig.clock.pass(5 * Second);
    rig.keeper->stop(id);
    QVERIFY(rig.data().rings.isEmpty());
    rig.clock.pass(3 * Day);
    QCOMPARE(rig.rang.size(), 1);
    rig.keeper->enableAlarm(id, true);
    QCOMPARE(rig.next(), u"2026-03-14 07:00"_s); // it is 06:59:59 + 3 days + 6 s: today's is past
}

void TestClock::sameMinute()
{
    Rig rig(u"2026-03-10 06:00"_s);
    const QString a = rig.add(alarm(u"07:00"_s)), b = rig.add(alarm(u"07:00"_s, Daily)), c = rig.add(alarm(u"07:01"_s));
    const QString t = rig.timer(Hour);
    rig.clock.pass(Hour);
    QCOMPARE(rig.rang.size(), 3);
    rig.keeper->stop(a); // one of them
    QCOMPARE(rig.data().rings.size(), 2);
    rig.keeper->snooze({}); // and the others together
    QCOMPARE(rig.ringing.size(), 0);
    rig.clock.pass(Minute); // the timer's minute, and the alarm of 07:01
    QCOMPARE(rig.rang.size(), 5);
    QCOMPARE(rig.ringing, (QSet<QString>{t, c}));
    rig.keeper->stop({}); // what is snoozed isn't stopped with those that ring
    QCOMPARE(rig.data().rings.size(), 1);
    rig.clock.pass(9 * Minute);
    QCOMPARE(rig.ringing, QSet<QString>{b});
}

void TestClock::nobodyAnswers()
{
    Rig rig(u"2026-03-10 06:59"_s);
    rig.add(alarm(u"07:00"_s, Daily, u"Wake up"_s));
    rig.clock.pass(Minute + Keeper::Lasts - 1);
    QCOMPARE(rig.ringing.size(), 1);
    rig.clock.pass(1);
    QCOMPARE(rig.ringing.size(), 0);
    QCOMPARE(rig.data().notices.size(), 1);
    QCOMPARE(rig.data().notices[0].kind, u"unanswered"_s);
    QCOMPARE(rig.data().notices[0].label, u"Wake up"_s);
    QCOMPARE(rig.rang.size(), 1);
    QCOMPARE(rig.next(), u"2026-03-11 07:00"_s);
}

void TestClock::midnight()
{
    Rig rig(u"2026-03-10 23:59:30"_s);
    rig.add(alarm(u"00:00"_s, {3})); // Wednesday, which is in 30 seconds
    rig.add(alarm(u"23:59"_s, {2}));
    QCOMPARE(rig.next(1), u"2026-03-17 23:59"_s);
    rig.clock.pass(30 * Second);
    QCOMPARE(rig.rang, QStringList{u"2026-03-11 00:00:00"_s});
}

void TestClock::leapDay()
{
    Rig rig(u"2028-02-28 12:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.pass(3 * Day);
    QCOMPARE(rig.rang, (QStringList{u"2028-02-29 07:00:00"_s, u"2028-03-01 07:00:00"_s, u"2028-03-02 07:00:00"_s}));
    Rig usual(u"2027-02-28 12:00"_s);
    usual.add(alarm(u"07:00"_s));
    QCOMPARE(usual.next(), u"2027-03-01 07:00"_s);
}

void TestClock::newYear()
{
    Rig rig(u"2026-12-31 23:00"_s);
    rig.add(alarm(u"00:05"_s));
    rig.clock.pass(2 * Hour);
    QCOMPARE(rig.rang, QStringList{u"2027-01-01 00:05:00"_s});
}

void TestClock::springForward_data()
{
    QTest::addColumn<QByteArray>("zone");
    QTest::addColumn<QString>("before"); // the day before, at noon
    QTest::addColumn<QString>("time");
    QTest::addColumn<QStringList>("rings");
    // 02:30 doesn't exist: an hour is added, as if the clock had not been changed yet
    QTest::newRow("New York") << QByteArray("America/New_York") << u"2026-03-07 12:00"_s << u"02:30"_s << QStringList{u"2026-03-08 03:30:00"_s, u"2026-03-09 02:30:00"_s};
    QTest::newRow("Lisbon") << QByteArray("Europe/Lisbon") << u"2026-03-28 12:00"_s << u"01:00"_s << QStringList{u"2026-03-29 02:00:00"_s, u"2026-03-30 01:00:00"_s};
    QTest::newRow("Lisbon, just before") << QByteArray("Europe/Lisbon") << u"2026-03-28 12:00"_s << u"00:59"_s << QStringList{u"2026-03-29 00:59:00"_s, u"2026-03-30 00:59:00"_s};
    QTest::newRow("Sao Paulo, at midnight") << QByteArray("America/Sao_Paulo") << u"2018-11-03 12:00"_s << u"00:00"_s << QStringList{u"2018-11-04 01:00:00"_s, u"2018-11-05 00:00:00"_s};
    QTest::newRow("Lord Howe, half an hour") << QByteArray("Australia/Lord_Howe") << u"2026-10-03 12:00"_s << u"02:15"_s << QStringList{u"2026-10-04 02:45:00"_s, u"2026-10-05 02:15:00"_s};
}

void TestClock::springForward()
{
    QFETCH(QByteArray, zone);
    QFETCH(QString, before);
    QFETCH(QString, time);
    QFETCH(QStringList, rings);
    Rig rig(before, zone);
    rig.add(alarm(time, Daily));
    rig.add(alarm(u"12:00"_s)); // an hour less until noon
    QCOMPARE(rig.keeper->next(rig.data().alarms[1]) - rig.clock.wall(), zone == "Australia/Lord_Howe" ? Day - Hour / 2 : Day - Hour);
    rig.keeper->removeAlarm(rig.data().alarms[1].id);
    rig.clock.until(before.left(8) + QString::number(before.mid(8, 2).toInt() + 1).rightJustified(2, u'0') + u" 23:59"_s);
    rig.clock.pass(18 * Hour);
    QCOMPARE(rig.rang, rings);
}

void TestClock::fallBack_data()
{
    QTest::addColumn<QByteArray>("zone");
    QTest::addColumn<QString>("before");
    QTest::addColumn<QString>("time");
    QTest::newRow("New York") << QByteArray("America/New_York") << u"2026-10-31 12:00"_s << u"01:30"_s;
    QTest::newRow("Lisbon") << QByteArray("Europe/Lisbon") << u"2026-10-24 12:00"_s << u"01:00"_s;
    QTest::newRow("Sao Paulo, at midnight") << QByteArray("America/Sao_Paulo") << u"2019-02-16 12:00"_s << u"23:15"_s;
}

void TestClock::fallBack()
{
    QFETCH(QByteArray, zone);
    QFETCH(QString, before);
    QFETCH(QString, time);
    Rig rig(before, zone);
    rig.add(alarm(time, Daily));
    const qint64 first = rig.keeper->next(rig.data().alarms[0]);
    // the hour that comes twice: it rings the first time and not the second, with a restart in between too
    rig.clock.pass(first - rig.clock.wall());
    QCOMPARE(rig.rang.size(), 1);
    rig.keeper->stop({});
    rig.kill();
    rig.start();
    rig.clock.pass(2 * Hour);
    QCOMPARE(rig.rang.size(), 1);
    QCOMPARE(rig.keeper->next(rig.data().alarms[0]) - first, 25 * Hour);
    rig.clock.pass(23 * Hour);
    QCOMPARE(rig.rang.size(), 2);
}

void TestClock::aDayThatNeverWas()
{
    Rig rig(u"2011-12-29 12:00"_s, "Pacific/Apia"); // the 30th was skipped
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.pass(2 * Day);
    QCOMPARE(rig.rang, (QStringList{u"2011-12-31 07:00:00"_s, u"2012-01-01 07:00:00"_s}));
}

void TestClock::everyZoneEveryDay_data()
{
    QTest::addColumn<int>("part");
    for (int i = 0; i < 8; ++i)
        QTest::addRow("%d", i) << i;
}

// Two years in every time zone there is, at eight hours of the day: each day has its ring, once, at the hour of the alarm
// or, where that was skipped, later on the same day.
void TestClock::everyZoneEveryDay()
{
    QFETCH(int, part);
    const QList<QByteArray> zones = QTimeZone::availableTimeZoneIds();
    const QString hours[] = {u"00:00"_s, u"00:30"_s, u"01:30"_s, u"02:00"_s, u"02:30"_s, u"03:00"_s, u"12:00"_s, u"23:59"_s};
    int checked = 0;
    for (qsizetype z = part; z < zones.size(); z += 8) {
        FakeClock clock(u"2025-12-31 23:59:30"_s, zones[z]);
        Keeper keeper(&clock, {});
        keeper.setAlarm(alarm(hours[(z / 8) % 8], Daily));
        const QTime wanted = QTime::fromString(hours[(z / 8) % 8], u"HH:mm"_s);
        for (int day = 0; day < 730; ++day) {
            const qint64 next = keeper.next(keeper.data().alarms[0]);
            const QDateTime when = QDateTime::fromMSecsSinceEpoch(next, clock.zone());
            const QDate expected = QDate(2026, 1, 1).addDays(day);
            if (when.date() != expected || (when.time() != wanted && (when.time() < wanted || QDateTime(expected, wanted, clock.zone(), QDateTime::TransitionResolution::Reject).isValid())))
                QFAIL(qPrintable(QString::fromLatin1(zones[z]) + u' ' + when.toString(Qt::ISODate) + u" instead of "_s + expected.toString(Qt::ISODate)));
            clock.pass(next - clock.wall());
            if (keeper.data().rings.size() != 1)
                QFAIL(qPrintable(QString::fromLatin1(zones[z]) + u" didn't ring at "_s + when.toString(Qt::ISODate)));
            keeper.stop({});
            ++checked;
        }
    }
    QVERIFY(checked > 730 * 50);
}

void TestClock::travelling()
{
    Rig rig(u"2026-03-10 05:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.timer(3 * Hour);
    rig.clock.travel("Europe/Lisbon"); // it is 08:00 there: 07:00 is an hour ago
    QCOMPARE(rig.rang.size(), 0);
    QCOMPARE(rig.data().notices.size(), 1);
    QCOMPARE(rig.data().notices[0].kind, u"missed"_s);
    QCOMPARE(rig.next(), u"2026-03-11 07:00"_s);
    rig.clock.travel("America/Sao_Paulo"); // and back: 05:00 again, so 07:00 is still to come
    QCOMPARE(rig.next(), u"2026-03-10 07:00"_s);
    QCOMPARE(rig.data().notices.size(), 1);
    rig.clock.pass(2 * Hour);
    QCOMPARE(rig.rang, QStringList{u"2026-03-10 07:00:00"_s});
    rig.keeper->stop({});
    rig.clock.travel("America/Los_Angeles"); // 03:00: today's rang already
    rig.clock.pass(Hour); // the timer doesn't care
    QCOMPARE(rig.rang.size(), 2);
    rig.keeper->stop({});
    rig.clock.pass(Day + 4 * Hour);
    QCOMPARE(rig.rang.size(), 3);
    QCOMPARE(rig.rang.last(), u"2026-03-11 07:00:00"_s);

    Rig off(u"2026-03-10 05:00"_s); // the same with the computer off on the way
    off.add(alarm(u"07:00"_s));
    off.kill();
    off.clock.restart(Hour);
    off.clock.travel("Asia/Tokyo");
    off.start();
    QCOMPARE(off.data().notices.size(), 1);
    QVERIFY(!off.data().alarms[0].on);
    off.clock.travel("America/Sao_Paulo");
    QCOMPARE(off.next(), u"2026-03-10 07:00"_s);
}

void TestClock::clockForward()
{
    Rig rig(u"2026-03-10 06:30"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.set(rig.clock.at(u"2026-03-10 07:05"_s)); // over it, by a little: it rings now
    QCOMPARE(rig.rang, QStringList{u"2026-03-10 07:05:00"_s});
    rig.keeper->stop({});
    rig.clock.set(rig.clock.at(u"2026-03-11 09:00"_s)); // by much: it only tells
    QCOMPARE(rig.rang.size(), 1);
    QCOMPARE(rig.data().notices.size(), 1);
    QCOMPARE(rig.next(), u"2026-03-12 07:00"_s);
}

void TestClock::clockBack()
{
    Rig rig(u"2026-03-10 06:59"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.pass(2 * Minute);
    QCOMPARE(rig.rang.size(), 1);
    rig.keeper->stop({});
    rig.clock.set(rig.clock.at(u"2026-03-10 06:50"_s)); // 07:00 comes again
    rig.kill();
    rig.start();
    rig.clock.pass(20 * Minute);
    QCOMPARE(rig.rang.size(), 1);
    QCOMPARE(rig.next(), u"2026-03-11 07:00"_s);
    // it is the alarm of one day: set again by the person it is a new one
    rig.clock.set(rig.clock.at(u"2026-03-10 06:50"_s));
    rig.keeper->enableAlarm(rig.data().alarms[0].id, true);
    QCOMPARE(rig.next(), u"2026-03-10 07:00"_s);
}

void TestClock::clockWrongForAWhile()
{
    // at start the clock is five hours ahead, until the network tells the time: nothing is lost
    Rig rig(u"2026-03-10 09:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.add(alarm(u"07:30"_s));
    rig.clock.set(rig.clock.at(u"2026-03-11 04:00"_s));
    rig.kill();
    rig.clock.set(rig.clock.at(u"2026-03-11 09:00"_s));
    rig.start();
    QCOMPARE(rig.data().notices.size(), 2);
    QVERIFY(!rig.data().alarms[1].on);
    rig.clock.set(rig.clock.at(u"2026-03-11 04:01"_s));
    QCOMPARE(rig.data().notices.size(), 0);
    QCOMPARE(rig.next(0), u"2026-03-11 07:00"_s);
    QCOMPARE(rig.next(1), u"2026-03-11 07:30"_s);
    rig.clock.pass(4 * Hour);
    QCOMPARE(rig.rang, (QStringList{u"2026-03-11 07:00:00"_s, u"2026-03-11 07:30:00"_s}));
}

void TestClock::clockAYearAhead()
{
    Rig rig(u"2026-03-10 09:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.set(rig.clock.at(u"2027-06-01 06:59"_s));
    rig.clock.pass(2 * Minute);
    QCOMPARE(rig.rang.size(), 1);
    rig.keeper->stop({});
    rig.clock.set(rig.clock.at(u"2026-03-10 09:05"_s));
    rig.clock.pass(2 * Day);
    QCOMPARE(rig.rang.mid(1), (QStringList{u"2026-03-11 07:00:00"_s, u"2026-03-12 07:00:00"_s}));
}

void TestClock::sleeping()
{
    Rig rig(u"2026-03-10 23:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.sleep(8 * Hour + 9 * Minute); // it was woken a little late
    QCOMPARE(rig.rang, QStringList{u"2026-03-11 07:09:00"_s});
    rig.clock.pass(Minute);
    QCOMPARE(rig.rang.size(), 1);
    rig.clock.sleep(Hour); // while it rang
    QCOMPARE(rig.ringing.size(), 0);
    QCOMPARE(rig.data().notices[0].kind, u"unanswered"_s);
}

void TestClock::sleptTooLong()
{
    Rig rig(u"2026-03-10 23:00"_s);
    rig.add(alarm(u"07:00"_s, Daily, u"Wake up"_s));
    rig.add(alarm(u"07:00"_s));
    rig.clock.sleep(8 * Hour + Keeper::Late + 1);
    QCOMPARE(rig.rang.size(), 0);
    QCOMPARE(rig.data().notices.size(), 2);
    QCoreApplication::processEvents();
    QCOMPARE(rig.missed, (QStringList{u"missed"_s, u"missed"_s}));
    rig.kill();
    rig.start(); // told once
    QCoreApplication::processEvents();
    QCOMPARE(rig.missed.size(), 2);
    QCOMPARE(rig.next(), u"2026-03-12 07:00"_s);
    QCOMPARE(rig.next(1), QString());
}

void TestClock::off()
{
    Rig rig(u"2026-03-10 23:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.kill();
    rig.clock.restart(8 * Hour + 2 * Minute);
    rig.start();
    QCOMPARE(rig.rang, QStringList{u"2026-03-11 07:02:00"_s});
    rig.keeper->stop({});
    rig.kill();
    rig.clock.restart(Minute);
    rig.start();
    QCOMPARE(rig.rang.size(), 1);
}

void TestClock::offForWeeks()
{
    Rig rig(u"2026-03-10 23:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.add(alarm(u"08:00"_s, {1}));
    rig.kill();
    rig.clock.restart(40 * Day);
    rig.start();
    QCOMPARE(rig.rang.size(), 0);
    QCOMPARE(rig.data().notices.size(), 2); // one for each, not forty
    QCOMPARE(QDateTime::fromMSecsSinceEpoch(rig.data().notices[1].at, rig.clock.zone()).toString(Qt::ISODate).left(16), u"2026-04-19T07:00"_s);
    QCOMPARE(QDateTime::fromMSecsSinceEpoch(rig.data().notices[0].at, rig.clock.zone()).toString(Qt::ISODate).left(16), u"2026-04-13T08:00"_s);
}

void TestClock::snooze()
{
    Rig rig(u"2026-03-10 06:59"_s);
    const QString id = rig.add(alarm(u"07:00"_s));
    rig.clock.pass(Minute + 30 * Second);
    rig.keeper->snooze(id);
    QCOMPARE(rig.ringing.size(), 0);
    rig.clock.pass(10 * Minute - 1);
    QCOMPARE(rig.rang.size(), 1);
    rig.clock.pass(1);
    QCOMPARE(rig.rang.last(), u"2026-03-10 07:10:30"_s);
    rig.keeper->setSettings({{u"snooze"_s, 5}});
    rig.keeper->snooze(id);
    rig.clock.pass(5 * Minute);
    QCOMPARE(rig.rang.size(), 3);
    rig.keeper->snooze(id);
    rig.keeper->stop(id); // no more of it
    rig.clock.pass(Hour);
    QCOMPARE(rig.rang.size(), 3);
    QVERIFY(rig.data().notices.isEmpty());
}

void TestClock::snoozeAcrossMidnight()
{
    Rig rig(u"2026-03-10 23:54"_s);
    rig.add(alarm(u"23:55"_s, {2}));
    rig.clock.pass(Minute);
    rig.keeper->snooze({});
    rig.clock.set(rig.clock.wall() + 3 * Hour); // it is ten minutes all the same
    rig.clock.set(rig.clock.wall() - 3 * Hour);
    rig.clock.pass(10 * Minute);
    QCOMPARE(rig.rang, (QStringList{u"2026-03-10 23:55:00"_s, u"2026-03-11 00:05:00"_s}));
    rig.keeper->stop({});
    rig.clock.pass(5 * Day);
    QCOMPARE(rig.rang.size(), 2);
}

void TestClock::snoozeAndRestart()
{
    Rig rig(u"2026-03-10 06:59"_s);
    rig.add(alarm(u"07:00"_s));
    rig.clock.pass(Minute);
    rig.keeper->snooze({});
    rig.kill();
    rig.clock.pass(3 * Minute);
    rig.start();
    rig.clock.pass(7 * Minute);
    QCOMPARE(rig.rang.last(), u"2026-03-10 07:10:00"_s);
    rig.keeper->snooze({});
    rig.kill();
    rig.clock.restart(4 * Minute);
    rig.start();
    rig.clock.pass(6 * Minute);
    QCOMPARE(rig.rang.last(), u"2026-03-10 07:20:00"_s);
    rig.keeper->snooze({});
    rig.clock.sleep(Hour);
    QCOMPARE(rig.rang.size(), 3);
    QCOMPARE(rig.data().notices[0].kind, u"missed"_s);
}

void TestClock::timers()
{
    Rig rig(u"2026-03-10 12:00"_s);
    const QString a = rig.timer(5 * Minute), b = rig.timer(10 * Minute);
    rig.clock.pass(2 * Minute);
    rig.keeper->pauseTimer(a);
    rig.clock.pass(Hour); // b rang, and stopped by itself
    QCOMPARE(rig.rang, QStringList{u"2026-03-10 12:10:00"_s});
    QCOMPARE(rig.data().timers[0].left, 3 * Minute);
    rig.keeper->addTime(a, Minute);
    rig.keeper->startTimer(a);
    rig.keeper->addTime(a, Minute);
    QCOMPARE(rig.data().timers[0].total, 7 * Minute);
    rig.clock.pass(5 * Minute);
    QCOMPARE(rig.rang.last(), u"2026-03-10 13:07:00"_s);
    rig.keeper->snooze(a); // a minute more
    QCOMPARE(rig.data().rings.size(), 0);
    rig.clock.pass(Minute);
    QCOMPARE(rig.rang.last(), u"2026-03-10 13:08:00"_s);
    rig.keeper->stop(a);
    QCOMPARE(rig.data().timers[0].state, u"idle"_s);
    QCOMPARE(rig.data().timers[0].total, 5 * Minute);
    rig.keeper->startTimer(b);
    rig.keeper->resetTimer(b);
    rig.clock.pass(Hour);
    QCOMPARE(rig.rang.size(), 3);
    rig.keeper->startTimer(b);
    rig.keeper->setTimer({{u"id"_s, b}, {u"length"_s, 10 * Minute}, {u"label"_s, u"Tea"_s}}); // a name doesn't stop it
    QCOMPARE(rig.data().timers[1].state, u"running"_s);
    rig.keeper->removeTimer(b);
    rig.clock.pass(Hour);
    QCOMPARE(rig.rang.size(), 3);
}

void TestClock::timerAndClock()
{
    Rig rig(u"2026-03-10 12:00"_s);
    rig.timer(30 * Minute);
    rig.keeper->stopwatch(u"start"_s);
    const qint64 start = rig.clock.boot();
    rig.clock.pass(10 * Minute);
    rig.clock.set(rig.clock.wall() + 100 * Day);
    rig.clock.pass(5 * Minute);
    rig.clock.set(rig.clock.wall() - 200 * Day);
    rig.clock.travel("Asia/Kolkata");
    rig.clock.pass(15 * Minute - 1);
    QCOMPARE(rig.rang.size(), 0);
    rig.clock.pass(1);
    QCOMPARE(rig.rang.size(), 1);
    QCOMPARE(rig.clock.boot() - start, 30 * Minute);
    rig.keeper->stopwatch(u"pause"_s);
    QCOMPARE(rig.data().watch.sum, 30 * Minute);
}

void TestClock::timerAndRestart()
{
    Rig rig(u"2026-03-10 12:00"_s);
    rig.timer(30 * Minute);
    rig.kill();
    rig.clock.set(rig.clock.wall() + 5 * Hour); // the clock is changed while nobody looks
    rig.clock.pass(10 * Minute);
    rig.start();
    rig.clock.pass(20 * Minute - 1);
    QCOMPARE(rig.rang.size(), 0);
    rig.clock.pass(1);
    QCOMPARE(rig.rang.size(), 1);
}

void TestClock::timerAndReboot()
{
    Rig rig(u"2026-03-10 12:00"_s);
    rig.timer(30 * Minute);
    rig.keeper->stopwatch(u"start"_s);
    rig.keeper->stopwatch(u"lap"_s);
    rig.clock.set(rig.clock.wall() + Hour); // the file has to know about it
    rig.kill();
    rig.clock.restart(10 * Minute);
    rig.start();
    rig.clock.pass(20 * Minute - 1);
    QCOMPARE(rig.rang.size(), 0);
    rig.clock.pass(1);
    QCOMPARE(rig.rang.size(), 1);
    rig.keeper->stopwatch(u"pause"_s);
    QCOMPARE(rig.data().watch.sum, 30 * Minute);
}

void TestClock::timerMissed()
{
    Rig rig(u"2026-03-10 12:00"_s);
    rig.timer(30 * Minute);
    rig.kill();
    rig.clock.restart(2 * Hour);
    rig.start();
    QCOMPARE(rig.rang.size(), 0);
    QCOMPARE(rig.data().notices[0].kind, u"missed"_s);
    QCOMPARE(rig.data().notices[0].at, rig.clock.at(u"2026-03-10 12:30"_s));
    QCOMPARE(rig.data().timers[0].state, u"idle"_s);
}

void TestClock::timerOnce()
{
    Rig rig(u"2026-03-10 12:00"_s);
    const QString id = rig.timer(5 * Minute, true);
    rig.clock.pass(5 * Minute);
    QCOMPARE(rig.data().timers.size(), 1); // while it rings
    rig.keeper->snooze(id);
    QCOMPARE(rig.data().timers.size(), 1);
    rig.clock.pass(Minute);
    rig.keeper->stop(id);
    QCOMPARE(rig.data().timers.size(), 0);
    rig.keeper->resetTimer(rig.timer(Minute, true));
    QCOMPARE(rig.data().timers.size(), 0);
}

void TestClock::pomodoro()
{
    Rig rig(u"2026-03-10 12:00"_s);
    QSignalSpy phases(rig.keeper.get(), &Keeper::phaseEnded);
    const QString id = rig.keeper->startPomodoro({});
    rig.clock.pass(3 * 30 * Minute + 25 * Minute);
    QCOMPARE(phases.size(), 7);
    QCOMPARE(phases.last(), (QVariantList{u"work"_s, u"longBreak"_s, 15}));
    QCOMPARE(rig.data().timers[0].round, 4);
    rig.clock.pass(15 * Minute);
    QCOMPARE(rig.data().timers[0].phase, u"work"_s);
    QCOMPARE(rig.data().timers[0].round, 5);
    rig.keeper->skipPhase(id);
    QCOMPARE(rig.data().timers[0].phase, u"break"_s);
    QCOMPARE(phases.size(), 8); // who skips knows
    rig.clock.sleep(6 * Hour); // one phase, not fifteen
    QCOMPARE(rig.data().timers[0].phase, u"work"_s);
    QCOMPARE(rig.data().timers[0].end - rig.clock.boot(), 25 * Minute);
    QCOMPARE(rig.rang.size(), 0);
    QCOMPARE(rig.keeper->nextWake(), 0); // nor does it wake the computer
    rig.keeper->resetTimer(id);
    QCOMPARE(rig.data().timers.size(), 0);
}

void TestClock::stopwatch()
{
    Rig rig(u"2026-03-10 12:00"_s);
    rig.keeper->stopwatch(u"start"_s);
    rig.clock.pass(1234);
    rig.keeper->stopwatch(u"lap"_s);
    rig.clock.sleep(Hour);
    rig.keeper->stopwatch(u"pause"_s);
    rig.clock.pass(Hour);
    rig.keeper->stopwatch(u"lap"_s); // it stands still
    rig.keeper->stopwatch(u"start"_s);
    rig.kill();
    rig.start();
    rig.clock.pass(766);
    rig.keeper->stopwatch(u"lap"_s);
    QCOMPARE(rig.data().watch.laps, (QList<qint64>{1234, Hour + 2000}));
    rig.keeper->stopwatch(u"reset"_s);
    QCOMPARE(rig.data().watch.sum, 0);
    QVERIFY(!rig.data().watch.running && rig.data().watch.laps.isEmpty());
}

// It is ended at every moment between two writes, and starts again: one ring for each alarm that is due, always.
void TestClock::killedAnywhere()
{
    for (qint64 cut = 0; cut <= 26 * Minute; cut += 37 * Second) {
        Rig rig(u"2026-03-10 06:50"_s);
        rig.add(alarm(u"07:00"_s, Daily));
        rig.add(alarm(u"07:05"_s));
        qint64 left = 26 * Minute - cut;
        rig.clock.pass(cut);
        const QSet<QString> was = rig.ringing;
        const qsizetype heard = rig.rang.size();
        rig.kill();
        rig.clock.pass(qMin<qint64>(left, 2 * Second)); // systemd starts it again after a second
        rig.start();
        // what rang goes on, which isn't another ring
        QVERIFY(rig.rang.size() - heard >= was.size() || cut > 20 * Minute || (cut % (10 * Minute)) > 9 * Minute);
        rig.clock.pass(left - qMin<qint64>(left, 2 * Second));
        QCOMPARE(rig.rang.size() - was.size(), 2);
        QCOMPARE(rig.data().notices.size(), 2); // both unanswered
        QVERIFY(std::all_of(rig.data().notices.begin(), rig.data().notices.end(), [](const Notice &notice) { return notice.kind == u"unanswered"_s; }));
    }
}

void TestClock::damaged_data()
{
    QTest::addColumn<int>("keep");
    QTest::addColumn<QByteArray>("tail");
    QTest::newRow("empty") << 0 << QByteArray();
    QTest::newRow("half") << 150 << QByteArray();
    QTest::newRow("almost all") << -1 << QByteArray();
    QTest::newRow("zeros") << 0 << QByteArray(4096, '\0');
    QTest::newRow("zeros at the end") << 100 << QByteArray(400, '\0');
    QTest::newRow("another file") << 0 << QByteArray("{\"tasks\": []}");
    QTest::newRow("rubbish inside") << 0 << QByteArray(R"({"version":1,"alarms":[{"id":"a","time":"99:99"}],"timers":[],"rings":[],"notices":[]})");
}

void TestClock::damaged()
{
    QFETCH(int, keep);
    QFETCH(QByteArray, tail);
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily, u"Wake up"_s));
    rig.kill();
    QFile file(rig.file());
    QVERIFY(file.open(QIODevice::ReadWrite));
    const QByteArray all = file.readAll();
    file.resize(0);
    file.seek(0);
    file.write(all.first(keep < 0 ? all.size() + keep : keep) + tail);
    file.close();
    rig.clock.pass(Hour + Minute);
    rig.start();
    QCOMPARE(rig.rang, QStringList{u"2026-03-10 07:01:00"_s}); // nothing is lost
    QCOMPARE(rig.data().alarms[0].label, u"Wake up"_s);
    QCOMPARE(QDir(rig.folder.path() + u"/data"_s).entryList({u"clock.json.broken-*"_s}).size(), 1);
    QVERIFY(rig.data().notices.isEmpty());
    rig.keeper->stop({});
    rig.kill();
    rig.start();
    QCOMPARE(rig.rang.size(), 1);
}

void TestClock::damagedBoth()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.clock.pass(2 * Day + 20 * Minute); // the copy is of today, 00:00 or later
    const auto had = rig.rang.size();
    rig.kill();
    for (const QString &name : {rig.file(), QString(rig.file() + u".twin"_s)})
        QVERIFY(Disk::write(name, "{\"version"));
    rig.start();
    QCOMPARE(rig.data().alarms.size(), 1);
    QCOMPARE(rig.data().notices[0].kind, u"recovered"_s);
    QCoreApplication::processEvents();
    QVERIFY(rig.missed.contains(u"recovered"_s));
    QCOMPARE(rig.rang.size(), had);
    rig.clock.pass(Day);
    QCOMPARE(rig.rang.size(), had + 1);
}

void TestClock::damagedAll()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    rig.kill();
    QDir(rig.folder.path() + u"/data/backups"_s).removeRecursively();
    for (const QString &name : {rig.file(), QString(rig.file() + u".twin"_s)})
        QVERIFY(Disk::write(name, "rubbish"));
    rig.start();
    QCOMPARE(rig.data().alarms.size(), 0);
    QCOMPARE(rig.data().notices[0].kind, u"reset"_s);
    QCOMPARE(QDir(rig.folder.path() + u"/data"_s).entryList({u"*.broken-*"_s}).size(), 2); // to look into
    QVERIFY(!rig.add(alarm(u"08:00"_s)).isEmpty());
}

void TestClock::copies()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    const QDir folder(rig.folder.path() + u"/data/backups"_s);
    QCOMPARE(folder.entryList(QDir::Files), QStringList{u"2026-03-10.json"_s});
    rig.clock.pass(20 * Day); // no window, no change by the person: the ring of each day makes it
    const QStringList all = folder.entryList(QDir::Files, QDir::Name);
    QCOMPARE(all.size(), Keeper::Copies);
    QCOMPARE(all.last(), u"2026-03-29.json"_s);
}

void TestClock::copyAfterItRang()
{
    // the copy is of before it rang, once and daily, and with a timer
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s));
    rig.add(alarm(u"07:01"_s, Daily));
    rig.timer(Hour);
    QFile::remove(rig.folder.path() + u"/data/backups/2026-03-10.json"_s);
    rig.keeper->stopwatch(u"start"_s);
    rig.clock.pass(3 * Hour);
    QCOMPARE(rig.rang.size(), 3);
    rig.kill();
    for (const QString &name : {rig.file(), QString(rig.file() + u".twin"_s)})
        QVERIFY(QFile::remove(name));
    rig.start();
    QCOMPARE(rig.rang.size(), 3);
    QCOMPARE(rig.data().notices.size(), 1);
    QVERIFY(!rig.data().alarms[0].on);
    QCOMPARE(rig.data().timers[0].state, u"idle"_s);
    QCOMPARE(rig.next(1), u"2026-03-11 07:01"_s);
}

namespace
{
// The files can't grow beyond this: writing fails as on a full disk.
struct Full {
    Full()
    {
        std::signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &old);
        rlimit none{100, old.rlim_max};
        setrlimit(RLIMIT_FSIZE, &none);
    }
    ~Full() { setrlimit(RLIMIT_FSIZE, &old); }
    rlimit old;
};
}

void TestClock::fullDisk()
{
    Rig rig(u"2026-03-10 06:00"_s);
    const QString id = rig.add(alarm(u"07:00"_s, Daily));
    QFile file(rig.file());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray before = file.readAll();
    file.close();
    bool said = false, same = false;
    qsizetype alarms = 0;
    {
        Full full;
        const QString other = rig.add(alarm(u"08:00"_s));
        said = other.isEmpty() && !rig.keeper->problem().isEmpty(); // it doesn't say yes
        rig.keeper->removeAlarm(id);
        said = said && !rig.keeper->problem().isEmpty();
        alarms = rig.data().alarms.size();
        QFile now(rig.file());
        same = now.open(QIODevice::ReadOnly) && now.readAll() == before;
    }
    QVERIFY(said);
    QVERIFY(same);
    QCOMPARE(alarms, 1);
    QVERIFY(!rig.add(alarm(u"08:00"_s)).isEmpty());
    QVERIFY(rig.keeper->problem().isEmpty());
}

void TestClock::fullDiskWhileItRings()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    qsizetype rang = 0, left = 1;
    int wakes = 0;
    {
        Full full;
        rig.clock.pass(Hour);
        rang = rig.rang.size();
        rig.keeper->stop({});
        left = rig.data().rings.size();
        wakes = rig.clock.wakes;
        rig.clock.pass(10 * Minute);
        wakes = rig.clock.wakes - wakes;
    }
    QCOMPARE(rang, 1); // it rings, and stops, all the same
    QCOMPARE(left, 0);
    QCOMPARE(wakes, 20); // it tries again each half minute
    rig.clock.pass(30 * Second); // there is room again
    rig.kill();
    rig.start();
    QCOMPARE(rig.rang.size(), 1);
    wakes = rig.clock.wakes;
    rig.clock.pass(10 * Hour);
    QCOMPARE(rig.clock.wakes, wakes);
}

void TestClock::private_()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    for (const QString &name : {rig.file(), QString(rig.file() + u".twin"_s), QString(rig.folder.path() + u"/data/backups/2026-03-10.json"_s)})
        QCOMPARE(QFile::permissions(name) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());
}

void TestClock::exportImport()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, {1, 5}, u"Gym"_s));
    rig.add(alarm(u"08:00"_s));
    rig.keeper->setTimer({{u"length"_s, 5 * Minute}, {u"label"_s, u"Tea"_s}});
    rig.timer(Hour, true); // of the moment, so not for a file
    rig.keeper->setCities({u"Asia/Tokyo"_s, u"Europe/Lisbon"_s, u"Nowhere/Land"_s});
    QCOMPARE(rig.data().cities, (QStringList{u"Asia/Tokyo"_s, u"Europe/Lisbon"_s}));
    const QJsonObject file = QJsonDocument::fromJson(QJsonDocument(rig.keeper->exported()).toJson()).object();
    QVERIFY(!QJsonDocument(file).toJson().contains("\"after\""));

    Rig other(u"2026-03-20 12:00"_s, "Asia/Kolkata");
    other.add(alarm(u"05:00"_s, Daily));
    QCOMPARE(other.keeper->import(file, false), (QJsonObject{{u"alarms"_s, 2}, {u"timers"_s, 1}, {u"cities"_s, 2}}));
    QCOMPARE(other.keeper->import(file, false), (QJsonObject{{u"alarms"_s, 0}, {u"timers"_s, 0}, {u"cities"_s, 0}})); // twice is once
    QCOMPARE(other.data().alarms.size(), 3);
    QCOMPARE(other.next(1), u"2026-03-23 07:00"_s);
    QVERIFY(!other.data().alarms[2].on); // its day is past
    other.clock.pass(Second);
    QCOMPARE(other.rang.size(), 0);
    QCOMPARE(other.data().notices.size(), 0);
    QCOMPARE(other.keeper->import(file, true), (QJsonObject{{u"alarms"_s, 2}, {u"timers"_s, 1}, {u"cities"_s, 2}}));
    QCOMPARE(other.data().alarms.size(), 2);
    QCOMPARE(QDir(other.folder.path() + u"/data/backups"_s).entryList({u"before-import-*"_s}).size(), 1);
}

void TestClock::importRubbish_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::newRow("nothing") << QByteArray();
    QTest::newRow("other") << QByteArray(R"({"tasks": []})");
    QTest::newRow("no list") << QByteArray(R"({"app": "vitro-clock", "alarms": 3})");
    QTest::newRow("no time") << QByteArray(R"({"app": "vitro-clock", "alarms": [{"id": "a", "days": [1]}]})");
    QTest::newRow("id") << QByteArray(R"({"app": "vitro-clock", "alarms": [{"id": "../a", "time": "07:00", "days": [1]}]})");
    QTest::newRow("timer") << QByteArray(R"({"app": "vitro-clock", "alarms": [], "timers": [{"id": "a", "length": 1e300}]})");
    QByteArray many = R"({"app": "vitro-clock", "alarms": [)";
    for (int i = 0; i < 5000; ++i)
        many += QByteArray(i ? "," : "") + R"({"id":"a)" + QByteArray::number(i) + R"(","time":"07:00","days":[1]})";
    QTest::newRow("too many") << many + "]}";
}

void TestClock::importRubbish()
{
    QFETCH(QByteArray, json);
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily));
    QVERIFY(rig.keeper->import(QJsonDocument::fromJson(json).object(), true).contains(u"problem"_s));
    QCOMPARE(rig.data().alarms.size(), 1);
}

void TestClock::rubbishFields()
{
    Rig rig(u"2026-03-10 06:00"_s);
    for (const QString &time : {QString(), u"25:00"_s, u"7"_s, u"07:00:00"_s, u"aa:bb"_s}) {
        QVERIFY(rig.add(alarm(time)).isEmpty());
        QVERIFY(!rig.keeper->problem().isEmpty());
    }
    QVERIFY(rig.keeper->setTimer({{u"length"_s, 0}}).isEmpty());
    QVERIFY(rig.keeper->setTimer({{u"length"_s, 400'000'000}}).isEmpty());
    rig.add({{u"time"_s, u"07:00"_s}, {u"days"_s, QJsonArray{0, 1, 1, 9, u"x"_s}}, {u"sound"_s, u"/etc/passwd"_s}, {u"label"_s, QString(u"a\nb "_s + QString(500, u'x'))}});
    QCOMPARE(rig.data().alarms[0].days, QList<int>{1});
    QCOMPARE(rig.data().alarms[0].sound, u"dawn"_s);
    QCOMPARE(rig.data().alarms[0].label.size(), 200);
    rig.keeper->stop(u"nothing"_s);
    rig.keeper->snooze(u"nothing"_s);
    rig.keeper->startTimer(u"nothing"_s);
    QVERIFY(!rig.keeper->problem().isEmpty());
}

void TestClock::neverPolls()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.clock.pass(30 * Day);
    QCOMPARE(rig.clock.wakes, 0); // nothing to do is nothing done
    rig.add(alarm(u"07:00"_s, {1}));
    rig.keeper->stopwatch(u"start"_s);
    rig.timer(10 * Hour);
    rig.keeper->pauseTimer(rig.data().timers[0].id);
    rig.clock.pass(28 * Day);
    QCOMPARE(rig.clock.wakes, 8); // four Mondays: the start and the end of the ring
}

void TestClock::nextWake()
{
    Rig rig(u"2026-03-10 06:00"_s);
    QCOMPARE(rig.keeper->nextWake(), 0);
    rig.add(alarm(u"07:00"_s));
    QCOMPARE(rig.keeper->nextWake(), rig.clock.at(u"2026-03-10 07:00"_s));
    const QString id = rig.timer(30 * Minute);
    QCOMPARE(rig.keeper->nextWake(), rig.clock.at(u"2026-03-10 06:30"_s));
    rig.keeper->pauseTimer(id);
    rig.clock.pass(Hour);
    rig.keeper->snooze({});
    QCOMPARE(rig.keeper->nextWake(), rig.clock.at(u"2026-03-10 07:10"_s));
}

void TestClock::sounds()
{
    for (const QString &name : Keeper::Sounds) {
        const std::vector<qint16> wave = Sound::render(name);
        QVERIFY(wave.size() > Sound::Rate && wave.size() < 6 * Sound::Rate);
        const auto loud = [&](size_t i) { return std::abs(int(wave[i])); };
        int most = 0, jump = 0;
        for (size_t i = 0; i < wave.size(); ++i) {
            most = std::max(most, loud(i));
            if (i)
                jump = std::max(jump, std::abs(wave[i] - wave[i - 1]));
        }
        QVERIFY2(most > 20000, qPrintable(name));
        QVERIFY2(jump < 16000, qPrintable(name)); // a click
        QVERIFY(loud(0) < 200 && loud(wave.size() - 1) < 200); // it is repeated
    }
}

void TestClock::assistant()
{
    Rig rig(u"2026-03-10 06:00"_s);
    rig.add(alarm(u"07:00"_s, Daily, u"Wake up"_s));
    const auto ask = [&](const QString &method, const QJsonObject &params = {}) { return Mcp::answer({{u"jsonrpc"_s, u"2.0"_s}, {u"id"_s, 1}, {u"method"_s, method}, {u"params"_s, params}}, [&] { return rig.keeper->state(); }); };
    QCOMPARE(ask(u"initialize"_s, {{u"protocolVersion"_s, u"2025-06-18"_s}})["result"_L1]["protocolVersion"_L1].toString(), u"2025-06-18"_s);
    const QJsonArray tools = ask(u"tools/list"_s)["result"_L1]["tools"_L1].toArray();
    QCOMPARE(tools.size(), 3);
    for (const auto &tool : tools) {
        QVERIFY(tool["annotations"_L1]["readOnlyHint"_L1].toBool());
        const QJsonObject said = ask(u"tools/call"_s, {{u"name"_s, tool["name"_L1]}});
        QVERIFY(!said["result"_L1]["isError"_L1].toBool());
        QVERIFY(QJsonDocument::fromJson(said["result"_L1]["content"_L1][0]["text"_L1].toString().toUtf8()).isObject());
    }
    QVERIFY(ask(u"tools/call"_s, {{u"name"_s, u"set_alarm"_s}}).contains(u"error"_s));
    QVERIFY(Mcp::answer({{u"jsonrpc"_s, u"2.0"_s}, {u"method"_s, u"notifications/initialized"_s}}, [] { return QJsonObject(); }).isEmpty());
}

QTEST_GUILESS_MAIN(TestClock)
#include "tst_clock.moc"
