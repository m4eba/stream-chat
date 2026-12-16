# GitHub Actions Workflows

This directory contains the CI/CD workflows for stream-chat-qt.

## Workflows

### ci.yml
Builds the Linux desktop app, runs C++ tests with coverage, checks the API proxy,
and builds Android and QML targets on pushes and pull requests.

The Linux job caches only curl-impersonate's installed artifacts and headers.
Cache hits use CMake's prebuilt-library options; cache misses build the dependency
from source. Intermediate source trees and ExternalProject stamps are excluded
because a fresh checkout can trigger patches to be reapplied to cached sources.

### tests.yml
Direct testing without Docker. Runs on every push and PR.

- **Triggers**: Push to main/develop, PR, manual
- **Jobs**: Unit, Integration, GUI, E2E tests (parallel)
- **Time**: ~35 minutes
- **Artifacts**: Test logs on failure

### tests-docker.yml
Docker-based testing using the containerized environment.

- **Triggers**: Docker file changes, PR, manual
- **Jobs**: Docker build, quality checks, test reporting
- **Time**: ~20 minutes
- **Artifacts**: Docker test results

### codeql.yml
Static analysis and security scanning.

- **Triggers**: Push, PR, weekly schedule
- **Analysis**: C++, JavaScript
- **Reports**: SARIF format in Security tab

### release.yml
Automated release builds and Docker image push.

- **Triggers**: Tag push (v*.*.*)
- **Jobs**: Build and push images to GHCR
- **Artifacts**: Release notes and configs

## Quick Start

1. Workflows run automatically on push/PR
2. View status in GitHub UI or with `gh run list`
3. Check logs: `gh run view <id> --log`
4. Manually trigger: `gh workflow run tests.yml --ref main`

## Configuration

### Branch Protection

Enable required checks:
1. Settings > Branches > Branch protection rules > main
2. Select required status checks
3. Save

### Secrets

No secrets needed for basic usage. GITHUB_TOKEN is automatic.

For advanced usage:
- `DOCKER_USERNAME` - Docker Hub auth
- `DOCKER_PASSWORD` - Docker Hub auth
- `SLACK_WEBHOOK_URL` - Slack notifications

## For More Information

See **CI_CD_GUIDE.md** for comprehensive documentation.
