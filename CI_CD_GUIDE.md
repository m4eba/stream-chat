# CI/CD Guide

GitHub Actions workflows for building, testing and releasing stream-chat-qt.

## Workflows

### ci.yml - Build and test

Runs on pull requests, pushes to `main`, and manual trigger. A new push to a
branch cancels its running build.

| Job | What it does |
|-----|--------------|
| Linux desktop and C++ tests | Builds the app, curl-impersonate and all tests, then runs the full `ctest` suite with coverage |
| API proxy tests and build | Installs `api_proxy` with `npm ci`, then runs the type check, tests, build and `npm audit` |

The desktop job caches the built curl-impersonate library; without a cache hit it
builds it from source, which takes up most of its time. It uploads
`cpp-test-results` (JUnit XML, CTest log, curl configure logs, coverage) even
when it fails. The other artifacts are the Linux build and the proxy build with
coverage.

The tests do not need the Docker mock servers. See `DOCKER_ORCHESTRATION.md` for
running the containerized environment locally.

### release.yml - Release

Runs on tags matching `v*.*.*`, which must match the version in `CMakeLists.txt`, on
pull requests that change the packaging, and on manual trigger.

- Linux: builds the AppImage and the `.tar.gz` with `scripts/package-linux.sh` and starts
  them in containers with Ubuntu, Debian, Fedora and Arch.
- Windows: builds the zip and the installer with `scripts/package-windows.sh`, starts the
  app from both, and also updates and uninstalls it.

For tags it attaches the packages to a draft GitHub release, which you publish by hand.
They use the API proxy in `PROXY_URL` at the top of the workflow.

## Usage

```bash
# Checks of a pull request
gh pr checks <number>

# Recent runs, and the log of a failed one
gh run list --workflow=ci.yml
gh run view <id> --log-failed

# Start a run by hand
gh workflow run ci.yml --ref <branch>

# Download test results
gh run download <id> --name cpp-test-results
```

## Reproduce a CI failure locally

On Ubuntu 24.04, install the packages listed in `ci.yml`, then:

```bash
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure

cd api_proxy && npm ci && npm run typecheck && npm test && npm run build
```

## Branch protection

To block merges on failing checks, require these under
**Settings > Branches > main**:

- `Linux desktop and C++ tests`
- `API proxy tests and build`

## Related documentation

- `TESTING_INFRASTRUCTURE.md` - Overall testing overview
- `DOCKER_ORCHESTRATION.md` - Docker setup and usage
- `tests/INTEGRATION_TESTS.md` - Integration test reference
- `tests/GUI_TESTS.md` - GUI test reference
