// SPDX-License-Identifier: GPL-3.0-or-later
#include "service.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QJsonDocument>

using namespace Qt::StringLiterals;

namespace
{
QJsonObject object(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

QString text(const QJsonObject &object, QJsonDocument::JsonFormat format = QJsonDocument::Compact)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(format));
}
}

Service::Service(Keeper *keeper, Ringer *ringer, Waker *waker, QObject *parent)
    : QObject(parent)
    , m_keeper(keeper)
    , m_ringer(ringer)
    , m_waker(waker)
{
    connect(keeper, &Keeper::changed, this, &Service::tell);
    connect(waker, &Waker::ableChanged, this, &Service::tell);
    connect(ringer, &Ringer::wanted, this, &Service::Show);
}

bool Service::claim()
{
    auto bus = QDBusConnection::sessionBus();
    // the object first: who starts it over D-Bus calls it as soon as the name is there
    return bus.registerObject(u"/Clock"_s, this, QDBusConnection::ExportScriptableContents) && bus.registerService(QStringLiteral(APP_ID));
}

void Service::tell()
{
    m_waker->set(m_keeper->data().wake ? m_keeper->nextWake() : 0);
    const QString now = State();
    if (now == m_told)
        return;
    m_told = now;
    Q_EMIT Changed();
}

void Service::answer()
{
    if (const QString problem = m_keeper->problem(); !problem.isEmpty() && calledFromDBus())
        sendErrorReply(QStringLiteral(APP_ID) + u".Error"_s, problem);
}

QString Service::State() const
{
    QJsonObject out = m_keeper->state();
    out.insert(u"wake"_s, m_waker->able());
    return text(out);
}

QString Service::SetAlarm(const QString &fields)
{
    const QString id = m_keeper->setAlarm(object(fields));
    answer();
    return id;
}

void Service::EnableAlarm(const QString &id, bool on)
{
    m_keeper->enableAlarm(id, on);
    answer();
}

void Service::RemoveAlarm(const QString &id)
{
    m_keeper->removeAlarm(id);
    answer();
}

QString Service::SetTimer(const QString &fields)
{
    const QString id = m_keeper->setTimer(object(fields));
    answer();
    return id;
}

QString Service::StartPomodoro(const QString &fields)
{
    const QString id = m_keeper->startPomodoro(object(fields));
    answer();
    return id;
}

void Service::StartTimer(const QString &id)
{
    m_keeper->startTimer(id);
    answer();
}

void Service::PauseTimer(const QString &id)
{
    m_keeper->pauseTimer(id);
    answer();
}

void Service::ResetTimer(const QString &id)
{
    m_keeper->resetTimer(id);
    answer();
}

void Service::AddTime(const QString &id, qlonglong ms)
{
    m_keeper->addTime(id, ms);
    answer();
}

void Service::SkipPhase(const QString &id)
{
    m_keeper->skipPhase(id);
    answer();
}

void Service::RemoveTimer(const QString &id)
{
    m_keeper->removeTimer(id);
    answer();
}

void Service::Stopwatch(const QString &action)
{
    m_keeper->stopwatch(action);
    answer();
}

void Service::Stop(const QString &id)
{
    m_keeper->stop(id);
}

void Service::Snooze(const QString &id)
{
    m_keeper->snooze(id);
}

void Service::SetCities(const QStringList &zones)
{
    m_keeper->setCities(zones);
    answer();
}

void Service::SetSettings(const QString &fields)
{
    m_keeper->setSettings(object(fields));
    answer();
}

void Service::ClearNotices()
{
    m_keeper->clearNotices();
    answer();
}

void Service::Preview(const QString &sound)
{
    m_ringer->preview(sound);
}

QString Service::Export() const
{
    return text(m_keeper->exported(), QJsonDocument::Indented);
}

QString Service::Import(const QString &file, bool replace)
{
    const QJsonObject out = m_keeper->import(object(file), replace);
    m_keeper->problem(); // it is in the answer
    return text(out);
}

void Service::Show()
{
    // the bus starts the window when there is none
    const QString window = QStringLiteral(APP_ID) + u".Window"_s;
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(window, u"/Window"_s, window, u"Show"_s));
}
