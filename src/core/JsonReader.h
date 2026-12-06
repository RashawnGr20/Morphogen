#pragma once
#include "core/Diagnostic.h"

#include <nlohmann/json.hpp>

#include <initializer_list>
#include <string>
#include <vector>

namespace morphogen {

enum class ReadStatus
{
    Absent,
    Ok,
    Bad
};

enum class Need
{
    Required,
    Optional
};

std::string pointerToken(const std::string& key);

void addDiagnostic(std::vector<Diagnostic>& errors, const char* code, std::string path,
                   std::string message, std::string hint);

bool expectObject(const nlohmann::json& value, const std::string& path, const std::string& mustBe,
                  const std::string& hint, std::vector<Diagnostic>& errors);

class JsonReader
{
  public:
    JsonReader(const nlohmann::json& object, std::string path, std::vector<Diagnostic>& errors);

    void allowOnly(std::initializer_list<const char*> keys, const std::string& hint = "");
    bool has(const char* key) const;

    ReadStatus string(const char* key, std::string& out, Need need, const std::string& hint);
    ReadStatus number(const char* key, double& out, Need need, const std::string& hint);
    ReadStatus integer(const char* key, long long& out, Need need, const std::string& hint);
    const nlohmann::json* object(const char* key, Need need, const std::string& hint);
    const nlohmann::json* array(const char* key, Need need, const std::string& hint);

    void report(const char* code, const char* key, std::string message, std::string hint);
    void reportHere(const char* code, std::string message, std::string hint);
    std::string pathOf(const char* key) const;
    const std::string& path() const;

  private:
    const nlohmann::json* find(const char* key, Need need, const std::string& hint);

    const nlohmann::json& object_;
    std::string path_;
    std::vector<Diagnostic>& errors_;
};

}
