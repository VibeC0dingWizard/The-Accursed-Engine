// Made by AI
// Draws boxes and other shapes with OpenGL 4.5, for Linux. It does the same as direct3d11_backend.cpp,
// step for step, so a change to one belongs in the other as well.

#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "accursed/platform/linux_window.hpp"
#include "accursed/rendering/backend.hpp"
#include "draw_order.hpp"

namespace accursed {

namespace {

constexpr char version[] = "#version 450 core\n";

// The 36 corners of a box, without loading a model.
constexpr char boxCorners[] = R"(
const vec3 sides[6] = vec3[](vec3(1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0), vec3(0, -1, 0), vec3(0, 0, 1), vec3(0, 0, -1));
const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(-1, 1), vec2(1, -1), vec2(1, 1));
vec3 cornerOfBox(int id) {
    vec3 side = sides[id / 6];
    vec2 corner = corners[id % 6];
    return 0.5 * (side + corner.x * side.yzx + corner.y * side.zxy);
}
)";

constexpr char shared[] = R"(
layout(std140, row_major, binding = 0) uniform BoxData {
    mat4 toScreen;
    mat4 turn;
    mat4 place; // measured from the camera's eye
    vec4 color;
    uvec4 use;          // x is 1 when there is a skin and 2 when it has holes, y is how many lights reach it, z is 1 when some of the skin glows plus 2 when it has materials plus 4 when it is smooth plus 8 when the shape is round, w is 1 to be always bright
    uvec4 which[16];    // those lights, by number
    vec4 finish;        // mixed with everything. w is how shiny it is
};
struct Lamp {
    vec3 place;
    float reach;
    vec4 color;   // w is how close to it nothing blocks it
    vec4 towards; // w is where its beam ends, or -2 for all around
};
layout(std140, row_major, binding = 1) uniform FrameData {
    vec4 towardsLight; // where the daylight comes from. w is 1 for a flat picture
    vec4 daylight;
    vec4 forward;
    vec4 shading; // the shade, whether there are shadows, and how many lamps cast them
    mat4 toDaylight;
    Lamp lamps[256];
};
)";

constexpr char boxVertices[] = R"(
layout(location = 0) out vec3 outNormal;
layout(location = 1) out vec3 outTint;
layout(location = 2) out vec2 outInSkin; // less than 0 is no skin here
layout(location = 3) out vec3 outPlace;
layout(location = 4) out float outOpen; // how much daylight reaches it, or 2 for a face that is always bright
layout(location = 5) out float outClear; // how much one sees through it
void main() {
    vec3 position = cornerOfBox(gl_VertexID);
    gl_Position = toScreen * vec4(position, 1);
    outNormal = mat3(turn) * sides[gl_VertexID / 6];
    outTint = vec3(1);
    outInSkin = vec2(-1);
    outOpen = 1;
    outClear = 0;
    outPlace = (place * vec4(position, 1)).xyz;
}
)";

// The same, for a shape that was loaded.
constexpr char meshInputs[] = R"(
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 tint;
layout(location = 3) in vec2 inSkin;
layout(location = 4) in float open;
layout(location = 5) in float clear;
)";
constexpr char meshVertices[] = R"(
layout(location = 0) out vec3 outNormal;
layout(location = 1) out vec3 outTint;
layout(location = 2) out vec2 outInSkin;
layout(location = 3) out vec3 outPlace;
layout(location = 4) out float outOpen;
layout(location = 5) out float outClear;
void main() {
    gl_Position = toScreen * vec4(position, 1);
    outNormal = mat3(turn) * normal;
    outTint = tint;
    outInSkin = inSkin;
    outOpen = open;
    outClear = clear;
    outPlace = (place * vec4(position, 1)).xyz;
}
)";

constexpr char boxPixels[] = R"(
layout(location = 0) in vec3 cornerNormal;
layout(location = 1) in vec3 cornerTint;
layout(location = 2) in vec2 inSkin;
layout(location = 3) in vec3 cornerPlace;
layout(location = 4) in float cornerOpen;
layout(location = 5) in float cornerClear;
layout(location = 0) out vec4 result;
layout(binding = 0) uniform sampler2D skin;
layout(binding = 1) uniform sampler2DShadow daylightSees; // how far the daylight gets
layout(binding = 2) uniform samplerCubeArrayShadow lampSees;
layout(binding = 3) uniform sampler2D glow;     // which pixels of the skin are always bright
layout(binding = 4) uniform sampler2D surfaces; // shine, metal and height of each pixel of the skin

float saturate(float value) { return clamp(value, 0, 1); }

// From 0 in the shadow to 1 in the daylight.
float daylightReaches(vec3 place, vec3 normal) {
    // Starts a little off the surface, so that it does not cast a shadow on itself.
    vec3 at = (toDaylight * vec4(place + normal * 0.07, 1)).xyz;
    float edge = max(max(abs(at.x), abs(at.y)), abs(at.z * 2 - 1));
    if (edge >= 1) return 1;
    vec3 from = vec3(vec2(at.x, -at.y) * 0.5 + 0.5, at.z - 0.0001);
    float seen = textureLodOffset(daylightSees, from, 0, ivec2(-1, -1)) + textureLodOffset(daylightSees, from, 0, ivec2(0, -1)) + textureLodOffset(daylightSees, from, 0, ivec2(1, -1)) +
                 textureLodOffset(daylightSees, from, 0, ivec2(-1, 0)) + textureLodOffset(daylightSees, from, 0, ivec2(0, 0)) + textureLodOffset(daylightSees, from, 0, ivec2(1, 0)) +
                 textureLodOffset(daylightSees, from, 0, ivec2(-1, 1)) + textureLodOffset(daylightSees, from, 0, ivec2(0, 1)) + textureLodOffset(daylightSees, from, 0, ivec2(1, 1));
    return mix(seen / 9, 1, saturate(edge * 10 - 9)); // fades out where the shadows end
}

float lampReaches(uint number, Lamp lamp, vec3 place, vec3 normal) {
    vec3 from = place - lamp.place;
    from += normal * (0.02 + 0.015 * length(from));
    float far = max(max(abs(from.x), abs(from.y)), abs(from.z));
    float clear = lamp.color.w;
    float deep = lamp.reach / (lamp.reach - clear) * (1 - clear / max(far, clear));
    return texture(lampSees, vec4(from, number), deep - 0.0002);
}

// How much light falls on a place, in each color.
vec3 lightAt(vec3 place, vec3 normal, float open, float shine, inout vec3 mirrored) {
    bool isFlat = towardsLight.w > 0;
    float direct = isFlat ? 1 : saturate(dot(normal, towardsLight.xyz));
    if (shading.y > 0 && direct > 0) direct *= daylightReaches(place, normal);
    vec3 light = daylight.rgb * mix(shading.x, 1, direct * open);
    // Shiny things show a small bright spot where a light would be in a mirror.
    bool shiny = shine > 0 && !isFlat;
    vec3 toEye = normalize(-place);
    float sharp = mix(8, 160, shine);
    if (shiny) mirrored += daylight.rgb * direct * open * pow(saturate(dot(normal, normalize(towardsLight.xyz + toEye))), sharp);
    for (uint i = 0; i < use.y; ++i) {
        uint number = which[i / 4][i % 4];
        Lamp lamp = lamps[number];
        vec3 away = lamp.place - place;
        if (isFlat) away -= forward.xyz * dot(away, forward.xyz);
        float far = length(away);
        float left = saturate(1 - (far * far) / (lamp.reach * lamp.reach));
        vec3 way = away / max(far, 0.0001);
        float facing = isFlat ? 1 : saturate(dot(normal, way));
        float edge = lamp.towards.w;
        if (edge > -1.5) facing *= smoothstep(edge, mix(edge, 1, 0.4), dot(-way, lamp.towards.xyz));
        if (number < uint(shading.z) && left * facing > 0) facing *= lampReaches(number, lamp, place, normal);
        light += lamp.color.rgb * left * left * facing;
        if (shiny && facing > 0) mirrored += lamp.color.rgb * left * left * pow(saturate(dot(normal, normalize(way + toEye))), sharp);
    }
    return light;
}

float heightAt(vec2 at) { return (textureLod(surfaces, at, 0).b * 255 - 128) / 127; }

// Raised and sunken pixels of a skin catch the light at their edges.
vec3 withHeight(vec3 normal, vec3 placeX, vec3 placeY, vec2 pixelX, vec2 pixelY) {
    float turned = pixelX.x * pixelY.y - pixelX.y * pixelY.x;
    if (abs(turned) < 1e-9) return normal;
    vec3 across = normalize((placeX * pixelY.y - placeY * pixelX.y) / turned), down = normalize((placeY * pixelX.x - placeX * pixelY.x) / turned);
    vec2 reach = ((use.z & 4u) != 0 ? 1 : 0.15) / vec2(textureSize(surfaces, 0));
    float overX = heightAt(inSkin + vec2(reach.x, 0)) - heightAt(inSkin - vec2(reach.x, 0));
    float overY = heightAt(inSkin + vec2(0, reach.y)) - heightAt(inSkin - vec2(0, reach.y));
    float near = saturate(2 - 2 * max(length(pixelX), length(pixelY))); // too small to see from far away
    return normalize(normal - (across * overX + down * overY) * near * 1.5);
}

void main() {
    // These look at the pixels next to this one, so they come before anything that is not done for all of them.
    vec3 placeX = dFdx(cornerPlace), placeY = dFdy(cornerPlace);
    vec2 pixels = vec2(textureSize(surfaces, 0)), pixelX = dFdx(inSkin * pixels), pixelY = dFdy(inSkin * pixels);
    vec4 painted = texture(skin, inSkin);
    float size = length(cornerNormal);
    // Flat pictures have no depth, so a side that faces away would cover the one in front of it. On a round
    // shape the light says nothing about that, but the order of the corners does. Some cameras mirror them.
    if (towardsLight.w > 0 && size > 0 && ((use.z & 8u) != 0 ? gl_FrontFacing == (determinant(mat3(toScreen)) > 0) : dot(cornerNormal, forward.xyz) > -0.001 * size)) discard;
    bool bright = size == 0 || use.w > 0 || cornerOpen > 1.5;
    vec3 mirrored = vec3(0);
    float shine = finish.w, metal = 0;
    vec3 normal = size > 0 ? cornerNormal / size : vec3(0);
    if ((use.z & 2u) != 0 && inSkin.x >= 0) {
        vec4 surface = textureLod(surfaces, inSkin, 0);
        shine = max(shine, surface.r);
        metal = surface.g;
        if (!bright && towardsLight.w == 0) normal = withHeight(normal, placeX, placeY, pixelX, pixelY);
    }
    vec3 light = bright ? vec3(1) : lightAt(cornerPlace, normal, cornerOpen, shine, mirrored);
    if (use.x > 1 && painted.a < 0.5) discard;
    float amount = use.x > 0 && inSkin.x >= 0 ? painted.a : 0;
    if ((use.z & 1u) != 0 && inSkin.x >= 0) light = max(light, vec3(textureLod(glow, inSkin, 0).r));
    vec3 own = mix(color.rgb * cornerTint, painted.rgb, amount) * finish.rgb;
    float solid = color.a * (1 - cornerClear);
    if (metal > 0 && !bright && towardsLight.w == 0) {
        // Metal shows the sky and the ground around it, in its own color.
        float up = reflect(normalize(cornerPlace), normal).y;
        float around = mix(0.65, 1.7, smoothstep(-0.4, 0.8, up));
        result = vec4(own * light * mix(1, mix(0.7, around, shine), metal) + mirrored * shine * mix(vec3(1), own * 2, metal), solid);
        return;
    }
    result = vec4(own * light + mirrored * shine, solid);
}
)";

// Draws what a light can see. Only how far away things are is kept.
constexpr char shadowData[] = R"(
layout(std140, row_major, binding = 0) uniform ShadowData { mat4 toLight; };
)";
constexpr char shadowBoxVertices[] = R"(
void main() { gl_Position = toLight * vec4(cornerOfBox(gl_VertexID), 1); }
)";
constexpr char shadowMeshVertices[] = R"(
// Nothing is drawn for faces that are always bright, because all their corners go to one place.
void main() { gl_Position = open < 1.5 && dot(normal, normal) > 0 ? toLight * vec4(position, 1) : vec4(0, 0, -1, 1); }
)";
constexpr char noPixels[] = "void main() {}\n";

// Draws a picture as it is, over everything else.
constexpr char pictureVertices[] = R"(
layout(std140, binding = 0) uniform PictureData { vec4 area; }; // left, top, right and bottom on the screen
layout(location = 0) out vec2 outInPicture;
const vec2 corners[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(0, 1), vec2(1, 0), vec2(1, 1));
void main() {
    outInPicture = corners[gl_VertexID];
    gl_Position = vec4(mix(area.xy, area.zw, corners[gl_VertexID]), 0, 1);
}
)";
constexpr char picturePixels[] = R"(
layout(location = 0) in vec2 inPicture;
layout(location = 0) out vec4 result;
layout(binding = 0) uniform sampler2D picture;
void main() { result = texture(picture, inPicture); }
)";
// Changes the finished picture.
constexpr char screenPixels[] = R"(
layout(location = 0) in vec2 inPicture;
layout(location = 0) out vec4 result;
layout(binding = 0) uniform sampler2D picture;
layout(std140, binding = 1) uniform ScreenData {
    vec4 look; // brightness, contrast, how colorful, and how dark the edges are
    vec4 tint;
    vec4 cover; // laid over it. w is how much
};
void main() {
    vec3 color = texelFetch(picture, ivec2(gl_FragCoord.xy), 0).rgb * tint.rgb * look.x;
    color = (color - 0.5) * look.y + 0.5;
    color = mix(vec3(dot(color, vec3(0.3, 0.59, 0.11))), color, look.z);
    vec2 away = inPicture * 2 - 1;
    color *= 1 - look.w * smoothstep(0.3, 1.8, dot(away, away));
    result = vec4(mix(clamp(color, 0, 1), cover.rgb, cover.w), 1);
}
)";

Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix result{};
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t i = 0; i < 4; ++i) result[row * 4 + column] += a[row * 4 + i] * b[i * 4 + column];
        }
    }
    return result;
}

// What a lamp sees in one of six directions, in the order of the sides of a cube.
Matrix seenByLamp(const FrameLight& lamp, std::size_t direction) {
    using Three = std::array<float, 3>;
    constexpr std::array<Three, 6> forwards{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    constexpr std::array<Three, 6> rights{{{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}}};
    constexpr std::array<Three, 6> ups{{{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}}};
    const Three &f = forwards.at(direction), &r = rights.at(direction), &u = ups.at(direction), &p = lamp.place;
    const auto back = [&](const Three& way) { return -(way[0] * p[0] + way[1] * p[1] + way[2] * p[2]); };
    const float stretch = lamp.reach / (lamp.reach - lamp.clear);
    return {r[0], r[1], r[2], back(r), u[0], u[1], u[2], back(u), f[0] * stretch, f[1] * stretch, f[2] * stretch,
            back(f) * stretch - lamp.clear * stretch, f[0], f[1], f[2], back(f)};
}

struct ShadowData {
    Matrix toLight;
};
struct BoxData {
    Matrix toScreen;
    Matrix turn;
    Matrix place;
    float color[4];
    std::uint32_t use[4];
    std::uint32_t which[Frame::mostLightsOnBox];
    float finish[4];
};
struct ScreenData {
    float look[4], tint[4], cover[4];
};
struct FrameData {
    float towardsLight[4];
    float daylight[4];
    float forward[4];
    float shading[4];
    Matrix toDaylight;
    struct Lamp {
        float place[3], reach, color[4], towards[4];
    } lamps[Frame::mostLights];
};
static_assert(Frame::mostLightsOnBox == 16 * 4 && Frame::mostLights == 256, "The shader above counts on these numbers");

class OpenGLBackend final : public GraphicsBackend {
public:
    OpenGLBackend() = default;
    ~OpenGLBackend() override {
        if (egl_ == EGL_NO_DISPLAY) return;
        // Everything that was made belongs to the context, and goes away with it.
        eglMakeCurrent(egl_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context_ != EGL_NO_CONTEXT) eglDestroyContext(egl_, context_);
        if (surface_ != EGL_NO_SURFACE) eglDestroySurface(egl_, surface_);
        eglTerminate(egl_);
        eglReleaseThread();
    }
    OpenGLBackend(const OpenGLBackend&) = delete;
    OpenGLBackend& operator=(const OpenGLBackend&) = delete;

    void start(void* nativeWindow) override {
        window_ = *static_cast<const LinuxWindow*>(nativeWindow);
        egl_ = eglGetPlatformDisplay(EGL_PLATFORM_X11_KHR, window_.display.get(), nullptr);
        check(egl_ != EGL_NO_DISPLAY && eglInitialize(egl_, nullptr, nullptr), "starting");
        check(eglBindAPI(EGL_OPENGL_API), "starting");

        // The window was made without knowing about this, so the kind of picture has to fit the window.
        constexpr EGLint wanted[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
        EGLint count = 0;
        eglChooseConfig(egl_, wanted, nullptr, 0, &count);
        std::vector<EGLConfig> all(static_cast<std::size_t>(std::max(count, 0)));
        check(count > 0 && eglChooseConfig(egl_, wanted, all.data(), count, &count) && count > 0, "looking for a kind of picture");
        for (const EGLConfig one : all) {
            surface_ = eglCreatePlatformWindowSurface(egl_, one, &window_.window, nullptr);
            if (surface_ == EGL_NO_SURFACE) continue;
            constexpr EGLint kind[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
            context_ = eglCreateContext(egl_, one, EGL_NO_CONTEXT, kind);
            break;
        }
        check(surface_ != EGL_NO_SURFACE, "getting hold of the window");
        check(context_ != EGL_NO_CONTEXT, "starting. The graphics card and its driver need to know OpenGL 4.5");
        use();
        eglSwapInterval(egl_, 1); // waits for the screen, so games do not run too fast

        glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE); // counts from the top and from 0 to 1, as Direct3D does
        glFrontFace(GL_CW);
        glDepthFunc(GL_LESS);
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);

        boxProgram_ = program({version, shared, boxCorners, boxVertices}, {version, shared, boxPixels});
        meshProgram_ = program({version, shared, meshInputs, meshVertices}, {version, shared, boxPixels});
        boxData_ = buffer(sizeof(BoxData));
        frameData_ = buffer(sizeof(FrameData));

        glCreateSamplers(1, &sharp_);
        glCreateSamplers(1, &smooth_);
        for (const GLuint one : {sharp_, smooth_}) {
            glSamplerParameteri(one, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glSamplerParameteri(one, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glSamplerParameteri(sharp_, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR); // sharp squares up close
        glSamplerParameteri(sharp_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        glCreateVertexArrays(1, &noInputs_);
        glCreateVertexArrays(1, &meshInputs_);
        GLuint offset = 0;
        for (const auto& [place, size] : {std::pair{0u, 3}, {1u, 3}, {2u, 3}, {3u, 2}, {4u, 1}, {5u, 1}}) {
            glEnableVertexArrayAttrib(meshInputs_, place);
            glVertexArrayAttribFormat(meshInputs_, place, size, GL_FLOAT, GL_FALSE, offset);
            glVertexArrayAttribBinding(meshInputs_, place, 0);
            offset += static_cast<GLuint>(size) * static_cast<GLuint>(sizeof(float));
        }
    }

    Image draw(const Frame& frame, bool capture) override {
        use();
        resize(frame.width, frame.height);
        std::erase_if(loaded_, [](const auto& entry) {
            if (!entry.second.mesh.expired()) return false;
            glDeleteBuffers(1, &entry.second.buffer);
            glDeleteBuffers(1, &entry.second.inOrder); // 0 is fine
            return true;
        });
        std::erase_if(skins_, [](const auto& entry) {
            if (!entry.second.image.expired()) return false;
            const GLuint all[]{entry.second.view, entry.second.glow, entry.second.surface};
            glDeleteTextures(3, all);
            return true;
        });
        if (frame.shadows) drawShadows(frame);

        glBindFramebuffer(GL_FRAMEBUFFER, target_);
        glViewport(0, 0, frame.width, frame.height);
        const float background[4] = {frame.background.red, frame.background.green, frame.background.blue, 1};
        glDepthMask(GL_TRUE);
        glClearBufferfv(GL_COLOR, 0, background);
        constexpr float furthest = 1;
        glClearBufferfv(GL_DEPTH, 0, &furthest);
        nearerWins(!frame.flat);
        glDisable(GL_BLEND);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, boxData_);
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, frameData_);
        sendLights(frame);
        if (frame.shadows) {
            glBindTextureUnit(1, daylightSees_);
            glBindTextureUnit(2, lampSees_);
        }

        const Image* skinNow = nullptr;
        bool onTop = false, first = true, wasMesh = false, mixes = false;
        for (const auto& box : frame.boxes) {
            if (box.hidden) continue;
            if (box.onTop && !onTop) {
                nearerWins(false);
                onTop = true;
            }
            if (mixes != box.seeThrough()) {
                mixes = !mixes;
                if (mixes) {
                    glEnable(GL_BLEND);
                    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                } else glDisable(GL_BLEND);
                glDepthMask(mixes ? GL_FALSE : GL_TRUE); // so that it hides nothing
            }
            Loaded* shape = box.mesh ? &load(box.mesh) : nullptr;
            if (first || wasMesh != (shape != nullptr)) {
                glBindVertexArray(shape ? meshInputs_ : noInputs_);
                glUseProgram(shape ? meshProgram_ : boxProgram_);
                wasMesh = shape != nullptr;
                first = false;
            }
            const std::size_t lights = std::min(box.lights.size(), Frame::mostLightsOnBox);
            BoxData data{box.toScreen, box.turn, box.place, {box.color.red, box.color.green, box.color.blue, 1 - box.clear},
                         {box.skin ? (box.cutout ? 2u : 1u) : 0u, static_cast<std::uint32_t>(lights), box.skin ? (box.skin->glow.empty() ? 0u : 1u) + (box.skin->surface.empty() ? 0u : 2u) + (box.skin->smooth ? 4u : 0u) + (shape && shape->round ? 8u : 0u) : shape && shape->round ? 8u : 0u, box.bright ? 1u : 0u}, {},
                         {box.tint.red, box.tint.green, box.tint.blue, box.shine}};
            std::copy_n(box.lights.begin(), lights, data.which);
            if (box.skin && box.skin.get() != skinNow) {
                skinNow = box.skin.get();
                const LoadedSkin& skin = loadSkin(box.skin);
                glBindTextureUnit(0, skin.view);
                if (skin.glow) glBindTextureUnit(3, skin.glow);
                if (skin.surface) glBindTextureUnit(4, skin.surface);
                for (const GLuint unit : {0u, 3u, 4u}) glBindSampler(unit, skinNow->smooth ? smooth_ : sharp_);
            }
            if (shape && shape->corners == 0) continue;
            send(boxData_, data);
            if (shape) glBindVertexBuffer(0, shape->buffer, 0, sizeof(MeshCorner));
            if (shape && shape->order && mixes) {
                if (shape->order->look(box.place)) glNamedBufferSubData(shape->inOrder, 0, static_cast<GLsizeiptr>(shape->order->corners().size() * sizeof(std::uint32_t)), shape->order->corners().data());
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, shape->inOrder);
                glDrawElements(GL_TRIANGLES, shape->corners, GL_UNSIGNED_INT, nullptr);
            } else glDrawArrays(GL_TRIANGLES, 0, shape ? shape->corners : 36);
        }

        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        if (!frame.screen.plain()) changeScreen(frame);
        if (!frame.pictures.empty()) drawPictures(frame);

        Image image;
        if (capture) {
            image = {frame.width, frame.height, std::vector<std::uint8_t>(static_cast<std::size_t>(frame.width) * static_cast<std::size_t>(frame.height) * 4)};
            glReadPixels(0, 0, frame.width, frame.height, GL_RGBA, GL_UNSIGNED_BYTE, image.pixels.data());
        }
        if (window_.visible) {
            // The window counts from the bottom, so it is turned over on the way.
            glBlitNamedFramebuffer(target_, 0, 0, 0, frame.width, frame.height, 0, frame.height, frame.width, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            check(eglSwapBuffers(egl_, surface_), "showing the picture");
        }
        if (const GLenum problem = glGetError(); problem != GL_NO_ERROR) throw RenderingError("OpenGL failed while drawing (" + std::to_string(problem) + ")");
        return image;
    }

private:
    using MeshCorner = std::array<float, 13>; // position, normal, color, place in the skin, daylight, and how clear it is
    struct Loaded {
        std::weak_ptr<const Mesh> mesh;
        GLuint buffer = 0;
        GLsizei corners = 0;
        bool round = false; // has directions of its own at its corners
        std::optional<DrawOrder> order; // when one can see through it
        GLuint inOrder = 0;
    };
    struct LoadedSkin {
        std::weak_ptr<const Image> image;
        GLuint view = 0, glow = 0, surface = 0; // the last two are 0 when the skin has none
    };

    static void check(bool good, const std::string& doing) {
        if (good) return;
        char code[16];
        std::snprintf(code, sizeof(code), "0x%04X", static_cast<unsigned>(eglGetError()));
        throw RenderingError("OpenGL failed while " + doing + " (" + code + ")");
    }

    // There can be more than one window, each with its own things on the graphics card.
    void use() { check(eglMakeCurrent(egl_, surface_, surface_, context_), "turning to the window"); }

    static GLuint shaderOf(GLenum kind, const std::vector<const char*>& parts) {
        const GLuint made = glCreateShader(kind);
        glShaderSource(made, static_cast<GLsizei>(parts.size()), parts.data(), nullptr);
        glCompileShader(made);
        GLint good = 0;
        glGetShaderiv(made, GL_COMPILE_STATUS, &good);
        if (good) return made;
        char problems[2000]{};
        glGetShaderInfoLog(made, sizeof(problems), nullptr, problems);
        throw RenderingError(std::string("A shader has a mistake: ") + problems);
    }
    static GLuint program(const std::vector<const char*>& vertices, const std::vector<const char*>& pixels) {
        const GLuint made = glCreateProgram(), first = shaderOf(GL_VERTEX_SHADER, vertices), second = shaderOf(GL_FRAGMENT_SHADER, pixels);
        glAttachShader(made, first);
        glAttachShader(made, second);
        glLinkProgram(made);
        glDeleteShader(first);
        glDeleteShader(second);
        GLint good = 0;
        glGetProgramiv(made, GL_LINK_STATUS, &good);
        if (good) return made;
        char problems[2000]{};
        glGetProgramInfoLog(made, sizeof(problems), nullptr, problems);
        throw RenderingError(std::string("Two shaders do not fit: ") + problems);
    }
    static GLuint buffer(std::size_t size) {
        GLuint made = 0;
        glCreateBuffers(1, &made);
        glNamedBufferData(made, static_cast<GLsizeiptr>(size), nullptr, GL_STREAM_DRAW);
        return made;
    }
    // As a new one each time, so that it does not wait for what is still being drawn with the last.
    template <typename Data>
    static void send(GLuint to, const Data& data) { glNamedBufferData(to, sizeof(data), &data, GL_STREAM_DRAW); }

    static void nearerWins(bool yes) {
        if (yes) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
    }

    // Made the first time there is a picture.
    void preparePictures() {
        if (pictureData_) return;
        pictureProgram_ = program({version, pictureVertices}, {version, picturePixels});
        pictureData_ = buffer(4 * sizeof(float));
    }

    // Copies what is there so far, and draws it again the way the screen should look.
    void changeScreen(const Frame& frame) {
        preparePictures();
        if (!screenProgram_) {
            screenProgram_ = program({version, pictureVertices}, {version, screenPixels});
            screenData_ = buffer(sizeof(ScreenData));
        }
        if (!screenCopy_) screenCopy_ = emptyTexture(GL_RGBA8, frame.width, frame.height);
        glCopyImageSubData(picture_, GL_TEXTURE_2D, 0, 0, 0, 0, screenCopy_, GL_TEXTURE_2D, 0, 0, 0, 0, frame.width, frame.height, 1);

        const auto narrow = [](double number) { return static_cast<float>(number); };
        const ScreenLook& look = frame.screen;
        send(screenData_, ScreenData{{narrow(look.brightness), narrow(look.contrast), narrow(look.colorful), narrow(look.darkEdges)},
                                     {look.tint.red, look.tint.green, look.tint.blue, 1}, {look.cover.red, look.cover.green, look.cover.blue, narrow(look.covered)}});
        send(pictureData_, std::array<float, 4>{-1, 1, 1, -1});
        nearerWins(false);
        glBindVertexArray(noInputs_);
        glUseProgram(screenProgram_);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, pictureData_);
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, screenData_);
        glBindTextureUnit(0, screenCopy_);
        glBindSampler(0, sharp_);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    void drawPictures(const Frame& frame) {
        preparePictures();
        nearerWins(false);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBindVertexArray(noInputs_);
        glUseProgram(pictureProgram_);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, pictureData_);
        glBindSampler(0, sharp_);
        for (const auto& [image, left, top] : frame.pictures) {
            const auto across = [&](int x) { return 2.0f * static_cast<float>(x) / static_cast<float>(frame.width) - 1; };
            const auto down = [&](int y) { return 1 - 2.0f * static_cast<float>(y) / static_cast<float>(frame.height); };
            send(pictureData_, std::array<float, 4>{across(left), down(top), across(left + image->width), down(top + image->height)});
            glBindTextureUnit(0, loadSkin(image).view);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
        glDisable(GL_BLEND);
    }

    static std::size_t lampsWithShadows(const Frame& frame) {
        return frame.shadows ? std::min(frame.lights.size(), Frame::lightsWithShadows) : 0;
    }

    // Made the first time something has a shadow.
    void prepareShadows() {
        if (daylightSees_) return;
        shadowBoxes_ = program({version, shadowData, boxCorners, shadowBoxVertices}, {version, noPixels});
        shadowMeshes_ = program({version, shadowData, meshInputs, shadowMeshVertices}, {version, noPixels});
        shadowData_ = buffer(sizeof(ShadowData));
        glCreateFramebuffers(1, &shadowTarget_);
        glNamedFramebufferDrawBuffer(shadowTarget_, GL_NONE);
        glNamedFramebufferReadBuffer(shadowTarget_, GL_NONE);
        glCreateTextures(GL_TEXTURE_2D, 1, &daylightSees_);
        glTextureStorage2D(daylightSees_, 1, GL_DEPTH_COMPONENT32F, Frame::daylightPixels, Frame::daylightPixels);
        glCreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &lampSees_);
        glTextureStorage3D(lampSees_, 1, GL_DEPTH_COMPONENT32F, Frame::lightPixels, Frame::lightPixels, static_cast<GLsizei>(Frame::lightsWithShadows) * 6);
        for (const GLuint one : {daylightSees_, lampSees_}) {
            glTextureParameteri(one, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(one, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTextureParameteri(one, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(one, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTextureParameteri(one, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTextureParameteri(one, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        }
    }

    // Draws the scene once for the daylight, and six times for each lamp that casts shadows.
    void drawShadows(const Frame& frame) {
        prepareShadows();
        glBindTextureUnit(1, 0); // cannot be read and drawn at the same time
        glBindTextureUnit(2, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowTarget_);
        glDisable(GL_BLEND);
        nearerWins(true);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, shadowData_);

        // What can cast a shadow, with its middle and how far it reaches from there.
        struct Caster {
            const Box* box;
            std::array<float, 3> middle;
            float reach;
        };
        std::vector<Caster> casters;
        for (const auto& box : frame.boxes) {
            const auto& m = box.place;
            if (box.onTop || box.bright || box.cutout || box.seeThrough()) continue;
            float size = 0;
            for (std::size_t i = 0; i < 12; ++i) size += i % 4 == 3 ? 0 : m[i] * m[i];
            casters.push_back({&box, {m[3], m[7], m[11]}, std::sqrt(size) / 2});
        }

        const auto draw = [&](int pixels, const Matrix& toLight, const auto& wanted) {
            constexpr float furthest = 1;
            glClearBufferfv(GL_DEPTH, 0, &furthest);
            glViewport(0, 0, pixels, pixels);
            for (const auto& caster : casters) {
                if (wanted(caster)) drawShadow(*caster.box, toLight);
            }
        };

        const auto& d = frame.toDaylight;
        glNamedFramebufferTexture(shadowTarget_, GL_DEPTH_ATTACHMENT, daylightSees_, 0);
        draw(Frame::daylightPixels, frame.toDaylight, [&](const Caster& c) {
            const auto place = [&](std::size_t row) { return d[row] * c.middle[0] + d[row + 1] * c.middle[1] + d[row + 2] * c.middle[2] + d[row + 3]; };
            const float reach = 1 + c.reach * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            return std::abs(place(0)) < reach && std::abs(place(4)) < reach;
        });
        for (std::size_t i = 0; i < lampsWithShadows(frame); ++i) {
            const FrameLight& lamp = frame.lights[i];
            for (std::size_t side = 0; side < 6; ++side) {
                const Matrix toLight = seenByLamp(lamp, side);
                glNamedFramebufferTextureLayer(shadowTarget_, GL_DEPTH_ATTACHMENT, lampSees_, 0, static_cast<GLint>(i * 6 + side));
                draw(Frame::lightPixels, toLight, [&](const Caster& c) {
                    if (lamp.inside != 0 && c.box->owner == lamp.inside) return false;
                    const auto place = [&](std::size_t row) { return toLight[row] * c.middle[0] + toLight[row + 1] * c.middle[1] + toLight[row + 2] * c.middle[2] + toLight[row + 3]; };
                    const float ahead = place(12), spare = ahead + c.reach * 1.42f;
                    return ahead + c.reach > 0 && ahead - c.reach < lamp.reach && std::abs(place(0)) < spare && std::abs(place(4)) < spare;
                });
            }
        }
    }

    void drawShadow(const Box& box, const Matrix& toLight) {
        const Loaded* shape = box.mesh ? &load(box.mesh) : nullptr;
        if (shape && shape->corners == 0) return;
        send(shadowData_, ShadowData{multiply(toLight, box.place)});
        glBindVertexArray(shape ? meshInputs_ : noInputs_);
        glUseProgram(shape ? shadowMeshes_ : shadowBoxes_);
        if (shape) glBindVertexBuffer(0, shape->buffer, 0, sizeof(MeshCorner));
        glDrawArrays(GL_TRIANGLES, 0, shape ? shape->corners : 36);
    }

    void sendLights(const Frame& frame) {
        FrameData data{{frame.towardsLight[0], frame.towardsLight[1], frame.towardsLight[2], frame.flat ? 1.0f : 0.0f},
                       {frame.daylight[0], frame.daylight[1], frame.daylight[2], 1},
                       {frame.forward[0], frame.forward[1], frame.forward[2], 0},
                       {frame.shade, frame.shadows ? 1.0f : 0.0f, static_cast<float>(lampsWithShadows(frame)), 0},
                       frame.toDaylight, {}};
        for (std::size_t i = 0; i < std::min(frame.lights.size(), Frame::mostLights); ++i) {
            const FrameLight& light = frame.lights[i];
            data.lamps[i] = {{light.place[0], light.place[1], light.place[2]}, light.reach, {light.color[0], light.color[1], light.color[2], light.clear},
                             {light.towards[0], light.towards[1], light.towards[2], light.edge}};
        }
        send(frameData_, data);
    }

    // Half as wide and high. Clear pixels do not darken the ones next to them.
    static Image smaller(const Image& image) {
        Image half{image.width / 2, image.height / 2, {}};
        half.pixels.resize(static_cast<std::size_t>(half.width) * static_cast<std::size_t>(half.height) * 4);
        for (int y = 0; y < half.height; ++y) {
            for (int x = 0; x < half.width; ++x) {
                unsigned sum[3]{}, alpha = 0;
                for (int i = 0; i < 4; ++i) {
                    const auto* from = &image.pixels[(static_cast<std::size_t>(y * 2 + i / 2) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x * 2 + i % 2)) * 4];
                    for (int c = 0; c < 3; ++c) sum[c] += static_cast<unsigned>(from[c] * from[3]);
                    alpha += from[3];
                }
                auto* to = &half.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(half.width) + static_cast<std::size_t>(x)) * 4];
                for (int c = 0; c < 3; ++c) to[c] = static_cast<std::uint8_t>(alpha ? sum[c] / alpha : 0);
                to[3] = static_cast<std::uint8_t>(alpha / 4);
            }
        }
        return half;
    }

    static GLuint emptyTexture(GLenum kind, int width, int height, std::size_t levels = 1) {
        GLuint made = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &made);
        glTextureStorage2D(made, static_cast<GLsizei>(levels), kind, width, height);
        return made;
    }

    const LoadedSkin& loadSkin(const std::shared_ptr<const Image>& image) {
        const auto found = skins_.find(image.get());
        if (found != skins_.end()) return found->second;
        std::vector<Image> sizes; // each half as large as the one before
        for (int square = image->square; square >= 2 && square % 2 == 0; square /= 2) {
            sizes.push_back(smaller(sizes.empty() ? *image : sizes.back()));
        }
        LoadedSkin made{image, emptyTexture(GL_RGBA8, image->width, image->height, sizes.size() + 1), 0, 0};
        glTextureSubImage2D(made.view, 0, 0, 0, image->width, image->height, GL_RGBA, GL_UNSIGNED_BYTE, image->pixels.data());
        for (std::size_t i = 0; i < sizes.size(); ++i) {
            glTextureSubImage2D(made.view, static_cast<GLint>(i + 1), 0, 0, sizes[i].width, sizes[i].height, GL_RGBA, GL_UNSIGNED_BYTE, sizes[i].pixels.data());
        }
        if (!image->glow.empty()) {
            std::vector<std::uint8_t> bright;
            for (const Glow glow : image->glow) bright.push_back(glow == Glow::none ? 0 : 255);
            made.glow = emptyTexture(GL_R8, image->width, image->height);
            glTextureSubImage2D(made.glow, 0, 0, 0, image->width, image->height, GL_RED, GL_UNSIGNED_BYTE, bright.data());
        }
        if (!image->surface.empty()) {
            std::vector<std::uint8_t> each;
            each.reserve(image->surface.size() * 4);
            for (const Surface& one : image->surface) each.insert(each.end(), {one.shine, one.metal, static_cast<std::uint8_t>(128 + one.raised), 255});
            made.surface = emptyTexture(GL_RGBA8, image->width, image->height);
            glTextureSubImage2D(made.surface, 0, 0, 0, image->width, image->height, GL_RGBA, GL_UNSIGNED_BYTE, each.data());
        }
        return skins_[image.get()] = std::move(made);
    }

    // Sends a shape to the graphics card the first time it is drawn.
    Loaded& load(const std::shared_ptr<const Mesh>& mesh) {
        const auto found = loaded_.find(mesh.get());
        if (found != loaded_.end()) return found->second;
        std::vector<MeshCorner> corners;
        for (std::size_t f = 0; f < mesh->faces.size(); ++f) {
            const auto& face = mesh->faces[f];
            const Color tint = mesh->faceColors.empty() ? Color{} : mesh->faceColors.at(f);
            const bool glows = !mesh->faceGlows.empty() && mesh->faceGlows.at(f);
            const Vec3 flat = faceNormal(*mesh, face);
            const bool round = f < mesh->cornerNormals.size() && !mesh->cornerNormals[f].empty();
            const auto add = [&](std::size_t i) {
                const PicturePoint at = mesh->facePicture.empty() ? PicturePoint{} : mesh->facePicture.at(f).at(i);
                const Vec3& p = mesh->points.at(face[i]);
                const Vec3& normal = round ? mesh->cornerNormals[f].at(i) : flat;
                corners.push_back({static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z),
                                   static_cast<float>(normal.x), static_cast<float>(normal.y), static_cast<float>(normal.z),
                                   tint.red, tint.green, tint.blue, at.x, at.y,
                                   glows ? 2.0f : mesh->pointDaylight.empty() ? 1.0f : mesh->pointDaylight.at(face[i]),
                                   mesh->faceClear.empty() ? 0.0f : mesh->faceClear.at(f)});
            };
            for (std::size_t i = 2; i < face.size(); ++i) {
                add(0);
                add(i - 1);
                add(i);
            }
        }
        Loaded made{mesh, 0, static_cast<GLsizei>(corners.size()), !mesh->cornerNormals.empty(), std::nullopt, 0};
        if (!corners.empty() && !mesh->faceClear.empty()) {
            made.order.emplace(*mesh);
            glCreateBuffers(1, &made.inOrder);
            glNamedBufferData(made.inOrder, static_cast<GLsizeiptr>(corners.size() * sizeof(std::uint32_t)), nullptr, GL_DYNAMIC_DRAW);
        }
        if (!corners.empty()) {
            glCreateBuffers(1, &made.buffer);
            glNamedBufferStorage(made.buffer, static_cast<GLsizeiptr>(corners.size() * sizeof(MeshCorner)), corners.data(), 0);
        }
        return loaded_[mesh.get()] = std::move(made);
    }

    // Everything is drawn in a picture of its own, and then copied to the window.
    void resize(int width, int height) {
        if (target_ && width == width_ && height == height_) return;
        const GLuint before[]{picture_, depth_, screenCopy_};
        glDeleteTextures(3, before);
        screenCopy_ = 0;
        if (!target_) glCreateFramebuffers(1, &target_);
        picture_ = emptyTexture(GL_RGBA8, width, height);
        depth_ = emptyTexture(GL_DEPTH_COMPONENT32F, width, height);
        glNamedFramebufferTexture(target_, GL_COLOR_ATTACHMENT0, picture_, 0);
        glNamedFramebufferTexture(target_, GL_DEPTH_ATTACHMENT, depth_, 0);
        width_ = width;
        height_ = height;
    }

    LinuxWindow window_;
    EGLDisplay egl_ = EGL_NO_DISPLAY;
    EGLSurface surface_ = EGL_NO_SURFACE;
    EGLContext context_ = EGL_NO_CONTEXT;
    GLuint target_ = 0, picture_ = 0, depth_ = 0;
    GLuint boxProgram_ = 0, meshProgram_ = 0, boxData_ = 0, frameData_ = 0;
    GLuint noInputs_ = 0, meshInputs_ = 0;
    GLuint sharp_ = 0, smooth_ = 0;
    GLuint pictureProgram_ = 0, pictureData_ = 0;
    GLuint screenProgram_ = 0, screenData_ = 0, screenCopy_ = 0;
    GLuint shadowBoxes_ = 0, shadowMeshes_ = 0, shadowData_ = 0, shadowTarget_ = 0;
    GLuint daylightSees_ = 0, lampSees_ = 0;
    std::map<const Mesh*, Loaded> loaded_;
    std::map<const Image*, LoadedSkin> skins_;
    int width_ = 0, height_ = 0;
};

} // namespace

std::unique_ptr<GraphicsBackend> makeGraphics() { return std::make_unique<OpenGLBackend>(); }

} // namespace accursed
