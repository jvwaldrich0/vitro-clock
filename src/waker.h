// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QProcess>

// Wakes the computer from sleep. A program of a usual user may not, but its systemd may (since 254, where the person
// sits at the computer), so a timer there does it. It also starts this service, if that isn't there at the time.
class Waker : public QObject
{
    Q_OBJECT

public:
    explicit Waker(QObject *parent = nullptr);
    bool able() const { return m_able; } // as far as systemd goes: the computer and its firmware have a say too
    void set(qint64 wall); // ms; 0 is never

Q_SIGNALS:
    void ableChanged();

private:
    void next();
    bool m_ours = false, m_able = false;
    qint64 m_wanted = 0, m_set = -1; // seconds
    QProcess m_run;
};
