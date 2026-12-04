#include "core/Version.h"
#include "core/VersionConfig.h"

#include <doctest/doctest.h>

TEST_SUITE("gate_p0")
{
    TEST_CASE("version matches the CMake project version")
    {
        CHECK_FALSE(morphogen::version().empty());
        CHECK(morphogen::version() == morphogen::config::kVersion);
    }

    TEST_CASE("version has the form MAJOR.MINOR.PATCH")
    {
        const std::string_view v = morphogen::version();
        int dots = 0;
        bool digitsOnly = true;
        for (char c : v) {
            if (c == '.') {
                ++dots;
            } else if (c < '0' || c > '9') {
                digitsOnly = false;
            }
        }
        CHECK(dots == 2);
        CHECK(digitsOnly);
        CHECK(v.front() != '.');
        CHECK(v.back() != '.');
    }
}
