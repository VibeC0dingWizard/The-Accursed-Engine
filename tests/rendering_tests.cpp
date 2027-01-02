// Made by AI
#ifdef _WIN32
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/keysym.h>
#undef None
#endif

#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "accursed/kernel/kernel.hpp"
#include "accursed/platform/linux_window.hpp"
#include "accursed/platform/platform.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/world/world_module.hpp"
#include "check.hpp"

using namespace accursed;

namespace {

constexpr Color red{1, 0, 0}, green{0, 1, 0}, black{0, 0, 0};

// The whole engine with a hidden window and one scene.
struct Running {
    Kernel kernel;
    explicit Running(EnvironmentChoice choice) {
        kernel.add(makePlatform({.width = 320, .height = 240, .visible = false}));
        kernel.add(std::make_unique<WorldModule>(std::move(choice)));
        kernel.add(makeRendering());
        kernel.start();
        kernel.get<World>().createScene("a");
        rendering().show("a");
        rendering().setBackground(black);
    }
    Scene& scene() { return *kernel.get<World>().findScene("a"); }
    Rendering& rendering() { return kernel.get<Rendering>(); }
#ifdef _WIN32
    HWND window() { return static_cast<HWND>(kernel.get<Platform>().nativeWindow()); }
    void resize(int width, int height) { SetWindowPos(window(), nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
    void press(char key, bool down) { PostMessageW(window(), down ? WM_KEYDOWN : WM_KEYUP, key == '<' ? VK_LEFT : static_cast<WPARAM>(key), 0); }
    void leave() { SendMessageW(window(), WM_KILLFOCUS, 0, 0); }
    void mouse(int x, int y) { PostMessageW(window(), WM_MOUSEMOVE, 0, MAKELPARAM(x, y)); }
    void close() { PostMessageW(window(), WM_CLOSE, 0, 0); }
#else
    const LinuxWindow& window() { return *static_cast<const LinuxWindow*>(kernel.get<Platform>().nativeWindow()); }
    Display* display() { return window().display.get(); }
    void resize(int width, int height) { XResizeWindow(display(), window().window, static_cast<unsigned>(width), static_cast<unsigned>(height)); }
    void send(XEvent& event) {
        event.xany.window = window().window;
        XSendEvent(display(), window().window, False, 0, &event);
        XSync(display(), False);
    }
    void press(char key, bool down) {
        XEvent event{};
        event.type = down ? KeyPress : KeyRelease;
        event.xkey.root = DefaultRootWindow(display());
        event.xkey.keycode = XKeysymToKeycode(display(), key == '<' ? XK_Left : static_cast<KeySym>(key - 'A') + XK_a);
        send(event);
    }
    void mouse(int x, int y) {
        XEvent event{};
        event.type = MotionNotify;
        event.xmotion.x = x;
        event.xmotion.y = y;
        send(event);
    }
    void leave() {
        XEvent event{};
        event.type = FocusOut;
        event.xfocus.mode = NotifyNormal;
        send(event);
    }
    void close() {
        XEvent event{};
        event.type = ClientMessage;
        event.xclient.message_type = XInternAtom(display(), "WM_PROTOCOLS", False);
        event.xclient.format = 32;
        event.xclient.data.l[0] = static_cast<long>(XInternAtom(display(), "WM_DELETE_WINDOW", False));
        send(event);
    }
#endif
    ObjectId box(Vec3 position, Color color, int layer = 0) {
        const auto id = scene().add(Placement{position, Turn{}});
        rendering().setLook("a", id, Look{color, Vec3{1, 1, 1}, layer});
        return id;
    }
};

// Where a colour is in the picture. x and y are the middle, from -1 to 1, with up positive.
struct Seen {
    int pixels = 0;
    double x = 0, y = 0;
};

Seen look(const Image& image, bool wantRed) {
    Seen seen;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const auto* pixel = &image.pixels[static_cast<std::size_t>(y * image.width + x) * 4];
            if (pixel[wantRed ? 0 : 1] < 60 || pixel[wantRed ? 1 : 0] > 20) continue;
            ++seen.pixels;
            seen.x += (x + 0.5) / image.width * 2 - 1;
            seen.y += 1 - (y + 0.5) / image.height * 2;
        }
    }
    if (seen.pixels > 0) {
        seen.x /= seen.pixels;
        seen.y /= seen.pixels;
    }
    return seen;
}

const std::vector<EnvironmentChoice> everyView{{.environment = "2D"},
                                               {.environment = "2.5D"},
                                               {.environment = "2.5D", .style = "angled-view"},
                                               {.environment = "2.5D", .style = "flat-characters"},
                                               {.environment = "3D"}};

} // namespace

int main() {
    test("every view draws what it looks at in the middle, the right way round", [] {
        for (const auto& choice : everyView) {
            Running engine(choice);
            CHECK(look(engine.rendering().capture(), true).pixels == 0);
            const auto id = engine.box({5, 5, 5}, red);
            const Vec3 centre = engine.scene().placement(id).position;
            engine.rendering().lookAt(centre);
            const Seen middle = look(engine.rendering().capture(), true);
            CHECK(middle.pixels > 100);
            CHECK(std::abs(middle.x) < 0.05 && std::abs(middle.y) < 0.12);

            engine.scene().place(id, Placement{Vec3{centre.x + 2, centre.y, centre.z}, Turn{}});
            CHECK(look(engine.rendering().capture(), true).x > 0.1);
            engine.scene().place(id, Placement{Vec3{centre.x, centre.y + 2, centre.z}, Turn{}});
            CHECK(look(engine.rendering().capture(), true).y > 0.1);
        }
    });

    test("height goes up in the angled view and depth shrinks things in the side view", [] {
        Running angled({.environment = "2.5D", .style = "angled-view"});
        angled.box({0, 0, 3}, red);
        CHECK(look(angled.rendering().capture(), true).y > 0.1);

        Running side({.environment = "2.5D"});
        const auto id = side.box({0, 0, 0}, red);
        const int close = look(side.rendering().capture(), true).pixels;
        side.scene().place(id, Placement{Vec3{0, 0, 10}, Turn{}});
        CHECK(look(side.rendering().capture(), true).pixels < close / 2);
    });

    test("nearer covers further, and in 2D higher layers cover lower ones", [] {
        for (const bool nearerFirst : {true, false}) {
            Running engine({.environment = "3D"});
            // The red box is inside the green one, so every bit of it is behind something.
            const auto add = [&](bool outer) {
                const auto id = engine.box({0, 0, 0}, outer ? green : red);
                if (!outer) engine.rendering().setLook("a", id, Look{red, Vec3{0.5, 0.5, 0.5}, 0});
            };
            add(nearerFirst);
            add(!nearerFirst);
            const Image image = engine.rendering().capture();
            CHECK(look(image, false).pixels > 100);
            CHECK(look(image, true).pixels == 0);
        }
        Running flat({.environment = "2D"});
        flat.box({0, 0, 0}, green, 5);
        flat.box({0, 0, 0}, red, 1);
        CHECK(look(flat.rendering().capture(), true).pixels == 0);
        CHECK(look(flat.rendering().capture(), false).pixels > 100);
    });

    test("clear sides of one shape mix in the right order from wherever one looks", [] {
        // Two squares behind each other, a red one and a green one, both to be seen from either side.
        Mesh both;
        for (const double z : {-0.4, 0.4}) {
            const auto first = static_cast<std::uint32_t>(both.points.size());
            both.points.insert(both.points.end(), {{-0.5, -0.5, z}, {0.5, -0.5, z}, {0.5, 0.5, z}, {-0.5, 0.5, z}});
            both.faces.push_back({first, first + 1, first + 2, first + 3});
            both.faces.push_back({first + 3, first + 2, first + 1, first});
            for (int i = 0; i < 2; ++i) {
                both.faceColors.push_back(z < 0 ? red : green);
                both.faceClear.push_back(0.5f);
            }
        }
        Running engine{{.environment = "3D"}};
        engine.rendering().setLook("a", engine.scene().add({}), Look{.parts = {{.size = {4, 4, 4}, .color = {1, 1, 1}, .mesh = std::make_shared<const Mesh>(both), .light = false}}});
        for (const double across : {0.0, 180.0, 0.0}) {
            engine.rendering().lookAt({});
            engine.rendering().setOrbit(CameraOrbit{across, 0, 8});
            const Image image = engine.rendering().capture();
            const auto* middle = &image.pixels[static_cast<std::size_t>(image.width * (image.height / 2) + image.width / 2) * 4];
            const int near_ = middle[across == 0 ? 0 : 1], behind = middle[across == 0 ? 1 : 0]; // it looks to +z at first
            CHECK(near_ > 180 && near_ < 200 && behind > 40 && behind < 55); // each square is there twice
        }
    });


    test("a clear shape lets what is behind it show through", [] {
        Running engine({.environment = "3D"});
        const auto behind = engine.scene().add(Placement{});
        engine.rendering().setLook("a", behind, Look{.parts = {{.color = red, .light = false}}});
        const auto front = engine.scene().add(Placement{});
        engine.rendering().setLook("a", front, Look{.layer = 1, .parts = {{.color = green, .light = false, .clear = 0.5f}}});
        engine.rendering().lookAt({});
        const Vec3 towards = engine.rendering().sightAt(160, 120).direction;
        engine.scene().place(front, Placement{{-2 * towards.x, -2 * towards.y, -2 * towards.z}, {}});
        const Image image = engine.rendering().capture();
        const auto* pixel = &image.pixels[static_cast<std::size_t>(image.height / 2 * image.width + image.width / 2) * 4];
        CHECK(pixel[0] > 30 && pixel[0] < 200 && pixel[1] > 100);
    });

    test("one sees through clear things, whichever comes first", [] {
        for (const char* environment : {"2D", "3D"}) {
            for (const bool clearFirst : {false, true}) {
                Running engine({.environment = environment});
                const auto middle = [&] {
                    const Image image = engine.rendering().capture();
                    const auto* pixel = &image.pixels[static_cast<std::size_t>(image.height / 2 * image.width + image.width / 2) * 4];
                    return std::array<int, 3>{pixel[0], pixel[1], pixel[2]};
                };
                ObjectId behind = 0, front = 0;
                const auto add = [&](bool clear) {
                    ObjectId& id = clear ? front : behind;
                    id = engine.scene().add(Placement{});
                    engine.rendering().setLook("a", id, Look{.layer = clear ? 1 : 0, .parts = {{.color = clear ? green : red, .light = false, .clear = clear ? 0.5f : 0.0f}}});
                };
                add(clearFirst);
                add(!clearFirst);
                engine.rendering().lookAt({});
                if (std::string(environment) == "3D") {
                    const Vec3 towards = engine.rendering().sightAt(160, 120).direction;
                    engine.scene().place(front, Placement{{-2 * towards.x, -2 * towards.y, -2 * towards.z}, {}});
                    engine.scene().place(behind, Placement{{0, 0, 0}, {}});
                }
                const auto seen = middle();
                CHECK(seen[0] > 30 && seen[0] < 200 && seen[1] > 100 && seen[2] < 10);
            }
        }
    });

    test("removed objects and scenes disappear", [] {
        Running engine({.environment = "2D"});
        const auto id = engine.box({0, 0, 0}, red);
        engine.scene().remove(id);
        CHECK(look(engine.rendering().capture(), true).pixels == 0);
        CHECK_FAILS(engine.rendering().setLook("a", id, {}), "has no object");
        engine.box({0, 0, 0}, red);
        engine.kernel.get<World>().removeScene("a");
        CHECK(look(engine.rendering().capture(), true).pixels == 0);
        CHECK_FAILS(engine.rendering().show("a"), "no scene named 'a'");
    });

    test("lights of several colors mix, fade with distance and move with their object", [] {
        for (const std::string world : {"2D", "3D"}) {
            Running engine({.environment = world});
            Rendering& rendering = engine.rendering();
            const auto wall = engine.scene().add({});
            rendering.setLook("a", wall, {.color = {1, 1, 1}, .size = {40, 40, 1}});
            // The color at a place on the front of the wall.
            const auto at = [&](double x, double y) {
                const Image image = rendering.capture();
                for (int py = 0; py < image.height; ++py) {
                    for (int px = 0; px < image.width; ++px) {
                        const Sight sight = rendering.sightAt(px + 0.5, py + 0.5);
                        const double ahead = (-0.5 - sight.from.z) / sight.direction.z;
                        if (std::abs(sight.from.x + sight.direction.x * ahead - x) > 0.05 || std::abs(sight.from.y + sight.direction.y * ahead - y) > 0.05) continue;
                        const auto* p = &image.pixels[static_cast<std::size_t>(py * image.width + px) * 4];
                        return std::array<int, 3>{p[0], p[1], p[2]};
                    }
                }
                throw std::runtime_error("not in the picture");
            };
            rendering.setDaylight({.color = black});
            CHECK((at(0, 0) == std::array<int, 3>{0, 0, 0}));
            const auto lamp = [&](double x, Color color, double reach) {
                const auto id = engine.scene().add({{x, 0, -2}, {}});
                rendering.setLights("a", id, {{.color = color, .reach = reach}});
                return id;
            };
            const auto one = lamp(-1.5, red, 4), two = lamp(1.5, green, 4);
            const auto left = at(-1.5, 0), middle = at(0, 0), right = at(1.5, 0);
            CHECK(left[0] > 100 && left[0] > left[1] * 2 && left[2] == 0);
            CHECK(right[1] > 100 && right[1] > right[0] * 2);
            CHECK(middle[0] > 30 && std::abs(middle[0] - middle[1]) < 6 && middle[2] == 0); // both, so yellow
            CHECK(at(-3, 0)[0] < left[0] && at(-3, 0)[0] > 0);
            CHECK((at(1.5, 4.2) == std::array<int, 3>{0, 0, 0})); // too far from both
            // It moves with its object, and is stretched by nothing else.
            engine.scene().place(one, {{1.5, 0, -2}, {}});
            CHECK(at(-3, 0)[0] == 0 && at(1.5, 0)[0] > 100);
            // Two lights in one object, one of them to the side.
            rendering.setLights("a", one, {{.color = red, .reach = 4}, {.color = {0, 0, 1}, .reach = 4, .position = {-3, 0, 0}}});
            CHECK(at(-1.5, 0)[2] > 100 && at(-1.5, 0)[0] < 60);
            // Gone with their objects, or with an empty list.
            rendering.setLights("a", one, {});
            CHECK(at(1.5, 0)[0] == 0);
            engine.scene().remove(two);
            CHECK((at(1.5, 0) == std::array<int, 3>{0, 0, 0}));
            // Something that glows does not need any light, and daylight has a color.
            rendering.setLook("a", wall, {.color = {1, 1, 1}, .size = {40, 40, 1}, .glow = true});
            CHECK((at(0, 0) == std::array<int, 3>{255, 255, 255}));
            rendering.setLook("a", wall, {.color = {1, 1, 1}, .size = {40, 40, 1}});
            rendering.setDaylight({.color = {0, 0, 1}});
            CHECK(at(0, 0)[2] > 100 && at(0, 0)[0] == 0);
            CHECK_FAILS(rendering.setLights("a", two, {{}}), "has no object");
            CHECK_FAILS(rendering.setLights("a", one, {{.reach = 0}}), "has to reach more than 0");
            CHECK_FAILS(rendering.setLights("a", one, {{.strength = -1}}), "strength has to be");
        }
    });

    test("beams shine one way and turn with their object, and glowing pixels are always bright", [] {
        for (const std::string world : {"2D", "3D"}) {
            Running engine({.environment = world});
            Rendering& rendering = engine.rendering();
            rendering.setDaylight({.color = black});
            const auto wall = engine.scene().add({});
            rendering.setLook("a", wall, {.color = {1, 1, 1}, .size = {40, 40, 1}});
            // How much light there is left and right of the middle, and above and below it.
            const auto light = [&] {
                const Image image = rendering.capture();
                std::array<double, 4> sums{};
                for (int y = 0; y < image.height; ++y) {
                    for (int x = 0; x < image.width; ++x) {
                        const double value = image.pixels[static_cast<std::size_t>(y * image.width + x) * 4];
                        sums[x < image.width / 2 ? 0 : 1] += value;
                        sums[y < image.height / 2 ? 2 : 3] += value;
                    }
                }
                return sums;
            };
            const auto lamp = engine.scene().add({{0, 0, -1.5}, {}});
            const auto shine = [&](std::optional<Vec3> towards) { rendering.setLights("a", lamp, {{.color = red, .reach = 6, .towards = towards}}); };
            shine(Vec3{1, 0, 0.3});
            auto seen = light();
            CHECK(seen[1] > 1000 && seen[1] > seen[0] * 20);
            engine.scene().place(lamp, {{0, 0, -1.5}, {0, 0, 180}});
            seen = light();
            CHECK(seen[0] > 1000 && seen[0] > seen[1] * 20);
            engine.scene().place(lamp, {{0, 0, -1.5}, {}});
            shine(Vec3{0, 1, 0.3});
            seen = light();
            CHECK(seen[2] > 1000 && seen[2] > seen[3] * 20);
            shine({});
            seen = light();
            CHECK(seen[0] > 1000 && seen[1] > seen[0] * 0.8 && seen[0] > seen[1] * 0.8);
            shine(Vec3{0, 0, -1}); // away from the wall
            CHECK((light()[0] > 0) == (world == "2D")); // where that means towards the viewer
            CHECK_FAILS(shine(Vec3{}), "has to shine somewhere");
            CHECK_FAILS(rendering.setLights("a", lamp, {{.towards = Vec3{1, 0, 0}, .angle = 0}}), "degrees wide");
            rendering.setLights("a", lamp, {});
            CHECK(light()[0] == 0);
            // A skin of two pixels: only the right one glows.
            Image skin{2, 1, {255, 0, 0, 255, 255, 0, 0, 255}};
            skin.setGlow(1, Glow::around);
            LookPart front{.size = {4, 4, 1}};
            const std::vector<PicturePoint> whole{{0, 1}, {0, 0}, {1, 0}, {1, 1}};
            front.skin = std::make_shared<const Image>(skin);
            front.mesh = std::make_shared<const Mesh>(Mesh{{{-0.5, -0.5, -0.5}, {-0.5, 0.5, -0.5}, {0.5, 0.5, -0.5}, {0.5, -0.5, -0.5}}, {{0, 1, 2, 3}}, {}, {}, {}, {whole}});
            rendering.setLook("a", wall, {.size = {}, .parts = {front}});
            seen = light();
            CHECK(seen[0] == 0 && seen[1] > 1000);
        }
    });

    test("things cast shadows, and the daylight has a strength, a direction and a shade", [] {
        Running engine({.environment = "3D"});
        Rendering& rendering = engine.rendering();
        const auto floor = engine.scene().add({{0, -0.5, 0}, {}});
        rendering.setLook("a", floor, {.color = {1, 1, 1}, .size = {60, 1, 60}});
        // The brightness of a place on the floor.
        const auto at = [&](double x, double z) {
            const Image image = rendering.capture();
            double best = 1e9;
            int found = -1;
            for (int py = 0; py < image.height; ++py) {
                for (int px = 0; px < image.width; ++px) {
                    const Sight sight = rendering.sightAt(px + 0.5, py + 0.5);
                    if (sight.direction.y >= 0) continue;
                    const double ahead = -sight.from.y / sight.direction.y;
                    const double off = std::hypot(sight.from.x + sight.direction.x * ahead - x, sight.from.z + sight.direction.z * ahead - z);
                    if (off < best) best = off, found = image.pixels[static_cast<std::size_t>(py * image.width + px) * 4];
                }
            }
            if (best > 0.2) throw std::runtime_error("not in the picture");
            return found;
        };
        const auto near_ = [](int a, int b) { return std::abs(a - b) <= 3; };
        rendering.setDaylight({.from = Vec3{0, 5, 0}});
        CHECK(at(2, 0) == 255);
        rendering.setDaylight({.strength = 0.5, .from = Vec3{0, 5, 0}});
        CHECK(near_(at(2, 0), 128));

        // A roof with the light straight above it, and then from the side.
        const auto roof = engine.scene().add({{2, 4, 0}, {}});
        rendering.setLook("a", roof, {.color = {1, 1, 1}, .size = {1.5, 0.2, 1.5}});
        rendering.setDaylight({.from = Vec3{0, 1, 0}, .shade = 0.25});
        CHECK(near_(at(2, 0), 64) && at(-2, 0) == 255);
        rendering.setDaylight({.from = Vec3{1, 1, 0}, .shade = 0});
        CHECK(at(-2, 0) == 0 && at(2, 0) > 150);
        rendering.setDaylight({.from = Vec3{1, 1, 0}, .shade = 0, .shadows = false});
        CHECK(at(-2, 0) > 150);
        // What glows does not block light.
        rendering.setLook("a", roof, {.color = {1, 1, 1}, .size = {1.5, 0.2, 1.5}, .glow = true});
        rendering.setDaylight({.from = Vec3{1, 1, 0}, .shade = 0});
        CHECK(at(-2, 0) > 150);

        // A lamp behind a wall. The object that holds the lamp does not block it.
        engine.scene().remove(roof);
        rendering.setDaylight({.color = black});
        const auto lamp = engine.scene().add({{-2, 1, 0}, {}});
        rendering.setLook("a", lamp, {.color = {1, 1, 1}, .size = {0.5, 0.5, 0.5}});
        rendering.setLights("a", lamp, {{.reach = 12, .strength = 3}});
        const int before = at(2, 0), other = at(-3.5, 0);
        CHECK(before > 40 && other > 40);
        const auto wall = engine.scene().add({{0, 1, 0}, {}});
        rendering.setLook("a", wall, {.color = {1, 1, 1}, .size = {0.3, 4, 6}});
        CHECK(at(2, 0) == 0 && near_(at(-3.5, 0), other));
        rendering.setLook("a", wall, {.color = {1, 1, 1}, .size = {0.3, 1.2, 6}}); // low enough to look over
        rendering.setDaylight({.color = black, .shadows = false});
        CHECK(near_(at(2, 0), before));

        CHECK_FAILS(rendering.setDaylight({.strength = -1}), "strength has to be");
        CHECK_FAILS(rendering.setDaylight({.shade = 2}), "shade has to be");
        CHECK_FAILS(rendering.setDaylight({.from = Vec3{}}), "has to come from somewhere");
    });

    test("hundreds of lights still draw, and the nearest ones win", [] {
        Running engine({.environment = "3D"});
        const auto floor = engine.scene().add({{0, -1, 0}, {}});
        engine.rendering().setLook("a", floor, {.color = {1, 1, 1}, .size = {400, 1, 400}});
        engine.rendering().setDaylight({.color = black});
        for (int i = 0; i < 600; ++i) {
            const auto id = engine.scene().add({{i % 30 * 10.0 + 60, 1, i / 30 * 10.0 + 60}, {}});
            engine.rendering().setLights("a", id, {{.color = green, .reach = 6}});
        }
        CHECK(look(engine.rendering().capture(), true).pixels == 0);
        const auto near_ = engine.scene().add({{0, 1, 0}, {}});
        engine.rendering().setLights("a", near_, {{.color = red, .reach = 6}});
        CHECK(look(engine.rendering().capture(), true).pixels > 100);
    });

    test("what is beside the picture is left out, and what is partly in it is not", [] {
        struct Counting final : GraphicsBackend {
            explicit Counting(std::vector<ObjectId>& into) : seen(into) {}
            void start(void*) override {}
            Image draw(const Frame& frame, bool) override {
                seen.clear();
                for (const auto& box : frame.boxes) {
                    if (!box.hidden) seen.push_back(box.owner);
                }
                return {};
            }
            std::vector<ObjectId>& seen;
        };
        for (const std::string environment : {"2D", "3D"}) {
            std::vector<ObjectId> seen;
            Kernel kernel;
            kernel.add(makePlatform({.width = 400, .height = 400, .visible = false}));
            kernel.add(std::make_unique<WorldModule>(EnvironmentChoice{.environment = environment}));
            kernel.add(makeRendering([&] { return std::make_unique<Counting>(seen); }));
            kernel.start();
            Scene& scene = kernel.get<World>().createScene("a");
            auto& rendering = kernel.get<Rendering>();
            rendering.show("a");
            // The flat camera shows 12 meters. In 3D, 12.5 meters away with 55 degrees is about 13 meters.
            const auto add = [&](double x, double size) {
                const auto id = scene.add({{x, 0, 0}, {}});
                rendering.setLook("a", id, {.size = {size, size, size}});
                return id;
            };
            const auto middle = add(0, 1), partly = add(-8.5, 6), beside = add(20, 1), other = add(-20, 1);
            kernel.update(1.0 / 60);
            const auto drawn = [&](ObjectId id) { return std::find(seen.begin(), seen.end(), id) != seen.end(); };
            CHECK(drawn(middle) && drawn(partly) && !drawn(beside) && !drawn(other));
            rendering.lookAt({20, 0, 0});
            kernel.update(1.0 / 60);
            CHECK(!drawn(middle) && drawn(beside));
        }
    });

    test("a camera can be swapped or added", [] {
        class FarCamera final : public Camera {
        public:
            CameraView look(Vec3 focus) const override {
                return {.eye = {focus.x, focus.y, focus.z - 10},
                        .right = {1, 0, 0},
                        .up = {0, 1, 0},
                        .forward = {0, 0, 1},
                        .heightShown = 100,
                        .flat = true};
            }
        };
        Running engine({.environment = "2D"});
        engine.box({0, 0, 0}, red);
        const int before = look(engine.rendering().capture(), true).pixels;
        engine.rendering().cameras().add("far", [] { return std::make_unique<FarCamera>(); });
        engine.rendering().show("a", "far");
        const int after = look(engine.rendering().capture(), true).pixels;
        CHECK(after > 0 && after < before / 10);
        CHECK_FAILS(engine.rendering().show("a", "missing"), "no camera named 'missing'");
    });

    test("the picture follows the window size", [] {
        Running engine({.environment = "3D"});
        CHECK(engine.rendering().capture().width == 320);
        engine.resize(700, 500);
        const Image image = engine.rendering().capture();
        const WindowSize size = engine.kernel.get<Platform>().windowSize();
        CHECK(size.width > 600 && image.width == size.width && image.height == size.height);
    });

    test("a held mouse tells how far it went", [] {
        Running engine({.environment = "2D"});
        double across = 0, down = 0;
        int moves = 0;
        const auto turning = engine.kernel.messages().subscribe<MouseTurned>([&](const MouseTurned& turned) {
            across += turned.x;
            down += turned.y;
        });
        const auto moving = engine.kernel.messages().subscribe<MouseMoved>([&](const MouseMoved&) { ++moves; });
        const auto go = [&](int x, int y) {
            engine.mouse(x, y);
            engine.kernel.update(0.016);
        };
        go(10, 10);
        CHECK(moves == 1 && across == 0);
        engine.kernel.get<Platform>().holdPointer(true);
        go(50, 60); // where it is at first does not count
        CHECK(moves == 1 && across == 0 && down == 0);
        go(80, 50);
        go(85, 45);
        CHECK(moves == 1 && across == 35 && down == -15);
        engine.leave();
        go(300, 200); // coming back from another window does not turn anything
        CHECK(across == 35);
        engine.kernel.get<Platform>().holdPointer(false);
        go(20, 20);
        CHECK(moves == 2 && across == 35);
    });
    test("key presses and the close button are reported", [] {
        Running engine({.environment = "2D"});
        std::string heard;
        const auto listening = engine.kernel.messages().subscribe<KeyChanged>(
            [&](const KeyChanged& change) { heard += (change.down ? "+" : "-") + change.key; });
        engine.press('A', true);
        engine.press('A', true); // a repeat
        engine.press('<', true);
        engine.press('A', false);
        engine.kernel.update(0.016);
        CHECK(heard == "+a+left-a");
        engine.leave();
        engine.kernel.update(0.016);
        CHECK(heard == "+a+left-a-left");
        CHECK(!engine.kernel.get<Platform>().closeRequested());
        engine.close();
        engine.kernel.update(0.016);
        CHECK(engine.kernel.get<Platform>().closeRequested());
    });

    test("the engine can stop and start again", [] {
        Running engine({.environment = "3D"});
        engine.kernel.stop();
        engine.kernel.start();
        engine.kernel.get<World>().createScene("a");
        engine.rendering().show("a");
        engine.box({0, 0, 0}, red);
        CHECK(look(engine.rendering().capture(), true).pixels > 0);
    });

    return failures == 0 ? 0 : 1;
}
