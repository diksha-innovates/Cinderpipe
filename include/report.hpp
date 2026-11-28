#pragma once
#include <vector>
#include <string>
#include "sandbox.hpp"

namespace cinderpipe {

// Renders a human-readable build report to stdout and returns true if all
// steps succeeded (exit code 0, not timed out).
bool printReport(const std::string& pipelineName, const std::vector<StepResult>& results);

} // namespace cinderpipe
