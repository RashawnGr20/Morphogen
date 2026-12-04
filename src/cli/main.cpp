#include "core/Version.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <iostream>
#include <string>

namespace {

using nlohmann::json;

json makeEnvelope()
{
    return json{
        {"ok", true},
        {"schema_version", 1},
        {"data", json::object()},
        {"warnings", json::array()},
        {"errors", json::array()},
    };
}

void addError(json& envelope, const std::string& code, const std::string& message,
              const std::string& hint)
{
    envelope["ok"] = false;
    envelope["errors"].push_back(
        {{"code", code}, {"path", ""}, {"message", message}, {"hint", hint}});
}

}

int main(int argc, char** argv)
{
    const auto start = std::chrono::steady_clock::now();
    json envelope = makeEnvelope();

    const std::string command = argc > 1 ? argv[1] : "";
    if (argc == 2 && command == "--version") {
        envelope["data"] = {{"name", "morphogen"}, {"version", std::string(morphogen::version())}};
    } else if (argc < 2) {
        addError(envelope, "NO_COMMAND", "no command given", "try: morphogen-cli --version");
    } else {
        addError(envelope, "UNKNOWN_ARGUMENT",
                 "unrecognized arguments starting at '" + command + "'",
                 "the only command so far is --version");
    }

    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::steady_clock::now() - start;
    envelope["timing_ms"] = {{"total", elapsed.count()}};

    std::cout << envelope.dump() << '\n';
    return 0;
}
