#include "core/Constraints.h"

#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>

namespace morphogen {

namespace {

using nlohmann::json;

enum class Read
{
    Absent,
    Ok,
    Bad
};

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

std::string inQuotes(const std::string& text)
{
    return "\"" + text + "\"";
}

void report(std::vector<Diagnostic>& errors, const char* code, std::string path,
            std::string message, std::string hint)
{
    errors.push_back(Diagnostic{code, std::move(path), std::move(message), std::move(hint)});
}

void checkKeys(const json& object, const std::string& base,
               std::initializer_list<const char*> allowed, const std::string& allowedText,
               std::vector<Diagnostic>& errors)
{
    for (const auto& item : object.items()) {
        bool known = false;
        for (const char* name : allowed) {
            if (item.key() == name) {
                known = true;
                break;
            }
        }
        if (!known) {
            report(errors, "UNKNOWN_FIELD", base + "/" + pointerToken(item.key()),
                   "unknown field " + inQuotes(item.key()), "allowed fields: " + allowedText);
        }
    }
}

Read readString(const json& object, const std::string& base, const char* key,
                std::vector<Diagnostic>& errors, std::string& out)
{
    const auto it = object.find(key);
    if (it == object.end()) {
        return Read::Absent;
    }
    if (!it->is_string()) {
        report(errors, "INVALID_TYPE", base + "/" + key,
               std::string(key) + " must be a string, got " + it->type_name(),
               std::string("write ") + key + " in double quotes");
        return Read::Bad;
    }
    out = it->get<std::string>();
    return Read::Ok;
}

Read readNumber(const json& object, const std::string& base, const char* key,
                std::vector<Diagnostic>& errors, double& out)
{
    const auto it = object.find(key);
    if (it == object.end()) {
        return Read::Absent;
    }
    if (!it->is_number()) {
        report(errors, "INVALID_TYPE", base + "/" + key,
               std::string(key) + " must be a number, got " + it->type_name(),
               std::string("write ") + key + " as a plain number, without quotes");
        return Read::Bad;
    }
    const double value = it->get<double>();
    if (!std::isfinite(value)) {
        report(errors, "INVALID_VALUE", base + "/" + key, std::string(key) + " is not finite",
               std::string(key) + " must be a finite number");
        return Read::Bad;
    }
    out = value;
    return Read::Ok;
}

void reportMissing(std::vector<Diagnostic>& errors, const std::string& base, const char* key,
                   const std::string& hint)
{
    report(errors, "MISSING_FIELD", base + "/" + key, std::string("missing field ") + inQuotes(key),
           hint);
}

void readMetric(const json& clause, const std::string& base, std::vector<Diagnostic>& errors,
                std::string& metric)
{
    const char* hint = "metric names look like \"total_area\" or \"rooms.living.area\"";
    const Read read = readString(clause, base, "metric", errors, metric);
    if (read == Read::Absent) {
        reportMissing(errors, base, "metric", hint);
    } else if (read == Read::Ok && metric.empty()) {
        report(errors, "INVALID_VALUE", base + "/metric", "metric is empty", hint);
    }
}

void parseHard(const json& clause, const std::string& base, std::vector<Diagnostic>& errors,
               std::vector<HardClause>& out)
{
    const std::size_t before = errors.size();
    if (!clause.is_object()) {
        report(errors, "INVALID_TYPE", base,
               std::string("a hard clause must be an object, got ") + clause.type_name(),
               "write {\"metric\": ..., \"op\": ..., \"value\": ...}");
        return;
    }
    checkKeys(clause, base, {"metric", "op", "value", "tol"}, "metric, op, value, tol", errors);

    HardClause parsed;
    readMetric(clause, base, errors, parsed.metric);

    const char* opHint = "op must be \"le\", \"ge\" or \"eq\"";
    std::string op;
    bool opKnown = false;
    const Read opRead = readString(clause, base, "op", errors, op);
    if (opRead == Read::Absent) {
        reportMissing(errors, base, "op", opHint);
    } else if (opRead == Read::Ok) {
        if (op == "le") {
            parsed.op = ConstraintOp::Le;
            opKnown = true;
        } else if (op == "ge") {
            parsed.op = ConstraintOp::Ge;
            opKnown = true;
        } else if (op == "eq") {
            parsed.op = ConstraintOp::Eq;
            opKnown = true;
        } else {
            report(errors, "INVALID_VALUE", base + "/op", "unknown op " + inQuotes(op), opHint);
        }
    }

    if (readNumber(clause, base, "value", errors, parsed.value) == Read::Absent) {
        reportMissing(errors, base, "value", "value is the target number for the metric");
    }

    if (readNumber(clause, base, "tol", errors, parsed.tolerance) == Read::Ok) {
        if (parsed.tolerance < 0.0) {
            report(errors, "INVALID_VALUE", base + "/tol", "tol is negative",
                   "tol must be a number >= 0");
        } else if (opKnown && parsed.op != ConstraintOp::Eq) {
            report(errors, "INVALID_VALUE", base + "/tol",
                   "tol is only allowed with op \"eq\", this clause uses " + inQuotes(op),
                   "remove tol, or change the value to include the slack you want");
        }
    }

    if (errors.size() == before) {
        out.push_back(parsed);
    }
}

void parseSoft(const json& clause, const std::string& base, std::vector<Diagnostic>& errors,
               std::vector<SoftClause>& out)
{
    const std::size_t before = errors.size();
    if (!clause.is_object()) {
        report(errors, "INVALID_TYPE", base,
               std::string("a soft clause must be an object, got ") + clause.type_name(),
               "write {\"metric\": ..., \"goal\": ..., \"weight\": ..., \"scale\": ...}");
        return;
    }
    checkKeys(clause, base, {"metric", "goal", "weight", "scale"}, "metric, goal, weight, scale",
              errors);

    SoftClause parsed;
    readMetric(clause, base, errors, parsed.metric);

    const char* goalHint = "goal must be \"minimize\" or \"maximize\"";
    std::string goal;
    const Read goalRead = readString(clause, base, "goal", errors, goal);
    if (goalRead == Read::Absent) {
        reportMissing(errors, base, "goal", goalHint);
    } else if (goalRead == Read::Ok) {
        if (goal == "minimize") {
            parsed.goal = Goal::Minimize;
        } else if (goal == "maximize") {
            parsed.goal = Goal::Maximize;
        } else {
            report(errors, "INVALID_VALUE", base + "/goal", "unknown goal " + inQuotes(goal),
                   goalHint);
        }
    }

    if (readNumber(clause, base, "weight", errors, parsed.weight) == Read::Ok &&
        parsed.weight < 0.0) {
        report(errors, "INVALID_VALUE", base + "/weight", "weight is negative",
               "weight must be a number >= 0");
    }
    if (readNumber(clause, base, "scale", errors, parsed.scale) == Read::Ok &&
        !(parsed.scale > 0.0)) {
        report(errors, "INVALID_VALUE", base + "/scale", "scale must be greater than 0",
               "scale is the size of a meaningful change in the metric's unit, e.g. 10000 for a "
               "cost in dollars");
    }

    if (errors.size() == before) {
        out.push_back(parsed);
    }
}

template <class Clause, class Parser>
void parseList(const json& document, const char* key, std::vector<Diagnostic>& errors,
               std::vector<Clause>& out, Parser parser)
{
    const auto it = document.find(key);
    if (it == document.end()) {
        return;
    }
    const std::string base = std::string("/") + key;
    if (!it->is_array()) {
        report(errors, "INVALID_TYPE", base,
               std::string(key) + " must be an array, got " + it->type_name(),
               std::string("write ") + key + " as [ {...}, {...} ]");
        return;
    }
    for (std::size_t n = 0; n < it->size(); ++n) {
        parser((*it)[n], base + "/" + std::to_string(n), errors, out);
    }
}

}

ParsedConstraints parseConstraints(const json& document)
{
    ParsedConstraints result;
    std::vector<Diagnostic>& errors = result.errors;
    if (!document.is_object()) {
        report(errors, "INVALID_TYPE", "",
               std::string("a constraint file must be a JSON object, got ") + document.type_name(),
               "write {\"hard\": [...], \"soft\": [...]}");
        return result;
    }
    checkKeys(document, "", {"schema_version", "hard", "soft"}, "schema_version, hard, soft",
              errors);

    const auto version = document.find("schema_version");
    if (version != document.end()) {
        if (!version->is_number_integer()) {
            report(errors, "INVALID_TYPE", "/schema_version",
                   std::string("schema_version must be a whole number, got ") +
                       version->type_name(),
                   "write \"schema_version\": 1");
        } else if (version->get<long long>() != kConstraintSchemaVersion) {
            report(errors, "UNSUPPORTED_SCHEMA_VERSION", "/schema_version",
                   "schema_version " + std::to_string(version->get<long long>()) +
                       " is not supported",
                   "this engine reads constraint files with schema_version 1");
        }
    }

    ConstraintSet set;
    parseList(document, "hard", errors, set.hard, parseHard);
    parseList(document, "soft", errors, set.soft, parseSoft);
    if (errors.empty()) {
        result.constraints = std::move(set);
    }
    return result;
}

const char* spelling(ConstraintOp op)
{
    switch (op) {
    case ConstraintOp::Le:
        return "le";
    case ConstraintOp::Ge:
        return "ge";
    case ConstraintOp::Eq:
        return "eq";
    }
    return "?";
}

const char* spelling(Goal goal)
{
    switch (goal) {
    case Goal::Minimize:
        return "minimize";
    case Goal::Maximize:
        return "maximize";
    }
    return "?";
}

}
