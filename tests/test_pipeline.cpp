#include "pipeline.hpp"
#include <cassert>
#include <iostream>

int main() {
    std::string spec =
        "pipeline demo\n"
        "\n"
        "step build\n"
        "cmd = echo building\n"
        "timeout_sec = 10\n"
        "mem_limit_mb = 128\n"
        "\n"
        "step test\n"
        "cmd = echo testing\n"
        "timeout_sec = 20\n";

    auto p = cinderpipe::parsePipelineString(spec);
    assert(p.name == "demo");
    assert(p.steps.size() == 2);
    assert(p.steps[0].name == "build");
    assert(p.steps[0].cmd == "echo building");
    assert(p.steps[0].timeoutSec == 10);
    assert(p.steps[0].memLimitMb == 128);
    assert(p.steps[1].name == "test");
    assert(p.steps[1].cmd == "echo testing");
    assert(p.steps[1].timeoutSec == 20);

    std::cout << "test_pipeline: all assertions passed\n";
    return 0;
}
