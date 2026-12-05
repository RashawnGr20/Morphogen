#include "core/DebugPattern.h"
#include "core/Envelope.h"
#include "core/Png.h"
#include "core/Version.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace morphogen::cli {

using nlohmann::json;

constexpr int kDefaultScale = 16;
constexpr int kMaxScale = 64;

const char* const kUsageHint = "commands: --version | debug-pattern --out <file.png> [--scale N]";

std::optional<int> parseInt(const std::string& text)
{
    if (text.empty()) {
        return std::nullopt;
    }
    std::size_t used = 0;
    try {
        const int value = std::stoi(text, &used);
        if (used != text.size()) {
            return std::nullopt;
        }
        return value;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

void runVersion(const std::vector<std::string>& args, json& envelope)
{
    if (!args.empty()) {
        addError(envelope, "UNKNOWN_ARGUMENT",
                 "--version takes no arguments, got '" + args[0] + "'", kUsageHint);
        return;
    }
    envelope["data"] = {{"name", "morphogen"}, {"version", std::string(version())}};
}

void runDebugPattern(const std::vector<std::string>& args, json& envelope)
{
    std::optional<std::string> out;
    int scale = kDefaultScale;
    for (std::size_t n = 0; n < args.size(); ++n) {
        const std::string& arg = args[n];
        if (arg == "--out" || arg == "--scale") {
            if (n + 1 >= args.size()) {
                addError(envelope, "MISSING_ARGUMENT", arg + " needs a value", kUsageHint);
                return;
            }
            const std::string& value = args[++n];
            if (arg == "--out") {
                out = value;
                continue;
            }
            const std::optional<int> parsed = parseInt(value);
            if (!parsed || *parsed < 1 || *parsed > kMaxScale) {
                addError(envelope, "INVALID_ARGUMENT",
                         "--scale must be a whole number from 1 to " + std::to_string(kMaxScale) +
                             ", got '" + value + "'",
                         "try --scale " + std::to_string(kDefaultScale));
                return;
            }
            scale = *parsed;
        } else {
            addError(envelope, "UNKNOWN_ARGUMENT", "debug-pattern does not accept '" + arg + "'",
                     kUsageHint);
            return;
        }
    }
    if (!out) {
        addError(envelope, "MISSING_ARGUMENT", "debug-pattern needs --out <file.png>",
                 "try: morphogen-cli debug-pattern --out debug_pattern.png");
        return;
    }

    const ImageRgb8 image = upscaleNearest(
        colorize(makeDebugPattern(), ValueRange{0.0, 1.0}, Colormap::Viridis), scale);
    const std::vector<std::uint8_t> bytes = encodePng(image);
    if (!writeFile(std::filesystem::path(*out), bytes)) {
        addError(envelope, "WRITE_FAILED", "could not write '" + *out + "'",
                 "check that the folder exists and is writable");
        return;
    }
    envelope["data"] = {
        {"path", *out},
        {"width", image.width},
        {"height", image.height},
        {"bytes", bytes.size()},
    };
}

void run(const std::vector<std::string>& args, json& envelope)
{
    if (args.empty()) {
        addError(envelope, "NO_COMMAND", "no command given", kUsageHint);
        return;
    }
    const std::string& command = args[0];
    const std::vector<std::string> rest(args.begin() + 1, args.end());
    if (command == "--version") {
        runVersion(rest, envelope);
    } else if (command == "debug-pattern") {
        runDebugPattern(rest, envelope);
    } else {
        addError(envelope, "UNKNOWN_ARGUMENT", "unknown command '" + command + "'", kUsageHint);
    }
}

}

int main(int argc, char** argv)
{
    const auto start = std::chrono::steady_clock::now();
    nlohmann::json envelope = morphogen::makeEnvelope();
    int exitCode = 0;

    try {
        morphogen::cli::run(std::vector<std::string>(argv + 1, argv + argc), envelope);
    } catch (const std::exception& e) {
        envelope = morphogen::makeEnvelope();
        morphogen::addError(envelope, "INTERNAL_ERROR", e.what(),
                            "this is an engine bug, not a problem with the arguments");
        std::cerr << "morphogen-cli: internal error: " << e.what() << '\n';
        exitCode = 1;
    }

    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::steady_clock::now() - start;
    envelope["timing_ms"] = {{"total", elapsed.count()}};

    std::cout << envelope.dump() << '\n';
    return exitCode;
}
