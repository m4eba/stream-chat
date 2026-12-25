"""With real accounts: logs in with a browser profile that is logged in to Twitch and
Kick, and clicks "Authorize" there. Only for a developer's computer."""
import os
import pathlib
import shlex
import signal

import pytest

from conftest import RESULTS
from desktop import BUTTON, LABEL, Program, screenshot, wait_for

PROFILE = pathlib.Path(os.environ["APP_TEST_BROWSER_PROFILE"])
AUTHORIZE = ("Authorize", "Allow Access", "Allow", "Autorisieren", "Zulassen")
DONE = "You can close this window and return to Stream Chat."


def browser_process():
    """The Chrome that uses the profile. Its lock is a link to <host>-<process>."""
    lock = PROFILE / "SingletonLock"
    if not lock.is_symlink():
        return None
    process = int(os.readlink(lock).rsplit("-", 1)[1])
    return process if pathlib.Path(f"/proc/{process}").exists() else None


@pytest.fixture
def browser_command():
    if not PROFILE.exists():
        pytest.fail("Run scripts/test-app.sh --setup-login first")
    if browser_process():
        pytest.fail("Close the browser of --setup-login first")
    yield (f"exec google-chrome --user-data-dir={shlex.quote(str(PROFILE))} --password-store=basic --no-first-run "
           '--no-default-browser-check --force-renderer-accessibility --window-size=1100,900 "$1"')
    if browser_process():
        os.kill(browser_process(), signal.SIGTERM)
        wait_for(lambda: not browser_process(), "the browser closed")


def authorize(platform):
    """Platforms skip the question if they asked it before."""
    chrome = Program("Google Chrome")

    def state():
        if chrome.find(contains=DONE):
            return "done"
        if [button for name in AUTHORIZE for button in chrome.find(BUTTON, name)]:
            return "asks"
        if chrome.find("entry", contains="Email") or chrome.find("password text"):
            return "logged out"
        return None

    try:
        current = wait_for(state, f"{platform}'s question or the end of the login", 60)
        assert current != "logged out", f"Not logged in to {platform}. Run scripts/test-app.sh --setup-login"
        if current == "asks":
            [button for name in AUTHORIZE for button in chrome.find(BUTTON, name)][0].click()
            chrome.wait(contains=DONE, timeout=40)
    finally:
        screenshot(RESULTS / f"browser-{platform}.png")
        (RESULTS / f"browser-{platform}.controls.txt").write_text(chrome.describe())


@pytest.mark.parametrize("platform", ["Twitch", "Kick"])
def test_login(app, platform, live_channels):
    app.click("+ Add Account")
    app.click(platform, role=LABEL)
    app.click("Connect Account")
    authorize(platform)
    app.wait_gone(BUTTON, "Connect Account")

    app.open_settings("Accounts")
    account = app.wait("list item", contains=f"({platform.lower()})").name.rsplit(" (", 1)[0]

    # Signing in again keeps the one account
    app.find("list item")[0].click()
    app.click("Reauthenticate...")
    app.click("Connect Account")
    authorize(platform)
    app.wait_gone(BUTTON, "Connect Account")
    assert len(app.find("list item", contains=f"({platform.lower()})")) == 1
    app.click("Cancel")

    # The chat accepts messages of this account. None is sent
    app.join(platform, live_channels(platform)[0], account)
    wait_for(app.can_chat, "a chat that accepts messages", 40)
