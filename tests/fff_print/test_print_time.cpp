#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "libslic3r/Model.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/PrintTime.hpp"
#include "libslic3r/TriangleMesh.hpp"

#include "test_helpers.hpp"

using namespace Slic3r;
using namespace Slic3r::Test;

namespace {

DynamicPrintConfig named_config()
{
    DynamicPrintConfig config = DynamicPrintConfig::full_print_config();
    config.set_deserialize_strict({{"printer_settings_id", "Printer A"}, {"filament_settings_id", "\"PLA\""}});
    return config;
}

} // namespace

TEST_CASE("A slice snapshot describes the sliced print", "[PrintTime]")
{
    Print print;
    Model model;
    init_print({cube(20)}, print, model, named_config());
    print.print_statistics().total_weight = 12.5;
    print.print_statistics().total_cost   = 0.4;

    const PrintTime::SliceSnapshot snapshot = PrintTime::take_snapshot(print, 8100.);
    CHECK_THAT(snapshot.total_seconds, Catch::Matchers::WithinAbs(8100., 1e-9));
    CHECK_THAT(snapshot.filament_grams, Catch::Matchers::WithinAbs(12.5, 1e-9));
    CHECK_THAT(snapshot.cost, Catch::Matchers::WithinAbs(0.4, 1e-9));
    CHECK(snapshot.printer_preset == "Printer A");
    REQUIRE(snapshot.filament_presets.size() == 1);
    CHECK(snapshot.filament_presets.front() == "PLA");
    CHECK(snapshot.config.has("wall_loops"));
}

TEST_CASE("A slice snapshot recognises a changed model", "[PrintTime]")
{
    const DynamicPrintConfig config = named_config();
    Print                    print;
    Model                    model;
    init_print({cube(20)}, print, model, config);
    const PrintTime::SliceSnapshot before = PrintTime::take_snapshot(print, 100.);

    SECTION("the same model stays the same") {
        print.apply(model, config);
        CHECK_FALSE(PrintTime::compare(before, PrintTime::take_snapshot(print, 100.)).model_changed);
    }
    SECTION("a scaled model") {
        model.objects.front()->instances.front()->set_scaling_factor(Vec3d(1., 1., 2.));
        print.apply(model, config);
        CHECK(PrintTime::compare(before, PrintTime::take_snapshot(print, 100.)).model_changed);
    }
    SECTION("an extra copy") {
        ModelInstance* copy = model.objects.front()->add_instance(*model.objects.front()->instances.front());
        copy->set_offset(copy->get_offset() + Vec3d(40., 0., 0.));
        print.apply(model, config);
        CHECK(PrintTime::compare(before, PrintTime::take_snapshot(print, 100.)).model_changed);
    }
    SECTION("another model of the same size") {
        Print other_print;
        Model other_model;
        init_print({make_cylinder(10., 20.)}, other_print, other_model, config);
        CHECK(PrintTime::compare(before, PrintTime::take_snapshot(other_print, 100.)).model_changed);
    }
}
