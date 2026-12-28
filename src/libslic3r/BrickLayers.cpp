#include "BrickLayers.hpp"

#include "AABBTreeLines.hpp"
#include "ClipperUtils.hpp"
#include "ExtrusionEntityCollection.hpp"
#include "Flow.hpp"
#include "I18N.hpp"
#include "Layer.hpp"
#include "Print.hpp"
#include "PrintConfig.hpp"

#include <tbb/blocked_range.h>
#include <tbb/parallel_for.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

// Mark string for localization and translate.
#define L(s) Slic3r::I18N::translate(s)

namespace Slic3r {

namespace {

// How far a wall may shift between two layers and still count as the same wall, in line widths. At a larger shift the
// raised bead would end up in the space of the walls beside it on the next layer.
constexpr double MAX_SHIFT = 0.25;
// Shorter stretches of raised wall are not worth the interruption, in line widths.
constexpr double MIN_STRETCH = 10.;
// The same for the pieces that are left after cutting a wall, in line widths.
constexpr double MIN_PIECE = 2.;
// Shorter gaps in a raised wall are bridged, in line widths.
constexpr double MAX_GAP = 1.;

using Lines2D = AABBTreeLines::LinesDistancer<Line>;

// Where the seam between two layers is moved up by half the upper layer. Both layers use the same areas, so that the
// lower one never sticks out into a bead of the upper one that does not make room for it.
struct MovedSeam
{
    std::unique_ptr<Lines2D> areas;

    bool contains(const Point &point) const { return areas != nullptr && areas->outside(point) < 0; }
};

bool is_brick_wall(const ExtrusionEntity &entity)
{
    if (entity.inset_idx < 1 || entity.inset_idx % 2 == 0)
        return false;
    const auto *loop = dynamic_cast<const ExtrusionLoop *>(&entity);
    return loop == nullptr || !loop->print_after_infill;
}

bool is_brick_path(const ExtrusionPath &path, const Layer &layer)
{
    return path.role() == erPerimeter && path.size() > 1 && std::abs(path.height - layer.height) < EPSILON;
}

const ExtrusionPaths *paths_of(const ExtrusionEntity &entity)
{
    if (const auto *loop = dynamic_cast<const ExtrusionLoop *>(&entity))
        return &loop->paths;
    if (const auto *multi_path = dynamic_cast<const ExtrusionMultiPath *>(&entity))
        return &multi_path->paths;
    return nullptr;
}

// Adds the center lines of the walls that can move. Lines that follow each other are joined.
void collect_brick_lines(const ExtrusionEntityCollection &walls, const Layer &layer, Polylines &lines)
{
    for (const ExtrusionEntity *entity : walls.entities) {
        if (const auto *collection = dynamic_cast<const ExtrusionEntityCollection *>(entity)) {
            collect_brick_lines(*collection, layer, lines);
            continue;
        }
        const ExtrusionPaths *paths = paths_of(*entity);
        if (paths == nullptr || !is_brick_wall(*entity))
            continue;
        bool joined = false;
        for (const ExtrusionPath &path : *paths) {
            if (!is_brick_path(path, layer)) {
                joined = false;
                continue;
            }
            Polyline line = path.polyline.to_polyline();
            if (joined && lines.back().last_point() == line.first_point())
                lines.back().append(line.points.begin() + 1, line.points.end());
            else
                lines.emplace_back(std::move(line));
            joined = true;
        }
    }
}

// Two filaments in one layer means a filament change with raised beads around, and the other filament is printed level
// with the layer. The same goes for mixed filaments, which split the layer.
bool has_single_filament(const Layer &layer, const PrintConfig &config)
{
    std::vector<unsigned int> filaments;
    for (const LayerRegion *region : layer.regions())
        if (!region->slices.empty())
            PrintRegion::collect_object_printing_extruders(config, region->region().config(), false, filaments);
    sort_remove_duplicates(filaments);
    if (filaments.size() != 1)
        return false;
    const std::vector<unsigned char> &mixed = config.filament_is_mixed.values;
    return filaments.front() >= mixed.size() || !mixed[filaments.front()];
}

struct BrickArea
{
    Polygons polygons;
    double   max_shift{0.}; // scaled
};

// The area that a wall of the next layer has to stay in to be the same wall. One per region, as widths can differ.
std::vector<BrickArea> brick_areas(const Layer &layer, const PrintConfig &config)
{
    std::vector<BrickArea> areas;
    if (!has_single_filament(layer, config))
        return areas;
    for (const LayerRegion *region : layer.regions()) {
        if (!region->region().config().brick_layers)
            continue;
        Polylines lines;
        collect_brick_lines(region->perimeters, layer, lines);
        if (lines.empty())
            continue;
        const double max_shift = MAX_SHIFT * region->flow(frPerimeter).scaled_width();
        areas.push_back({offset(lines, float(max_shift), jtMiter, DefaultMiterLimit, etOpenSquare), max_shift});
    }
    return areas;
}

MovedSeam moved_seam(const Layer &lower, const std::vector<BrickArea> &lower_areas, const Layer &upper, const std::vector<BrickArea> &upper_areas)
{
    Lines edges;
    for (const BrickArea &a : lower_areas)
        for (const BrickArea &b : upper_areas) {
            const double max_shift = std::min(a.max_shift, b.max_shift);
            const double min_area  = 2. * max_shift * MIN_STRETCH * max_shift / MAX_SHIFT;
            for (const ExPolygon &area : intersection_ex(a.polygons, b.polygons))
                if (area.area() > min_area)
                    append(edges, area.lines());
        }
    MovedSeam seam;
    if (!edges.empty())
        seam.areas = std::make_unique<Lines2D>(std::move(edges));
    return seam;
}

bool can_move_seam(const Layer &lower, const Layer &upper)
{
    // Something floats, there is no wall right below.
    if (std::abs(upper.bottom_z() - lower.print_z) > EPSILON)
        return false;
    const double highest = lower.height + (BRICK_LAYERS_HIGHEST_BEAD - 1.) * upper.height;
    for (const LayerRegion *region : lower.regions())
        if (region->region().config().brick_layers && highest > region->flow(frPerimeter).nozzle_diameter() + EPSILON)
            return false;
    return true;
}

// Which of the two seams of a bead are moved.
struct Brick
{
    bool bottom{false};
    bool top{false};

    bool operator==(const Brick &other) const { return bottom == other.bottom && top == other.top; }
    bool operator!=(const Brick &other) const { return !(*this == other); }
};

// A part of a path with the same seams all along.
struct Stretch
{
    size_t  path_idx{0};
    Brick   brick;
    Points3 points;
    bool    fixed{false}; // Not a wall that can move, such as an overhang.

    double length() const
    {
        double sum = 0.;
        for (size_t i = 1; i < points.size(); ++i)
            sum += (points[i] - points[i - 1]).cast<double>().head<2>().norm();
        return sum;
    }
};

class LayerBuilder
{
public:
    LayerBuilder(const Layer &layer, const MovedSeam &bottom, const MovedSeam &top)
        : m_layer(layer), m_bottom(bottom), m_top(top), m_upper_height(layer.upper_layer == nullptr ? 0. : layer.upper_layer->height)
    {}

    void build(ExtrusionEntityCollection &walls) const
    {
        ExtrusionEntitiesPtr entities;
        entities.reserve(walls.entities.size());
        for (ExtrusionEntity *entity : walls.entities) {
            if (auto *collection = dynamic_cast<ExtrusionEntityCollection *>(entity)) {
                this->build(*collection);
                entities.push_back(entity);
            } else if (is_brick_wall(*entity) && paths_of(*entity) != nullptr)
                this->build_wall(entity, entities);
            else
                entities.push_back(entity);
        }
        walls.entities = std::move(entities);
    }

private:
    Brick brick_at(const Point &point) const { return {m_bottom.contains(point), m_top.contains(point)}; }

    // Cuts the path where it enters or leaves the areas of moved seams.
    void cut_path(const ExtrusionPath &path, size_t path_idx, std::vector<Stretch> &stretches) const
    {
        const Points3 &points = path.polyline.points;
        if (!is_brick_path(path, m_layer)) {
            stretches.push_back({path_idx, Brick(), points, true});
            return;
        }
        const size_t first = stretches.size();
        for (size_t i = 1; i < points.size(); ++i) {
            const Point         a      = points[i - 1].to_point();
            const Point         b      = points[i].to_point();
            const double        length = (b - a).cast<double>().norm();
            std::vector<double> cuts{0.};
            for (const MovedSeam *seam : {&m_bottom, &m_top})
                if (seam->areas != nullptr)
                    for (const auto &[point, idx] : seam->areas->intersections_with_line<false>(Line(a, b)))
                        cuts.push_back((point - a).cast<double>().norm());
            cuts.push_back(length);
            std::sort(cuts.begin(), cuts.end());

            double start = 0.;
            for (size_t k = 1; k < cuts.size(); ++k) {
                const bool last = k + 1 == cuts.size();
                if (!last && (cuts[k] - start < SCALED_EPSILON || length - cuts[k] < SCALED_EPSILON))
                    continue;
                const auto at = [&a, &b, length](double distance) {
                    return Point((a.cast<double>() + (b - a).cast<double>() * (length > 0. ? distance / length : 0.)).cast<coord_t>());
                };
                const Brick  brick = this->brick_at(at(0.5 * (start + cuts[k])));
                const Point3 end   = last ? points[i] : Point3(at(cuts[k]));
                if (stretches.size() == first || stretches.back().brick != brick) {
                    const Point3 begin = stretches.size() == first ? points.front() : stretches.back().points.back();
                    stretches.push_back({path_idx, brick, {begin}});
                }
                stretches.back().points.push_back(end);
                start = cuts[k];
            }
        }
    }

    // Flips the parts that are raised (or level) and shorter than this, so that they become one with what is around them.
    static void join_short_parts(std::vector<Stretch> &stretches, bool raised, double min_length, bool is_loop)
    {
        for (size_t begin = 0; begin < stretches.size();) {
            size_t end    = begin;
            double length = 0.;
            bool   fixed  = false;
            for (; end < stretches.size() && stretches[end].brick.top == stretches[begin].brick.top; ++end) {
                length += stretches[end].length();
                fixed |= stretches[end].fixed;
            }
            // A part at the start of a loop can go on at its end. That of an open wall has nothing raised beyond it.
            const bool at_end = begin == 0 || end == stretches.size();
            if (stretches[begin].brick.top == raised && !fixed && length < min_length && !(at_end && (is_loop || !raised)))
                for (size_t i = begin; i < end; ++i)
                    stretches[i].brick.top = !raised;
            begin = end;
        }
    }

    ExtrusionPath make_path(const ExtrusionPath &path, Stretch &&stretch) const
    {
        ExtrusionPath out(Polyline3(std::move(stretch.points)), path);
        const double  bottom = stretch.brick.bottom ? 0.5 * m_layer.height : 0.;
        const double  top    = stretch.brick.top ? 0.5 * m_upper_height : 0.;
        const double  height = m_layer.height - bottom + top;
        out.mm3_per_mm *= height / m_layer.height;
        out.height  = float(height);
        out.z_raise = float(top);
        return out;
    }

    void build_wall(ExtrusionEntity *entity, ExtrusionEntitiesPtr &out) const
    {
        const ExtrusionPaths &paths = *paths_of(*entity);
        std::vector<Stretch>  stretches;
        for (size_t i = 0; i < paths.size(); ++i)
            this->cut_path(paths[i], i, stretches);
        if (std::all_of(stretches.begin(), stretches.end(), [](const Stretch &s) { return s.brick == Brick(); })) {
            out.push_back(entity);
            return;
        }
        double width = 0.;
        for (const ExtrusionPath &path : paths)
            width = std::max(width, scale_(path.width));
        // A gap this short costs more, with a stop and a start on both sides, than the bit of filament that is too much.
        join_short_parts(stretches, false, MAX_GAP * width, entity->is_loop());
        // The room that the next layer leaves for a short raised part stays empty.
        join_short_parts(stretches, true, MIN_PIECE * width, entity->is_loop());

        ExtrusionPaths new_paths;
        for (Stretch &stretch : stretches) {
            const size_t path_idx = stretch.path_idx;
            new_paths.push_back(this->make_path(paths[path_idx], std::move(stretch)));
        }
        const auto raised     = [](const ExtrusionPath &path) { return path.z_raise > 0.f; };
        const auto changes_at = [&new_paths, &raised](size_t i) {
            return raised(new_paths[i]) != raised(new_paths[(i + new_paths.size() - 1) % new_paths.size()]);
        };
        auto *loop = dynamic_cast<ExtrusionLoop *>(entity);

        // Raised and level parts are printed at different times, so they cannot stay one wall.
        const bool uniform = std::all_of(new_paths.begin(), new_paths.end(), [&](const ExtrusionPath &path) { return raised(path) == raised(new_paths.front()); });
        if (uniform) {
            if (loop != nullptr)
                loop->paths = std::move(new_paths);
            else
                static_cast<ExtrusionMultiPath *>(entity)->paths = std::move(new_paths);
            out.push_back(entity);
            return;
        }
        if (loop != nullptr) {
            size_t start = 0;
            while (!changes_at(start))
                ++start;
            std::rotate(new_paths.begin(), new_paths.begin() + start, new_paths.end());
        }
        for (size_t begin = 0; begin < new_paths.size();) {
            size_t end = begin + 1;
            while (end < new_paths.size() && raised(new_paths[end]) == raised(new_paths[begin]))
                ++end;
            auto part       = std::make_unique<ExtrusionMultiPath>();
            part->inset_idx = entity->inset_idx;
            part->paths.assign(std::make_move_iterator(new_paths.begin() + begin), std::make_move_iterator(new_paths.begin() + end));
            out.push_back(part.release());
            begin = end;
        }
        delete entity;
    }

    const Layer     &m_layer;
    const MovedSeam &m_bottom;
    const MovedSeam &m_top;
    const double     m_upper_height;
};

} // namespace

bool brick_layers_possible(const PrintObject &object)
{
    const PrintConfig &config = object.print()->config();
    // A belt is not level with the layers. Purging into the object prints parts of it after its walls.
    return !config.spiral_mode && !config.belt_printer && !object.config().flush_into_infill && !object.config().flush_into_objects;
}

bool has_brick_layers(const PrintObject &object)
{
    if (!brick_layers_possible(object))
        return false;
    for (size_t region_id = 0; region_id < object.num_printing_regions(); ++region_id)
        if (object.printing_region(region_id).config().brick_layers)
            return true;
    return false;
}

std::string brick_layers_obstacle(const Print &print)
{
    for (const PrintObject *object : print.objects())
        for (size_t region_id = 0; region_id < object->num_printing_regions(); ++region_id) {
            const PrintRegion &region = object->printing_region(region_id);
            if (!region.config().brick_layers)
                continue;
            if (!brick_layers_possible(*object))
                return L("Brick layers have no effect in spiral vase mode, on a belt printer, or when purging into the object.");
            if (region.config().wall_loops < 2)
                return L("Brick layers have no effect with less than two walls.");
            const double layer_height = object->config().layer_height;
            if (BRICK_LAYERS_HIGHEST_BEAD * layer_height > region.flow(*object, frPerimeter, layer_height).nozzle_diameter() + EPSILON)
                return L("Brick layers have no effect at this layer height: one and a half times the layer height has to fit in the nozzle diameter.");
        }
    return {};
}

bool is_raised_wall(const ExtrusionEntity &entity)
{
    const ExtrusionPaths *paths = paths_of(entity);
    return paths != nullptr && !paths->empty() && paths->front().z_raise > 0.f;
}

void make_brick_layers(PrintObject &object, const std::function<void()> &throw_if_canceled)
{
    if (!has_brick_layers(object) || object.layer_count() < 3)
        return;

    const PrintConfig &config = object.print()->config();
    const auto         layers = object.layers();

    std::vector<std::vector<BrickArea>> areas(layers.size());
    tbb::parallel_for(tbb::blocked_range<size_t>(0, layers.size()), [&](const tbb::blocked_range<size_t> &range) {
        for (size_t i = range.begin(); i < range.end(); ++i) {
            throw_if_canceled();
            areas[i] = brick_areas(*layers[i], config);
        }
    });

    // seams[i] is the one between layers i and i + 1. The first layer stays as it is, for its grip on the bed.
    std::vector<MovedSeam> seams(layers.size());
    tbb::parallel_for(tbb::blocked_range<size_t>(1, layers.size() - 1), [&](const tbb::blocked_range<size_t> &range) {
        for (size_t i = range.begin(); i < range.end(); ++i) {
            throw_if_canceled();
            if (can_move_seam(*layers[i], *layers[i + 1]))
                seams[i] = moved_seam(*layers[i], areas[i], *layers[i + 1], areas[i + 1]);
        }
    });
    areas.clear();

    tbb::parallel_for(tbb::blocked_range<size_t>(1, layers.size()), [&](const tbb::blocked_range<size_t> &range) {
        for (size_t i = range.begin(); i < range.end(); ++i) {
            throw_if_canceled();
            if (seams[i - 1].areas == nullptr && seams[i].areas == nullptr)
                continue;
            const LayerBuilder builder(*layers[i], seams[i - 1], seams[i]);
            for (LayerRegion *region : layers[i]->regions())
                if (region->region().config().brick_layers)
                    builder.build(region->perimeters);
        }
    });
}

} // namespace Slic3r
