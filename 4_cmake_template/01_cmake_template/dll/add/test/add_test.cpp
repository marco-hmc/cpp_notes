#define CATCH_CONFIG_MAIN

#include "add.h"

#include <spdlog/spdlog.h>

#include "catch.hpp"

TEST_CASE("add numbers correctly", "[add]") {
    spdlog::info("running add_test: checking add(5,3)");
    REQUIRE(add(5, 3) == 8);
}