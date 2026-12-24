// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "keeper.h"
#include "sound.h"

#include <QDBusMessage>
#include <QHash>
#include <QSet>

// What rings is heard and shown: the sound is only made here, whoever shows it.
class Ringer : public QObject
{
    Q_OBJECT

public:
    explicit Ringer(Keeper *keeper, QObject *parent = nullptr);
    void preview(const QString &sound); // once; nothing stops it

Q_SIGNALS:
    void wanted(); // the window: there is nothing else to show it on

private Q_SLOTS:
    void acted(uint number, const QString &action);
    void closed(uint number, uint reason);

private:
    void update();
    void show(const Ring &ring);
    void tell(const QString &title, const QString &text);
    void send(const QString &title, const QString &text, const QStringList &actions, bool urgent, const QString &id);

    Keeper *m_keeper;
    Sound m_sound;
    QHash<QString, uint> m_shown; // the notification of each that rings, 0 until it has one
    QSet<uint> m_told; // the other notifications
    bool m_ringing = false;
};
