# Phase 11 - CI/CD Integration

Complete guide for the GitHub Actions CI/CD pipeline for automated testing.

## Overview

Phase 11 implements comprehensive CI/CD automation with:
- **Automated Test Runs** - On every push and pull request
- **Multiple Test Categories** - Unit, Integration, GUI, E2E tests
- **Docker Integration** - Uses Phase 10 containerized environment
- **Code Quality Analysis** - Static analysis with CodeQL
- **Release Automation** - Docker image builds on tag push
- **Artifact Management** - Test results and logs
- **Status Checks** - Branch protection and PR checks

## Architecture

```
┌─────────────────────────────────────────────────────┐
│         GitHub Actions Workflows                     │
├──────────────────────────────────────────────────────┤
│                                                      │
│  ┌─────────────────┐  ┌──────────────────┐          │
│  │  tests.yml      │  │ tests-docker.yml │          │
│  │  (Direct build) │  │ (Docker compose) │          │
│  └────────┬────────┘  └────────┬─────────┘          │
│           │                    │                     │
│           ├─► Unit Tests       ├─► Docker Tests     │
│           ├─► Integration      ├─► Registry Push    │
│           ├─► GUI Tests        └─► Artifact Upload  │
│           └─► E2E Tests                             │
│                                                      │
│  ┌──────────────────┐  ┌──────────────────┐         │
│  │  codeql.yml      │  │  release.yml     │         │
│  │  (Code quality)  │  │ (Release build)  │         │
│  └────────┬─────────┘  └────────┬─────────┘         │
│           │                    │                     │
│           └─► SARIF Report    ├─► Build Images      │
│                               ├─► Push to Registry  │
│                               └─► Create Release    │
│                                                      │
└──────────────────────────────────────────────────────┘
```

## Workflows

### 1. tests.yml - Direct Testing

Runs on:
- Push to `main` or `develop`
- Pull requests to `main` or `develop`
- Manual trigger via `workflow_dispatch`

**Jobs**:
1. **unit-tests** - ~5 min
   - Install Qt6 and dependencies
   - Configure CMake with test mode
   - Run unit tests only

2. **integration-tests** - ~30 min (depends on unit-tests)
   - Start mock servers with docker-compose
   - Run integration tests
   - Cleanup mock servers

3. **gui-tests** - ~15 min (depends on unit-tests)
   - Configure headless rendering
   - Run GUI widget tests

4. **e2e-tests** - ~20 min (depends on integration-tests)
   - Start mock servers
   - Run end-to-end workflow tests
   - Cleanup

5. **test-summary** - Final report
   - Summarize all test results
   - Fail if any tests failed

**Total Time**: ~30 minutes (parallel execution)

### 2. tests-docker.yml - Docker Integration

Runs on:
- Push to `main` or `develop` (if Docker-related files changed)
- Pull requests to `main` or `develop`
- Manual trigger

**Jobs**:
1. **docker-tests** - ~20 min
   - Build Docker images
   - Run docker-compose with test-runner
   - Collect test results
   - Push images to registry (main branch only)

2. **docker-build-quality** - ~10 min
   - Validate Dockerfile syntax
   - Lint docker-compose.yml

3. **test-report** - Publish results

**Total Time**: ~20 minutes

### 3. codeql.yml - Code Quality

Runs on:
- Push to `main` or `develop`
- Pull requests
- Weekly schedule (Sundays 2 AM)

**Analyzes**:
- C++ code for security issues
- JavaScript code (mock servers)
- Both languages for code quality

**Reports**:
- SARIF format for GitHub Security tab
- Automatic comments on PRs

### 4. release.yml - Release Automation

Runs on:
- Tag push matching `v*.*.*` (e.g., v1.0.0)
- Manual trigger

**Jobs**:
1. **build-and-push** - ~25 min
   - Build test-runner image
   - Build mock-twitch-irc image
   - Build mock-kick-pusher image
   - Build mock-emote-apis image
   - Push to GitHub Container Registry

2. **test-release** - Verify release
   - Pull released images
   - Verify image metadata
   - Confirm registry availability

**Total Time**: ~25 minutes

## Configuration

### Branch Protection

Recommended settings for main branch:

```yaml
# Settings > Branches > Branch protection rules > main

Required status checks:
  ✓ Tests / Unit Tests
  ✓ Tests / Integration Tests
  ✓ Tests / GUI Tests
  ✓ Tests / E2E Tests
  ✓ Tests (Docker) / Docker Tests
  ✓ CodeQL / Analyze (cpp)
  ✓ CodeQL / Analyze (javascript)

Require branches to be up to date: Yes
Require code reviews before merging: Yes (1 approval)
Require conversation resolution: Yes
Include administrators: Yes
Restrict who can push to matching branches: Yes
```

### Secrets

No additional secrets required if using GITHUB_TOKEN (default).

Optional secrets for advanced usage:

```yaml
# Settings > Secrets > Actions

DOCKER_USERNAME        # For non-GitHub registry
DOCKER_PASSWORD        # For non-GitHub registry
SLACK_WEBHOOK_URL      # For Slack notifications
CODECOV_TOKEN          # For codecov.io integration
```

### Environment Variables

Set in workflow files or organization settings:

```yaml
env:
  QT_VERSION: "6.5"
  CMAKE_VERSION: "3.27"
  REGISTRY: "ghcr.io"
  IMAGE_NAME: "${{ github.repository }}"
```

## Usage

### Automatic Triggers

Tests run automatically:

```
Push to main/develop → tests.yml runs → PR shows status
                    ↓
                  success/failure
                    ↓
            Branch protection enforced
```

### Manual Trigger

Run workflows manually via GitHub UI:

1. Go to **Actions** tab
2. Select workflow (Tests, Tests (Docker), etc.)
3. Click **Run workflow**
4. Select branch
5. Click **Run workflow** button

Or via CLI:

```bash
# Using GitHub CLI
gh workflow run tests.yml --ref main
gh workflow run release.yml --ref main
```

### Check Status

View workflow status:

```bash
# List recent runs
gh run list --workflow=tests.yml

# View specific run
gh run view 12345 --log

# Watch live logs
gh run watch 12345 --log
```

## Test Results

### View Results

**In GitHub UI**:
1. Go to **Actions** tab
2. Click workflow name
3. Click run number
4. Expand job for details

**Download Artifacts**:
1. Click **Summary** tab
2. Scroll to **Artifacts** section
3. Click download

**Via CLI**:

```bash
# List artifacts from run
gh run download 12345 --dir artifacts

# View job logs
gh run view 12345 --log --job=integration-tests
```

### Artifacts

Each job uploads artifacts on failure:

- **unit-test-logs** - CMake test logs
- **integration-test-logs** - CMake test logs
- **gui-test-logs** - CMake test logs
- **e2e-test-logs** - CMake test logs
- **docker-test-results** - Docker test output and logs

Retention: 7 days (configurable)

## Pull Request Integration

### Status Checks

PR shows status for each job:

```
✓ Tests / Unit Tests — passed in 5m 32s
✓ Tests / Integration Tests — passed in 28m 15s
✓ Tests / GUI Tests — passed in 12m 44s
✓ Tests / E2E Tests — passed in 19m 23s
```

### Blocking on Failure

With branch protection enabled:

```
Cannot merge while tests are running
❌ Some checks failed
  - Tests / Unit Tests: Failed
  [Details]  [View Log]
```

### Auto-Merge

If configured, automatically merge once all checks pass:

```bash
# Enable auto-merge on PR
gh pr merge --auto --merge

# Disable auto-merge
gh pr merge --disable-auto
```

## Docker Image Management

### GitHub Container Registry (GHCR)

Images automatically pushed:

- **On main branch**: Push with `latest` and `sha` tags
- **On tag push**: Push with version and `sha` tags
- **On PR**: Build only, don't push

**Pull images**:

```bash
docker pull ghcr.io/username/repo-test-runner:latest
docker pull ghcr.io/username/repo-test-runner:v1.0.0
docker pull ghcr.io/username/repo-test-runner:abc123def456
```

### Public vs Private

By default, images are **private** (same as repo visibility).

To make public:

```bash
# Via GitHub UI
# Packages > Select image > Settings > Change visibility to Public

# Or via command
gh api repos/{owner}/{repo}/user-packages/docker/{image_name}/access --input -
```

## Code Quality

### CodeQL Analysis

Automatic security scanning on:
- Push to main/develop
- Pull requests
- Weekly schedule

**Security Issues**:
- Buffer overflows
- SQL injection
- XSS vulnerabilities
- Use after free

**Available in**:
- GitHub Security tab (Vulnerabilities)
- Pull request checks
- Code scanning alerts

### View Results

1. Go to **Security** tab
2. Click **Code scanning alerts**
3. View vulnerability details

## Performance Optimization

### Caching

Workflows use caching for:
- Qt6 installation (~500MB)
- pip packages
- Docker build layers

Cache is keyed by:
- OS and Qt version
- CMakeLists.txt hash

Cache restored from:
- Exact match
- Partial match (Qt version)

### Parallel Execution

Jobs run in parallel where possible:

```
Unit Tests ──┐
             ├─► Integration Tests ──┐
GUI Tests ───┤                       │
             │                   E2E Tests
             └─► Docker Tests ───┘
```

**Estimated Savings**: ~25 minutes total vs 60 minutes sequential

### Resource Limits

- **CPU**: Shared (4 cores estimated)
- **RAM**: ~7GB available
- **Disk**: ~14GB available
- **Timeout**: 360 minutes per job

### Optimization Tips

1. **Cache aggressively**: Reuse installed dependencies
2. **Parallelize**: Run independent tests simultaneously
3. **Fail fast**: Stop on first error in sequential steps
4. **Artifact cleanup**: Remove test logs after retention

## Troubleshooting

### Tests Fail in CI but Pass Locally

**Common causes**:
- Qt version mismatch (CI uses 6.5, local might differ)
- Environment variable not set
- File path issues (Windows vs Linux line endings)

**Solution**:
```bash
# Reproduce exact CI environment locally
export QT_VERSION="6.5"
export QT_QPA_PLATFORM=offscreen
cd build
ctest --output-on-failure
```

### Docker Build Fails

**Common causes**:
- Network timeout fetching packages
- Disk space exhausted
- Base image unavailable

**Solution**:
```bash
# Force rebuild without cache
docker-compose -f docker-compose.test.yml build --no-cache --progress=plain

# Check logs
docker-compose logs --tail=100 test-runner
```

### Workflow Doesn't Trigger

**Check**:
1. Workflow file syntax: `.github/workflows/tests.yml` valid YAML
2. Trigger conditions: Push to correct branch, file changes
3. Permissions: Repository allows workflows

**Debug**:
```bash
# View all workflow runs
gh run list --all

# Check workflow configuration
gh workflow view tests.yml
```

### Slow Tests

**Profile execution**:
```bash
# Enable timing output
ctest --output-on-failure --verbose --time-output

# Check job duration in GitHub UI
# Actions > Workflow > Run > Job timing
```

**Optimize**:
- Run tests in parallel: `ctest -j4`
- Skip slow tests on PR (run full suite on merge)
- Use caching effectively

## Advanced Usage

### Custom Test Filters

Run specific test categories:

```yaml
- name: Run specific tests
  run: |
    cd build
    ctest -R "test_chat" --output-on-failure
```

### Matrix Testing

Test against multiple configurations:

```yaml
strategy:
  matrix:
    qt-version: ['6.4', '6.5', '6.6']
    os: [ubuntu-20.04, ubuntu-22.04]

steps:
  - uses: jurplel/install-qt-action@v3
    with:
      version: ${{ matrix.qt-version }}
```

### Conditional Steps

Run steps only on certain conditions:

```yaml
- name: Publish coverage
  if: github.ref == 'refs/heads/main'
  run: codecov -f coverage.xml
```

### Notifications

Integrate with external services:

```yaml
- name: Slack notification
  if: failure()
  uses: 8398a7/action-slack@v3
  with:
    status: ${{ job.status }}
    webhook_url: ${{ secrets.SLACK_WEBHOOK }}
```

## Statistics

### Build Times

| Workflow | Time |
|----------|------|
| Unit Tests | 5-10 min |
| Integration Tests | 25-35 min |
| GUI Tests | 10-15 min |
| E2E Tests | 15-25 min |
| Docker Tests | 15-25 min |
| CodeQL | 20-30 min |
| Release | 20-30 min |
| **Total (parallel)** | **~35-40 min** |

### Resource Usage

| Resource | Limit | Usage |
|----------|-------|-------|
| Storage | 100GB | ~5-10GB |
| Bandwidth | Unlimited | ~500MB |
| Minutes | 2000/month | ~50/build × 20/month = 1000/month |

## Best Practices

1. **Fail Fast**: Stop on first error
2. **Run in Parallel**: Execute independent jobs together
3. **Cache Aggressively**: Reuse expensive computations
4. **Cleanup Always**: Remove artifacts and containers
5. **Monitor Performance**: Track build times
6. **Document Changes**: Update CI when modifying tests
7. **Test Locally First**: Reproduce failures locally before pushing
8. **Use Branch Protection**: Enforce quality standards
9. **Keep Secrets Safe**: Don't commit credentials
10. **Review Logs**: Check artifacts on failure

## Maintenance

### Updating Workflows

When updating workflows:

1. Test changes in a branch
2. Create PR with changes
3. Verify in workflow runs
4. Merge only when green
5. Document changes

### Updating Dependencies

When updating Qt version:

```yaml
env:
  QT_VERSION: "6.6"  # Changed from 6.5

# Also update:
# - mock-servers Docker images
# - Dockerfile.test base image
# - Matrix testing versions
```

### Archiving Workflows

To disable a workflow without deleting:

```bash
# Rename file
mv .github/workflows/old-workflow.yml .github/workflows/.old-workflow.yml.disabled
```

## Support

### Resources

- [GitHub Actions Documentation](https://docs.github.com/en/actions)
- [Qt Testing Guide](https://doc.qt.io/qt-6/qtest.html)
- [Docker Compose Reference](https://docs.docker.com/compose/)
- [CMake Documentation](https://cmake.org/cmake/help/latest/)

### Related Documentation

- `TESTING_INFRASTRUCTURE.md` - Overall testing overview
- `DOCKER_ORCHESTRATION.md` - Docker setup and usage
- `tests/INTEGRATION_TESTS.md` - Integration test reference
- `tests/GUI_TESTS.md` - GUI test reference

---

## Summary

Phase 11 provides:

- ✅ Automated testing on every push and PR
- ✅ Multiple test categories (unit, integration, GUI, E2E)
- ✅ Docker-based testing environment
- ✅ Code quality and security scanning
- ✅ Release automation with Docker image builds
- ✅ Comprehensive artifact management
- ✅ Branch protection integration
- ✅ Detailed test reporting

The infrastructure is now complete and ready for production use with:
- 120+ comprehensive tests
- Full CI/CD automation
- Docker containerization
- GitHub Actions integration
- Code quality analysis
- Automated releases

**All 11 phases complete! 🎉**
