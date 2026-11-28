#include "pipeline.hpp"
#include "sandbox.hpp"
#include "report.hpp"
#include <iostream>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <pipeline-spec-file>\n";
        return 1;
    }

    auto pipelineOpt = cinderpipe::parsePipelineFile(argv[1]);
    if (!pipelineOpt) {
        std::cerr << "cinderpipe: could not open pipeline file '" << argv[1] << "'\n";
        return 1;
    }
    auto& pipeline = *pipelineOpt;

    if (pipeline.steps.empty()) {
        std::cerr << "cinderpipe: pipeline file has no steps\n";
        return 1;
    }

    std::cout << "cinderpipe: running pipeline '" << pipeline.name
              << "' with " << pipeline.steps.size() << " step(s)\n";

    std::vector<cinderpipe::StepResult> results;
    for (auto& step : pipeline.steps) {
        std::cout << "-> running step '" << step.name << "': " << step.cmd << "\n";
        auto r = cinderpipe::runStepIsolated(step);
        if (!r.warning.empty()) {
            std::cout << "   [warn] " << r.warning << "\n";
        }
        results.push_back(r);
        if (r.exitCode != 0 || r.timedOut) {
            std::cout << "   step failed, stopping pipeline.\n";
            break;
        }
    }

    bool ok = cinderpipe::printReport(pipeline.name, results);
    return ok ? 0 : 1;
}
