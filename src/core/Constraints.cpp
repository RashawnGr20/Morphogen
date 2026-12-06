#include "core/Constraints.h"

#include "core/JsonReader.h"

#include <cstddef>
#include <string>
#include <utility>

namespace morphogen {

namespace {

using nlohmann::json;

std::string inQuotes(const std::string& text)
{
    return "\"" + text + "\"";
}

void readMetric(JsonReader& reader, std::string& metric)
{
    const char* hint = "metric names look like \"total_area\" or \"rooms.living.area\"";
    if (reader.string("metric", metric, Need::Required, hint) == ReadStatus::Ok && metric.empty()) {
        reader.report("INVALID_VALUE", "metric", "metric is empty", hint);
    }
}

void parseHard(const json& clause, const std::string& base, std::vector<Diagnostic>& errors,
               std::vector<HardClause>& out)
{
    const std::size_t before = errors.size();
    if (!expectObject(clause, base, "a hard clause must be an object",
                      "write {\"metric\": ..., \"op\": ..., \"value\": ...}", errors)) {
        return;
    }
    JsonReader reader(clause, base, errors);
    reader.allowOnly({"metric", "op", "value", "tol"});

    HardClause parsed;
    readMetric(reader, parsed.metric);

    const char* opHint = "op must be \"le\", \"ge\" or \"eq\"";
    std::string op;
    bool opKnown = false;
    if (reader.string("op", op, Need::Required, opHint) == ReadStatus::Ok) {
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
            reader.report("INVALID_VALUE", "op", "unknown op " + inQuotes(op), opHint);
        }
    }

    reader.number("value", parsed.value, Need::Required,
                  "value is the target number for the metric");

    if (reader.number("tol", parsed.tolerance, Need::Optional, "") == ReadStatus::Ok) {
        if (parsed.tolerance < 0.0) {
            reader.report("INVALID_VALUE", "tol", "tol is negative", "tol must be a number >= 0");
        } else if (opKnown && parsed.op != ConstraintOp::Eq) {
            reader.report("INVALID_VALUE", "tol",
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
    if (!expectObject(clause, base, "a soft clause must be an object",
                      "write {\"metric\": ..., \"goal\": ..., \"weight\": ..., \"scale\": ...}",
                      errors)) {
        return;
    }
    JsonReader reader(clause, base, errors);
    reader.allowOnly({"metric", "goal", "weight", "scale"});

    SoftClause parsed;
    readMetric(reader, parsed.metric);

    const char* goalHint = "goal must be \"minimize\" or \"maximize\"";
    std::string goal;
    if (reader.string("goal", goal, Need::Required, goalHint) == ReadStatus::Ok) {
        if (goal == "minimize") {
            parsed.goal = Goal::Minimize;
        } else if (goal == "maximize") {
            parsed.goal = Goal::Maximize;
        } else {
            reader.report("INVALID_VALUE", "goal", "unknown goal " + inQuotes(goal), goalHint);
        }
    }

    if (reader.number("weight", parsed.weight, Need::Optional, "") == ReadStatus::Ok &&
        parsed.weight < 0.0) {
        reader.report("INVALID_VALUE", "weight", "weight is negative",
                      "weight must be a number >= 0");
    }
    if (reader.number("scale", parsed.scale, Need::Optional, "") == ReadStatus::Ok &&
        !(parsed.scale > 0.0)) {
        reader.report("INVALID_VALUE", "scale", "scale must be greater than 0",
                      "scale is the size of a meaningful change in the metric's unit, e.g. 10000 "
                      "for a cost in dollars");
    }

    if (errors.size() == before) {
        out.push_back(parsed);
    }
}

template <class Clause, class Parser>
void parseList(JsonReader& reader, const char* key, std::vector<Diagnostic>& errors,
               std::vector<Clause>& out, Parser parser)
{
    const json* list = reader.array(key, Need::Optional, "");
    if (list == nullptr) {
        return;
    }
    const std::string base = reader.pathOf(key);
    for (std::size_t n = 0; n < list->size(); ++n) {
        parser((*list)[n], base + "/" + std::to_string(n), errors, out);
    }
}

}

ParsedConstraints parseConstraints(const json& document)
{
    ParsedConstraints result;
    std::vector<Diagnostic>& errors = result.errors;
    if (!expectObject(document, "", "a constraint file must be a JSON object",
                      "write {\"hard\": [...], \"soft\": [...]}", errors)) {
        return result;
    }
    JsonReader reader(document, "", errors);
    reader.allowOnly({"schema_version", "hard", "soft"});

    long long version = kConstraintSchemaVersion;
    if (reader.integer("schema_version", version, Need::Optional, "write \"schema_version\": 1") ==
            ReadStatus::Ok &&
        version != kConstraintSchemaVersion) {
        reader.report("UNSUPPORTED_SCHEMA_VERSION", "schema_version",
                      "schema_version " + std::to_string(version) + " is not supported",
                      "this engine reads constraint files with schema_version 1");
    }

    ConstraintSet set;
    parseList(reader, "hard", errors, set.hard, parseHard);
    parseList(reader, "soft", errors, set.soft, parseSoft);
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
