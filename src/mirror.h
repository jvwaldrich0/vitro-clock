// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <functional>

class QDBusMessage;

// What the service has, as the window sees it. It reads here and changes there, and never waits for an answer.
class Mirror : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed) // see Service::State()
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(int weekStart READ weekStart CONSTANT) // 1 is Monday
    Q_PROPERTY(qreal pace READ pace CONSTANT) // of the animations, as set for the desktop: 0 is none

public:
    explicit Mirror(QObject *parent = nullptr);
    QVariantMap state() const { return m_state; }
    bool ready() const { return !m_state.isEmpty(); }
    int weekStart() const;
    qreal pace() const;

    Q_INVOKABLE double boot() const; // ms, the clock of the timers
    Q_INVOKABLE void act(const QString &method, const QString &what = {}); // one that takes an id or a word
    Q_INVOKABLE void tell(const QString &method, const QVariantMap &fields); // one that takes fields
    Q_INVOKABLE void enable(const QString &alarm, bool on);
    Q_INVOKABLE void addTime(const QString &timer, double ms);
    Q_INVOKABLE void setCities(const QStringList &zones);
    Q_INVOKABLE void clearNotices();

    Q_INVOKABLE QVariantList zones() const; // [{zone, name, symbol}], by name
    Q_INVOKABLE QVariantMap city(const QString &zone, double wall) const; // {name, land, hour, minute, day (-1 is yesterday), ahead (minutes, of here)}

    Q_INVOKABLE void exportTo(const QUrl &file); // the answer is exported()
    Q_INVOKABLE QVariantMap look(const QUrl &file); // what is in it, before bring(): {alarms, timers, cities, problem}
    Q_INVOKABLE void bring(bool replace); // the answer is imported()

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    void changed();
    void failed(const QString &text);
    void exported(const QString &problem);
    void imported(const QVariantMap &what);

private:
    void ask(const QString &method, const QVariantList &arguments, const std::function<void(const QDBusMessage &)> &then = {});
    QVariantMap m_state;
    QString m_text, m_file;
};
