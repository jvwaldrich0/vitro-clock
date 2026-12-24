// SPDX-License-Identifier: GPL-3.0-or-later
#include "sound.h"

#include <cmath>
#include <numbers>
#include <pulse/error.h>
#include <pulse/simple.h>
#include <thread>

using namespace Qt::StringLiterals;

namespace
{
struct Note {
    double at, pitch, lasts, loud; // s, Hz, s until it is a third as loud, 0 to 1
};
struct Part {
    double times, loud, lasts; // the pitch of the note, and how it compares with it
};
}

std::vector<qint16> Sound::render(const QString &name)
{
    std::vector<Note> notes;
    std::vector<Part> parts;
    double length = 4;
    if (name == "bell"_L1) {
        parts = {{0.5, 0.35, 1.6}, {1, 1, 1}, {1.19, 0.4, 0.8}, {1.5, 0.3, 0.7}, {2, 0.5, 0.6}, {2.74, 0.3, 0.35}, {4.1, 0.15, 0.2}};
        notes = {{0, 587.3, 0.9, 0.5}, {1.5, 587.3, 0.9, 0.5}};
        length = 3;
    } else if (name == "marimba"_L1) {
        parts = {{1, 1, 1}, {3.93, 0.3, 0.3}, {9.2, 0.08, 0.12}};
        const double tune[] = {523.3, 659.3, 784, 1046.5, 784, 659.3, 880, 1046.5};
        for (int i = 0; i < 8; ++i)
            notes.push_back({i * 0.19, tune[i], 0.17, 0.55});
        length = 2.6;
    } else if (name == "beep"_L1) {
        parts = {{1, 1, 1}, {3, 0.25, 1}};
        for (int i = 0; i < 4; ++i)
            notes.push_back({i * 0.16, 1975, 0, 0.4});
        length = 1.2;
    } else { // dawn
        parts = {{1, 1, 1}, {2, 0.3, 0.6}, {3, 0.12, 0.4}, {0.5, 0.25, 1.2}};
        const double tune[] = {392, 493.9, 587.3, 784, 739.99, 587.3};
        for (int i = 0; i < 6; ++i)
            notes.push_back({i * 0.42, tune[i], 0.75, 0.42});
        length = 4.6;
    }
    std::vector<double> sum(size_t(length * Rate));
    for (const Note &note : notes)
        for (const Part &part : parts)
            for (size_t i = size_t(note.at * Rate); i < sum.size(); ++i) {
                const double t = double(i) / Rate - note.at, left = length - double(i) / Rate;
                double loud = note.loud * part.loud * std::min(1.0, t / 0.004) * std::min(1.0, left / 0.05); // no clicks
                if (note.lasts > 0)
                    loud *= std::exp(-t / (note.lasts * part.lasts));
                else if (t < 0.09)
                    loud *= std::min(1.0, (0.09 - t) / 0.004);
                else
                    break;
                sum[i] += loud * std::sin(2 * std::numbers::pi * note.pitch * part.times * t);
            }
    double most = 0;
    for (const double one : sum)
        most = std::max(most, std::abs(one));
    std::vector<qint16> out(sum.size());
    for (size_t i = 0; i < sum.size(); ++i)
        out[i] = qint16(sum[i] / most * 26000);
    return out;
}

void Sound::start(const QString &name, bool once)
{
    stop();
    m_go = std::make_shared<std::atomic_bool>(true);
    // On its own, and never waited for: a sound server that hangs can't stop the service. It ends by itself.
    std::thread([go = m_go, name, once] {
        const std::vector<qint16> wave = render(name);
        const pa_sample_spec spec{PA_SAMPLE_S16NE, Sound::Rate, 1};
        const pa_buffer_attr buffer{uint32_t(-1), uint32_t(pa_usec_to_bytes(200'000, &spec)), uint32_t(-1), uint32_t(-1), uint32_t(-1)};
        constexpr size_t Step = Sound::Rate / 20;
        std::vector<qint16> piece(Step);
        size_t at = 0, played = 0;
        bool told = false;
        while (*go) {
            int error = 0;
            pa_simple *out = pa_simple_new(nullptr, "Vitro Clock", PA_STREAM_PLAYBACK, nullptr, "Alarm", &spec, nullptr, &buffer, &error);
            if (!out) { // it isn't there yet, or starts again
                if (!std::exchange(told, true))
                    qWarning("No sound: %s", pa_strerror(error));
                for (int i = 0; i < 10 && *go; ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            bool ok = true;
            while (*go && ok) {
                const size_t n = std::min(Step, wave.size() - at);
                const double loud = once ? 0.7 : std::min(1.0, 0.35 + 0.65 * double(played) / (12.0 * Sound::Rate)); // it starts softly
                for (size_t i = 0; i < n; ++i)
                    piece[i] = qint16(wave[at + i] * loud);
                ok = pa_simple_write(out, piece.data(), n * sizeof(qint16), &error) == 0;
                at += n;
                played += n;
                if (at >= wave.size()) {
                    at = 0;
                    if (once) {
                        pa_simple_drain(out, nullptr);
                        *go = false;
                    }
                }
            }
            if (!*go)
                pa_simple_flush(out, nullptr);
            pa_simple_free(out);
        }
    }).detach();
}

void Sound::stop()
{
    if (m_go)
        *m_go = false;
    m_go.reset();
}
