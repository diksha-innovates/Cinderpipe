#pragma once
#include <string>
#include "pipeline.hpp"

namespace cinderpipe {

struct StepResult {
    std::string name;
    int exitCode = -1;
    bool timedOut = false;
    double durationSec = 0.0;
    std::string stdoutData;
    std::string stderrData;
    std::string isolationMode; // "namespaces+cgroups", "namespaces", "rlimit-fallback"
    std::string warning;       // non-empty if we had to degrade isolation
};

// Runs a single step as isolated as this environment allows:
//  1. Try Linux namespaces (PID/mount/UTS via unshare) + cgroups v2 limits.
//  2. If that fails (no privilege, not Linux, cgroup fs not writable), fall
//     back to a plain fork/exec with setrlimit-based CPU/memory/file limits,
//     and record a clear warning in the result.
StepResult runStepIsolated(const Step& step);

} // namespace cinderpipe
