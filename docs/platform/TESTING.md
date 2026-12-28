# Testing

The repository separates fast host checks from behavior that only real PS5
hardware can prove.

## Commands

| Command | Scope |
| --- | --- |
| `make test-deps` | Fetch and verify the pinned host-only GoogleTest source. |
| `make test-unit` | Compile and run the host-native GoogleTest application tests, under the address and undefined-behaviour sanitizers, in a new random order each time and in parts side by side. |
| `make test-race` | The same tests built with ThreadSanitizer (in `build/tests-race`), for the code that runs on threads of its own. |
| `make test-integration` | Exercise repository scripts through subprocesses and temporary files. |
| `make test` | Run both host test suites. |
| `make fuzz` | Build the fuzz programs in `tests/fuzz` and run each for a minute; see [tests/fuzz/README.md](../../tests/fuzz/README.md). |
| `make check` | Run linting, all host tests, the race check, and a complete folder build. |

GitHub Actions runs `make test-unit` and `make test-integration` as separate
Ubuntu steps, so every pull request executes both layers with clear failure
reporting, and `make test-race` in a job of its own ("Race check") beside
them: a race it finds fails that check, and a release, which waits for the
build alone, is not held back by it. Host tests must remain deterministic,
must never contact a console, and must be safe to run in parallel with
unrelated console work. The first unit-test run downloads a pinned GoogleTest
archive after verifying its SHA-256; later runs reuse `.deps/test/`.

Run one test or suite with normal GoogleTest arguments:

```bash
make test-unit GTEST_ARGS='--gtest_filter=AssetTextTest.MissingAssetUsesFallback'
```

The order of the tests changes with every run, so that a test which leans on
what another left behind shows itself. The tests run in parts side by side
(`tools/run-tests.sh`), one a core and eight at most: one after the other they
take a quarter of an hour. Each part has a temporary folder of its own and,
where the system lets everyone make one, a network of its own. A run prints its
order's seed and the number of parts; the same two run that order again:

```bash
make test-unit TEST_SEED=4242 TEST_SHARDS=8
```

`TEST_SHARDS=1` runs them in one program, with its output as it comes. What each
part said is in `build/tests/parts/`.

A test that starts a server takes a free port (`tests/unit/free_port.hpp`),
never a number written in the test: two runs of the suite on one machine (the
tests and the race check, two checkouts) would fight over it.

`make test-race` takes the same variables. ThreadSanitizer and the
address sanitizer cannot share a program, which is why the race check is a
build of its own; it reports two threads touching the same memory without a
lock between them, even when the run happened to go well.

## Unit-test policy

Write unit tests for reusable logic with meaningful behavior: parsers, state
transitions, bounds handling, input mapping, protocol messages, resource
ownership, and error paths. Keep platform calls behind a small boundary so the
logic can compile and run on Linux without a PS5 or proprietary SDK.

The starter suite in `tests/test_demo_renderer.cpp` uses GoogleTest to validate
fallback, line-ending, truncation, and null-termination behavior for packaged
text assets. GoogleTest is a host-only development dependency: it is never
compiled into `eboot.bin`, `libc.prx`, or a PS5 package.

Do not add tests for trivial constants or one-line drawing calls merely to
increase a coverage percentage. Test observable contracts and regressions.

## Host integration tests

`tests/test_tools.py` invokes complete repository scripts with temporary input
and controlled environment variables. Use this level for metadata updates,
build orchestration, package validation, and deployment resolution. Network
operations must be mocked or use an explicit dry-run mode; host CI must never
contact a console.

Each test must clean up its files, avoid shared mutable state, and include the
failure case that would have caught the associated bug.

## PS5 integration validation

Rendering, controller input, AudioOut, mounted paths, launch/closure behavior,
and firmware compatibility require hardware validation. A passing host suite
does not prove those properties.

For a hardware milestone:

1. Build an exact candidate from a clean commit and record its digest.
2. Acquire the shared console lock only for the test window.
3. Deploy the title through the documented LAN-only procedure.
4. Capture the expected visual result and relevant logs.
5. Close the title, release the lock, and record firmware, loader, result, and
   artifact identity.
6. Commit the validation record separately from the implementation when the
   project workflow requires one.

Follow [Deployment](DEPLOYMENT.md) and the separate
[PS5 Homebrew Development Protocol](https://github.com/blackbearreloaded/ps5-homebrew-dev-protocol)
for console coordination, evidence collection, and milestone policy.

## Adding tests

- Add GoogleTest cases to C++ files under `tests/`; the `test-unit` recipe owns
  their host-only compilation.
- Add Python subprocess tests as `tests/test_*.py`; discovery is automatic.
- Preserve the GPL header on every test source.
- Run `make test`, `make lint`, and `make` before submitting a change; add
  `make test-race` when the change has a thread in it, and `make fuzz` when it
  reads bytes from a file or the network.
- Reserve real-console claims for recorded hardware results.
