# GitHub Actions Workflows

- **ci.yml** - Builds the Linux desktop app and the API proxy, and runs the tests of
  both with coverage. Runs on pull requests, pushes to `main`, and manually. Only curl-impersonate's installed
  library and headers are cached; a cached source tree would be patched twice.
- **release.yml** - Builds the Linux and Windows packages, starts them on several systems,
  and creates a draft release with them. Runs on `v*.*.*` tags; on pull requests that
  change the packaging, and started manually, it only builds and tests.

No secrets are needed; `GITHUB_TOKEN` is automatic.

See [CI_CD_GUIDE.md](../../CI_CD_GUIDE.md) for usage and troubleshooting.
