#include "report.hpp"
#include <iostream>
#include <iomanip>

namespace cinderpipe {

bool printReport(const std::string& pipelineName, const std::vector<StepResult>& results) {
    std::cout << "\n================ Cinderpipe Build Report ================\n";
    std::cout << "Pipeline: " << pipelineName << "\n";
    std::cout << "-----------------------------------------------------------\n";

    bool allOk = true;
    double totalTime = 0;
    for (auto& r : results) {
        bool ok = (r.exitCode == 0 && !r.timedOut);
        allOk = allOk && ok;
        totalTime += r.durationSec;

        std::cout << "[" << (ok ? "PASS" : "FAIL") << "] step: " << r.name << "\n";
        std::cout << "       isolation : " << r.isolationMode << "\n";
        std::cout << "       duration  : " << std::fixed << std::setprecision(2)
                   << r.durationSec << "s\n";
        if (r.timedOut) {
            std::cout << "       result    : TIMED OUT\n";
        } else {
            std::cout << "       exit code : " << r.exitCode << "\n";
        }
        if (!r.warning.empty()) {
            std::cout << "       warning   : " << r.warning << "\n";
        }
        if (!r.stdoutData.empty()) {
            std::cout << "       stdout    : " << r.stdoutData.substr(0, 400);
            if (r.stdoutData.size() > 400) std::cout << "... (truncated)";
            if (r.stdoutData.back() != '\n') std::cout << "\n";
        }
        if (!r.stderrData.empty()) {
            std::cout << "       stderr    : " << r.stderrData.substr(0, 400);
            if (r.stderrData.size() > 400) std::cout << "... (truncated)";
            if (r.stderrData.back() != '\n') std::cout << "\n";
        }
        std::cout << "-----------------------------------------------------------\n";
    }

    std::cout << "Total steps: " << results.size()
              << "  |  Total time: " << std::fixed << std::setprecision(2) << totalTime << "s\n";
    std::cout << "Overall result: " << (allOk ? "SUCCESS" : "FAILURE") << "\n";
    std::cout << "===========================================================\n\n";
    return allOk;
}

} // namespace cinderpipe
