"""With real accounts: logs in with a browser profile that is logged in to Twitch and
Kick, and clicks "Authorize" there. Only for a developer's computer."""
import os
import pathlib
import secrets
import shlex
import signal
import subprocess
import time

import pytest

from conftest import RESULTS
from desktop import BUTTON, LABEL, Atspi, Program, screenshot, wait_for, xdotool

PROFILE = pathlib.Path(os.environ["APP_TEST_BROWSER_PROFILE"])
AUTHORIZE = ("Authorize", "Allow access")
DONE = "You can close this window and return to Stream Chat."
CHATS = {"Twitch": "https://www.twitch.tv/popout/{}/chat", "Kick": "https://kick.com/popout/{}/chat"}


def browser_process():
    """The Chrome that uses the profile. Its lock is a link to <host>-<process>."""
    lock = PROFILE / "SingletonLock"
    if not lock.is_symlink():
        return None
    process = int(os.readlink(lock).rsplit("-", 1)[1])
    return process if pathlib.Path(f"/proc/{process}").exists() else None


def close_browser():
    if browser_process():
        os.kill(browser_process(), signal.SIGTERM)
        wait_for(lambda: not browser_process(), "the browser closed")


@pytest.fixture
def browser_command():
    if not PROFILE.exists():
        pytest.fail("Run scripts/test-app.sh --setup-login first")
    if browser_process():
        pytest.fail("Close the browser of --setup-login first")
    yield (f"exec google-chrome --user-data-dir={shlex.quote(str(PROFILE))} --password-store=basic --no-first-run "
           '--no-default-browser-check --force-renderer-accessibility --window-size=1100,900 "$1"')
    close_browser()


def authorize(platform):
    """Platforms skip the question if they asked it before."""
    chrome = Program("Google Chrome")

    def button():
        return next((found for name in AUTHORIZE for found in chrome.find(BUTTON, name)), None)

    def usable_button():
        """Against clickjacking, Kick's works only when the page has the focus, which popups of
        Chrome take, and the mouse moved in it."""
        left, _, _, bottom = chrome.find("document web")[0].box
        xdotool("mousemove", left + 5, bottom - 5, "click", 1)
        found = button()
        found.point()
        return found if found.has(Atspi.StateType.ENABLED) else None

    def state():
        if chrome.find(contains=DONE):
            return "done"
        if button():
            return "asks"
        if chrome.find("entry", contains="Email") or chrome.find("password text"):
            return "logged out"
        return None

    try:
        current = wait_for(state, f"{platform}'s question or the end of the login", 60)
        assert current != "logged out", f"Not logged in to {platform}. Run scripts/test-app.sh --setup-login"
        if current == "asks":
            wait_for(usable_button, f"{platform}'s button accepts clicks").click()
            chrome.wait(contains=DONE, timeout=40)
    except AssertionError:
        screenshot(RESULTS / f"browser-{platform}.png")
        (RESULTS / f"browser-{platform}.controls.txt").write_text(chrome.describe())
        raise
    close_browser()  # The next login must not find this page


def connect(app, platform, dialog):
    app.click("Connect Account")
    authorize(platform)
    app.wait_gone("dialog", dialog)
    app.show()


@pytest.mark.parametrize("platform", ["Twitch", "Kick"])
def test_login(app, home, platform):
    app.click("+ Add Account")
    app.click(platform, role=LABEL)
    connect(app, platform, "Add Account")

    app.open_settings("Accounts")
    entry = app.wait("list item", contains=f"({platform.lower()})")
    account = entry.name.rsplit(" (", 1)[0]

    # Signing in again keeps the one account
    entry.click()
    app.click("Reauthenticate...")
    connect(app, platform, "Reauthenticate Account")
    assert len(app.find("list item", contains=f"({platform.lower()})")) == 1
    app.click("Cancel")

    # A message to the account's own channel arrives in the browser
    channel = account.lower().replace("_", "-") if platform == "Kick" else account.lower()
    app.join(platform, channel, account)
    wait_for(app.can_chat, "a chat that accepts messages", 40)
    chrome = Program("Google Chrome")
    subprocess.run(["setsid", "--fork", home / "test-browser", CHATS[platform].format(channel)], check=True)
    message = f"Stream Chat test {secrets.token_hex(4)}"
    try:
        chrome.wait(contains="Send a message", timeout=40)
        app.show()
        app.send(message)
        chrome.wait(contains=message, timeout=30)
    finally:
        subprocess.run(["wmctrl", "-a", "Google Chrome"])
        time.sleep(0.5)
        screenshot(RESULTS / f"chat-{platform}.png")
        (RESULTS / f"chat-{platform}.controls.txt").write_text(chrome.describe())
