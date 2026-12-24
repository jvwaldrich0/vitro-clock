// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// Hours, days and lengths in words, as the locale writes them.
QtObject {
    readonly property string format: Qt.locale().timeFormat(Locale.ShortFormat)
    readonly property bool half: /a/i.test(format) // 7:00 AM
    readonly property string between: (format.match(/h+([^hm]+)m/i) ?? [0, ":"])[1]
    readonly property int weekStart: Theme.weekStart

    function pad(number) { return String(number).padStart(2, "0"); }
    function digits(h, m) { return (half ? h % 12 || 12 : pad(h)) + between + pad(m); }
    function tail(h) { return half ? (h < 12 ? Qt.locale().amText : Qt.locale().pmText) : ""; }
    function hour(h, m) { return digits(h, m) + (half ? " " + tail(h) : ""); }
    function time(ms) { const at = new Date(ms); return hour(at.getHours(), at.getMinutes()); }
    function alarm(text) { const [h, m] = text.split(":").map(Number); return { h: h, m: m, digits: digits(h, m), tail: tail(h), text: hour(h, m) }; }
    function capital(text) { return text.charAt(0).toUpperCase() + text.slice(1); }
    function date(ms) { return capital(new Date(ms).toLocaleDateString(Qt.locale(), Locale.LongFormat)); }

    function week() { return [0, 1, 2, 3, 4, 5, 6].map(i => (weekStart - 1 + i) % 7 + 1); } // 1 is Monday
    function dayName(day, how) { return capital(Qt.locale().standaloneDayName(day % 7, how ?? Locale.ShortFormat).replace(".", "")); }
    function days(list) {
        if (list.length === 7)
            return qsTr("Every day");
        if (list.length === 5 && !list.includes(6) && !list.includes(7))
            return qsTr("Monday to Friday");
        if (list.length === 2 && list.includes(6) && list.includes(7))
            return qsTr("Weekends");
        if (list.length === 1)
            return qsTr("Every %1").arg(dayName(list[0], Locale.LongFormat));
        return week().filter(day => list.includes(day)).map(day => dayName(day)).join(", ");
    }
    function when(ms, now) { // the day of a moment
        const midnight = at => { const d = new Date(at); return Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()); };
        const ahead = Math.round((midnight(ms) - midnight(now)) / 86400000);
        if (ahead === 0)
            return qsTr("Today");
        if (ahead === 1)
            return qsTr("Tomorrow");
        if (ahead === -1)
            return qsTr("Yesterday");
        if (ahead > 1 && ahead < 7)
            return dayName(new Date(ms).getDay() || 7, Locale.LongFormat);
        return new Date(ms).toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }
    function ahead(ms) { // "7 h 20 min", rounded up as a clock without seconds shows it
        const minutes = Math.max(1, Math.ceil(ms / 60000)), days = Math.floor(minutes / 1440), hours = Math.floor(minutes / 60) % 24, rest = minutes % 60;
        if (days > 0)
            return hours ? qsTr("%n day(s)", "", days) + " " + qsTr("%1 h").arg(hours) : qsTr("%n day(s)", "", days);
        return hours ? qsTr("%1 h").arg(hours) + (rest ? " " + qsTr("%1 min").arg(rest) : "") : qsTr("%1 min").arg(rest);
    }
    function left(ms) { // 1:02:03 or 02:03; what is left of a second is still a second
        const s = Math.max(0, Math.ceil(ms / 1000 - 0.002)), h = Math.floor(s / 3600);
        return (h ? h + ":" : "") + pad(Math.floor(s / 60) % 60) + ":" + pad(s % 60);
    }
    function lasted(ms) { // 01:02.34
        const c = Math.floor(ms / 10), h = Math.floor(c / 360000);
        return (h ? h + ":" : "") + pad(Math.floor(c / 6000) % 60) + ":" + pad(Math.floor(c / 100) % 60) + "." + pad(c % 100);
    }
    function length(ms) { // of a timer: "1 h 30 min", "45 s"
        const s = Math.round(ms / 1000), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
        return [h ? qsTr("%1 h").arg(h) : "", m ? qsTr("%1 min").arg(m) : "", s % 60 ? qsTr("%1 s").arg(s % 60) : ""].filter(t => t).join(" ");
    }
    function apart(minutes) { // a city from here
        if (!minutes)
            return qsTr("Same time as here");
        const all = Math.abs(minutes), h = Math.floor(all / 60), m = all % 60, text = [h ? qsTr("%1 h").arg(h) : "", m ? qsTr("%1 min").arg(m) : ""].filter(t => t).join(" ");
        return minutes > 0 ? qsTr("%1 ahead").arg(text) : qsTr("%1 behind").arg(text);
    }
    function sound(name) { return ({ dawn: qsTr("Dawn"), bell: qsTr("Bell"), marimba: qsTr("Marimba"), beep: qsTr("Beep") })[name] ?? name; }
    readonly property var sounds: ["dawn", "bell", "marimba", "beep"]
    function phase(name) { return ({ work: qsTr("Focus"), break: qsTr("Break"), longBreak: qsTr("Long break") })[name]; }
    function timer(timer) { return timer.pomodoro ? qsTr("%1, round %2").arg(phase(timer.pomodoro.phase)).arg(timer.pomodoro.round) : timer.label || length(timer.length); }
    function ring(ring) { return ring.label || (ring.kind === "timer" ? qsTr("Timer") : qsTr("Alarm")); }
    function notice(notice, now) {
        const at = (when(notice.at, now) === qsTr("Today") ? "" : when(notice.at, now) + ", ") + time(notice.at), name = notice.label ? notice.label + ", " + at : at;
        return ({ missed: qsTr("Missed: %1. The computer was asleep or off.").arg(name), unanswered: qsTr("Nobody stopped it: %1. It rang for 10 minutes.").arg(name),
            recovered: qsTr("The file with your alarms was damaged. These come from a copy of %1: see if all of them are here.").arg(at), reset: qsTr("The file with your alarms was damaged, and there was no copy yet. It is still in the folder of Vitro Clock.") })[notice.kind] ?? "";
    }
}
