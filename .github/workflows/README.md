# GitHub Actions Workflows

- **ci.yml** - Builds the Linux desktop app, the QML app and the Android APK, runs
  the C++, QML and API proxy tests with coverage for C++ and the proxy. Runs on
  pull requests, pushes to `main`, and manually. Only curl-impersonate's installed
  library and headers are cached; a cached source tree would be patched twice.
- **release.yml** - Builds and pushes the Docker images and creates a release.
  Runs on `v*.*.*` tags and manually.

No secrets are needed; `GITHUB_TOKEN` is automatic.

See [CI_CD_GUIDE.md](../../CI_CD_GUIDE.md) for usage and troubleshooting.
