# GitHub Actions Workflows

- **ci.yml** - Builds the Linux desktop app, runs all C++ tests, and type checks
  and builds the API proxy. Runs on pull requests, pushes to `main`, and manually.
- **release.yml** - Builds and pushes the Docker images and creates a release.
  Runs on `v*.*.*` tags and manually.

No secrets are needed; `GITHUB_TOKEN` is automatic.

See [CI_CD_GUIDE.md](../../CI_CD_GUIDE.md) for usage and troubleshooting.
