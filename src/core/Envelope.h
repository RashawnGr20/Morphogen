#pragma once
#include "core/Diagnostic.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace morphogen {

constexpr int kEnvelopeSchemaVersion = 1;

nlohmann::json makeEnvelope();

void addError(nlohmann::json& envelope, const std::string& code, const std::string& message,
              const std::string& hint, const std::optional<std::string>& path = std::nullopt);

void addError(nlohmann::json& envelope, const Diagnostic& diagnostic);

}
