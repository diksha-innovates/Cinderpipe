#include "pipeline.hpp"
#include <fstream>
#include <sstream>
#include <algorithm>

namespace cinderpipe {

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

Pipeline parsePipelineString(const std::string& content) {
    Pipeline pipeline;
    std::istringstream iss(content);
    std::string line;
    Step* current = nullptr;

    while (std::getline(iss, line)) {
        std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;

        if (trimmed.rfind("pipeline", 0) == 0 && trimmed.find('=') == std::string::npos) {
            // "pipeline <name>"
            std::istringstream ls(trimmed);
            std::string kw;
            ls >> kw;
            std::string rest;
            std::getline(ls, rest);
            pipeline.name = trim(rest);
            continue;
        }

        if (trimmed.rfind("step", 0) == 0 && trimmed.find('=') == std::string::npos) {
            std::istringstream ls(trimmed);
            std::string kw;
            ls >> kw;
            std::string rest;
            std::getline(ls, rest);
            pipeline.steps.push_back(Step{});
            current = &pipeline.steps.back();
            current->name = trim(rest);
            continue;
        }

        size_t eq = trimmed.find('=');
        if (eq == std::string::npos || current == nullptr) continue;
        std::string key = trim(trimmed.substr(0, eq));
        std::string value = trim(trimmed.substr(eq + 1));

        if (key == "cmd") current->cmd = value;
        else if (key == "timeout_sec") current->timeoutSec = std::stol(value);
        else if (key == "mem_limit_mb") current->memLimitMb = std::stol(value);
        else if (key == "cpu_limit_sec") current->cpuLimitSec = std::stol(value);
    }
    return pipeline;
}

std::optional<Pipeline> parsePipelineFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return std::nullopt;
    std::ostringstream ss;
    ss << f.rdbuf();
    return parsePipelineString(ss.str());
}

} // namespace cinderpipe
