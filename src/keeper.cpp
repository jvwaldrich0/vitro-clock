// SPDX-License-Identifier: GPL-3.0-or-later
#include "keeper.h"
#include "disk.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSet>
#include <QUuid>

using namespace Qt::StringLiterals;

const QStringList Keeper::Sounds{u"dawn"_s, u"bell"_s, u"marimba"_s, u"beep"_s};

namespace
{
constexpr int MostAlarms = 200, MostTimers = 100, MostLaps = 999, MostCities = 50, MostNotices = 20;
constexpr qint64 Longest = 359'999'000; // 99:59:59

QString newId()
{
    return QUuid::createUuid().toString(QUuid::Id128).left(12);
}

bool goodId(const QString &id)
{
    return !id.isEmpty() && id.size() <= 40 && std::all_of(id.begin(), id.end(), [](QChar c) { return c.unicode() < 128 && (c.isLetterOrNumber() || c == u'-'); });
}

QString label(const QJsonValue &value)
{
    return value.toString().simplified().left(200);
}

QString sound(const QJsonValue &value)
{
    return Keeper::Sounds.contains(value.toString()) ? value.toString() : Keeper::Sounds.first();
}

QTime hour(const QString &text)
{
    return QTime::fromString(text, u"HH:mm"_s);
}

QList<int> days(const QJsonValue &value)
{
    QSet<int> set;
    const QJsonArray all = value.toArray();
    for (const auto &day : all)
        if (day.toInt() >= 1 && day.toInt() <= 7)
            set << day.toInt();
    QList<int> out(set.begin(), set.end());
    std::sort(out.begin(), out.end());
    return out;
}

qint64 ms(const QJsonValue &value)
{
    return value.toInteger(qint64(value.toDouble()));
}

QJsonObject toJson(const Alarm &a)
{
    return {{u"id"_s, a.id}, {u"label"_s, a.label}, {u"sound"_s, a.sound}, {u"time"_s, a.time}, {u"days"_s, [&] { QJsonArray out; for (int day : a.days) out << day; return out; }()},
            {u"date"_s, a.date}, {u"on"_s, a.on}, {u"after"_s, a.after}, {u"rang"_s, a.rang}, {u"lost"_s, a.lost}};
}

QJsonObject toJson(const Countdown &t)
{
    QJsonObject out{{u"id"_s, t.id}, {u"label"_s, t.label}, {u"sound"_s, t.sound}, {u"length"_s, t.length}, {u"total"_s, t.total}, {u"state"_s, t.state}, {u"end"_s, t.end}, {u"left"_s, t.left}, {u"once"_s, t.once}};
    if (!t.phase.isEmpty())
        out.insert(u"pomodoro"_s, QJsonObject{{u"phase"_s, t.phase}, {u"round"_s, t.round}, {u"work"_s, t.work}, {u"break"_s, t.rest}, {u"longBreak"_s, t.longRest}, {u"every"_s, t.every}});
    return out;
}

QJsonObject toJson(const Ring &r)
{
    return {{u"id"_s, r.id}, {u"kind"_s, r.kind}, {u"label"_s, r.label}, {u"sound"_s, r.sound}, {u"due"_s, r.due}, {u"until"_s, r.until}, {u"snoozed"_s, r.snoozed}};
}

QJsonObject toJson(const Watch &w)
{
    return {{u"running"_s, w.running}, {u"start"_s, w.start}, {u"sum"_s, w.sum}, {u"laps"_s, [&] { QJsonArray out; for (qint64 lap : w.laps) out << lap; return out; }()}};
}

QJsonObject toJson(const Notice &n)
{
    return {{u"id"_s, n.id}, {u"kind"_s, n.kind}, {u"label"_s, n.label}, {u"at"_s, n.at}};
}

template<typename T>
QJsonArray list(const QList<T> &all)
{
    QJsonArray out;
    for (const T &one : all)
        out << toJson(one);
    return out;
}

bool read(const QJsonObject &from, Alarm &a)
{
    a = {from.value("id"_L1).toString(), label(from.value("label"_L1)), sound(from.value("sound"_L1)), from.value("time"_L1).toString(), days(from.value("days"_L1)), from.value("date"_L1).toString(),
         from.value("on"_L1).toBool(true), ms(from.value("after"_L1)), from.value("rang"_L1).toString(), from.value("lost"_L1).toBool()};
    return goodId(a.id) && hour(a.time).isValid() && (!a.days.isEmpty() || QDate::fromString(a.date, Qt::ISODate).isValid());
}

bool read(const QJsonObject &from, Countdown &t)
{
    t = {from.value("id"_L1).toString(), label(from.value("label"_L1)), sound(from.value("sound"_L1)), ms(from.value("length"_L1)), ms(from.value("total"_L1)), from.value("state"_L1).toString(),
         ms(from.value("end"_L1)), ms(from.value("left"_L1)), from.value("once"_L1).toBool()};
    if (const QJsonObject p = from.value("pomodoro"_L1).toObject(); !p.isEmpty()) {
        t.phase = p.value("phase"_L1).toString();
        t.round = qMax(1, p.value("round"_L1).toInt(1));
        t.work = qBound(1, p.value("work"_L1).toInt(25), 600);
        t.rest = qBound(1, p.value("break"_L1).toInt(5), 600);
        t.longRest = qBound(1, p.value("longBreak"_L1).toInt(15), 600);
        t.every = qBound(1, p.value("every"_L1).toInt(4), 100);
        if (!QStringList{u"work"_s, u"break"_s, u"longBreak"_s}.contains(t.phase))
            return false;
    }
    return goodId(t.id) && t.length >= 1000 && t.length <= Longest && QStringList{u"idle"_s, u"running"_s, u"paused"_s}.contains(t.state);
}

bool read(const QJsonObject &from, Ring &r)
{
    r = {from.value("id"_L1).toString(), from.value("kind"_L1).toString(), label(from.value("label"_L1)), sound(from.value("sound"_L1)), ms(from.value("due"_L1)), ms(from.value("until"_L1)), from.value("snoozed"_L1).toBool()};
    return goodId(r.id) && (r.kind == "alarm"_L1 || r.kind == "timer"_L1);
}

bool read(const QJsonObject &from, Notice &n)
{
    n = {from.value("id"_L1).toString(), from.value("kind"_L1).toString(), label(from.value("label"_L1)), ms(from.value("at"_L1))};
    return !n.kind.isEmpty();
}

template<typename T>
bool readAll(const QJsonValue &from, QList<T> &to)
{
    if (!from.isArray())
        return false;
    const QJsonArray all = from.toArray();
    for (const auto &one : all)
        if (!read(one.toObject(), to.emplaceBack()))
            return false;
    return true;
}

template<typename T>
T *find(QList<T> &all, const QString &id)
{
    const auto it = std::find_if(all.begin(), all.end(), [&](const T &one) { return one.id == id; });
    return it == all.end() ? nullptr : &*it;
}

QStringList zones(const QJsonValue &value)
{
    QStringList out;
    const QJsonArray all = value.toArray();
    for (const auto &one : all)
        if (const QString id = one.toString(); !out.contains(id) && out.size() < MostCities && QTimeZone::isTimeZoneIdAvailable(id.toUtf8()))
            out << id;
    return out;
}
}

Keeper::Keeper(Clock *clock, const QString &file, QObject *parent)
    : QObject(parent)
    , m_clock(clock)
    , m_file(file)
    , m_zone(clock->zone())
    , m_offset(clock->wall() - clock->boot())
{
    connect(clock, &Clock::woke, this, &Keeper::look);
}

void Keeper::start()
{
    if (!m_file.isEmpty())
        load();
    look();
    backup();
}

// ---- When

QDate Keeper::today() const
{
    return QDateTime::fromMSecsSinceEpoch(m_clock->wall(), m_clock->zone()).date();
}

Keeper::Due Keeper::due(const Alarm &alarm, const QDate &day, const QTimeZone &zone)
{
    if (alarm.days.isEmpty() ? day.toString(Qt::ISODate) != alarm.date : !alarm.days.contains(day.dayOfWeek()))
        return {};
    // Summer time: an hour that is skipped is an hour later on the clock, which is the same moment as if nothing had been
    // skipped, and of an hour that comes twice it is the first one.
    const QDateTime when(day, hour(alarm.time), zone, QDateTime::TransitionResolution::RelativeToBefore);
    const QString key = day.toString(Qt::ISODate) + u'T' + alarm.time;
    // a whole day can be skipped too, where the date line moved
    if (!when.isValid() || when.date() != day || key == alarm.rang)
        return {};
    return {when.toMSecsSinceEpoch(), key};
}

qint64 Keeper::next(const Alarm &alarm) const
{
    if (!alarm.on)
        return 0;
    const qint64 from = qMax(m_clock->wall(), alarm.after);
    if (alarm.days.isEmpty()) {
        const Due one = due(alarm, QDate::fromString(alarm.date, Qt::ISODate));
        return one.at > from ? one.at : 0;
    }
    const QDate first = today().addDays(-1);
    for (int i = 0; i < 17; ++i) // a week, the next one if it was skipped, and the day before for the date line
        if (const Due one = due(alarm, first.addDays(i)); one.at > from)
            return one.at;
    return 0;
}

qint64 Keeper::nextWake() const
{
    qint64 first = 0;
    const auto take = [&](qint64 at) {
        if (at > 0 && (!first || at < first))
            first = at;
    };
    for (const Alarm &alarm : m.alarms)
        take(next(alarm));
    for (const Countdown &timer : m.timers)
        if (timer.state == "running"_L1 && timer.phase.isEmpty()) // nobody works while the computer sleeps
            take(timer.end + m_offset);
    for (const Ring &ring : m.rings)
        if (ring.snoozed)
            take(ring.until + m_offset);
    return first;
}

// The computer is in another time zone. What was to ring next may be past there, before the alarm was even set: that is told too.
void Keeper::travelled()
{
    const QTimeZone old = std::exchange(m_zone, m_clock->zone());
    for (Alarm &alarm : m.alarms) {
        const QDate first = alarm.days.isEmpty() ? QDate::fromString(alarm.date, Qt::ISODate) : QDateTime::fromMSecsSinceEpoch(alarm.after, old).date();
        for (int i = 0; alarm.on && i < (alarm.days.isEmpty() ? 1 : 16); ++i) {
            if (due(alarm, first.addDays(i), old).at <= alarm.after)
                continue;
            if (const Due now = due(alarm, first.addDays(i)); now.at && now.at <= alarm.after)
                alarm.after = now.at - 1;
            break;
        }
    }
}

void Keeper::look()
{
    const qint64 wall = m_clock->wall(), boot = m_clock->boot();
    bool touched = false, passed = false;
    if (const qint64 offset = wall - boot; qAbs(offset - m_offset) > 500) { // the clock was set
        m_offset = offset;
        touched = true;
        m.notices.removeIf([&](const Notice &notice) { return notice.kind == "missed"_L1 && notice.at > wall; }); // it was set back: that is ahead again
    }
    if (m_zone != m_clock->zone()) {
        travelled();
        touched = true;
    }
    QList<QStringList> phases;

    for (Alarm &alarm : m.alarms) {
        if (alarm.after > wall) { // the clock was set back: what was only missed is ahead again
            alarm.after = wall;
            touched = true;
        }
        if (alarm.lost && due(alarm, QDate::fromString(alarm.date, Qt::ISODate)).at > wall) {
            alarm.on = true;
            alarm.lost = false;
            touched = true;
        }
        if (!alarm.on)
            continue;
        Due late;
        if (alarm.days.isEmpty()) {
            late = due(alarm, QDate::fromString(alarm.date, Qt::ISODate));
        } else {
            // the last one that is past; those before it aren't worth a word
            const QDate last = today().addDays(1);
            for (int i = 0; i < 17 && !(late.at && late.at <= wall); ++i)
                late = due(alarm, last.addDays(-i));
        }
        if (!late.at || late.at > wall)
            continue;
        if (late.at <= alarm.after) {
            if (alarm.days.isEmpty()) { // from a copy of before it rang
                alarm.on = false;
                touched = true;
            }
            continue;
        }
        passed = true;
        alarm.after = late.at;
        const bool rings = wall - late.at <= Late;
        if (alarm.days.isEmpty()) {
            alarm.on = false;
            alarm.lost = !rings;
        }
        if (rings) {
            alarm.rang = late.key;
            ring({alarm.id, u"alarm"_s, alarm.label, alarm.sound, late.at, boot + Lasts, false});
        } else {
            notice(alarm.id, u"missed"_s, alarm.label, late.at);
        }
    }

    for (Ring &one : m.rings) {
        if (one.until > boot)
            continue;
        passed = true;
        if (one.snoozed && boot - one.until <= Late) {
            one.snoozed = false;
            one.until = boot + Lasts;
            continue;
        }
        notice(one.id, one.snoozed ? u"missed"_s : u"unanswered"_s, one.label, one.due);
        one.until = -1;
    }
    QStringList ended;
    for (const Ring &one : std::as_const(m.rings))
        if (one.until < 0)
            ended << one.id;

    for (Countdown &timer : m.timers) {
        if (timer.state != "running"_L1 || timer.end > boot)
            continue;
        passed = true;
        if (!timer.phase.isEmpty()) {
            const QString was = timer.phase;
            // a phase that ended while the computer slept doesn't take the next one with it
            advance(timer, boot - timer.end < 2000 ? timer.end : boot);
            phases << QStringList{was, timer.phase, QString::number(timer.length / 60'000)};
            continue;
        }
        timer.state = u"idle"_s;
        timer.total = timer.length;
        const qint64 at = timer.end + m_offset;
        if (boot - timer.end <= Late) {
            ring({timer.id, u"timer"_s, timer.label, timer.sound, at, boot + Lasts, false});
        } else {
            notice(timer.id, u"missed"_s, timer.label, at);
            ended << timer.id;
        }
    }
    for (const QString &id : std::as_const(ended))
        over(id);

    // on the disk first: after a crash it is known to ring already, and goes on instead of starting again
    if (touched || passed || (m_retry && boot >= m_retry))
        save();
    after();
    for (const QStringList &phase : std::as_const(phases))
        Q_EMIT phaseEnded(phase[0], phase[1], phase[2].toInt());
    if (passed)
        backup();
}

void Keeper::ring(const Ring &ring)
{
    m.rings.removeIf([&](const Ring &one) { return one.id == ring.id; });
    m.rings << ring;
}

void Keeper::over(const QString &id)
{
    m.rings.removeIf([&](const Ring &one) { return one.id == id; });
    m.timers.removeIf([&](const Countdown &timer) { return timer.id == id && timer.once && timer.state == "idle"_L1; });
}

void Keeper::notice(const QString &id, const QString &kind, const QString &label, qint64 at)
{
    const Notice one{id, kind, label, at};
    m.notices.removeIf([&](const Notice &old) { return !id.isEmpty() && old.id == id; }); // the last one says enough
    m.notices.prepend(one);
    m.notices.resize(qMin<qsizetype>(m.notices.size(), MostNotices));
    QMetaObject::invokeMethod(this, [this, one] { Q_EMIT noticed(one); }, Qt::QueuedConnection);
}

void Keeper::advance(Countdown &timer, qint64 from)
{
    if (timer.phase == "work"_L1) {
        timer.phase = timer.round % timer.every ? u"break"_s : u"longBreak"_s;
    } else {
        ++timer.round;
        timer.phase = u"work"_s;
    }
    timer.length = timer.total = 60'000 * (timer.phase == "work"_L1 ? timer.work : timer.phase == "break"_L1 ? timer.rest : timer.longRest);
    timer.state = u"running"_s;
    timer.end = from + timer.length;
}

void Keeper::after()
{
    qint64 wall = 0, boot = m_retry;
    const auto first = [](qint64 &to, qint64 at) {
        if (at > 0 && (!to || at < to))
            to = at;
    };
    for (const Alarm &alarm : std::as_const(m.alarms))
        first(wall, next(alarm));
    for (const Countdown &timer : std::as_const(m.timers))
        if (timer.state == "running"_L1)
            first(boot, timer.end);
    for (const Ring &ring : std::as_const(m.rings))
        first(boot, ring.until);
    m_clock->wake(wall, boot);
    Q_EMIT changed();
}

// ---- The file

QJsonObject Keeper::pack(const Data &data)
{
    return {{u"version"_s, 1}, {u"alarms"_s, list(data.alarms)}, {u"timers"_s, list(data.timers)}, {u"rings"_s, list(data.rings)}, {u"stopwatch"_s, toJson(data.watch)}, {u"cities"_s, QJsonArray::fromStringList(data.cities)},
            {u"notices"_s, list(data.notices)}, {u"settings"_s, QJsonObject{{u"snooze"_s, data.snooze}, {u"wake"_s, data.wake}}}};
}

bool Keeper::unpack(const QJsonObject &from, Data &data)
{
    data = {};
    if (from.value("version"_L1).toInt() < 1 || !readAll(from.value("alarms"_L1), data.alarms) || !readAll(from.value("timers"_L1), data.timers) || !readAll(from.value("rings"_L1), data.rings) || !readAll(from.value("notices"_L1), data.notices))
        return false;
    const QJsonObject watch = from.value("stopwatch"_L1).toObject(), settings = from.value("settings"_L1).toObject();
    data.watch = {watch.value("running"_L1).toBool(), ms(watch.value("start"_L1)), ms(watch.value("sum"_L1)), {}};
    const QJsonArray laps = watch.value("laps"_L1).toArray();
    for (const auto &lap : laps)
        data.watch.laps << ms(lap);
    data.cities = zones(from.value("cities"_L1));
    data.snooze = qBound(1, settings.value("snooze"_L1).toInt(10), 60);
    data.wake = settings.value("wake"_L1).toBool(true);
    return true;
}

void Keeper::load()
{
    // The file, its twin, then the copies of the days before. The twin is written after the file, so one of the two is always whole.
    QStringList from{m_file, m_file + u".twin"_s};
    const QDir copies(QFileInfo(m_file).absolutePath() + u"/backups"_s);
    const QStringList names = copies.entryList({u"[0-9]*.json"_s}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QString &name : names)
        from << copies.filePath(name);
    bool any = false;
    int used = -1;
    QJsonObject all;
    for (int i = 0; i < from.size() && used < 0; ++i) {
        QFile file(from[i]);
        if (!file.exists())
            continue;
        any = true;
        if (!file.open(QIODevice::ReadOnly))
            continue;
        all = QJsonDocument::fromJson(file.readAll()).object();
        if (unpack(all, m))
            used = i;
    }
    if (!any)
        return;
    // never write over what can't be read
    const QString stamp = u".broken-"_s + QString::number(m_clock->wall() / 1000);
    for (int i = 0; i < 2 && used != 0; ++i)
        if (i != used && QFile::exists(from[i])) {
            qWarning("%s can't be read, it is now %s", qPrintable(from[i]), qPrintable(from[i] + stamp));
            QFile::rename(from[i], from[i] + stamp);
        }
    if (used < 0) {
        m = {};
        notice({}, u"reset"_s, {}, m_clock->wall());
        save();
        return;
    }
    // shortcut: after a restart of the computer only its clock tells how long it was off, so timers are wrong by as much as
    // that clock is; worth more when timers of many hours matter with a clock that is wrong at start
    if (all.value("boot"_L1).toString() != m_clock->bootId()) {
        const qint64 shift = ms(all.value("offset"_L1)) - m_offset;
        for (Countdown &timer : m.timers)
            timer.end += shift;
        for (Ring &ring : m.rings)
            ring.until += shift;
        m.watch.start += shift;
    }
    if (const QTimeZone old(all.value("zone"_L1).toString().toUtf8()); old.isValid())
        m_zone = old; // so that it is noticed when this isn't it any more
    // more than there can be: written on another clock, or by hand
    const qint64 boot = m_clock->boot();
    for (Countdown &timer : m.timers)
        timer.end = qMin(timer.end, boot + Longest);
    for (Ring &ring : m.rings)
        ring.until = qMin(ring.until, boot + (ring.snoozed ? 60 * 60'000 : Lasts));
    m.watch.start = qMin(m.watch.start, boot);
    if (used > 1) { // the twin is the same, but a copy is of another time: what came since then may have rung already
        for (Alarm &alarm : m.alarms)
            alarm.after = qMax(alarm.after, m_clock->wall() - Late);
        for (Countdown &timer : m.timers)
            if (timer.state == "running"_L1 && boot - timer.end > Late)
                timer.state = u"idle"_s;
        m.rings.clear();
        notice({}, u"recovered"_s, {}, QFileInfo(from[used]).lastModified().toMSecsSinceEpoch());
    }
    if (used > 0)
        save();
}

bool Keeper::save()
{
    m_offset = m_clock->wall() - m_clock->boot();
    if (m_file.isEmpty())
        return true;
    QJsonObject all = pack(m);
    all.insert(u"boot"_s, m_clock->bootId());
    all.insert(u"offset"_s, m_offset);
    all.insert(u"zone"_s, QString::fromUtf8(m_zone.id()));
    const QByteArray bytes = QJsonDocument(all).toJson(QJsonDocument::Compact);
    QString why;
    const bool ok = Disk::write(m_file, bytes, &why);
    if (ok)
        Disk::write(m_file + u".twin"_s, bytes);
    else
        qWarning("%s couldn't be saved: %s", qPrintable(m_file), qPrintable(why));
    m_problem = ok ? QString() : why;
    m_retry = ok ? 0 : m_clock->boot() + 30'000;
    return ok;
}

bool Keeper::change(const std::function<void()> &what)
{
    const Data old = m;
    const qint64 retry = m_retry;
    m_problem.clear();
    what();
    if (!m_problem.isEmpty() || !save()) {
        m = old;
        m_retry = retry;
        return false;
    }
    after();
    backup();
    return true;
}

QString Keeper::problem()
{
    return std::exchange(m_problem, {});
}

void Keeper::backup()
{
    if (m_file.isEmpty() || (m.alarms.isEmpty() && m.timers.isEmpty() && m.cities.isEmpty()))
        return;
    QDir folder(QFileInfo(m_file).absolutePath() + u"/backups"_s);
    const QString path = folder.filePath(today().toString(Qt::ISODate) + u".json"_s);
    if (QFile::exists(path) || !QFile::exists(m_file))
        return;
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly) || !Disk::write(path, file.readAll()))
        return;
    const QStringList names = folder.entryList({u"[0-9]*.json"_s}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QString &old : names.mid(Copies))
        folder.remove(old);
}

QJsonObject Keeper::state() const
{
    QJsonObject out = pack(m);
    QJsonArray alarms;
    for (const Alarm &alarm : m.alarms) {
        QJsonObject one = toJson(alarm);
        one.insert(u"next"_s, next(alarm));
        alarms << one;
    }
    out.insert(u"alarms"_s, alarms);
    out.insert(u"zone"_s, QString::fromUtf8(m_clock->zone().id()));
    return out;
}

// ---- Changes

QString Keeper::setAlarm(const QJsonObject &fields)
{
    QString id = fields.value("id"_L1).toString();
    const bool ok = change([&] {
        if (id.isEmpty())
            id = newId();
        Alarm *alarm = find(m.alarms, id);
        const QTime time = hour(fields.value("time"_L1).toString());
        if (!goodId(id) || !time.isValid())
            return refuse(u"An alarm needs a time, as HH:MM"_s);
        if (!alarm) {
            if (m.alarms.size() >= MostAlarms)
                return refuse(u"There are too many alarms"_s);
            alarm = &m.alarms.emplaceBack();
        }
        *alarm = {id, label(fields.value("label"_L1)), sound(fields.value("sound"_L1)), time.toString(u"HH:mm"_s), days(fields.value("days"_L1)), {}, fields.value("on"_L1).toBool(true), m_clock->wall(), {}, false};
        if (alarm->days.isEmpty())
            for (int i = 0; i < 4; ++i) { // the next time that the clock shows this hour
                alarm->date = today().addDays(i).toString(Qt::ISODate);
                if (due(*alarm, today().addDays(i)).at > alarm->after)
                    break;
            }
        m.rings.removeIf([&](const Ring &ring) { return ring.id == id; });
        std::stable_sort(m.alarms.begin(), m.alarms.end(), [](const Alarm &a, const Alarm &b) { return a.time < b.time; });
    });
    return ok ? id : QString();
}

void Keeper::enableAlarm(const QString &id, bool on)
{
    const Alarm *alarm = find(m.alarms, id);
    if (!alarm)
        return refuse(u"There is no alarm with this id"_s);
    QJsonObject fields = toJson(*alarm);
    fields.insert(u"on"_s, on);
    setAlarm(fields);
}

void Keeper::removeAlarm(const QString &id)
{
    change([&] {
        m.alarms.removeIf([&](const Alarm &alarm) { return alarm.id == id; });
        m.rings.removeIf([&](const Ring &ring) { return ring.id == id; });
    });
}

QString Keeper::setTimer(const QJsonObject &fields)
{
    QString id = fields.value("id"_L1).toString();
    const bool ok = change([&] {
        if (id.isEmpty())
            id = newId();
        const qint64 length = ms(fields.value("length"_L1));
        if (!goodId(id) || length < 1000 || length > Longest)
            return refuse(u"A timer lasts from a second to 99:59:59"_s);
        Countdown *timer = find(m.timers, id);
        if (!timer) {
            if (m.timers.size() >= MostTimers)
                return refuse(u"There are too many timers"_s);
            timer = &m.timers.emplaceBack();
        }
        const Countdown old = *timer;
        *timer = {id, label(fields.value("label"_L1)), sound(fields.value("sound"_L1)), length, length};
        timer->once = fields.value("once"_L1).toBool();
        if (old.length == length && old.phase.isEmpty()) { // another name doesn't touch the time
            timer->state = old.state;
            timer->total = old.total;
            timer->end = old.end;
            timer->left = old.left;
        }
        if (fields.value("start"_L1).toBool() && timer->state != "running"_L1) {
            m.rings.removeIf([&](const Ring &ring) { return ring.id == id; });
            timer->state = u"running"_s;
            timer->end = m_clock->boot() + length;
        }
    });
    return ok ? id : QString();
}

QString Keeper::startPomodoro(const QJsonObject &fields)
{
    QString id;
    const bool ok = change([&] {
        if (m.timers.size() >= MostTimers)
            return refuse(u"There are too many timers"_s);
        QJsonObject from = fields;
        from.insert(u"phase"_s, u"work"_s);
        from.insert(u"round"_s, 1);
        Countdown timer;
        read({{u"pomodoro"_s, from}}, timer); // only for the limits
        timer.id = id = newId();
        timer.once = true;
        timer.state = u"running"_s;
        timer.length = timer.total = timer.work * 60'000;
        timer.end = m_clock->boot() + timer.length;
        m.timers << timer;
    });
    return ok ? id : QString();
}

void Keeper::startTimer(const QString &id)
{
    change([&] {
        Countdown *timer = find(m.timers, id);
        if (!timer)
            return refuse(u"There is no timer with this id"_s);
        if (timer->state == "running"_L1)
            return;
        m.rings.removeIf([&](const Ring &ring) { return ring.id == id; });
        timer->end = m_clock->boot() + (timer->state == "paused"_L1 ? timer->left : timer->length);
        if (timer->state == "idle"_L1)
            timer->total = timer->length;
        timer->state = u"running"_s;
    });
}

void Keeper::pauseTimer(const QString &id)
{
    change([&] {
        Countdown *timer = find(m.timers, id);
        if (!timer || timer->state != "running"_L1)
            return;
        timer->left = qMax<qint64>(1, timer->end - m_clock->boot());
        timer->state = u"paused"_s;
    });
}

void Keeper::resetTimer(const QString &id)
{
    change([&] {
        Countdown *timer = find(m.timers, id);
        if (!timer)
            return;
        timer->state = u"idle"_s;
        timer->total = timer->length;
        over(id); // of the island, or a Pomodoro: there is nothing to go back to
    });
}

void Keeper::addTime(const QString &id, qint64 add)
{
    change([&] {
        Countdown *timer = find(m.timers, id);
        if (!timer || timer->state == "idle"_L1)
            return;
        const qint64 boot = m_clock->boot(), left = timer->state == "running"_L1 ? timer->end - boot : timer->left, then = qBound<qint64>(1000, left + add, Longest);
        timer->total = qMax(then, timer->total + then - left);
        timer->end = boot + then;
        timer->left = then;
    });
}

void Keeper::skipPhase(const QString &id)
{
    change([&] {
        if (Countdown *timer = find(m.timers, id); timer && !timer->phase.isEmpty())
            advance(*timer, m_clock->boot());
    });
}

void Keeper::removeTimer(const QString &id)
{
    change([&] {
        m.timers.removeIf([&](const Countdown &timer) { return timer.id == id; });
        m.rings.removeIf([&](const Ring &ring) { return ring.id == id; });
    });
}

void Keeper::stopwatch(const QString &action)
{
    change([&] {
        Watch &watch = m.watch;
        const qint64 boot = m_clock->boot(), shown = watch.sum + (watch.running ? boot - watch.start : 0);
        if (action == "start"_L1 && !watch.running) {
            watch.running = true;
            watch.start = boot;
        } else if (action == "pause"_L1 && watch.running) {
            watch.running = false;
            watch.sum = shown;
        } else if (action == "lap"_L1 && watch.running) {
            if (watch.laps.size() >= MostLaps)
                return refuse(u"There are too many laps"_s);
            watch.laps << shown;
        } else if (action == "reset"_L1) {
            watch = {};
        }
    });
}

void Keeper::setCities(const QStringList &cities)
{
    change([&] { m.cities = zones(QJsonArray::fromStringList(cities)); });
}

void Keeper::setSettings(const QJsonObject &fields)
{
    change([&] {
        m.snooze = qBound(1, fields.value("snooze"_L1).toInt(m.snooze), 60);
        m.wake = fields.value("wake"_L1).toBool(m.wake);
    });
}

void Keeper::clearNotices()
{
    change([&] { m.notices.clear(); });
}

void Keeper::stop(const QString &id)
{
    QStringList ids;
    for (const Ring &ring : std::as_const(m.rings))
        if (ring.id == id || (id.isEmpty() && !ring.snoozed))
            ids << ring.id;
    if (ids.isEmpty())
        return;
    for (const QString &one : std::as_const(ids))
        over(one);
    save();
    after();
}

void Keeper::snooze(const QString &id)
{
    const qint64 boot = m_clock->boot();
    bool any = false;
    QStringList timers;
    for (Ring &ring : m.rings) {
        if (ring.snoozed || (!id.isEmpty() && ring.id != id))
            continue;
        any = true;
        if (Countdown *timer = ring.kind == "timer"_L1 ? find(m.timers, ring.id) : nullptr) {
            timer->state = u"running"_s;
            timer->total = 60'000;
            timer->end = boot + 60'000;
            timers << ring.id;
        } else {
            ring.snoozed = true;
            ring.until = boot + m.snooze * 60'000;
        }
    }
    if (!any)
        return;
    m.rings.removeIf([&](const Ring &ring) { return timers.contains(ring.id); });
    save();
    after();
}

QJsonObject Keeper::exported() const
{
    QJsonArray alarms, timers;
    for (const Alarm &alarm : m.alarms) {
        QJsonObject one = toJson(alarm);
        for (const auto &key : {"after"_L1, "rang"_L1, "lost"_L1})
            one.remove(key);
        alarms << one;
    }
    for (const Countdown &timer : m.timers)
        if (!timer.once)
            timers << QJsonObject{{u"id"_s, timer.id}, {u"label"_s, timer.label}, {u"sound"_s, timer.sound}, {u"length"_s, timer.length}};
    return {{u"app"_s, u"vitro-clock"_s}, {u"version"_s, 1}, {u"alarms"_s, alarms}, {u"timers"_s, timers}, {u"cities"_s, QJsonArray::fromStringList(m.cities)}};
}

QJsonObject Keeper::import(const QJsonObject &file, bool replace)
{
    if (file.value("app"_L1).toString() != "vitro-clock"_L1 || !file.value("alarms"_L1).isArray())
        return {{u"problem"_s, u"file"_s}};
    // read whole first, so that a bad one changes nothing
    QList<Alarm> alarms;
    QList<Countdown> timers;
    const qint64 wall = m_clock->wall();
    const QJsonArray from = file.value("alarms"_L1).toArray(), more = file.value("timers"_L1).toArray();
    for (const auto &value : from) {
        Alarm &alarm = alarms.emplaceBack();
        if (!read(value.toObject(), alarm))
            return {{u"problem"_s, u"file"_s}};
        alarm.after = wall; // what is past is past
        alarm.rang.clear();
        alarm.lost = false;
        if (alarm.days.isEmpty() && due(alarm, QDate::fromString(alarm.date, Qt::ISODate)).at <= wall)
            alarm.on = false;
    }
    for (const auto &value : more) {
        QJsonObject one = value.toObject();
        one.insert(u"state"_s, u"idle"_s);
        one.remove("pomodoro"_L1);
        Countdown &timer = timers.emplaceBack();
        if (!read(one, timer))
            return {{u"problem"_s, u"file"_s}};
        timer.total = timer.length;
        timer.once = false;
    }
    if (alarms.size() > MostAlarms || timers.size() > MostTimers)
        return {{u"problem"_s, u"file"_s}};
    if (replace && !m_file.isEmpty() && (!m.alarms.isEmpty() || !m.timers.isEmpty())
        && !Disk::write(QFileInfo(m_file).absolutePath() + u"/backups/before-import-"_s + QString::number(wall) + u".json"_s, QJsonDocument(exported()).toJson(), &m_problem))
        return {{u"problem"_s, u"disk"_s}};
    int a = 0, t = 0, c = 0;
    const bool ok = change([&] {
        if (replace) {
            m.alarms.clear();
            m.timers.clear();
            m.cities.clear();
            m.rings.clear();
        }
        for (const Alarm &alarm : std::as_const(alarms))
            if (!find(m.alarms, alarm.id) && m.alarms.size() < MostAlarms) {
                m.alarms << alarm;
                ++a;
            }
        for (const Countdown &timer : std::as_const(timers))
            if (!find(m.timers, timer.id) && m.timers.size() < MostTimers) {
                m.timers << timer;
                ++t;
            }
        std::stable_sort(m.alarms.begin(), m.alarms.end(), [](const Alarm &a, const Alarm &b) { return a.time < b.time; });
        const qsizetype had = m.cities.size();
        m.cities = zones(QJsonArray::fromStringList(m.cities + zones(file.value("cities"_L1))));
        c = m.cities.size() - had;
    });
    if (!ok)
        return {{u"problem"_s, u"disk"_s}};
    return {{u"alarms"_s, a}, {u"timers"_s, t}, {u"cities"_s, c}};
}
