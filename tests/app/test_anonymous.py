"""Without an account. Uses the real proxy, Twitch and Kick."""
import time
import urllib.parse
import urllib.request

import pytest
from PIL import ImageChops, ImageStat

from conftest import RESULTS
from desktop import BUTTON, CHECK, LABEL, press, screenshot, wait_for, windows


def logged_messages(home):
    files = [file for file in (home / ".local/share/StreamChat/logs").rglob("*") if file.is_file()]
    return "".join(file.read_text(errors="replace") for file in files).splitlines()


def turn_on_logging(app):
    app.open_settings("Chat")
    box = app.wait(CHECK, contains="chat logging")
    assert not box.checked
    box.click()
    wait_for(lambda: app.wait(CHECK, contains="chat logging").checked, "chat logging turned on")
    app.click("Apply")
    app.wait_gone(BUTTON, "Apply")


@pytest.mark.parametrize("platform", ["Twitch", "Kick"])
def test_chat_arrives(app, home, live_channels, platform):
    channels = live_channels(platform)[:3]
    turn_on_logging(app)
    for channel in channels:
        app.join(platform, channel)
    # One is enough: at times only a quiet channel of the list is live
    wait_for(lambda: logged_messages(home), f"messages from {channels}", 120)
    assert not app.can_chat()


def test_settings_and_channels_survive_a_restart(app, live_channels):
    channel = live_channels("Twitch")[0]
    turn_on_logging(app)
    app.join("Twitch", channel)
    app.wait(BUTTON, "Close tab")
    app.close()
    app.start()
    app.wait(BUTTON, "Close tab")
    app.wait_gone(LABEL, "No channels open.")
    app.open_settings("Chat")
    assert app.wait(CHECK, contains="chat logging").checked


@pytest.mark.parametrize("platform", ["Twitch", "Kick"])
def test_a_declined_login_returns_to_the_app(app, home, platform):
    app.click("+ Add Account")
    app.click(platform, role=LABEL)
    app.click("Connect Account")
    url = wait_for(lambda: (home / "url").exists() and (home / "url").read_text(), "the login in the browser")
    query = dict(urllib.parse.parse_qsl(urllib.parse.urlsplit(url).query))
    assert query["redirect_uri"].endswith(f"/{platform.lower()}/callback")

    # What the platform does after a click on "Cancel"
    declined = urllib.parse.urlencode({"error": "access_denied", "state": query["state"]})
    with urllib.request.urlopen(f"{query['redirect_uri']}?{declined}", timeout=20) as reply:
        assert reply.url.startswith("http://127.0.0.1:")
    app.wait(LABEL, "The login was declined.")


def test_video_plays(app, live_channels):
    app.join("Twitch", live_channels("Twitch")[0])
    app.wait(BUTTON, "Close tab")
    app.wait(CHECK, "Live 1", timeout=10)
    press("ctrl+p")
    area = wait_for(lambda: [box for title, box in windows() if title != "Stream Chat"], "the player")[0]

    def moves():
        first = screenshot(RESULTS / "video-1.png").crop(area)
        time.sleep(1.5)
        second = screenshot(RESULTS / "video-2.png").crop(area)
        changed = ImageStat.Stat(ImageChops.difference(first, second).convert("L")).mean[0]
        return changed > 1 and max(ImageStat.Stat(second.convert("L")).stddev) > 10
    wait_for(moves, "a moving picture", 60)
