#pragma once

#include "ExtrusionEntity.hpp"

#include <functional>
#include <string>

namespace Slic3r {

class Print;
class PrintObject;

// Brick layers: every second wall, counted from the outer one, is moved up by half a layer, so that the seams between
// its layers lie halfway the layers of the walls beside it, like bricks.
//
// Such a wall starts with a bead of one and a half layer and ends with a bead of half a layer, which keeps its bottom
// and top level with the other walls. A bead only moves up where the layer above has the same wall in the same place.
// On slopes, overhangs and below top surfaces the walls stay as they are.
//
// Beads that moved up stick out above their layer. The G-code writer prints them after everything else of the object
// in that layer.

// The highest bead of a brick wall is this many times the layer height, and has to fit under the nozzle.
constexpr double BRICK_LAYERS_HIGHEST_BEAD = 1.5;

// False when something else in the settings of the object rules out walls that stick out above their layer.
bool brick_layers_possible(const PrintObject &object);

// Whether brick layers are on for some part of the object, and possible.
bool has_brick_layers(const PrintObject &object);

// Why brick layers are on for some object without having any effect there. Empty when there is no such object.
std::string brick_layers_obstacle(const Print &print);

// Moves the walls. To be called once, on freshly generated perimeters.
void make_brick_layers(PrintObject &object, const std::function<void()> &throw_if_canceled);

// Whether this wall sticks out above its layer.
bool is_raised_wall(const ExtrusionEntity &entity);

} // namespace Slic3r
