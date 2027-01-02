// Made by AI
#include "accursed/looks/dressing.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "accursed/project/skin.hpp"

namespace accursed {

namespace {

// ---- Numbers worth changing ----
constexpr double nearEnough = 0.22; // how far a pixel can be from a color to still belong to it. Black and white are 1.7 apart
constexpr double keepsShade = 0.7;  // how much of the light and dark spots is left in a new color
constexpr int shapeDetail = 128;    // pixels across the picture of a shape with clothes over it
const std::string shapeBefore = "shape "; // how the names of such parts begin

double apart(const Color& a, const Color& b) {
    return std::sqrt(std::pow(a.red - b.red, 2.0) + std::pow(a.green - b.green, 2.0) + std::pow(a.blue - b.blue, 2.0));
}
double lightness(const Color& color) { return 0.3 * color.red + 0.59 * color.green + 0.11 * color.blue; }

// The color that a pixel belongs to, or null.
const Recolor* nearest(const Color& color, const std::string& part, const std::vector<Recolor>& all) {
    const Recolor* best = nullptr;
    double least = nearEnough;
    for (const auto& one : all) {
        if (!one.parts.empty() && !one.parts.contains(part)) continue;
        if (const double away = apart(color, one.from); away < least) {
            least = away;
            best = &one;
        }
    }
    return best && !best->same ? best : nullptr;
}
Color changed(const Color& color, const Recolor& by) {
    const auto times = static_cast<float>(std::pow((lightness(color) + 0.02) / (lightness(by.from) + 0.02), keepsShade));
    return {std::min(by.to.red * times, 1.0f), std::min(by.to.green * times, 1.0f), std::min(by.to.blue * times, 1.0f)};
}

std::shared_ptr<const Image> recolored(const std::shared_ptr<const Image>& skin, const std::string& part, const std::vector<Recolor>& colors) {
    if (!skin) return skin;
    std::shared_ptr<Image> made;
    for (std::size_t i = 0; i + 3 < skin->pixels.size(); i += 4) {
        if (skin->pixels[i + 3] == 0) continue;
        const Color now{skin->pixels[i] / 255.0f, skin->pixels[i + 1] / 255.0f, skin->pixels[i + 2] / 255.0f};
        const Recolor* by = nearest(now, part, colors);
        if (!by) continue;
        if (!made) made = std::make_shared<Image>(*skin);
        const Color next = changed(now, *by);
        made->pixels[i] = static_cast<std::uint8_t>(std::lround(next.red * 255));
        made->pixels[i + 1] = static_cast<std::uint8_t>(std::lround(next.green * 255));
        made->pixels[i + 2] = static_cast<std::uint8_t>(std::lround(next.blue * 255));
    }
    return made ? made : skin;
}

// Both with the pixels of the finer one.
void paintOver(ModelPart& under, const ModelPart& over) {
    if (!over.skin || !isCuboid(under) || !isCuboid(over)) return;
    const int detail = std::max(detailOf(under), detailOf(over));
    auto skin = std::make_shared<Image>(under.skin ? withDetail(under, detail) : clearSkin(under, detail));
    const Image paint = withDetail(over, detail);
    for (std::size_t i = 0; i < skin->pixels.size() / 4 && i < paint.pixels.size() / 4; ++i) {
        if (paint.pixels[i * 4 + 3] >= 128) skin->take(i, paint, i);
    }
    under.skin = std::move(skin);
    under.layers.clear(); // the skin is already what they look like together
}

// Seen from the front, a shape gets the pixels of the first box behind each spot of it that goes along with the same
// part. Where there is none, or only bare skin, it keeps its own. The clear pixels of paint are nothing.
struct Cloth {
    const ModelPart* part;
    bool paint = false;
};
void clothe(ModelPart& shape, const std::vector<Cloth>& clothes, const std::optional<Color>& bare, const std::vector<Recolor>& colors) {
    if (isCuboid(shape)) return;
    std::size_t front = 0;
    while (sideOfFace(front) != Side::front) ++front;
    struct Placed {
        const ModelPart* part;
        bool paint;
        double left, right, low, high, near;
    };
    std::vector<Placed> all;
    for (const auto& [one, paint] : clothes) {
        if (!isCuboid(*one) || one->turn.x != 0 || one->turn.y != 0 || one->turn.z != 0) continue;
        const Vec3 half{one->size.x / 2, one->size.y / 2, one->size.z / 2};
        all.push_back({one, paint, one->position.x - half.x, one->position.x + half.x, one->position.y - half.y, one->position.y + half.y, one->position.z - half.z});
    }
    const auto isBare = [&](const Color& color) {
        if (!bare || apart(color, *bare) >= nearEnough) return false;
        return std::none_of(colors.begin(), colors.end(), [&](const Recolor& other) { return apart(color, other.from) < apart(color, *bare); });
    };
    const int detail = shape.skin ? detailOf(shape) : shapeDetail;
    auto skin = std::make_shared<Image>(shape.skin ? *shape.skin : clearSkin(shape, detail));
    const auto spots = spotsOf(shape, detail);
    bool painted = false;
    for (std::size_t i = 0; i < spots.size(); ++i) {
        if (!spots[i].used) continue;
        const Vec3& at = spots[i].point;
        double nearest = 1e18;
        const ModelPart* found = nullptr;
        std::size_t pixel = 0;
        for (const Placed& one : all) {
            if (at.x < one.left || at.x > one.right || at.y < one.low || at.y > one.high || one.near > nearest) continue;
            std::size_t own = 0;
            if (one.part->skin) {
                const int across = detailOf(*one.part);
                const Pixel where = pixelAt(*one.part, front, at, across);
                own = static_cast<std::size_t>(where.y) * static_cast<std::size_t>(one.part->skin->width) + static_cast<std::size_t>(where.x);
                if (one.paint && one.part->skin->pixels[own * 4 + 3] < 128) continue;
            }
            nearest = one.near;
            found = one.part;
            pixel = own;
        }
        if (!found) continue;
        const bool paint = found->skin && found->skin->pixels[pixel * 4 + 3] >= 128;
        const auto part = [&](std::size_t which) { return found->skin->pixels[pixel * 4 + which] / 255.0f; };
        const Color color = paint ? Color{part(0), part(1), part(2)} : found->color;
        if (isBare(color)) continue;
        if (paint) {
            skin->take(i, *found->skin, pixel);
        } else {
            const auto byte = [](float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255)); };
            skin->pixels[i * 4] = byte(color.red);
            skin->pixels[i * 4 + 1] = byte(color.green);
            skin->pixels[i * 4 + 2] = byte(color.blue);
        }
        skin->pixels[i * 4 + 3] = 255;
        painted = true;
    }
    if (painted) shape.skin = std::move(skin);
}

} // namespace

Model dressed(Model body, const std::vector<std::shared_ptr<const Model>>& worn, const std::vector<Recolor>& colors, double scale,
              const std::vector<std::shared_ptr<const Model>>& shapes, const std::optional<Color>& bare) {
    const std::size_t own = body.parts.size();
    const auto ofBody = [&](const std::string& name) {
        const auto end = body.parts.begin() + static_cast<std::ptrdiff_t>(own);
        const auto found = std::find_if(body.parts.begin(), end, [&](const ModelPart& part) { return part.name == name; });
        return found == end ? nullptr : &*found;
    };
    const std::size_t before = body.parts.size();
    std::vector<ModelPart> painted; // over parts of the body
    int number = 0;
    for (const auto& one : worn) {
        // Things from two files can have the same name.
        const std::string first = "worn " + std::to_string(++number) + " ";
        const auto named = [&](const std::string& name) { return name.empty() || ofBody(name) ? name : first + name; };
        for (ModelPart part : scaled(*one, scale).parts) {
            if (ModelPart* under = ofBody(part.name)) {
                paintOver(*under, part);
                if (part.skin) painted.push_back(std::move(part));
                continue;
            }
            part.name = named(part.name);
            part.attachedTo = named(part.attachedTo);
            part.bendsWith = named(part.bendsWith);
            body.parts.push_back(std::move(part));
        }
    }
    // Shapes of the body, with everything over them. What is worn later goes over what they look like by then.
    const std::size_t clothed = body.parts.size();
    for (const auto& one : shapes) {
        for (ModelPart part : scaled(*one, scale).parts) {
            if (ofBody(part.name)) continue;
            part.name = shapeBefore + part.name;
            body.parts.push_back(std::move(part));
        }
    }
    for (auto& shape : body.parts) {
        if (!shape.name.starts_with(shapeBefore)) continue;
        const bool fresh = &shape >= body.parts.data() + clothed;
        std::vector<Cloth> clothes;
        if (!fresh) {
            for (const auto& part : painted) {
                if (part.name == shape.attachedTo) clothes.push_back({&part, true});
            }
        }
        for (std::size_t i = fresh ? 0 : before; i < clothed; ++i) {
            const ModelPart& part = body.parts[i];
            if (!part.name.starts_with(shapeBefore) && (part.name == shape.attachedTo || part.attachedTo == shape.attachedTo)) clothes.push_back({&part});
        }
        clothe(shape, clothes, bare, colors);
    }
    for (auto& part : body.parts) {
        // What is worn goes by the part of the body that it is on.
        const ModelPart* at = &part;
        for (std::size_t i = 0; i < body.parts.size() && !ofBody(at->name) && !at->attachedTo.empty(); ++i) {
            const auto next = std::find_if(body.parts.begin(), body.parts.end(), [&](const ModelPart& each) { return each.name == at->attachedTo; });
            if (next == body.parts.end()) break;
            at = &*next;
        }
        const std::string place = at->name;
        if (const Recolor* by = nearest(part.color, place, colors)) part.color = changed(part.color, *by);
        part.skin = recolored(part.skin, place, colors);
        part.gridSkin = recolored(part.gridSkin, place, colors);
    }
    return body;
}

} // namespace accursed
