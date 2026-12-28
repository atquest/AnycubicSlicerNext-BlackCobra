// The texts about print times that the preview and the top bar share.
#include <catch2/catch_test_macros.hpp>

#include "slic3r/GUI/PrintTimeText.hpp"

using Slic3r::GUI::duration_text;
using Slic3r::GUI::exact_duration_text;

TEST_CASE("A duration below an hour shows its seconds", "[PrintTimeText]")
{
    CHECK(exact_duration_text(3599.) == "59 min 59 s");
    CHECK(exact_duration_text(189.) == "3 min 09 s");
    CHECK(exact_duration_text(60.) == "1 min 00 s");
    CHECK(exact_duration_text(42.) == "42 s");
    CHECK(exact_duration_text(1.) == "1 s");
}

TEST_CASE("Seconds round up into minutes and hours", "[PrintTimeText]")
{
    CHECK(exact_duration_text(59.4) == "59 s");
    CHECK(exact_duration_text(59.6) == "1 min 00 s");
    CHECK(exact_duration_text(3599.6) == duration_text(3600.));
}

TEST_CASE("A duration of an hour or more is written as the total time is", "[PrintTimeText]")
{
    CHECK(exact_duration_text(3600.) == duration_text(3600.));
    CHECK(exact_duration_text(8130.) == duration_text(8130.));
    CHECK(exact_duration_text(100000.) == duration_text(100000.));
}

TEST_CASE("Only no time at all is zero seconds", "[PrintTimeText]")
{
    CHECK(exact_duration_text(0.) == "0 s");
    CHECK(exact_duration_text(0.2) == "<1 s");
    CHECK(exact_duration_text(0.99) == "<1 s");
}
