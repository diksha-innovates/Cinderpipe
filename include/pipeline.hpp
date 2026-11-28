#pragma once
#include <string>
#include <vector>
#include <optional>

namespace cinderpipe {

struct Step {
    std::string name;
    std::string cmd;
    long timeoutSec = 30;
    long memLimitMb = 256;
    long cpuLimitSec = 20;
};

struct Pipeline {
    std::string name = "pipeline";
    std::vector<Step> steps;
};

// Parses a simple key=value / "step <name>" block format (not full YAML).
// Returns std::nullopt if the file can't be opened.
std::optional<Pipeline> parsePipelineFile(const std::string& path);

// Parses from an in-memory string (used by tests).
Pipeline parsePipelineString(const std::string& content);

} // namespace cinderpipe
