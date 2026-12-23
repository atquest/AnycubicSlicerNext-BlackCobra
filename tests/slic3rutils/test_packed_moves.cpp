// The compact form in which the preview keeps the moves of a sliced plate.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "libslic3r/CustomGCode.hpp"
#include "libslic3r/ExtrusionEntity.hpp"
#include "libslic3r/GCode/GCodeProcessor.hpp"
#include "libvgcode/include/GCodeInputData.hpp"
#include "libvgcode/include/PathVertex.hpp"
#include "libvgcode/include/Types.hpp"
#include "libvgcode/include/Viewer.hpp"
#include "slic3r/GUI/LibVGCode/LibVGCodeWrapper.hpp"

using namespace Slic3r;
using MoveVertex = GCodeProcessorResult::MoveVertex;

namespace {

// 4 layers of 100 moves, of which every tenth travels. No two fields of a move have the same value.
std::vector<MoveVertex> sample_moves()
{
    std::vector<MoveVertex> moves;
    for (unsigned int id = 0; id < 400; ++id) {
        const bool  travel = id % 10 == 0;
        const float x      = static_cast<float>(id);
        MoveVertex  move;
        move.gcode_id         = 1000 + id;
        move.type             = travel ? EMoveType::Travel : EMoveType::Extrude;
        move.extrusion_role   = travel ? erNone : erPerimeter;
        move.extruder_id      = 2;
        move.cp_color_id      = 3;
        move.position         = {x + 0.1f, x + 0.2f, x + 0.3f};
        move.delta_extruder   = x + 0.4f;
        move.feedrate         = travel ? 500.f : 200.f;
        move.actual_feedrate  = x + 0.5f;
        move.width            = x + 0.6f;
        move.height           = 0.24f;
        move.mm3_per_mm       = x + 0.7f;
        move.travel_dist      = x + 0.8f;
        move.fan_speed        = 70.f;
        move.temperature      = 215.f;
        move.pressure_advance = 0.03f;
        move.acceleration     = travel ? 10000.f : 6000.f;
        move.jerk             = 9.f;
        move.time             = {x + 0.9f, x + 0.95f};
        move.layer_duration   = 12.f;
        move.layer_id         = id / 100;
        move.internal_only    = id % 7 == 0;
        move.object_label_id  = 44;
        move.print_z          = 0.2f * static_cast<float>(move.layer_id + 1);
        moves.push_back(move);
    }
    return moves;
}

void check_same(const MoveVertex& a, const MoveVertex& b)
{
    CHECK(a.gcode_id == b.gcode_id);
    CHECK(a.type == b.type);
    CHECK(a.extrusion_role == b.extrusion_role);
    CHECK(a.extruder_id == b.extruder_id);
    CHECK(a.cp_color_id == b.cp_color_id);
    CHECK(a.position == b.position);
    CHECK(a.delta_extruder == b.delta_extruder);
    CHECK(a.feedrate == b.feedrate);
    CHECK(a.actual_feedrate == b.actual_feedrate);
    CHECK(a.width == b.width);
    CHECK(a.height == b.height);
    CHECK(a.mm3_per_mm == b.mm3_per_mm);
    CHECK(a.travel_dist == b.travel_dist);
    CHECK(a.fan_speed == b.fan_speed);
    CHECK(a.temperature == b.temperature);
    CHECK(a.pressure_advance == b.pressure_advance);
    CHECK(a.acceleration == b.acceleration);
    CHECK(a.jerk == b.jerk);
    CHECK(a.time == b.time);
    CHECK(a.layer_duration == b.layer_duration);
    CHECK(a.layer_id == b.layer_id);
    CHECK(a.internal_only == b.internal_only);
    CHECK(a.object_label_id == b.object_label_id);
    CHECK(a.print_z == b.print_z);
}

libvgcode::GCodeInputData to_preview(const GCodeProcessorResult& result)
{
    return libvgcode::convert(result, {"#FFFFFF"}, {}, libvgcode::Viewer(), nullptr);
}

} // namespace

TEST_CASE("Packing the moves keeps every field of each", "[PackedMoves]")
{
    const std::vector<MoveVertex> moves = sample_moves();
    GCodeProcessorResult          result;
    result.moves = moves;
    result.pack_moves();

    CHECK(result.moves.empty());
    REQUIRE(result.moves_count() == moves.size());
    for (size_t i = 0; i < moves.size(); ++i)
        check_same(result.packed_moves[i], moves[i]);
}

TEST_CASE("Packed moves take less memory than the moves", "[PackedMoves]")
{
    GCodeProcessorResult result;
    result.moves            = sample_moves();
    const size_t unpacked   = result.moves.size() * sizeof(MoveVertex);
    result.pack_moves();
    CHECK(result.packed_moves.size_in_bytes() < unpacked * 3 / 4);
}

TEST_CASE("A result has moves before and after packing, and none after a reset", "[PackedMoves]")
{
    GCodeProcessorResult result;
    CHECK_FALSE(result.has_moves());
    result.pack_moves();
    CHECK_FALSE(result.has_moves());

    result.moves = sample_moves();
    CHECK(result.has_moves());
    result.pack_moves();
    CHECK(result.has_moves());

    size_t visited = 0;
    CHECK_FALSE(result.all_moves([&visited](const MoveVertex& move) { ++visited; return move.layer_id == 0; }));
    CHECK(visited == 101);

    result.reset();
    CHECK_FALSE(result.has_moves());
}

TEST_CASE("The preview gets the same toolpaths from packed moves", "[PackedMoves]")
{
    GCodeProcessorResult result;
    result.moves = sample_moves();
    const libvgcode::GCodeInputData before = to_preview(result);
    result.pack_moves();
    const libvgcode::GCodeInputData after = to_preview(result);

    REQUIRE(before.vertices.size() > result.moves_count() - 1);
    REQUIRE(after.vertices.size() == before.vertices.size());
    for (size_t i = 0; i < before.vertices.size(); ++i) {
        CHECK(after.vertices[i].position == before.vertices[i].position);
        CHECK(after.vertices[i].gcode_id == before.vertices[i].gcode_id);
        CHECK(after.vertices[i].layer_id == before.vertices[i].layer_id);
        CHECK(after.vertices[i].times == before.vertices[i].times);
    }
}

TEST_CASE("Path vertices keep every field, also after a change of the layer times", "[PackedMoves][Libvgcode]")
{
    libvgcode::PathVertices list;
    std::vector<libvgcode::PathVertex> plain;
    for (uint32_t id = 0; id < 50; ++id) {
        const float                 x = static_cast<float>(id);
        const libvgcode::PathVertex v{{x + 0.1f, x + 0.2f, x + 0.3f}, 0.24f, x + 0.4f, 200.f, x + 0.5f, x + 0.6f, 70.f, 215.f,
                                      libvgcode::EGCodeExtrusionRole::Perimeter, libvgcode::EMoveType::Extrude, 1000 + id, id / 10,
                                      1, 2, {x + 0.7f, x + 0.8f}, 0.f, 0.03f, 6000.f, 9.f};
        list.push_back(v);
        plain.push_back(v);
    }
    list.update_shared([](libvgcode::PathVertexFields::Shared& v) { v.layer_duration = 10.f * static_cast<float>(v.layer_id); });

    REQUIRE(list.size() == plain.size());
    for (size_t i = 0; i < plain.size(); ++i) {
        const libvgcode::PathVertex v = list[i];
        CHECK(v.position == plain[i].position);
        CHECK(v.height == plain[i].height);
        CHECK(v.width == plain[i].width);
        CHECK(v.feedrate == plain[i].feedrate);
        CHECK(v.actual_feedrate == plain[i].actual_feedrate);
        CHECK(v.mm3_per_mm == plain[i].mm3_per_mm);
        CHECK(v.fan_speed == plain[i].fan_speed);
        CHECK(v.temperature == plain[i].temperature);
        CHECK(v.role == plain[i].role);
        CHECK(v.type == plain[i].type);
        CHECK(v.gcode_id == plain[i].gcode_id);
        CHECK(v.layer_id == plain[i].layer_id);
        CHECK(v.extruder_id == plain[i].extruder_id);
        CHECK(v.color_id == plain[i].color_id);
        CHECK(v.times == plain[i].times);
        CHECK(v.layer_duration == 10.f * static_cast<float>(i / 10));
        CHECK(v.pressure_advance == plain[i].pressure_advance);
        CHECK(v.acceleration == plain[i].acceleration);
        CHECK(v.jerk == plain[i].jerk);
    }
}

TEST_CASE("Iterators over packed vertices find a vertex by its layer", "[PackedMoves][Libvgcode]")
{
    libvgcode::PathVertices list;
    for (uint32_t id = 0; id < 50; ++id) {
        libvgcode::PathVertex v;
        v.gcode_id = id;
        v.layer_id = id / 10;
        list.push_back(v);
    }
    const auto it = std::lower_bound(list.begin(), list.end(), 3u,
                                     [](const libvgcode::PathVertex& v, uint32_t layer) { return v.layer_id < layer; });
    REQUIRE(it != list.end());
    CHECK(it->gcode_id == 30);
    CHECK(it - list.begin() == 30);
}

TEST_CASE("A preview path goes on over rounding of the flow and ends where the flow changes", "[PackedMoves][Libvgcode]")
{
    // The first move is the starting point of the second, which starts the path.
    auto vertices_for = [](float second_flow) {
        GCodeProcessorResult result;
        for (unsigned int id = 0; id < 4; ++id) {
            MoveVertex move;
            move.gcode_id       = id;
            move.type           = EMoveType::Extrude;
            move.extrusion_role = erPerimeter;
            move.position       = {static_cast<float>(id), 0.f, 0.2f};
            move.mm3_per_mm     = id < 2 ? 0.0900f : second_flow;
            result.moves.push_back(move);
        }
        return to_preview(result).vertices.size();
    };
    CHECK(vertices_for(0.0900f) == 4);
    CHECK(vertices_for(0.0915f) == 4);
    CHECK(vertices_for(0.0882f) == 4);
    CHECK(vertices_for(0.0990f) == 5);
    CHECK(vertices_for(0.0810f) == 5);
}
