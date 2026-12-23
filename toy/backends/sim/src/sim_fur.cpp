#include "sim_fur.hpp"

#include <SDL.h>
#ifndef NOMINMAX
#define NOMINMAX  // SDL_opengl.h brings windows.h
#endif
#define GL_GLEXT_PROTOTYPES  // for the types of the functions; they are looked up, not linked
#include <SDL_opengl.h>

#include <algorithm>
#include <cmath>

#include "fur_shaders.hpp"  // generated from web/public/fur.js

namespace toy::sim {

using companion3d::V;

// Every OpenGL function used, looked up at run time: nothing to link.
#define TOY_FUR_GL(X)                                                                                              \
    X(ActiveTexture) X(AttachShader) X(BindBuffer) X(BindFramebuffer) X(BindRenderbuffer) X(BindTexture)           \
    X(BindVertexArray) X(BlendFunc) X(BlitFramebuffer) X(BufferData) X(BufferSubData) X(CheckFramebufferStatus)    \
    X(Clear) X(CompileShader) X(CreateProgram) X(CreateShader) X(DeleteShader) X(DepthMask) X(Disable)            \
    X(DrawArrays) X(DrawElements) X(DrawElementsInstanced) X(Enable) X(EnableVertexAttribArray)                    \
    X(FramebufferRenderbuffer) X(GenBuffers) X(GenFramebuffers) X(GenRenderbuffers) X(GenTextures)                 \
    X(GenVertexArrays) X(GetError) X(GetProgramInfoLog) X(GetProgramiv) X(GetShaderInfoLog) X(GetShaderiv)         \
    X(GetString) X(GetUniformLocation) X(LinkProgram) X(PixelStorei) X(ReadPixels) X(RenderbufferStorage)          \
    X(RenderbufferStorageMultisample) X(ShaderSource) X(TexImage2D) X(TexImage3D) X(TexParameteri) X(Uniform1f)    \
    X(Uniform1i) X(Uniform2f) X(Uniform3f) X(Uniform3fv) X(Uniform4f) X(Uniform4fv) X(Uniform4i) X(UseProgram)     \
    X(VertexAttribPointer) X(Viewport)

namespace {

// Makes a context current and puts the previous one back: SDL's own renderer
// may be OpenGL too.
struct Current {
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    SDL_GLContext context = SDL_GL_GetCurrentContext();
    bool ok;
    Current(SDL_Window* w, SDL_GLContext c) : ok(SDL_GL_MakeCurrent(w, c) == 0) {}
    ~Current() { SDL_GL_MakeCurrent(window, context); }
};

// A tiling cube of jittered points, as volume() in fur.js. Kind 1: distance to
// the nearest point and its random number (a strand each). Kind 2: the way to
// the nearest point and its random number (a lock each).
std::vector<uint8_t> volume(int size, int cells, int kind) {
    uint32_t seed = 7u * static_cast<uint32_t>(kind);
    std::vector<float> pts(static_cast<size_t>(cells * cells * cells * 4));
    for (float& p : pts) {
        seed = seed * 1664525u + 1013904223u;
        p = static_cast<float>(seed / 4294967296.0);
    }
    std::vector<uint8_t> data(static_cast<size_t>(size * size * size * 4));
    const float k = static_cast<float>(cells) / static_cast<float>(size), jitter = kind == 1 ? .8f : .9f;
    auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.f, 255.f)); };
    size_t o = 0;
    for (int z = 0; z < size; ++z)
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x, o += 4) {
                const V p{(x + .5f) * k, (y + .5f) * k, (z + .5f) * k};
                const int cx = static_cast<int>(p.x), cy = static_cast<int>(p.y), cz = static_cast<int>(p.z);
                float best = 9, id = 0;
                V way{0, 0, 0};
                for (int dz = -1; dz < 2; ++dz)
                    for (int dy = -1; dy < 2; ++dy)
                        for (int dx = -1; dx < 2; ++dx) {
                            const auto wrap = [cells](int v) { return (v + cells) % cells; };
                            const size_t i = static_cast<size_t>(((wrap(cz + dz) * cells + wrap(cy + dy)) * cells + wrap(cx + dx)) * 4);
                            const V e{cx + dx + .5f + (pts[i] - .5f) * jitter - p.x, cy + dy + .5f + (pts[i + 1] - .5f) * jitter - p.y,
                                      cz + dz + .5f + (pts[i + 2] - .5f) * jitter - p.z};
                            const float d = dot(e, e);
                            if (d < best) {
                                best = d;
                                way = e;
                                id = pts[i + 3];
                            }
                        }
                if (kind == 1) {
                    data[o] = byte(std::sqrt(best) * 255);
                    data[o + 1] = byte(id * 255);
                } else {
                    data[o] = byte(127.5f + way.x * 127);
                    data[o + 1] = byte(127.5f + way.y * 127);
                    data[o + 2] = byte(127.5f + way.z * 127);
                    data[o + 3] = byte(id * 255);
                }
            }
    return data;
}

}  // namespace

struct FurRenderer::Gl {
#define TOY_FUR_DECLARE(name) decltype(&::gl##name) name = nullptr;
    TOY_FUR_GL(TOY_FUR_DECLARE)
#undef TOY_FUR_DECLARE

    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    GLuint solid = 0, shell = 0, back = 0;
    GLuint boneTexture = 0, strands = 0, clumps = 0;
    GLuint skinArray = 0, coatArray = 0, emptyArray = 0, posBuffer = 0, norBuffer = 0, combBuffer = 0;
    GLuint drawn = 0, whole = 0, shown = 0;  // framebuffers: many samples a pixel, one, and the picture's size
    GLuint buffers[4] = {};                  // colour and depth of drawn, colour of whole and shown
    int large = 0, size = 0, vertices = 0;
    bool fresh = true;
    std::array<companion3d::TrumboRig::Affine, companion3d::TrumboRig::boneCount> trail{};
    std::vector<uint8_t> pixels;
    std::string name;

    bool open(std::string& why);
    bool program(GLuint& out, const std::string& vs, const char* fs, std::string& why);
    GLuint cube(int size, int cells, int kind);
    void load(const companion3d::TrumboRig& rig);
    bool resize(int largeNow, int sizeNow);
    int at(GLuint p, const char* uniform) const { return GetUniformLocation(p, uniform); }
};

bool FurRenderer::Gl::open(std::string& why) {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);  // macOS wants it
    window = SDL_CreateWindow("Trumbo's fur", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (window) context = SDL_GL_CreateContext(window);
    SDL_GL_ResetAttributes();
    if (!context) {
        why = std::string("no OpenGL 3.3: ") + SDL_GetError();
        return false;
    }
#define TOY_FUR_LOAD(name)                                                          \
    name = reinterpret_cast<decltype(name)>(SDL_GL_GetProcAddress("gl" #name));     \
    if (!name) {                                                                    \
        why = "OpenGL has no gl" #name;                                             \
        return false;                                                               \
    }
    TOY_FUR_GL(TOY_FUR_LOAD)
#undef TOY_FUR_LOAD
    if (const GLubyte* s = GetString(GL_RENDERER)) this->name = reinterpret_cast<const char*>(s);
    // OpenGL without a chip is much slower than the simulator's own drawing.
    if (!SDL_getenv("TOY_SIM_SOFTWARE_GL"))
        for (const char* software : {"llvmpipe", "softpipe", "SwiftShader", "GDI Generic", "Basic Render"})
            if (this->name.find(software) != std::string::npos) {
                why = "no graphics chip, only " + this->name;
                return false;
            }
    const std::string shared = fur_shaders::SHARED;
    if (!program(solid, shared + fur_shaders::SOLID_VS, fur_shaders::SOLID_FS, why) ||
        !program(shell, shared + fur_shaders::SHELL_VS, fur_shaders::SHELL_FS, why) ||
        !program(back, fur_shaders::BACK_VS, fur_shaders::BACK_FS, why))
        return false;
    strands = cube(80, 16, 1);
    clumps = cube(32, 8, 2);
    GenTextures(1, &boneTexture);
    BindTexture(GL_TEXTURE_2D, boneTexture);
    TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    GenVertexArrays(1, &emptyArray);
    return true;
}

bool FurRenderer::Gl::program(GLuint& out, const std::string& vs, const char* fs, std::string& why) {
    out = CreateProgram();
    char log[1024] = "";
    GLint ok = 0;
    for (const auto& [type, body] : {std::pair<GLenum, std::string>{GL_VERTEX_SHADER, vs}, {GL_FRAGMENT_SHADER, fs}}) {
        const std::string source = "#version 330 core\n" + body;
        const char* text = source.c_str();
        const GLuint s = CreateShader(type);
        ShaderSource(s, 1, &text, nullptr);
        CompileShader(s);
        GetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            GetShaderInfoLog(s, sizeof log, nullptr, log);
            why = std::string("the fur's shader does not compile: ") + log;
            return false;
        }
        AttachShader(out, s);
        DeleteShader(s);
    }
    LinkProgram(out);
    GetProgramiv(out, GL_LINK_STATUS, &ok);
    if (!ok) {
        GetProgramInfoLog(out, sizeof log, nullptr, log);
        why = std::string("the fur's shaders do not link: ") + log;
        return false;
    }
    return true;
}

GLuint FurRenderer::Gl::cube(int side, int cells, int kind) {
    const auto data = volume(side, cells, kind);
    GLuint t = 0;
    GenTextures(1, &t);
    BindTexture(GL_TEXTURE_3D, t);
    TexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, side, side, side, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) TexParameteri(GL_TEXTURE_3D, p, GL_LINEAR);
    for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) TexParameteri(GL_TEXTURE_3D, p, GL_REPEAT);
    return t;
}

void FurRenderer::Gl::load(const companion3d::TrumboRig& rig) {
    vertices = static_cast<int>(rig.tag.size() / 4);
    GLuint tagBuffer = 0;
    auto buffer = [&](GLuint& b, GLenum target, size_t bytes, const void* data, GLenum usage) {
        GenBuffers(1, &b);
        BindBuffer(target, b);
        BufferData(target, static_cast<GLsizeiptr>(bytes), data, usage);
    };
    buffer(posBuffer, GL_ARRAY_BUFFER, rig.pos.size() * 2, rig.pos.data(), GL_DYNAMIC_DRAW);
    buffer(norBuffer, GL_ARRAY_BUFFER, rig.nor.size(), rig.nor.data(), GL_DYNAMIC_DRAW);
    buffer(tagBuffer, GL_ARRAY_BUFFER, rig.tag.size(), rig.tag.data(), GL_STATIC_DRAW);
    const std::vector<float> none(static_cast<size_t>(vertices) * 4);
    buffer(combBuffer, GL_ARRAY_BUFFER, none.size() * 4, none.data(), GL_DYNAMIC_DRAW);
    for (const bool coat : {false, true}) {
        GLuint& array = coat ? coatArray : skinArray;
        GenVertexArrays(1, &array);
        BindVertexArray(array);
        const struct { GLuint buffer; GLenum type; GLboolean norm; } attributes[] = {
            {posBuffer, GL_SHORT, GL_FALSE}, {norBuffer, GL_BYTE, GL_TRUE}, {tagBuffer, GL_UNSIGNED_BYTE, GL_FALSE}, {combBuffer, GL_FLOAT, GL_FALSE}};
        for (GLuint i = 0; i < 4; ++i) {
            BindBuffer(GL_ARRAY_BUFFER, attributes[i].buffer);
            EnableVertexAttribArray(i);
            VertexAttribPointer(i, 4, attributes[i].type, attributes[i].norm, 0, nullptr);
        }
        const auto& index = coat ? rig.coat : rig.solid;
        GLuint b = 0;
        buffer(b, GL_ELEMENT_ARRAY_BUFFER, index.size() * 2, index.data(), GL_STATIC_DRAW);
    }
    BindVertexArray(0);
}

bool FurRenderer::Gl::resize(int largeNow, int sizeNow) {
    if (!drawn) {
        for (GLuint* f : {&drawn, &whole, &shown}) GenFramebuffers(1, f);
        GenRenderbuffers(4, buffers);
    }
    auto attach = [&](GLuint frame, GLenum where, GLuint buffer, GLenum format, int side, int samples) {
        BindRenderbuffer(GL_RENDERBUFFER, buffer);
        if (samples) RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, side, side);
        else RenderbufferStorage(GL_RENDERBUFFER, format, side, side);
        BindFramebuffer(GL_FRAMEBUFFER, frame);
        FramebufferRenderbuffer(GL_FRAMEBUFFER, where, GL_RENDERBUFFER, buffer);
    };
    auto complete = [&](GLuint frame) {
        BindFramebuffer(GL_FRAMEBUFFER, frame);
        return CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };
    if (large != largeNow) {
        large = largeNow;
        attach(drawn, GL_COLOR_ATTACHMENT0, buffers[0], GL_RGBA8, large, 4);
        attach(drawn, GL_DEPTH_ATTACHMENT, buffers[1], GL_DEPTH_COMPONENT24, large, 4);
        attach(whole, GL_COLOR_ATTACHMENT0, buffers[2], GL_RGBA8, large, 0);
    }
    if (size != sizeNow) {
        size = sizeNow;
        attach(shown, GL_COLOR_ATTACHMENT0, buffers[3], GL_RGBA8, size, 0);
        pixels.resize(static_cast<size_t>(size) * size * 4);
    }
    return complete(drawn) && complete(whole) && complete(shown);
}

FurRenderer::FurRenderer() : gl_(new Gl) {}

FurRenderer::~FurRenderer() {
    // The context takes its textures, buffers and programs with it.
    if (gl_->context) SDL_GL_DeleteContext(gl_->context);
    if (gl_->window) SDL_DestroyWindow(gl_->window);
}

std::string FurRenderer::chip() const { return gl_->name; }

std::unique_ptr<FurRenderer> FurRenderer::create(std::string& why) {
    std::unique_ptr<FurRenderer> r(new FurRenderer);
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    const SDL_GLContext context = SDL_GL_GetCurrentContext();
    const bool ok = r->gl_->open(why);
    SDL_GL_MakeCurrent(window, context);
    if (!ok) r.reset();
    return r;
}

const std::vector<uint8_t>* FurRenderer::draw(const companion3d::TrumboRig& rig, companion3d::CoatHand& hand,
                                              const companion3d::State& state, const Look& look, float dt) {
    using companion3d::CoatView;
    using companion3d::TrumboRig;
    Gl& gl = *gl_;
    const companion3d::Coat* coat = companion3d::coatOf(state.material);
    if (!coat || rig.tag.empty()) return nullptr;
    const Current current(gl.window, gl.context);
    if (!current.ok) return nullptr;
    while (gl.GetError() != GL_NO_ERROR) {}
    if (!gl.vertices) gl.load(rig);
    const int size = std::clamp(look.size, 120, 1200);
    if (!gl.resize(std::clamp(static_cast<int>(size * look.sharp), 120, 2048), size)) return nullptr;

    // The mouth's folds move inside the mesh; the comb moves with the hand.
    auto send = [&](GLuint buffer, size_t from, size_t bytes, const void* data) {
        gl.BindBuffer(GL_ARRAY_BUFFER, buffer);
        gl.BufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(from), static_cast<GLsizeiptr>(bytes), data);
    };
    const size_t fold = static_cast<size_t>(rig.foldStart) * 4, folds = static_cast<size_t>(rig.foldCount) * 4;
    send(gl.posBuffer, fold * 2, folds * 2, rig.pos.data() + fold);
    send(gl.norBuffer, fold, folds, rig.nor.data() + fold);
    if (hand.changed && !hand.comb.empty()) send(gl.combBuffer, 0, hand.comb.size() * sizeof(float), hand.comb.data());
    hand.changed = false;

    // The coat follows the body with a delay, like hair on a spring.
    const float follow = gl.fresh ? 1.f : 1 - std::exp(-dt * 9);
    gl.fresh = false;
    constexpr int bones = TrumboRig::boneCount;
    std::vector<float> texels(static_cast<size_t>(bones) * 2 * 16);
    for (int b = 0; b < bones; ++b) {
        auto& late = gl.trail[b];
        const auto& now = rig.bones[b];
        for (V TrumboRig::Affine::*column : {&TrumboRig::Affine::x, &TrumboRig::Affine::y, &TrumboRig::Affine::z, &TrumboRig::Affine::at})
            late.*column = mix(late.*column, now.*column, follow);
        for (int half = 0; half < 2; ++half) {
            const auto& m = half ? late : now;
            float* t = texels.data() + static_cast<size_t>(half * bones + b) * 16;
            for (const V& v : {m.x, m.y, m.z, m.at}) {
                t[0] = v.x;
                t[1] = v.y;
                t[2] = v.z;
                t += 4;
            }
        }
    }
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, gl.boneTexture);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, bones * 2, 0, GL_RGBA, GL_FLOAT, texels.data());
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_3D, gl.strands);
    gl.ActiveTexture(GL_TEXTURE2);
    gl.BindTexture(GL_TEXTURE_3D, gl.clumps);

    gl.BindFramebuffer(GL_FRAMEBUFFER, gl.drawn);
    gl.Viewport(0, 0, gl.large, gl.large);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_BLEND);
    gl.Disable(GL_CULL_FACE);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_DEPTH_BUFFER_BIT);
    constexpr float scale = 2 * CoatView::zoom;
    gl.UseProgram(gl.back);
    gl.Uniform3f(gl.at(gl.back, "uGround"), .96f, .91f, .835f);
    gl.Uniform1f(gl.at(gl.back, "uFloor"), (CoatView::floor - CoatView::centre) * std::cos(CoatView::tilt));
    gl.Uniform2f(gl.at(gl.back, "uAspect"), scale, scale);
    gl.BindVertexArray(gl.emptyArray);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Enable(GL_DEPTH_TEST);
    gl.Enable(GL_CULL_FACE);

    const auto& posed = rig.posed();
    const auto colours = companion3d::coatColours(posed.palette, state.material);
    const int layers = std::max(6, static_cast<int>(std::lround(coat->layers * look.layers)));
    for (const GLuint p : {gl.solid, gl.shell}) {
        gl.UseProgram(p);
        gl.Uniform1i(gl.at(p, "uBones"), 0);
        gl.Uniform1i(gl.at(p, "uStrands"), 1);
        gl.Uniform1i(gl.at(p, "uClumps"), 2);
        gl.Uniform1i(gl.at(p, "uBoneCount"), bones);
        using namespace companion3d::trumbo_rig;
        gl.Uniform4i(gl.at(p, "uEarBones"), b_ear_r, b_ear_pad_r, b_ear_l, b_ear_pad_l);
        gl.Uniform4fv(gl.at(p, "uEars"), 2, rig.ears.data());
        gl.Uniform3f(gl.at(p, "uView"), state.rotation, CoatView::tilt, CoatView::centre);
        gl.Uniform2f(gl.at(p, "uScale"), scale, scale);
        gl.Uniform3fv(gl.at(p, "uPalette"), 12, &colours.root[0].r);
        gl.Uniform3fv(gl.at(p, "uTips"), 12, &colours.tip[0].r);
        gl.Uniform4f(gl.at(p, "uShape"), coat->length, coat->density, coat->thickness, coat->taper);
        gl.Uniform4f(gl.at(p, "uFlow"), coat->clump, coat->curl, coat->lean, static_cast<float>(layers));
        gl.Uniform4f(gl.at(p, "uMood"), posed.puff, posed.droop, posed.ripple, posed.tremble);
        gl.Uniform4f(gl.at(p, "uLook"), coat->shine, 0, state.reduced ? 0 : state.time, coat->glow);
        gl.Uniform1f(gl.at(p, "uSoft"), coat->soft);
        if (p == gl.solid) {
            gl.BindVertexArray(gl.skinArray);
            gl.DrawElements(GL_TRIANGLES, static_cast<GLsizei>(rig.solid.size()), GL_UNSIGNED_SHORT, nullptr);
        } else {
            gl.Enable(GL_BLEND);
            gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            gl.BindVertexArray(gl.coatArray);
            gl.DrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(rig.coat.size()), GL_UNSIGNED_SHORT, nullptr, layers);
        }
    }
    gl.BindVertexArray(0);

    // One sample a pixel, then the picture's size, upside down: SDL's rows start at the top.
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, gl.drawn);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, gl.whole);
    gl.BlitFramebuffer(0, 0, gl.large, gl.large, 0, 0, gl.large, gl.large, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, gl.whole);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, gl.shown);
    gl.BlitFramebuffer(0, 0, gl.large, gl.large, 0, gl.size, gl.size, 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, gl.shown);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl.ReadPixels(0, 0, gl.size, gl.size, GL_RGBA, GL_UNSIGNED_BYTE, gl.pixels.data());
    if (gl.GetError() != GL_NO_ERROR) return nullptr;
    for (size_t i = 3; i < gl.pixels.size(); i += 4) gl.pixels[i] = 255;
    return &gl.pixels;
}

// Share of layers and of pixels, step by step.
static constexpr float kPaceSteps[][2] = {{1, 1}, {.75f, 1}, {.75f, .75f}, {.55f, .75f}, {.55f, .6f}, {.4f, .45f}};
static constexpr int kPaceLast = static_cast<int>(std::size(kPaceSteps)) - 1;
float FurPace::layers() const { return kPaceSteps[step_][0]; }
float FurPace::pixels() const { return kPaceSteps[step_][1]; }

// The window draws every 33 ms and has other work to do in between.
bool FurPace::drawn(float ms) {
    total_ += ms;
    if (++count_ < 15 && total_ < 1000) return false;
    const float mean = total_ / static_cast<float>(count_);
    total_ = 0;
    count_ = 0;
    slow_ = mean > 24 ? slow_ + 1 : 0;
    quick_ = mean < 10 ? quick_ + 1 : 0;
    if (step_ > 0 && quick_ >= 20) {  // ten quiet seconds: the chip was busy with something else, such as a local LLM
        --step_;
        quick_ = 0;
    }
    if (slow_ < 2) return false;
    if (step_ < kPaceLast) {
        ++step_;
        slow_ = 0;
        return false;
    }
    return mean > 60 && slow_ >= 5;
}

}  // namespace toy::sim
