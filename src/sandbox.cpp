#include "sandbox.hpp"
#include <unistd.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <fcntl.h>
#include <poll.h>
#include <cstring>
#include <chrono>
#include <sstream>
#include <fstream>
#include <csignal>
#include <iostream>

#if defined(__linux__)
#include <sched.h>
#include <sys/mount.h>
#endif

namespace cinderpipe {

using Clock = std::chrono::steady_clock;

#if defined(__linux__)
static bool fileWritable(const std::string& path) {
    return access(path.c_str(), W_OK) == 0;
}

// Returns true if a usable cgroup v2 subtree was set up for this step; cgroupPath
// is filled in with the directory to write pids into (handled by caller after fork).
static bool setupCgroupV2(const std::string& stepName, long memLimitMb, std::string& outDir) {
    const std::string base = "/sys/fs/cgroup";
    if (!fileWritable(base)) return false;
    std::string dir = base + "/cinderpipe-" + stepName + "-" + std::to_string(getpid());
    if (mkdir(dir.c_str(), 0755) != 0) return false;

    std::ofstream memMax(dir + "/memory.max");
    if (memMax.is_open()) {
        memMax << (memLimitMb * 1024 * 1024);
    }
    std::ofstream pidsMax(dir + "/pids.max");
    if (pidsMax.is_open()) {
        pidsMax << 64;
    }
    outDir = dir;
    return true;
}

static void addSelfToCgroup(const std::string& dir) {
    std::ofstream procs(dir + "/cgroup.procs");
    if (procs.is_open()) procs << getpid();
}

static void cleanupCgroup(const std::string& dir) {
    if (!dir.empty()) rmdir(dir.c_str());
}
#endif

static void applyRlimits(long memLimitMb, long cpuLimitSec) {
#if defined(__linux__)
    // RLIMIT_AS is a reasonably reliable memory cap on Linux. On macOS, the
    // dynamic linker needs a much larger address-space reservation just to
    // start /bin/sh, so enforcing a tight RLIMIT_AS there makes fork()/exec()
    // fail outright rather than limiting the workload - so we skip it there.
    struct rlimit rl;
    rl.rlim_cur = rl.rlim_max = (rlim_t)(memLimitMb * 1024L * 1024L);
    setrlimit(RLIMIT_AS, &rl);
#else
    (void)memLimitMb;
#endif
    struct rlimit cpu;
    cpu.rlim_cur = cpu.rlim_max = (rlim_t)cpuLimitSec;
    setrlimit(RLIMIT_CPU, &cpu);

#if defined(__linux__) && defined(RLIMIT_NPROC)
    // RLIMIT_NPROC is a per-user process count on macOS (not per-process),
    // so setting it here would fight with the rest of the user's session;
    // only apply it on Linux where it behaves as a sane per-process cap.
    struct rlimit nproc;
    nproc.rlim_cur = nproc.rlim_max = 64;
    setrlimit(RLIMIT_NPROC, &nproc);
#endif
}

static std::string drainPipe(int fd) {
    std::string out;
    char buf[4096];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        out.append(buf, (size_t)n);
    }
    return out;
}

StepResult runStepIsolated(const Step& step) {
    StepResult result;
    result.name = step.name;

    int outPipe[2], errPipe[2];
    if (pipe(outPipe) != 0 || pipe(errPipe) != 0) {
        result.exitCode = -1;
        result.warning = "failed to create pipes";
        return result;
    }

#if defined(__linux__)
    bool usedCgroups = false;
    std::string cgroupDir;
    usedCgroups = setupCgroupV2(step.name, step.memLimitMb, cgroupDir);
#endif

    auto start = Clock::now();
    pid_t pid = fork();
    if (pid < 0) {
        result.exitCode = -1;
        result.warning = "fork() failed: " + std::string(strerror(errno));
        close(outPipe[0]); close(outPipe[1]); close(errPipe[0]); close(errPipe[1]);
        return result;
    }

    if (pid == 0) {
        // Child. Put it in its own process group so a timeout can kill the
        // whole subtree (e.g. "sleep 5" spawned by /bin/sh -c), not just sh.
        setpgid(0, 0);
        close(outPipe[0]);
        close(errPipe[0]);
        dup2(outPipe[1], STDOUT_FILENO);
        dup2(errPipe[1], STDERR_FILENO);
        close(outPipe[1]);
        close(errPipe[1]);

#if defined(__linux__)
        bool nsOk = (unshare(CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWUTS) == 0);
        if (nsOk) {
            // Best-effort: make our mount namespace private so step output
            // about mounts doesn't leak to the host.
            mount(nullptr, "/", nullptr, MS_PRIVATE | MS_REC, nullptr);
        }
        if (usedCgroups) {
            addSelfToCgroup(cgroupDir);
        }
#endif
        applyRlimits(step.memLimitMb, step.cpuLimitSec);

        execl("/bin/sh", "sh", "-c", step.cmd.c_str(), (char*)nullptr);
        // execl failed.
        std::cerr << "cinderpipe: exec failed: " << strerror(errno) << "\n";
        _exit(127);
    }

    // Parent.
    close(outPipe[1]);
    close(errPipe[1]);

    // Poll both pipes + wait with a timeout.
    std::string outBuf, errBuf;
    bool outClosed = false, errClosed = false;
    bool timedOut = false;
    int status = 0;
    bool exited = false;

    while (!exited) {
        struct pollfd fds[2];
        int nfds = 0;
        int outIdx = -1, errIdx = -1;
        if (!outClosed) { fds[nfds] = {outPipe[0], POLLIN, 0}; outIdx = nfds++; }
        if (!errClosed) { fds[nfds] = {errPipe[0], POLLIN, 0}; errIdx = nfds++; }

        double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        double remaining = step.timeoutSec - elapsed;
        if (remaining <= 0) {
            killpg(pid, SIGKILL);
            timedOut = true;
        }

        int pollTimeoutMs = timedOut ? 100 : std::min(200.0, std::max(10.0, remaining * 1000));
        if (nfds > 0) {
            int rc = poll(fds, nfds, pollTimeoutMs);
            if (rc > 0) {
                if (outIdx >= 0 && (fds[outIdx].revents & (POLLIN | POLLHUP))) {
                    char buf[4096];
                    ssize_t n = read(outPipe[0], buf, sizeof(buf));
                    if (n > 0) outBuf.append(buf, (size_t)n);
                    else outClosed = true;
                }
                if (errIdx >= 0 && (fds[errIdx].revents & (POLLIN | POLLHUP))) {
                    char buf[4096];
                    ssize_t n = read(errPipe[0], buf, sizeof(buf));
                    if (n > 0) errBuf.append(buf, (size_t)n);
                    else errClosed = true;
                }
            }
        }

        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            exited = true;
        } else if (nfds == 0) {
            // Pipes closed but process hasn't reported exit yet; block briefly.
            usleep(5000);
        }
    }

    // Drain any remaining buffered data.
    outBuf += drainPipe(outPipe[0]);
    errBuf += drainPipe(errPipe[0]);
    close(outPipe[0]);
    close(errPipe[0]);

#if defined(__linux__)
    if (usedCgroups) cleanupCgroup(cgroupDir);
#endif

    result.durationSec = std::chrono::duration<double>(Clock::now() - start).count();
    result.stdoutData = outBuf;
    result.stderrData = errBuf;
    result.timedOut = timedOut;
    result.exitCode = timedOut ? -1 : (WIFEXITED(status) ? WEXITSTATUS(status) : -1);

#if defined(__linux__)
    if (usedCgroups) result.isolationMode = "namespaces+cgroups-v2";
    else result.isolationMode = "namespaces (no cgroups)";
    if (!usedCgroups) {
        result.warning = "cgroups v2 not writable (no root / restricted env) - "
                          "falling back to setrlimit for memory/CPU limits";
    }
#else
    result.isolationMode = "rlimit-fallback";
    result.warning = "Linux namespaces/cgroups unavailable on this platform - "
                      "running as a plain isolated subprocess with setrlimit limits only";
#endif

    return result;
}

} // namespace cinderpipe
