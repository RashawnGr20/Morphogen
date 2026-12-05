#include "core/Metrics.h"

#include <cmath>
#include <stdexcept>

namespace morphogen {

namespace {

bool isNameChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

}

bool isValidMetricName(const std::string& name)
{
    bool partHasChars = false;
    for (const char c : name) {
        if (c == '.') {
            if (!partHasChars) {
                return false;
            }
            partHasChars = false;
        } else if (isNameChar(c)) {
            partHasChars = true;
        } else {
            return false;
        }
    }
    return partHasChars;
}

void Metrics::add(const std::string& name, double value, const std::string& unit)
{
    if (!isValidMetricName(name)) {
        throw std::invalid_argument("Metrics::add: '" + name +
                                    "' is not a valid metric name (lowercase letters, digits and "
                                    "'_' in parts joined by single dots)");
    }
    if (!std::isfinite(value)) {
        throw std::invalid_argument("Metrics::add: '" + name + "' has a non-finite value");
    }
    if (unit.empty()) {
        throw std::invalid_argument("Metrics::add: '" + name +
                                    "' needs a unit (use \"1\" for dimensionless values)");
    }
    if (!values_.emplace(name, MetricValue{value, unit}).second) {
        throw std::logic_error("Metrics::add: '" + name + "' was added twice");
    }
}

bool Metrics::has(const std::string& name) const
{
    return values_.count(name) != 0;
}

const MetricValue* Metrics::find(const std::string& name) const
{
    const auto it = values_.find(name);
    return it == values_.end() ? nullptr : &it->second;
}

std::vector<std::string> Metrics::names() const
{
    std::vector<std::string> result;
    result.reserve(values_.size());
    for (const auto& entry : values_) {
        result.push_back(entry.first);
    }
    return result;
}

std::size_t Metrics::size() const
{
    return values_.size();
}

bool Metrics::empty() const
{
    return values_.empty();
}

Metrics::const_iterator Metrics::begin() const
{
    return values_.begin();
}

Metrics::const_iterator Metrics::end() const
{
    return values_.end();
}

nlohmann::json toJson(const Metrics& metrics)
{
    nlohmann::json out = nlohmann::json::object();
    for (const auto& entry : metrics) {
        out[entry.first] = {{"value", entry.second.value}, {"unit", entry.second.unit}};
    }
    return out;
}

}
