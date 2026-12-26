"""Controls Stream Chat from outside: finds its controls through the accessibility
interface (AT-SPI), like a screen reader, and uses mouse and keyboard through xdotool."""
import os
import pathlib
import subprocess
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib  # noqa: E402
from PIL import Image  # noqa: E402

BUTTON, CHECK, COMBO, LABEL, TEXT = "push button", "check box", "combo box", "label", "text"


def wait_for(condition, what, timeout=20):
    """The first true result of condition, which is asked again and again."""
    end = time.monotonic() + timeout
    while True:
        result = condition()
        if result:
            return result
        if time.monotonic() > end:
            raise AssertionError(f"Not after {timeout} seconds: {what}")
        time.sleep(0.3)


def xdotool(*arguments):
    subprocess.run(["xdotool", *map(str, arguments)], check=True)


def press(*keys):
    xdotool("key", "--delay", 60, *keys)


def type_text(text):
    xdotool("type", "--delay", 30, text)


def screenshot(path):
    subprocess.run(["import", "-window", "root", str(path)], check=True)
    return Image.open(path).convert("RGB")


def windows():
    """Titles and boxes of the open windows. Players have no title."""
    result = []
    for line in subprocess.run(["wmctrl", "-l", "-G"], capture_output=True, text=True).stdout.splitlines():
        _, _, x, y, width, height, _, *title = line.split(None, 7)
        x, y = int(x), int(y)
        result.append((title[0] if title else "", (x, y, x + int(width), y + int(height))))
    return result


def _walk(node):
    yield node
    for index in range(node.get_child_count()):
        child = node.get_child_at_index(index)
        if child:
            yield from _walk(child)


class Program:
    """A running program, by the name it has in the accessibility interface."""

    def __init__(self, name):
        self.name = name

    def controls(self):
        desktop = Atspi.get_desktop(0)
        desktop.clear_cache()
        found = []
        for index in range(desktop.get_child_count()):
            try:
                program = desktop.get_child_at_index(index)
                if program and program.get_name() == self.name:
                    program.clear_cache()
                    found += [Control(node) for node in _walk(program)]
            except GLib.Error:
                pass  # Changed meanwhile; the next call sees the new state
        return found

    def find(self, role=None, name=None, contains=None):
        """Visible controls. Names are texts or tooltips."""
        result = []
        for control in self.controls():
            try:
                texts = [control.node.get_name() or "", control.node.get_description() or ""]
                if role and control.node.get_role_name() != role:
                    continue
                if name and name not in texts:
                    continue
                if contains and not any(contains in text for text in texts):
                    continue
                if control.has(Atspi.StateType.SHOWING):
                    result.append(control)
            except GLib.Error:
                pass
        return result

    def wait(self, role=None, name=None, contains=None, timeout=20):
        what = f"{role or 'control'} {name or contains or ''} in {self.name}"
        return wait_for(lambda: self.find(role, name, contains), what, timeout)[0]

    def wait_gone(self, role=None, name=None, contains=None, timeout=20):
        wait_for(lambda: not self.find(role, name, contains), f"no {name or contains}", timeout)

    def click(self, name, role=BUTTON, timeout=20):
        def enabled():
            return [c for c in self.find(role, name) if c.has(Atspi.StateType.ENABLED)]
        wait_for(enabled, f"enabled {role} {name} in {self.name}", timeout)[0].click()

    def describe(self):
        """All visible controls, for the report of a failed test."""
        lines = []
        for control in self.find():
            try:
                lines.append(f"{control.node.get_role_name()}: {control.node.get_name()!r} "
                             f"{control.node.get_description()!r} {control.box}")
            except GLib.Error:
                pass
        return "\n".join(lines)


class Control:
    def __init__(self, node):
        self.node = node

    @property
    def name(self):
        return self.node.get_name() or ""

    @property
    def box(self):
        area = self.node.get_extents(Atspi.CoordType.SCREEN)
        return area.x, area.y, area.x + area.width, area.y + area.height

    def has(self, state):
        return self.node.get_state_set().contains(state)

    @property
    def checked(self):
        return self.has(Atspi.StateType.CHECKED)

    def point(self):
        """Moves the mouse here from slightly to the left."""
        left, top, right, bottom = self.box
        x, y = (left + right) // 2, (top + bottom) // 2
        xdotool("mousemove", x - 20, y, "sleep", 0.05, "mousemove", x, y, "sleep", 0.1)

    def click(self):
        self.point()
        xdotool("click", 1)


class StreamChat(Program):
    """The app, with data of its own in home."""

    def __init__(self, executable, home: pathlib.Path, log: pathlib.Path):
        super().__init__("StreamChat")
        self.executable, self.home, self.log = executable, home, log
        self.process = None

    def start(self):
        environment = {key: value for key, value in os.environ.items()
                       if not key.startswith(("XDG_DATA", "XDG_CONFIG", "XDG_CACHE", "STREAMCHAT_"))}
        environment |= {
            "HOME": str(self.home),
            "TMPDIR": str(self.home),  # Has the socket that finds a running Stream Chat
            "APPIMAGE_EXTRACT_AND_RUN": "1",
            "QT_LINUX_ACCESSIBILITY_ALWAYS_ON": "1",
        }
        with open(self.log, "a") as log:
            self.process = subprocess.Popen([self.executable], env=environment, stdout=log, stderr=log,
                                            start_new_session=True)
        self.wait(BUTTON, "+ Add Channel", timeout=40)
        return self

    def _window(self):
        window = subprocess.run(["xdotool", "search", "--name", "^Stream Chat$"],
                                capture_output=True, text=True).stdout.split()
        return hex(int(window[-1]))

    def show(self):
        """In front of the browser."""
        subprocess.run(["wmctrl", "-i", "-a", self._window()], check=True)
        time.sleep(0.5)

    def close(self):
        """Like a user, so that it saves its state."""
        subprocess.run(["wmctrl", "-i", "-c", self._window()], check=True)
        assert self.process.wait(20) == 0
        self.process = None

    def kill(self):
        if self.process:
            subprocess.run(["pkill", "-KILL", "-s", str(self.process.pid)])
            self.process.wait()

    def join(self, platform, channel, account=None):
        self.click("+ Add Channel")
        self.wait(BUTTON, "Join")
        if platform == "Kick":
            self.find(COMBO)[0].click()
            press("Down", "Return")
        if account:
            self.find(COMBO)[1].click()
            type_text(account)
            press("Return")
        self.find(TEXT)[-1].click()
        type_text(channel)
        self.click("Join")
        self.wait_gone(BUTTON, "Join")

    def can_chat(self):
        return any(button.has(Atspi.StateType.ENABLED) for button in self.find(BUTTON, "Chat"))

    def send(self, message):
        """In the chat that is open."""
        left, top, _, bottom = self.wait(BUTTON, "Emotes").box
        xdotool("mousemove", left - 60, (top + bottom) // 2, "click", 1)  # The input has no name
        type_text(message)
        self.click("Chat")

    def open_settings(self, tab):
        self.click("Settings")
        self.click(tab, role="page tab")
