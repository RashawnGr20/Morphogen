#include "core/Envelope.h"

namespace morphogen {

nlohmann::json makeEnvelope()
{
    return nlohmann::json{
        {"ok", true},
        {"schema_version", kEnvelopeSchemaVersion},
        {"data", nlohmann::json::object()},
        {"warnings", nlohmann::json::array()},
        {"errors", nlohmann::json::array()},
    };
}

void addError(nlohmann::json& envelope, const std::string& code, const std::string& message,
              const std::string& hint, const std::optional<std::string>& path)
{
    envelope["ok"] = false;
    envelope["errors"].push_back({
        {"code", code},
        {"path", path ? nlohmann::json(*path) : nlohmann::json(nullptr)},
        {"message", message},
        {"hint", hint},
    });
}

void addError(nlohmann::json& envelope, const Diagnostic& diagnostic)
{
    addError(envelope, diagnostic.code, diagnostic.message, diagnostic.hint, diagnostic.path);
}

}
