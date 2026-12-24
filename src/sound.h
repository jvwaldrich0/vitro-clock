// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QtTypes>
#include <atomic>
#include <memory>
#include <vector>

// The sounds are computed, so there are no files to lose and nothing to decode.
class Sound
{
public:
    static constexpr int Rate = 48000;
    static std::vector<qint16> render(const QString &name); // once, with the silence until it starts again
    ~Sound() { stop(); }
    void start(const QString &name, bool once = false); // again and again until stop()
    void stop();
    bool playing() const { return m_go && *m_go; }

private:
    std::shared_ptr<std::atomic_bool> m_go;
};
