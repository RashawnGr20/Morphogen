#include "core/Envelope.h"

#include <doctest/doctest.h>

TEST_SUITE("gate_p1")
{
    TEST_CASE("a new envelope is ok with empty data, warnings and errors")
    {
        const nlohmann::json e = morphogen::makeEnvelope();
        CHECK(e.at("ok") == true);
        CHECK(e.at("schema_version") == 1);
        CHECK(e.at("data").is_object());
        CHECK(e.at("data").empty());
        CHECK(e.at("warnings").is_array());
        CHECK(e.at("errors").is_array());
        CHECK(e.at("errors").empty());
    }

    TEST_CASE("addError sets ok to false and writes a null path when there is no location")
    {
        nlohmann::json e = morphogen::makeEnvelope();
        morphogen::addError(e, "MISSING_ARGUMENT", "needs --out", "try --out x.png");
        CHECK(e.at("ok") == false);
        REQUIRE(e.at("errors").size() == 1);
        const nlohmann::json& err = e.at("errors").at(0);
        CHECK(err.at("code") == "MISSING_ARGUMENT");
        CHECK(err.contains("path"));
        CHECK(err.at("path").is_null());
        CHECK(err.at("message") == "needs --out");
        CHECK(err.at("hint") == "try --out x.png");
    }

    TEST_CASE("addError keeps a JSON Pointer path, including the empty whole-document pointer")
    {
        nlohmann::json e = morphogen::makeEnvelope();
        morphogen::addError(e, "A", "m", "h", std::string("/rooms/2/width"));
        morphogen::addError(e, "B", "m", "h", std::string(""));
        REQUIRE(e.at("errors").size() == 2);
        CHECK(e.at("errors").at(0).at("path") == "/rooms/2/width");
        CHECK(e.at("errors").at(1).at("path") == "");
    }
}
