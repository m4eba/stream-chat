import json
import os
import pathlib
import urllib.request

import pytest

from desktop import StreamChat, screenshot

RESULTS = pathlib.Path(os.environ["APP_TEST_RESULTS"])

# Those with the most viewers are picked, so it doesn't matter if some are gone
CHANNELS = {
    "twitch": "logins=kaicenat,jynxzi,caseoh_,xqc,hasanabi,zackrawrr,summit1g,lirik,shroud,tarik,ohnepixel,"
              "eslcs,riotgames,gamesdonequick,nasa,monstercat,montanablack88,papaplatte,gronkh,trymacs,eliasn97,"
              "ibai,auronplay,rubius,gaules,loud_coringa,otplol_,kamet0,zerator,squeezie,buster,evelone2004,"
              "k3soju,loltyler1,caedrel,emiru,sodapoppin,moonmoon,nl_kripp,esl_dota2,dota2ti,chess,gmhikaru,"
              "botezlive,rocketleague,valorant,fortnite,warframe,critical_role,bobross,relaxing234,forsen,"
              "asmongold,mizkif,nmplol,esfandtv,quin69,sypherpk,ninja,timthetatman,cohhcarnage,admiralbahroo,"
              "piratesoftware,theburntpeanut,stableronaldo,plaqueboymax,jasontheween,stewie2k,s1mple,fps_shaka,"
              "stylishnoob4,kato_junichi0817,k4sen,elmariana,juansguarnizo,elxokas,illojuan,thegrefg,alanzoka",
    "kick": "slugs=xqc,adinross,trainwreckstv,amouranth,westcol,roshtein,nickmercs,iceposeidon,clavicular,"
            "asmongold,cuffem,vitaly,davooxeneize,lacy,n3on,classybeef,jonvlogs,odablock,hikaru,xposed,"
            "ac7ionman,deepak,lospollostv,suspendas,absolutelybarnaby,coscu,duendepablo,sweetflips",
}


@pytest.hookimpl(tryfirst=True, hookwrapper=True)
def pytest_runtest_makereport(item):
    outcome = yield
    setattr(item, "result_" + outcome.get_result().when, outcome.get_result())


@pytest.fixture
def browser_command():
    """Shell command that gets the links of the app: this keeps them instead."""
    return 'printf %s "$1" > "$HOME/url.new" && mv "$HOME/url.new" "$HOME/url"'


@pytest.fixture
def home(tmp_path_factory, browser_command):
    # Short, because sockets are in it
    home = tmp_path_factory.mktemp("h")
    applications = home / ".local/share/applications"
    applications.mkdir(parents=True)
    (home / ".config").mkdir()
    script = home / "test-browser"
    script.write_text(f"#!/bin/sh\n{browser_command}\n")
    script.chmod(0o755)
    (applications / "test-browser.desktop").write_text(
        f"[Desktop Entry]\nType=Application\nName=Test browser\nExec={script} %u\n")
    (home / ".config/mimeapps.list").write_text(
        "[Default Applications]\nx-scheme-handler/http=test-browser.desktop\n"
        "x-scheme-handler/https=test-browser.desktop\n")
    return home


@pytest.fixture
def app(request, home):
    name = request.node.name
    app = StreamChat(os.environ["APP_TEST_EXECUTABLE"], home, RESULTS / f"{name}.log")
    try:
        yield app.start()
    finally:
        screenshot(RESULTS / f"{name}.png")
        if not getattr(request.node, "result_call", None) or request.node.result_call.failed:
            (RESULTS / f"{name}.controls.txt").write_text(app.describe())
        app.kill()


@pytest.fixture(scope="session")
def live_channels():
    """The candidates that are live now, those with the most viewers first."""
    def pick(platform):
        address = f"https://sc.m4eba.com/{platform.lower()}/streams?{CHANNELS[platform.lower()]}"
        with urllib.request.urlopen(address, timeout=20) as reply:
            streams = json.load(reply)["streams"]
        if not streams:
            pytest.skip(f"No {platform} channel of the list is live")
        return sorted(streams, key=lambda name: -streams[name]["viewer_count"])
    return pick
