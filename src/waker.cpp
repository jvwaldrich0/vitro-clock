// SPDX-License-Identifier: GPL-3.0-or-later
#include "waker.h"

#include <QFile>
#include <linux/capability.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Waker::Waker(QObject *parent)
    : QObject(parent)
{
    // only when systemd started it: a test, or a second one by hand, leaves the timer alone
    m_ours = qgetenv("SYSTEMD_EXEC_PID") == QByteArray::number(getpid());
    if (!m_ours)
        return;
    QFile status(u"/proc/%1/status"_s.arg(getppid()));
    if (status.open(QIODevice::ReadOnly))
        for (const QByteArray &line : status.readAll().split('\n'))
            if (line.startsWith("CapEff:"))
                m_able = line.mid(7).trimmed().toULongLong(nullptr, 16) >> CAP_WAKE_ALARM & 1;
    connect(&m_run, &QProcess::finished, this, [this](int code, QProcess::ExitStatus how) {
        const bool ok = how == QProcess::NormalExit && code == 0;
        if (!ok)
            qWarning("The timer that wakes the computer couldn't be set: %s", m_run.readAllStandardError().trimmed().constData());
        if (ok != m_able && m_set > 0) {
            m_able = ok;
            Q_EMIT ableChanged();
        }
        next();
    });
}

void Waker::set(qint64 wall)
{
    m_wanted = wall / 1000;
    next();
}

void Waker::next()
{
    if (!m_ours || m_run.state() != QProcess::NotRunning || m_wanted == m_set)
        return;
    m_set = m_wanted;
    QString what = u"systemctl --user stop vitro-clock.timer 2> /dev/null; "_s;
    if (m_set > 0)
        what += u"exec systemd-run --user --quiet --unit=vitro-clock --on-calendar=@%1 --timer-property=WakeSystem=yes --timer-property=AccuracySec=1us --timer-property=RemainAfterElapse=no"_s.arg(m_set);
    else
        what += u"exit 0"_s;
    m_run.start(u"/bin/sh"_s, {u"-c"_s, what});
}
