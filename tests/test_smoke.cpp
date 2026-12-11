#include <catch2/catch_test_macros.hpp>

#include "Product.h"

TEST_CASE("product name", "[smoke]")
{
    REQUIRE(reeltease::productName() == "Reel Tease");
}
