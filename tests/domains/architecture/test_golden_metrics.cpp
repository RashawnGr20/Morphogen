#include "domains/architecture/BuildScene.h"
#include "domains/architecture/Cost.h"
#include "domains/architecture/DesignIO.h"
#include "domains/architecture/PlanMetrics.h"
#include "domains/architecture/Realize.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace morphogen;
using namespace morphogen::architecture;
using nlohmann::json;

namespace {

Design loadDesign(const char* name)
{
    const std::filesystem::path path =
        std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "architecture" / name;
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "missing test data file " << path.string());
    const ParsedDesign parsed = parseDesign(json::parse(in));
    REQUIRE(parsed.errors.empty());
    REQUIRE(parsed.design.has_value());
    return *parsed.design;
}

enum class Check
{
    Exact,
    Relative,
    Rounded
};

struct Expected
{
    std::string name;
    double value;
    std::string unit;
    Check check;
};

constexpr double kRelativeTolerance = 1e-12;
constexpr double kRoundedTolerance = 5e-7;
constexpr double kSquareFoot = kMetersPerFoot * kMetersPerFoot;

double handCost(double areaM2, double wetWallM, double windowM2)
{
    return areaM2 * 2000.0 + wetWallM * 1500.0 + windowM2 * 900.0;
}

std::vector<Expected> roomTypeCounts(const std::vector<std::string>& present)
{
    const std::array<const char*, kRoomTypeCount> types = {
        "living", "kitchen", "dining", "bedroom", "bathroom",
        "entry",  "hall",    "office", "laundry", "storage"};
    std::vector<Expected> counts;
    for (const char* type : types) {
        const double n = static_cast<double>(std::count(present.begin(), present.end(), type));
        counts.push_back({std::string("count.") + type, n, "count", Check::Exact});
    }
    return counts;
}

void checkFullMetricSet(const char* file, std::vector<Expected> expected,
                        const std::vector<std::string>& roomTypes)
{
    CAPTURE(file);
    const std::vector<Expected> counts = roomTypeCounts(roomTypes);
    expected.insert(expected.end(), counts.begin(), counts.end());

    const Design design = loadDesign(file);
    const Metrics metrics = computeMetrics(design, realize(design), placeholderCostModel());

    std::set<std::string> expectedNames;
    for (const Expected& e : expected) {
        CAPTURE(e.name);
        CHECK(expectedNames.insert(e.name).second);
    }
    for (const std::string& name : metrics.names()) {
        if (expectedNames.count(name) == 0) {
            FAIL_CHECK("unexpected metric " << name);
        }
    }

    for (const Expected& e : expected) {
        CAPTURE(e.name);
        const MetricValue* found = metrics.find(e.name);
        if (found == nullptr) {
            FAIL_CHECK("missing metric " << e.name);
            continue;
        }
        CHECK(found->unit == e.unit);
        switch (e.check) {
        case Check::Exact:
            CHECK(found->value == e.value);
            break;
        case Check::Relative:
            CHECK(std::abs(found->value - e.value) <= kRelativeTolerance * std::abs(e.value));
            break;
        case Check::Rounded:
            CHECK(std::abs(found->value - e.value) <= kRoundedTolerance);
            break;
        }
    }
    CHECK(metrics.names().size() == expected.size());
}

struct Extent
{
    double lo[3];
    double hi[3];
};

Extent boxExtent(const std::vector<SceneBox>& boxes, double pad, bool includeNeighbors)
{
    const double inf = std::numeric_limits<double>::infinity();
    Extent e{{inf, inf, inf}, {-inf, -inf, -inf}};
    for (const SceneBox& b : boxes) {
        if (b.material == kMaterialNeighbor && !includeNeighbors) {
            continue;
        }
        const double lo[3] = {b.lo.x, b.lo.y, b.lo.z};
        const double hi[3] = {b.hi.x, b.hi.y, b.hi.z};
        for (int a = 0; a < 3; ++a) {
            e.lo[a] = std::min(e.lo[a], lo[a]);
            e.hi[a] = std::max(e.hi[a], hi[a]);
        }
    }
    for (int a = 0; a < 3; ++a) {
        e.lo[a] -= pad;
        e.hi[a] += pad;
    }
    return e;
}

constexpr float kFaceMargin = 1e-4f;

bool nearBoxFace(const std::vector<SceneBox>& boxes, Vec3 p)
{
    for (const SceneBox& b : boxes) {
        const bool inGrown = p.x >= b.lo.x - kFaceMargin && p.x <= b.hi.x + kFaceMargin &&
                             p.y >= b.lo.y - kFaceMargin && p.y <= b.hi.y + kFaceMargin &&
                             p.z >= b.lo.z - kFaceMargin && p.z <= b.hi.z + kFaceMargin;
        const bool inShrunk = p.x > b.lo.x + kFaceMargin && p.x < b.hi.x - kFaceMargin &&
                              p.y > b.lo.y + kFaceMargin && p.y < b.hi.y - kFaceMargin &&
                              p.z > b.lo.z + kFaceMargin && p.z < b.hi.z - kFaceMargin;
        if (inGrown && !inShrunk) {
            return true;
        }
    }
    return false;
}

struct Agreement
{
    std::size_t compared = 0;
    std::size_t skipped = 0;
    std::size_t disagreed = 0;
    std::array<std::size_t, 256> byMaterial{};
};

void comparePoint(const Scene& scene, const std::vector<SceneBox>& boxes, Vec3 p, Agreement& result)
{
    if (nearBoxFace(boxes, p)) {
        ++result.skipped;
        return;
    }
    ++result.compared;
    const std::uint8_t fromScene = scene.material(p);
    const std::uint8_t fromBoxes = boxMaterialAt(boxes, p);
    if (fromScene != fromBoxes) {
        if (result.disagreed == 0) {
            FAIL_CHECK("first disagreement at (" << p.x << ", " << p.y << ", " << p.z << "): scene "
                                                 << static_cast<int>(fromScene) << ", boxes "
                                                 << static_cast<int>(fromBoxes));
        }
        ++result.disagreed;
        return;
    }
    ++result.byMaterial[fromScene];
}

constexpr double kGridStep = 0.05;
constexpr std::size_t kRandomPoints = 100000;
constexpr std::uint32_t kRandomSeed = 5;

Agreement compareSceneAndBoxes(const Design& design, const SceneOptions& options)
{
    const RealizedPlan plan = realize(design);
    const Scene scene = buildScene(design, plan, options);
    const std::vector<SceneBox> boxes = buildBoxes(design, plan, options);
    REQUIRE_FALSE(boxes.empty());
    const Extent house = boxExtent(boxes, 2.0 * kGridStep, false);
    const Extent all = boxExtent(boxes, 2.0 * kGridStep, true);

    Agreement result;
    int cells[3];
    for (int a = 0; a < 3; ++a) {
        cells[a] = static_cast<int>(std::ceil((house.hi[a] - house.lo[a]) / kGridStep));
    }
    for (int k = 0; k < cells[2]; ++k) {
        for (int j = 0; j < cells[1]; ++j) {
            for (int i = 0; i < cells[0]; ++i) {
                const Vec3 p(static_cast<float>(house.lo[0] + (i + 0.5) * kGridStep),
                             static_cast<float>(house.lo[1] + (j + 0.5) * kGridStep),
                             static_cast<float>(house.lo[2] + (k + 0.5) * kGridStep));
                comparePoint(scene, boxes, p, result);
            }
        }
    }

    std::mt19937 random(kRandomSeed);
    const double toUnit = 1.0 / 4294967296.0;
    for (std::size_t n = 0; n < kRandomPoints; ++n) {
        double c[3];
        for (int a = 0; a < 3; ++a) {
            const double u = static_cast<double>(random()) * toUnit;
            c[a] = all.lo[a] + u * (all.hi[a] - all.lo[a]);
        }
        comparePoint(
            scene, boxes,
            Vec3(static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2])),
            result);
    }
    return result;
}

void checkAgreement(const std::string& label, const Design& design, const SceneOptions& options,
                    bool expectNeighbor)
{
    CAPTURE(label);
    const Agreement a = compareSceneAndBoxes(design, options);
    MESSAGE(label << ": " << a.compared << " points compared, " << a.skipped
                  << " skipped near a face, " << a.disagreed << " disagreed");
    CHECK(a.disagreed == 0);
    CHECK(a.skipped * 100 < a.compared);
    CHECK(a.byMaterial[0] > 0);
    CHECK(a.byMaterial[kMaterialWall] > 0);
    CHECK(a.byMaterial[kMaterialFloor] > 0);
    CHECK(a.byMaterial[kMaterialRoof] > 0);
    CHECK((a.byMaterial[kMaterialNeighbor] > 0) == expectNeighbor);
}

const char* const kGoldenDesigns[] = {
    "single_room.json",   "two_rooms.json",  "four_rooms_m.json",        "six_rooms_ft.json",
    "circulation_m.json", "appendix_a.json", "appendix_a_connected.json"};

}

TEST_SUITE("gate_p5")
{
    TEST_CASE("P5.7 full metric set of single_room")
    {
        checkFullMetricSet("single_room.json",
                           {
                               {"total_area", 48.0, "m2", Check::Exact},
                               {"lot_coverage", 48.0 / 140.0, "1", Check::Exact},
                               {"geometry.min_room_dim", 6.0, "m", Check::Exact},
                               {"geometry.window_area", 2.4, "m2", Check::Exact},
                               {"rooms.studio.area", 48.0, "m2", Check::Exact},
                               {"rooms.studio.aspect", 8.0 / 6.0, "1", Check::Exact},
                               {"rooms.studio.glazing_ratio", 2.4 / 48.0, "1", Check::Relative},
                               {"reachable_from_entry", 1.0, "1", Check::Exact},
                               {"circulation.entry_to.studio", 4.0, "m", Check::Exact},
                               {"glazing.rooms_below_min", 1.0, "count", Check::Exact},
                               {"glazing.min_habitable_ratio", 2.4 / 48.0, "1", Check::Relative},
                               {"geometry.wet_wall_length", 0.0, "m", Check::Exact},
                               {"cost.estimate", handCost(48.0, 0.0, 2.4), "usd", Check::Relative},
                           },
                           {"living"});
    }

    TEST_CASE("P5.7 full metric set of two_rooms")
    {
        checkFullMetricSet(
            "two_rooms.json",
            {
                {"total_area", 40.0, "m2", Check::Exact},
                {"lot_coverage", 40.0 / 100.0, "1", Check::Exact},
                {"geometry.min_room_dim", 2.0, "m", Check::Exact},
                {"geometry.window_area", 1.8, "m2", Check::Exact},
                {"rooms.hall.area", 10.0, "m2", Check::Exact},
                {"rooms.hall.aspect", 2.5, "1", Check::Exact},
                {"rooms.hall.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.living.area", 30.0, "m2", Check::Exact},
                {"rooms.living.aspect", 6.0 / 5.0, "1", Check::Exact},
                {"rooms.living.glazing_ratio", 1.8 / 30.0, "1", Check::Relative},
                {"reachable_from_entry", 1.0, "1", Check::Exact},
                {"circulation.entry_to.hall", 2.5, "m", Check::Exact},
                {"circulation.entry_to.living", std::sqrt(7.25) + 3.0, "m", Check::Rounded},
                {"glazing.rooms_below_min", 1.0, "count", Check::Exact},
                {"glazing.min_habitable_ratio", 1.8 / 30.0, "1", Check::Relative},
                {"geometry.wet_wall_length", 0.0, "m", Check::Exact},
                {"cost.estimate", handCost(40.0, 0.0, 1.8), "usd", Check::Relative},
            },
            {"hall", "living"});
    }

    TEST_CASE("P5.7 full metric set of four_rooms_m")
    {
        checkFullMetricSet(
            "four_rooms_m.json",
            {
                {"total_area", 80.0, "m2", Check::Exact},
                {"lot_coverage", 80.0 / 192.0, "1", Check::Exact},
                {"geometry.min_room_dim", 3.0, "m", Check::Exact},
                {"geometry.window_area", 3.96, "m2", Check::Exact},
                {"rooms.entry.area", 12.0, "m2", Check::Exact},
                {"rooms.entry.aspect", 4.0 / 3.0, "1", Check::Exact},
                {"rooms.entry.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.living.area", 28.0, "m2", Check::Exact},
                {"rooms.living.aspect", 1.75, "1", Check::Exact},
                {"rooms.living.glazing_ratio", 2.16 / 28.0, "1", Check::Relative},
                {"rooms.kitchen.area", 12.0, "m2", Check::Exact},
                {"rooms.kitchen.aspect", 4.0 / 3.0, "1", Check::Exact},
                {"rooms.kitchen.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bed1.area", 28.0, "m2", Check::Exact},
                {"rooms.bed1.aspect", 1.75, "1", Check::Exact},
                {"rooms.bed1.glazing_ratio", 1.8 / 28.0, "1", Check::Relative},
                {"reachable_from_entry", 1.0, "1", Check::Exact},
                {"circulation.entry_to.entry", 1.5, "m", Check::Exact},
                {"circulation.entry_to.living", 6.5, "m", Check::Exact},
                {"circulation.entry_to.kitchen", 4.5, "m", Check::Exact},
                {"circulation.entry_to.bed1", 5.0 + std::sqrt(16.25), "m", Check::Rounded},
                {"glazing.rooms_below_min", 3.0, "count", Check::Exact},
                {"glazing.min_habitable_ratio", 0.0, "1", Check::Exact},
                {"geometry.wet_wall_length", 14.0, "m", Check::Exact},
                {"cost.estimate", handCost(80.0, 14.0, 3.96), "usd", Check::Relative},
            },
            {"entry", "living", "kitchen", "bedroom"});
    }

    TEST_CASE("P5.7 full metric set of six_rooms_ft")
    {
        const double r61 = std::sqrt(61.0);
        checkFullMetricSet(
            "six_rooms_ft.json",
            {
                {"total_area", 1200.0, "ft2", Check::Rounded},
                {"lot_coverage", 1200.0 / 3500.0, "1", Check::Relative},
                {"geometry.min_room_dim", 8.0, "ft", Check::Rounded},
                {"geometry.window_area", 64.0, "ft2", Check::Rounded},
                {"rooms.entry.area", 120.0, "ft2", Check::Rounded},
                {"rooms.entry.aspect", 1.2, "1", Check::Relative},
                {"rooms.entry.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.living.area", 216.0, "ft2", Check::Rounded},
                {"rooms.living.aspect", 1.5, "1", Check::Relative},
                {"rooms.living.glazing_ratio", 24.0 / 216.0, "1", Check::Relative},
                {"rooms.kitchen.area", 144.0, "ft2", Check::Rounded},
                {"rooms.kitchen.aspect", 1.0, "1", Check::Relative},
                {"rooms.kitchen.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bed1.area", 360.0, "ft2", Check::Rounded},
                {"rooms.bed1.aspect", 20.0 / 18.0, "1", Check::Relative},
                {"rooms.bed1.glazing_ratio", 20.0 / 360.0, "1", Check::Relative},
                {"rooms.bath.area", 144.0, "ft2", Check::Rounded},
                {"rooms.bath.aspect", 2.25, "1", Check::Relative},
                {"rooms.bath.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bed2.area", 216.0, "ft2", Check::Rounded},
                {"rooms.bed2.aspect", 1.5, "1", Check::Relative},
                {"rooms.bed2.glazing_ratio", 20.0 / 216.0, "1", Check::Relative},
                {"reachable_from_entry", 1.0, "1", Check::Exact},
                {"circulation.entry_to.entry", 6.0, "ft", Check::Rounded},
                {"circulation.entry_to.living", r61 + 9.0, "ft", Check::Rounded},
                {"circulation.entry_to.kitchen", r61 + 24.0, "ft", Check::Rounded},
                {"circulation.entry_to.bed1", 12.0 + std::sqrt(106.0), "ft", Check::Rounded},
                {"circulation.entry_to.bath", r61 + std::sqrt(232.0) + 9.0, "ft", Check::Rounded},
                {"circulation.entry_to.bed2", r61 + 27.0 + std::sqrt(72.0), "ft", Check::Rounded},
                {"circulation.bed_to_bath.bed1", std::sqrt(106.0) + r61 + std::sqrt(232.0) + 9.0,
                 "ft", Check::Rounded},
                {"circulation.bed_to_bath.bed2", 18.0 + std::sqrt(72.0) + std::sqrt(52.0), "ft",
                 Check::Rounded},
                {"glazing.rooms_below_min", 2.0, "count", Check::Exact},
                {"glazing.min_habitable_ratio", 0.0, "1", Check::Exact},
                {"geometry.wet_wall_length", 100.0, "ft", Check::Rounded},
                {"cost.estimate",
                 handCost(1200.0 * kSquareFoot, 100.0 * kMetersPerFoot, 64.0 * kSquareFoot), "usd",
                 Check::Relative},
            },
            {"entry", "living", "kitchen", "bedroom", "bathroom", "bedroom"});
    }

    TEST_CASE("P5.7 full metric set of circulation_m")
    {
        const double r2 = std::sqrt(2.0);
        const double r13 = std::sqrt(13.0);
        checkFullMetricSet(
            "circulation_m.json",
            {
                {"total_area", 128.0, "m2", Check::Exact},
                {"lot_coverage", 128.0 / 320.0, "1", Check::Exact},
                {"geometry.min_room_dim", 3.0, "m", Check::Exact},
                {"geometry.window_area", 0.0, "m2", Check::Exact},
                {"rooms.entry.area", 16.0, "m2", Check::Exact},
                {"rooms.entry.aspect", 1.0, "1", Check::Exact},
                {"rooms.entry.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.kitchen.area", 24.0, "m2", Check::Exact},
                {"rooms.kitchen.aspect", 1.5, "1", Check::Exact},
                {"rooms.kitchen.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.dining.area", 24.0, "m2", Check::Exact},
                {"rooms.dining.aspect", 1.5, "1", Check::Exact},
                {"rooms.dining.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bath1.area", 16.0, "m2", Check::Exact},
                {"rooms.bath1.aspect", 1.0, "1", Check::Exact},
                {"rooms.bath1.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bed1.area", 24.0, "m2", Check::Exact},
                {"rooms.bed1.aspect", 1.5, "1", Check::Exact},
                {"rooms.bed1.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bath2.area", 12.0, "m2", Check::Exact},
                {"rooms.bath2.aspect", 4.0 / 3.0, "1", Check::Exact},
                {"rooms.bath2.glazing_ratio", 0.0, "1", Check::Exact},
                {"rooms.bed2.area", 12.0, "m2", Check::Exact},
                {"rooms.bed2.aspect", 4.0 / 3.0, "1", Check::Exact},
                {"rooms.bed2.glazing_ratio", 0.0, "1", Check::Exact},
                {"reachable_from_entry", 1.0, "1", Check::Exact},
                {"circulation.entry_to.entry", 2.0, "m", Check::Exact},
                {"circulation.entry_to.kitchen", 2.0 * r2 + 3.0, "m", Check::Rounded},
                {"circulation.entry_to.dining", 2.0 * r2 + 9.0, "m", Check::Rounded},
                {"circulation.entry_to.bath1", 6.0, "m", Check::Exact},
                {"circulation.entry_to.bed1", 2.0 * r2 + r13 + 2.0, "m", Check::Rounded},
                {"circulation.entry_to.bath2", 2.0 * r2 + 2.0 * r13 + 1.5, "m", Check::Rounded},
                {"circulation.entry_to.bed2", 2.0 * r2 + 8.0 + std::sqrt(24.25), "m",
                 Check::Rounded},
                {"circulation.kitchen_to_dining", 6.0, "m", Check::Exact},
                {"circulation.bed_to_bath.bed1", 4.5, "m", Check::Exact},
                {"circulation.bed_to_bath.bed2", 3.5 + std::sqrt(24.25) + 2.0 * r13, "m",
                 Check::Rounded},
                {"glazing.rooms_below_min", 4.0, "count", Check::Exact},
                {"glazing.min_habitable_ratio", 0.0, "1", Check::Exact},
                {"geometry.wet_wall_length", 50.0, "m", Check::Exact},
                {"cost.estimate", handCost(128.0, 50.0, 0.0), "usd", Check::Relative},
            },
            {"entry", "kitchen", "dining", "bathroom", "bedroom", "bathroom", "bedroom"});
    }

    TEST_CASE("P5.7 full metric set of the Appendix A design, verbatim and connected")
    {
        const double toLiving = std::sqrt(84.52) + std::sqrt(121.32);
        std::vector<Expected> common = {
            {"total_area", 768.0, "ft2", Check::Rounded},
            {"lot_coverage", 768.0 / 1800.0, "1", Check::Relative},
            {"geometry.min_room_dim", 10.8, "ft", Check::Rounded},
            {"geometry.window_area", 27.0, "ft2", Check::Rounded},
            {"rooms.living.area", 345.6, "ft2", Check::Rounded},
            {"rooms.living.aspect", 32.0 / 10.8, "1", Check::Relative},
            {"rooms.living.glazing_ratio", 27.0 / 345.6, "1", Check::Relative},
            {"rooms.entry.area", 168.96, "ft2", Check::Rounded},
            {"rooms.entry.aspect", 13.2 / 12.8, "1", Check::Relative},
            {"rooms.entry.glazing_ratio", 0.0, "1", Check::Exact},
            {"rooms.bed1.area", 253.44, "ft2", Check::Rounded},
            {"rooms.bed1.aspect", 19.2 / 13.2, "1", Check::Relative},
            {"rooms.bed1.glazing_ratio", 0.0, "1", Check::Exact},
            {"circulation.entry_to.entry", 6.4, "ft", Check::Rounded},
            {"circulation.entry_to.living", toLiving, "ft", Check::Rounded},
            {"glazing.rooms_below_min", 2.0, "count", Check::Exact},
            {"glazing.min_habitable_ratio", 0.0, "1", Check::Exact},
            {"geometry.wet_wall_length", 0.0, "ft", Check::Exact},
            {"cost.estimate", handCost(768.0 * kSquareFoot, 0.0, 27.0 * kSquareFoot), "usd",
             Check::Relative},
        };
        const std::vector<std::string> types = {"living", "entry", "bedroom"};

        SUBCASE("verbatim: bed1 has no door")
        {
            std::vector<Expected> expected = common;
            expected.push_back({"reachable_from_entry", 0.0, "1", Check::Exact});
            checkFullMetricSet("appendix_a.json", expected, types);
        }
        SUBCASE("connected: d2 reaches bed1")
        {
            std::vector<Expected> expected = common;
            expected.push_back({"reachable_from_entry", 1.0, "1", Check::Exact});
            expected.push_back({"circulation.entry_to.bed1", 22.4, "ft", Check::Rounded});
            checkFullMetricSet("appendix_a_connected.json", expected, types);
        }
    }

    TEST_CASE("P5.7 the SDF scene and the box list agree on every golden design")
    {
        for (const char* file : kGoldenDesigns) {
            checkAgreement(std::string(file), loadDesign(file), SceneOptions{}, false);
        }
    }

    TEST_CASE("P5.7 the SDF scene and the box list agree with neighbors on all four sides")
    {
        const Design design = loadDesign("four_rooms_m.json");
        SceneOptions withNeighbors;
        withNeighbors.neighbors = {{Side::Left, 6.0, 3.0},
                                   {Side::Right, 2.0, 1.5},
                                   {Side::Front, 4.0, 2.0},
                                   {Side::Rear, 9.0, 4.0}};
        checkAgreement("four_rooms_m with neighbors", design, withNeighbors, true);
    }
}
