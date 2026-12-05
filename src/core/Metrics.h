#pragma once
#include <nlohmann/json.hpp>

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace morphogen {

struct MetricValue
{
    double value = 0.0;
    std::string unit;
};

bool isValidMetricName(const std::string& name);

class Metrics
{
  public:
    using const_iterator = std::map<std::string, MetricValue>::const_iterator;

    void add(const std::string& name, double value, const std::string& unit);

    bool has(const std::string& name) const;
    const MetricValue* find(const std::string& name) const;
    std::vector<std::string> names() const;
    std::size_t size() const;
    bool empty() const;

    const_iterator begin() const;
    const_iterator end() const;

  private:
    std::map<std::string, MetricValue> values_;
};

nlohmann::json toJson(const Metrics& metrics);

}
