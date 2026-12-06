#include "core/JsonReader.h"

#include <cmath>
#include <utility>

namespace morphogen {

using nlohmann::json;

std::string pointerToken(const std::string& key)
{
    std::string token;
    for (const char c : key) {
        if (c == '~') {
            token += "~0";
        } else if (c == '/') {
            token += "~1";
        } else {
            token += c;
        }
    }
    return token;
}

void addDiagnostic(std::vector<Diagnostic>& errors, const char* code, std::string path,
                   std::string message, std::string hint)
{
    errors.push_back(Diagnostic{code, std::move(path), std::move(message), std::move(hint)});
}

bool expectObject(const json& value, const std::string& path, const std::string& mustBe,
                  const std::string& hint, std::vector<Diagnostic>& errors)
{
    if (value.is_object()) {
        return true;
    }
    addDiagnostic(errors, "INVALID_TYPE", path, mustBe + ", got " + value.type_name(), hint);
    return false;
}

JsonReader::JsonReader(const json& object, std::string path, std::vector<Diagnostic>& errors)
    : object_(object), path_(std::move(path)), errors_(errors)
{}

void JsonReader::allowOnly(std::initializer_list<const char*> keys, const std::string& hint)
{
    std::string allowedText;
    for (const char* key : keys) {
        if (!allowedText.empty()) {
            allowedText += ", ";
        }
        allowedText += key;
    }
    for (const auto& item : object_.items()) {
        bool known = false;
        for (const char* key : keys) {
            if (item.key() == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            addDiagnostic(errors_, "UNKNOWN_FIELD", path_ + "/" + pointerToken(item.key()),
                          "unknown field \"" + item.key() + "\"",
                          hint.empty() ? "allowed fields: " + allowedText : hint);
        }
    }
}

bool JsonReader::has(const char* key) const
{
    return object_.find(key) != object_.end();
}

const json* JsonReader::find(const char* key, Need need, const std::string& hint)
{
    const auto it = object_.find(key);
    if (it == object_.end()) {
        if (need == Need::Required) {
            report("MISSING_FIELD", key, std::string("missing field \"") + key + "\"", hint);
        }
        return nullptr;
    }
    return &*it;
}

ReadStatus JsonReader::string(const char* key, std::string& out, Need need, const std::string& hint)
{
    const json* value = find(key, need, hint);
    if (value == nullptr) {
        return ReadStatus::Absent;
    }
    if (!value->is_string()) {
        report("INVALID_TYPE", key,
               std::string(key) + " must be a string, got " + value->type_name(),
               std::string("write ") + key + " in double quotes");
        return ReadStatus::Bad;
    }
    out = value->get<std::string>();
    return ReadStatus::Ok;
}

ReadStatus JsonReader::number(const char* key, double& out, Need need, const std::string& hint)
{
    const json* value = find(key, need, hint);
    if (value == nullptr) {
        return ReadStatus::Absent;
    }
    if (!value->is_number()) {
        report("INVALID_TYPE", key,
               std::string(key) + " must be a number, got " + value->type_name(),
               std::string("write ") + key + " as a plain number, without quotes");
        return ReadStatus::Bad;
    }
    const double number = value->get<double>();
    if (!std::isfinite(number)) {
        report("INVALID_VALUE", key, std::string(key) + " is not finite",
               std::string(key) + " must be a finite number");
        return ReadStatus::Bad;
    }
    out = number;
    return ReadStatus::Ok;
}

ReadStatus JsonReader::integer(const char* key, long long& out, Need need, const std::string& hint)
{
    const json* value = find(key, need, hint);
    if (value == nullptr) {
        return ReadStatus::Absent;
    }
    if (!value->is_number_integer()) {
        report("INVALID_TYPE", key,
               std::string(key) + " must be a whole number, got " + value->type_name(), hint);
        return ReadStatus::Bad;
    }
    out = value->get<long long>();
    return ReadStatus::Ok;
}

const json* JsonReader::object(const char* key, Need need, const std::string& hint)
{
    const json* value = find(key, need, hint);
    if (value == nullptr) {
        return nullptr;
    }
    if (!value->is_object()) {
        report("INVALID_TYPE", key,
               std::string(key) + " must be an object, got " + value->type_name(),
               std::string("write ") + key + " as { ... }");
        return nullptr;
    }
    return value;
}

const json* JsonReader::array(const char* key, Need need, const std::string& hint)
{
    const json* value = find(key, need, hint);
    if (value == nullptr) {
        return nullptr;
    }
    if (!value->is_array()) {
        report("INVALID_TYPE", key,
               std::string(key) + " must be an array, got " + value->type_name(),
               std::string("write ") + key + " as [ {...}, {...} ]");
        return nullptr;
    }
    return value;
}

void JsonReader::report(const char* code, const char* key, std::string message, std::string hint)
{
    addDiagnostic(errors_, code, pathOf(key), std::move(message), std::move(hint));
}

void JsonReader::reportHere(const char* code, std::string message, std::string hint)
{
    addDiagnostic(errors_, code, path_, std::move(message), std::move(hint));
}

std::string JsonReader::pathOf(const char* key) const
{
    return path_ + "/" + pointerToken(key);
}

const std::string& JsonReader::path() const
{
    return path_;
}

}
