# Cinderpipe

A minimal sandboxed CI/build-step runner. It reads a simple pipeline spec,
runs each step in as much isolation as the host will allow (Linux namespaces
+ cgroups v2 CPU/memory limits when privileged; a plain rlimit'd subprocess
otherwise), captures stdout/stderr/exit code per step, enforces a timeout,
and prints a build report.

## Problem it solves

Shared CI runners regularly get wrecked by one misbehaving build step: a
runaway `make` that forks forever, a test that leaks memory until the box
swaps to death, or a script that never exits and blocks the whole pipeline
for everyone else. The fix in real CI systems (GitHub Actions runners,
GitLab's Docker executor, Buildkite agents) is to run each step in its own
isolated namespace with hard CPU/memory/time limits, so one bad step fails
loudly and locally instead of taking the whole machine down. Cinderpipe
implements that core idea at a small, readable scale: per-step isolation,
resource limits, a timeout, and a report — and it's explicit about *when*
it can't actually isolate (no root, no cgroup access) so a CI operator never
gets a false sense of safety.

## Architecture

```
  pipeline.cinder  --parse-->  Pipeline { steps[] }
                                      |
                                      v
                     for each step: runStepIsolated()
                                      |
                 +--------------------+--------------------+
                 |                                         |
        privileged Linux host                      unprivileged / non-Linux
                 |                                         |
   unshare(NEWPID|NEWNS|NEWUTS)              plain fork() + exec("/bin/sh -c ...")
   + cgroups v2 memory.max / pids.max                       |
                 |                                          |
                 +--------------------+--------------------+
                                      |
                        setrlimit(CPU, AS, NPROC) always applied
                        poll() stdout/stderr pipes + enforce wall timeout
                        killpg() on timeout (kills the whole step subtree)
                                      |
                                      v
                           StepResult{exit, stdout, stderr, duration}
                                      |
                                      v
                              printReport() -> pass/fail per step, totals
```

Each step runs as its own child process with its stdout/stderr redirected
through pipes that the parent `poll()`s. If the step doesn't finish within
its configured `timeout_sec`, Cinderpipe sends `SIGKILL` to the step's whole
process group (so `sh -c "sleep 999"` actually dies, not just the `sh`), and
reports it as `TIMED OUT` rather than hanging the pipeline.

## Pipeline spec format

A tiny key=value format, not full YAML (kept dependency-free):

```
pipeline demo-ci

step build
cmd = make -j4
timeout_sec = 30
mem_limit_mb = 512
cpu_limit_sec = 20

step test
cmd = ./run_tests.sh
timeout_sec = 60
```

## Build & run

```bash
cmake -B build -S .
cmake --build build
ctest --test-dir build        # runs the parser unit test

./scripts/run_demo.sh          # builds (if needed) and runs the example pipeline
```

`examples/demo-pipeline.cinder` runs three normal steps and one step that
deliberately exceeds its timeout, so the demo shows both the happy path and
the sandbox killing a runaway step.

### Running with real namespace/cgroup isolation

On a Linux box with root (or `CAP_SYS_ADMIN` + a writable cgroup v2
hierarchy at `/sys/fs/cgroup`), Cinderpipe will automatically:
- `unshare()` a new PID/mount/UTS namespace per step,
- create a `cinderpipe-<step>-<pid>` cgroup and set `memory.max`/`pids.max`.

Without that privilege (e.g. inside a container, CI-in-CI, or on macOS during
development), it logs a clear `[warn]` line and falls back to a plain
`fork()`/`exec()` with `setrlimit` CPU/address-space/process-count caps —
this is the path exercised in this repo's demo and in its development
environment.

## What was hard / interesting

- Killing the *whole* step, not just the immediate child: `/bin/sh -c "sleep
  5"` forks `sleep` as a grandchild, so a plain `kill(pid, SIGKILL)` on
  timeout leaves `sleep` running as an orphan. Fixed by `setpgid(0,0)` in the
  child and `killpg()` from the parent on timeout.
- Making the memory rlimit cross-platform-safe: `RLIMIT_AS` is a solid memory
  cap on Linux, but on macOS the dynamic linker needs a large address-space
  reservation just to start `/bin/sh`, so a tight `RLIMIT_AS` there makes
  `fork`/`exec` fail outright instead of limiting the workload — the code
  detects the platform and only applies it on Linux.
- Designing the isolation path so the "no privilege" fallback isn't a stub:
  it still gives real CPU-time and memory caps and a real timeout, it just
  can't guarantee namespace-level isolation — and the tool says so explicitly
  in the report instead of silently degrading.
- Non-blocking I/O multiplexing of a child's stdout+stderr with a wall-clock
  timeout using `poll()`, without losing buffered output when the step is
  killed mid-write.

## Resume bullets

- Built a C++17 CI-step sandbox that isolates build commands with Linux
  namespaces and cgroups v2 (memory/PID limits) on privileged hosts, with an
  automatic, clearly-logged fallback to rlimit-based isolation on restricted
  environments.
- Implemented wall-clock timeout enforcement that kills a step's entire
  process subtree via process groups, preventing runaway child processes
  from blocking a pipeline indefinitely.
- Designed a dependency-free pipeline spec parser and per-step build report
  generator, with unit tests run via CTest.
- Verified the isolation fallback path end-to-end in an unprivileged dev
  environment, ensuring the tool degrades gracefully instead of failing
  outright when sandboxing primitives are unavailable.
