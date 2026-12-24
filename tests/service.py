#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The service from outside, with the real clock, on a bus and in a folder of its own, with a desktop that is made up.
It makes no sound and shows nothing. Needs python-gobject.
usage: service.py path/to/vitro-clockd"""
import atexit, datetime, json, os, pathlib, shutil, signal, subprocess, sys, tempfile, time

daemon, app = os.path.abspath(sys.argv[1]), "io.github.jvwaldrich0.VitroClock"
if "VITRO_CLOCK_HOME" not in os.environ:
    # nothing of the person's session goes in: neither its bus, nor its sound server, nor its systemd
    home = tempfile.mkdtemp(prefix="vitro-clock-")
    clean = {"PATH": os.environ["PATH"], "HOME": home, "XDG_DATA_HOME": home + "/data", "XDG_CONFIG_HOME": home + "/config", "XDG_DATA_DIRS": home, "XDG_RUNTIME_DIR": home, "PULSE_SERVER": "unix:" + home + "/no-sound",
             "QT_FORCE_STDERR_LOGGING": "1", "VITRO_CLOCK_HOME": home, "LC_ALL": os.environ.get("LC_ALL", "C.UTF-8"), **({"TZ": os.environ["TZ"]} if "TZ" in os.environ else {})}
    # a bus that starts no other program
    pathlib.Path(home, "bus.conf").write_text(f'''<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:dir={home}</listen><policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>''')
    code = subprocess.run(["dbus-run-session", f"--config-file={home}/bus.conf", "--", sys.executable, *sys.argv], env=clean).returncode
    shutil.rmtree(home)
    sys.exit(code)

from gi.repository import Gio, GLib  # noqa: E402

home = pathlib.Path(os.environ["VITRO_CLOCK_HOME"])
kept = home / "data/vitro-clock/clock.json"
log = open(home / "log", "w+")
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
loop = GLib.MainContext.default()


class Desktop:
    """The notifications: what was shown, and with what buttons."""
    xml = """<node><interface name="org.freedesktop.Notifications">
      <method name="Notify"><arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="as" direction="in"/><arg type="a{sv}" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="out"/></method>
      <method name="CloseNotification"><arg type="u" direction="in"/></method></interface></node>"""

    def __init__(self):
        self.shown, self.closed, self.count = {}, [], 0
        bus.register_object("/org/freedesktop/Notifications", Gio.DBusNodeInfo.new_for_xml(self.xml).interfaces[0], self.called)
        self.name = None

    def come(self):
        self.name = Gio.bus_own_name_on_connection(bus, "org.freedesktop.Notifications", 0, None, None)

    def go(self):
        Gio.bus_unown_name(self.name)
        self.shown = {}

    def called(self, _bus, _from, _path, _interface, method, args, call):
        args = args.unpack()
        if method == "Notify":
            self.count += 1
            self.shown[self.count] = {"title": args[3], "text": args[4], "actions": args[5], "hints": args[6], "timeout": args[7]}
            call.return_value(GLib.Variant("(u)", (self.count,)))
        else:
            self.shown.pop(args[0], None)
            self.closed.append(args[0])
            call.return_value(None)

    def say(self, signal_name, *args):
        bus.emit_signal(None, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", signal_name, GLib.Variant("(us)" if signal_name == "ActionInvoked" else "(uu)", args))

    def press(self, number, what):
        self.say("ActionInvoked", number, next(a for a in self.shown[number]["actions"] if a.startswith(what)))


class Window:
    """What is asked to show itself."""
    def __init__(self):
        self.asked = 0
        xml = f'<node><interface name="{app}.Window"><method name="Show"/></interface></node>'
        bus.register_object("/Window", Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0], self.called)
        Gio.bus_own_name_on_connection(bus, app + ".Window", 0, None, None)

    def called(self, *args):
        self.asked += 1
        args[-1].return_value(None)


def wait(until, seconds=5, what=""):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        while loop.iteration(False):
            pass
        if until():
            return
        time.sleep(0.01)
    raise AssertionError(what or "waited in vain")


def call(method, signature="", *args):
    done = {}

    def answered(source, result):
        try:
            done["ok"] = source.call_finish(result).unpack()
        except GLib.Error as error:
            done["error"] = error.message
    bus.call(app, "/Clock", app, method, GLib.Variant(f"({signature})", args) if signature else None, None, 0, 8000, None, answered)
    wait(lambda: done, 9, method)
    if "error" in done:
        raise RuntimeError(done["error"])
    out = done["ok"][0] if done["ok"] else None
    return json.loads(out) if isinstance(out, str) and out[:1] == "{" else out


def state():
    return call("State")


def start():
    one = subprocess.Popen([daemon], stderr=log)
    atexit.register(one.kill)
    wait(lambda: bus.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "NameHasOwner", GLib.Variant("(s)", (app,)), None, 0, -1).unpack()[0], 10, "the service didn't start")
    return one


def kill(one):
    one.send_signal(signal.SIGKILL)
    one.wait()


def ticks(one):  # of the processor, and how often it was woken
    stat = pathlib.Path(f"/proc/{one.pid}/stat").read_text().rsplit(")", 1)[1].split()
    switches = sum(int(line.split()[1]) for task in pathlib.Path(f"/proc/{one.pid}/task").iterdir() for line in (task / "status").read_text().splitlines() if "voluntary_ctxt" in line)
    return int(stat[11]) + int(stat[12]), switches


def boot():
    return time.clock_gettime(time.CLOCK_BOOTTIME) * 1000


def timer(seconds, **more):
    return call("SetTimer", "s", json.dumps({"length": int(seconds * 1000), "start": True, **more}))


desktop, window = Desktop(), Window()
desktop.come()
one = start()

# what was answered survives the worst end, every time
ids = []
for i in range(8):
    ids.append(call("SetAlarm", "s", json.dumps({"time": f"0{i}:30", "days": [1, 2, 3], "label": f"Alarm {i}"})))
    kill(one)
    assert ids[-1] in [a["id"] for a in json.loads(kept.read_text())["alarms"]], i
    one = start()
assert [a["label"] for a in state()["alarms"]] == [f"Alarm {i}" for i in range(8)]
assert kept.stat().st_mode & 0o77 == 0, "others can read it"
second = subprocess.run([daemon], capture_output=True, text=True, timeout=20)
assert second.returncode == 1 and "already running" in second.stderr, second
for method, signature, args in (("SetAlarm", "s", ['{"time": "25:00"}']), ("SetAlarm", "s", ["rubbish"]), ("SetTimer", "s", ['{"length": 5}']), ("StartTimer", "s", ["nothing"])):
    try:
        call(method, signature, *args)
        raise AssertionError(method)
    except RuntimeError:
        pass

# an alarm at the next minute of the real clock; everything below happens until then
soon = datetime.datetime.now() + datetime.timedelta(seconds=75)
real = call("SetAlarm", "s", json.dumps({"time": soon.strftime("%H:%M"), "label": "Real <b>one</b>"}))
due = next(a["next"] for a in state()["alarms"] if a["id"] == real)
assert due == int(soon.replace(second=0, microsecond=0).timestamp()) * 1000, due

# a timer rings at its moment, shows itself, and stops with the button
desktop.shown.clear()
began = boot()
tea = timer(1.5, label="Tea")
wait(lambda: desktop.shown, 4, "no notification")
assert 1495 <= boot() - began < 1800, boot() - began
number, shown = next(iter(desktop.shown.items()))
assert shown["title"] == "Tea" and shown["hints"]["urgency"] == 2 and shown["hints"]["suppress-sound"] and shown["timeout"] == 0, shown
assert [r["id"] for r in state()["rings"]] == [tea]
desktop.press(number, "stop")
wait(lambda: not state()["rings"], what="the button didn't stop it")
wait(lambda: number in desktop.closed, what="the notification stays")

# ended with -9 while it rings: it goes on, and the buttons of the old notification work
call("StartTimer", "s", tea)
wait(lambda: desktop.shown, 4)
old = next(iter(desktop.shown))
kill(one)
one = start()
wait(lambda: len(desktop.shown) == 2, what="it doesn't go on")
desktop.press(old, "stop")
wait(lambda: not state()["rings"], what="the old button didn't stop it")
kill(one)
one = start()
assert not state()["rings"]
desktop.shown.clear()

# closed by the person is an answer, closed by the desktop isn't
call("StartTimer", "s", tea)
wait(lambda: desktop.shown, 4)
desktop.say("NotificationClosed", next(iter(desktop.shown)), 1)
time.sleep(0.2)
assert state()["rings"]
desktop.go()  # the desktop starts again, and gets it again
desktop.come()
wait(lambda: desktop.shown, what="not shown again")
desktop.say("NotificationClosed", next(iter(desktop.shown)), 2)
wait(lambda: not state()["rings"], what="closing it is no answer")

# without anything that shows notifications it is the window that comes
desktop.go()
asked = window.asked
call("StartTimer", "s", tea)
wait(lambda: window.asked > asked, 4, "no window")
assert state()["rings"]
call("Stop", "s", "")
desktop.come()

# it doesn't know when the computer is on: a timer that ended while the service was away
call("StartTimer", "s", tea)
kill(one)
time.sleep(1.7)
one = start()
wait(lambda: desktop.shown, what="lost")
call("Stop", "s", "")
desktop.shown.clear()

# idle: nothing at all, also with alarms, a running stopwatch and a long timer
call("Stopwatch", "s", "start")
long = timer(3600)
time.sleep(0.5)
before = ticks(one)
time.sleep(5)
after = ticks(one)
assert after == before, f"it works while there is nothing to do: {before} {after}"
call("RemoveTimer", "s", long)

# a full disk, more or less: it says no and nothing changes
call("Stopwatch", "s", "pause")
before = state()
os.chmod(kept.parent, 0o500)
if os.access(kept.parent, os.W_OK):
    print("root can write anywhere: the refused change wasn't tried")
else:
    try:
        call("RemoveAlarm", "s", ids[0])
        raise AssertionError("it said yes")
    except RuntimeError:
        pass
    assert state() == before
os.chmod(kept.parent, 0o700)

# out to a file, and back
file = call("Export")
assert len(file["alarms"]) == 9 and [t["label"] for t in file["timers"]] == ["Tea"]
assert call("Import", "sb", json.dumps(file), False) == {"alarms": 0, "timers": 0, "cities": 0}
assert "problem" in call("Import", "sb", "{}", True) and len(state()["alarms"]) == 9

# the file and its twin are broken: it goes on from the copy of the day
kill(one)
copies = list((kept.parent / "backups").glob("????-??-??.json"))
assert len(copies) in (1, 2), copies
kept.write_text('{"alarms": [{"id"')
one = start()
assert len(state()["alarms"]) == 9 and not state()["notices"]
kill(one)
for path in (kept, kept.with_name("clock.json.twin")):
    path.write_bytes(b"\0" * 500)
one = start()
assert len(state()["alarms"]) == len(json.loads(max(copies).read_text())["alarms"]) > 0
assert [n["kind"] for n in state()["notices"]] == ["recovered"]
wait(lambda: desktop.shown, what="it doesn't tell")
call("ClearNotices")
desktop.shown.clear()
call("Import", "sb", json.dumps(file), False)
assert real in [a["id"] for a in state()["alarms"]]

# the assistant
messages = [{"id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}}, {"method": "notifications/initialized"}, {"id": 2, "method": "tools/list"}, {"id": 3, "method": "tools/call", "params": {"name": "list_alarms"}}]
asked = subprocess.Popen([daemon, "--mcp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
said = [json.loads(line) for line in asked.communicate("".join(json.dumps({"jsonrpc": "2.0", **m}) + "\n" for m in messages), timeout=30)[0].splitlines()]
assert [m["id"] for m in said] == [1, 2, 3] and all(t["annotations"]["readOnlyHint"] for t in said[1]["result"]["tools"])
assert "Real <b>one</b>" in said[2]["result"]["content"][0]["text"]

# and the alarm, at its minute
assert time.time() * 1000 < due, "the rest took too long"
wait(lambda: desktop.shown, 80, "the alarm didn't ring")
late = time.time() * 1000 - due
assert 0 <= late < 300, late
shown = next(iter(desktop.shown.values()))
assert shown["title"] == "Real <b>one</b>" and [r["id"] for r in state()["rings"]] == [real]
desktop.press(next(iter(desktop.shown)), "snooze")
wait(lambda: state()["rings"][0]["snoozed"], what="not snoozed")
assert abs(state()["rings"][0]["until"] - boot() - 600_000) < 1000
call("Stop", "s", real)
assert not state()["rings"]
kill(one)
log.seek(0)
print(f"ok (the alarm was {late:.0f} ms late)")
