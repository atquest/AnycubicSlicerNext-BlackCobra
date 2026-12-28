#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "libslic3r/BrickLayers.hpp"
#include "libslic3r/ExtrusionEntity.hpp"
#include "libslic3r/ExtrusionEntityCollection.hpp"
#include "libslic3r/GCode/GCodeProcessor.hpp"
#include "libslic3r/GCodeReader.hpp"
#include "libslic3r/Layer.hpp"
#include "libslic3r/Line.hpp"
#include "libslic3r/Point.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/libslic3r.h"

#include "test_helpers.hpp"
#include "test_utils.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace Slic3r;
using namespace Slic3r::Test;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

DynamicPrintConfig brick_config(bool on, const std::string &wall_generator = "classic")
{
    DynamicPrintConfig config = DynamicPrintConfig::full_print_config();
    config.set_deserialize_strict({
        {"layer_height", 0.2},
        {"initial_layer_print_height", 0.2},
        {"nozzle_diameter", "0.4"},
        {"wall_loops", 4},
        {"wall_generator", wall_generator},
        {"sparse_infill_density", "15%"},
        {"top_shell_layers", 3},
        {"bottom_shell_layers", 3},
        {"skirt_loops", 0},
        {"brim_type", "no_brim"},
        {"enable_arc_fitting", 0},
        {"brick_layers", on ? 1 : 0},
    });
    return config;
}

struct Wall
{
    int           inset_idx;
    ExtrusionPath path;
};

void collect_walls(const ExtrusionEntityCollection &collection, std::vector<Wall> &walls)
{
    for (const ExtrusionEntity *entity : collection.entities) {
        if (const auto *nested = dynamic_cast<const ExtrusionEntityCollection *>(entity))
            collect_walls(*nested, walls);
        else if (const auto *loop = dynamic_cast<const ExtrusionLoop *>(entity))
            for (const ExtrusionPath &path : loop->paths)
                walls.push_back({entity->inset_idx, path});
        else if (const auto *multi_path = dynamic_cast<const ExtrusionMultiPath *>(entity))
            for (const ExtrusionPath &path : multi_path->paths)
                walls.push_back({entity->inset_idx, path});
    }
}

std::vector<Wall> walls_of(const Layer &layer)
{
    std::vector<Wall> walls;
    for (const LayerRegion *region : layer.regions())
        collect_walls(region->perimeters, walls);
    return walls;
}

void collect_parts(const ExtrusionEntityCollection &collection, std::vector<const ExtrusionMultiPath *> &parts)
{
    for (const ExtrusionEntity *entity : collection.entities) {
        if (const auto *nested = dynamic_cast<const ExtrusionEntityCollection *>(entity))
            collect_parts(*nested, parts);
        else if (const auto *part = dynamic_cast<const ExtrusionMultiPath *>(entity); part != nullptr && part->inset_idx % 2 == 1)
            parts.push_back(part);
    }
}

double wall_volume(const Print &print)
{
    double volume = 0.;
    for (const Layer *layer : print.objects().front()->layers())
        for (const Wall &wall : walls_of(*layer))
            volume += wall.path.total_volume();
    return volume;
}

bool has_raised_walls(const Print &print)
{
    for (const PrintObject *object : print.objects())
        for (const Layer *layer : object->layers())
            for (const Wall &wall : walls_of(*layer))
                if (wall.path.z_raise > 0.f)
                    return true;
    return false;
}

} // namespace

TEST_CASE("Brick layers move every second wall up by half a layer", "[BrickLayers]")
{
    const std::string wall_generator = GENERATE("classic", "arachne");
    CAPTURE(wall_generator);
    Print plain, bricks;
    init_and_process_print({cube(20)}, plain, brick_config(false, wall_generator));
    init_and_process_print({cube(20)}, bricks, brick_config(true, wall_generator));

    const auto   layers = bricks.objects().front()->layers();
    const size_t last   = layers.size() - 1;
    REQUIRE(layers.size() == 100);
    for (size_t i = 0; i < layers.size(); ++i) {
        const std::vector<Wall> walls    = walls_of(*layers[i]);
        const std::vector<Wall> original = walls_of(*plain.objects().front()->layers()[i]);
        CAPTURE(i);
        REQUIRE(walls.size() == original.size());
        for (size_t k = 0; k < walls.size(); ++k) {
            const ExtrusionPath &path = walls[k].path;
            CAPTURE(k, walls[k].inset_idx);
            REQUIRE(walls[k].inset_idx == original[k].inset_idx);
            // The first layer keeps its grip on the bed, and the walls below the top layer end level with it, which has
            // one wall by default.
            const bool   brick  = walls[k].inset_idx % 2 == 1;
            const bool   bottom = brick && i > 1 && walls_of(*layers[i]).size() > 1;
            const bool   top    = brick && i > 0 && i < last && walls_of(*layers[i + 1]).size() > 1;
            const double height = 0.2 - (bottom ? 0.1 : 0.) + (top ? 0.1 : 0.);
            CHECK_THAT(path.z_raise, WithinAbs(top ? 0.1 : 0., 1e-5));
            CHECK_THAT(path.height, WithinAbs(height, 1e-5));
            CHECK_THAT(path.mm3_per_mm, WithinRel(original[k].path.mm3_per_mm * height / 0.2, 1e-5));
            CHECK(path.polyline.points == original[k].path.polyline.points);
        }
    }
    CHECK(has_raised_walls(bricks));
    // The bead of one and a half layer and the one of half a layer make up for each other.
    CHECK_THAT(wall_volume(bricks), WithinRel(wall_volume(plain), 1e-5));
}

TEST_CASE("Without brick layers no wall changes", "[BrickLayers]")
{
    Print print;
    init_and_process_print({cube(20)}, print, brick_config(false));
    CHECK_FALSE(has_raised_walls(print));
    CHECK(gcode(print).find("raised wall") == std::string::npos);
}

TEST_CASE("Raised walls are the last thing that is printed of a layer", "[BrickLayers]")
{
    DynamicPrintConfig config = brick_config(true);
    const bool         ironing = GENERATE(false, true);
    CAPTURE(ironing);
    if (ironing)
        config.set_deserialize_strict({{"ironing_type", "top"}});
    const std::string text = slice({TestMesh::step}, config);

    // Extruded height within the layer that is being printed.
    GCodeReader reader;
    reader.apply_config(config);
    double highest = 0.;
    int    raised = 0, lower_after_raised = 0;
    reader.parse_buffer(text, [&](GCodeReader &self, const GCodeReader::GCodeLine &line) {
        if (line.raw().find("LAYER_CHANGE") != std::string::npos)
            highest = 0.;
        if (!line.extruding(self) || line.dist_XY(self) <= 0.)
            return;
        const double z = line.new_Z(self);
        if (z < highest - EPSILON)
            ++lower_after_raised;
        if (highest > 0. && z > highest + EPSILON)
            ++raised;
        highest = std::max(highest, z);
    });
    CHECK(raised > 0);
    CHECK(lower_after_raised == 0);
}

TEST_CASE("The filament of the brick layers matches that of the plain print", "[BrickLayers]")
{
    const auto filament = [](const DynamicPrintConfig &config) {
        Print print;
        init_and_process_print({cube(20)}, print, config);
        gcode(print);
        return print.print_statistics().total_used_filament;
    };
    CHECK_THAT(filament(brick_config(true)), WithinRel(filament(brick_config(false)), 0.005));
}

TEST_CASE("A raised wall only sticks out where the next layer makes room for it", "[BrickLayers]")
{
    // Walls of a slope shift from layer to layer, those of a step end below a top surface.
    const TestMesh           shape = GENERATE(TestMesh::pyramid, TestMesh::slopy_cube, TestMesh::step, TestMesh::cube_with_hole, TestMesh::overhang);
    const DynamicPrintConfig config = brick_config(true, GENERATE("classic", "arachne"));
    CAPTURE(mesh_names.at(shape));
    Print print;
    init_and_process_print({shape}, print, config);
    const auto layers = print.objects().front()->layers();
    for (size_t i = 0; i < layers.size(); ++i) {
        std::vector<Wall> above;
        if (i + 1 < layers.size())
            above = walls_of(*layers[i + 1]);
        for (const Wall &wall : walls_of(*layers[i])) {
            if (wall.path.z_raise == 0.f)
                continue;
            for (const Point3 &point : wall.path.polyline.points) {
                double nearest = 1e9;
                for (const Wall &other : above) {
                    // The bead above has to start higher than its layer.
                    if (other.inset_idx % 2 == 0 || other.path.height - other.path.z_raise > layers[i + 1]->height - EPSILON)
                        continue;
                    for (const Line &line : other.path.polyline.to_polyline().lines())
                        nearest = std::min(nearest, unscale<double>(line.distance_to(point.to_point())));
                }
                CAPTURE(i, nearest);
                REQUIRE(nearest < 0.3 * wall.path.width);
            }
        }
    }
}

TEST_CASE("A raised wall is not interrupted for less than a line width", "[BrickLayers]")
{
    // The walls of a ball shift a bit more or less than what still counts as the same wall.
    Print print;
    init_and_process_print({TestMesh::sphere_50mm}, print, brick_config(true));
    int parts = 0;
    for (const Layer *layer : print.objects().front()->layers()) {
        std::vector<const ExtrusionMultiPath *> parts_of_layer, raised, level;
        for (const LayerRegion *region : layer->regions())
            collect_parts(region->perimeters, parts_of_layer);
        for (const ExtrusionMultiPath *part : parts_of_layer)
            (is_raised_wall(*part) ? raised : level).push_back(part);
        const auto touches_raised = [&raised](const Point &point) {
            return std::any_of(raised.begin(), raised.end(), [&point](const ExtrusionMultiPath *part) { return part->first_point() == point || part->last_point() == point; });
        };
        for (const ExtrusionMultiPath *part : level) {
            if (part->role() != erPerimeter || !touches_raised(part->first_point()) || !touches_raised(part->last_point()))
                continue;
            ++parts;
            CHECK(unscale<double>(part->length()) > part->paths.front().width);
        }
    }
    CHECK(parts > 0);
}

TEST_CASE("The preview knows the height of a layer with raised walls", "[BrickLayers]")
{
    const bool on = GENERATE(true, false);
    CAPTURE(on);
    Print print;
    init_and_process_print({cube(20)}, print, brick_config(on));
    GCodeProcessorResult result;
    const ScopedTemporaryFile file(".gcode");
    print.export_gcode(file.string(), &result, nullptr);
    CHECK(result.walls_above_layer == on);

    const auto layers = print.objects().front()->layers();
    int        above = 0;
    result.all_moves([&](const GCodeProcessorResult::MoveVertex &move) {
        if (move.type != EMoveType::Extrude || move.extrusion_role != erPerimeter)
            return true;
        // Only the setting makes a difference here, without it nothing changes.
        const double print_z = layers[move.layer_id - 1]->print_z;
        CHECK_THAT(move.print_z, WithinAbs(on ? print_z : 0., 1e-4));
        above += move.position.z() > print_z + 0.05;
        return true;
    });
    CHECK((above > 0) == on);
}

TEST_CASE("Z contouring leaves brick walls alone", "[BrickLayers]")
{
    DynamicPrintConfig config = brick_config(true);
    config.set_deserialize_strict({{"zaa_enabled", 1}, {"zaa_min_z", 0.05}});
    Print print;
    init_and_process_print({TestMesh::sphere_50mm}, print, config);
    int contoured = 0, bricks = 0;
    for (const Layer *layer : print.objects().front()->layers())
        for (const Wall &wall : walls_of(*layer)) {
            const bool brick = wall.path.z_raise > 0.f || (wall.path.role() == erPerimeter && std::abs(wall.path.height - layer->height) > EPSILON);
            bricks += brick;
            contoured += wall.path.z_contoured;
            if (brick)
                REQUIRE_FALSE(wall.path.z_contoured);
        }
    // Otherwise there was nothing to leave alone.
    CHECK(contoured > 0);
    CHECK(bricks > 0);
}

TEST_CASE("Brick layers stay off where they cannot work", "[BrickLayers]")
{
    DynamicPrintConfig config = brick_config(true);
    SECTION("the highest bead does not fit under the nozzle") { config.set_deserialize_strict({{"layer_height", 0.28}}); }
    SECTION("only one wall") { config.set_deserialize_strict({{"wall_loops", 1}}); }
    SECTION("purging into the infill") { config.set_deserialize_strict({{"flush_into_infill", 1}}); }
    Print print;
    init_and_process_print({cube(20)}, print, config);
    CHECK_FALSE(has_raised_walls(print));
    CHECK_FALSE(brick_layers_obstacle(print).empty());
}

TEST_CASE("Brick layers stay off in layers with two filaments", "[BrickLayers]")
{
    DynamicPrintConfig config = multifilament_config(2);
    config.set_deserialize_strict({{"layer_height", 0.2},
                                   {"wall_loops", 4},
                                   {"brick_layers", 1},
                                   {"sparse_infill_density", "15%"},
                                   {"sparse_infill_filament_id", 2}});
    Print print;
    init_and_process_print({cube(20)}, print, config);
    CHECK_FALSE(has_raised_walls(print));
}

TEST_CASE("Turning brick layers on or off generates the walls again", "[BrickLayers]")
{
    Print print;
    Model model;
    init_print({cube(20)}, print, model, brick_config(false));
    print.process();
    REQUIRE(print.objects().front()->is_step_done(posPerimeters));
    print.apply(model, brick_config(true));
    CHECK_FALSE(print.objects().front()->is_step_done(posPerimeters));
    print.process();
    CHECK(has_raised_walls(print));
    print.apply(model, brick_config(false));
    print.process();
    CHECK_FALSE(has_raised_walls(print));
}
