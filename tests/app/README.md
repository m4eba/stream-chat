# Tests of the finished app

These start a package as it is released, and control it from outside like a user: they find
its controls through the accessibility interface (AT-SPI), click and type with `xdotool`, and
compare screenshots where a control has no text, such as the video. They run on an invisible
screen, without sound, with app data of their own. The tests of the code are in
[GUI_TESTS.md](../GUI_TESTS.md).

They need Ubuntu 24.04 or something similar:

```bash
sudo apt install $(cat tests/app/packages.txt)
```

## Without an account

```bash
scripts/test-app.sh StreamChat-0.1.0-x86_64.AppImage
```

The release workflow runs these too. They use the proxy of the package, Twitch and Kick, so
they need internet: chat of live channels, a video, settings and channels after a restart, and
a login that is declined.

## With your accounts

Only on your own computer, with Google Chrome. Log in to Twitch and Kick once, in a browser
profile that is only for this test, and close that browser:

```bash
scripts/test-app.sh --setup-login
```

From then on this logs in to the app, and clicks "Authorize" by itself:

```bash
scripts/test-app.sh --login StreamChat-0.1.0-x86_64.AppImage
```

For Twitch and for Kick, it adds the account, signs in to it again, sends "Stream Chat test"
and a random number to the account's own channel, and checks that this arrives in the
browser. These messages are public.

The app's copy of the login is deleted afterwards. The browser profile stays in
`~/.local/share/stream-chat-test-browser`: whoever has it is logged in as you.

## Results

`build-package/app-test-results` has a screenshot of each test, the log of the app, and the
visible controls if a test failed. Those of `--login` show your account names. More arguments
go to pytest, for example `-k video`.
