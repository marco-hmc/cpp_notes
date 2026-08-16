#define CATCH_CONFIG_MAIN

#include "sub.h"

#include <spdlog/spdlog.h>

#include "catch.hpp"

TEST_CASE("sub subtracts numbers correctly", "[sub]") {
    spdlog::info("running sub_test: checking sub(5,3)");
    REQUIRE(sub(5, 3) == 2);
}