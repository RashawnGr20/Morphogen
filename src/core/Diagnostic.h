#pragma once
#include <optional>
#include <string>

namespace morphogen {

struct Diagnostic
{
    std::string code;
    std::optional<std::string> path;
    std::string message;
    std::string hint;
};

}
