// Exports Trumbo for the fur page. Built by export-trumbo.sh.
#include <cstdio>
#include <string>
#include "companion3d.hpp"
using namespace companion3d;
using namespace companion3d::trumbo_rig;

static std::string base64(const void* data, size_t size) {
    static const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto* p = static_cast<const uint8_t*>(data);
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t v = p[i] << 16 | (i + 1 < size ? p[i + 1] << 8 : 0) | (i + 2 < size ? p[i + 2] : 0);
        out += a[v >> 18];
        out += a[v >> 12 & 63];
        out += i + 1 < size ? a[v >> 6 & 63] : '=';
        out += i + 2 < size ? a[v & 63] : '=';
    }
    return out;
}

struct Affine { V x, y, z, at; };  // columns
static int16_t q(float v) { return int16_t(std::lround(std::clamp(v, -1.999f, 1.999f) * 16384)); }

// Haunch, leg, foot and three toes a side: ellipsoids the simulator adds.
constexpr int kBalls = 12;
constexpr int kBones = boneCount + kBalls;

static std::array<Affine, kBalls> balls(const Mesh& m) {
    std::array<Affine, kBalls> out;
    int k = 0;
    const auto& p = m.lastPlace;
    auto ball = [&](V c, V r) { out[k++] = {{r.x, 0, 0}, {0, r.y, 0}, {0, 0, r.z}, c}; };
    for (int side : {-1, 1}) {
        const V hip{side * .36f * p.wide, (.26f * p.tall + p.rise) - .95f + p.hop, -.08f * p.wide + p.shift};
        const V foot{side * .45f, -.80f + p.hop, .22f - .12f * p.stand};
        const V haunch = mix(hip, V{side * .40f, -.52f + p.hop, -.02f}, p.stand * .6f);
        ball(haunch, {.225f * p.wide, .25f * p.tall + .05f * p.stand, .31f - .07f * p.stand});
        const V a = haunch + V{0, -.10f, .02f}, axis = foot - a, d = unit(axis);
        const V u = unit(cross(std::abs(d.y) > .9f ? V{1, 0, 0} : V{0, 1, 0}, d)), v = cross(d, u);
        const float half = std::sqrt(dot(axis, axis)) * .5f + .0825f;
        out[k++] = {u * .165f, d * half, v * .165f, mix(a, foot, .5f)};
        ball(foot, {.165f, .145f, .19f});
        for (int t = -1; t <= 1; ++t) ball(foot + V{t * .098f, -.055f + (t ? 0 : .008f), .165f + (t ? 0 : .022f)}, {.062f, .07f, .078f});
    }
    return out;
}

static Affine placed(const Mesh& m, int bone) {
    const auto& p = m.lastPlace;
    const auto& f = m.lastWorld[bone];
    auto turn = [&](V v) { return V{v.x * p.wide, v.z * p.tall, -v.y * p.wide}; };
    // Model millimetres times .01 come out as scene units, so rows stay near 1.
    Affine a{turn({f.r[0], f.r[3], f.r[6]}), turn({f.r[1], f.r[4], f.r[7]}), turn({f.r[2], f.r[5], f.r[8]}), {}};
    a.at = turn(f.at * .01f) + V{0, p.rise - .95f + p.hop, p.shift};
    return a;
}
static V apply(const Affine& a, V v) { return a.x * v.x + a.y * v.y + a.z * v.z + a.at; }

int main() {
    // One vertex: position (bone space, .1 m units), normal, light, bone, colour, coat length.
    std::vector<int16_t> pos;
    std::vector<int8_t> nor;
    std::vector<uint8_t> tag;
    std::vector<uint16_t> solid, coat;
    std::vector<uint8_t> furry;

    // Coat length of a part, 0..1. The trunk, paws and ears are shorter.
    auto length = [](int b) -> float {
        switch (b) {
            case b_belly: return .85f;
            case b_head: return .8f;
            case b_ear_r: case b_ear_l: return .62f;
            case b_t1: case b_t2: return .42f;
            case b_t3: case b_t4: return .34f;
            case b_t5: case b_t6: case b_tip: return .26f;
            case b_paw_r: case b_paw_l: return .5f;
            case b_arm_r: case b_arm_l: case b_arm2_r: case b_arm2_l: return .62f;
            case b_tail_1: case b_tail_2: return .4f;
            case b_tail_tip: return 1.f;
            case b_jaw: return .35f;
            case b_lid_r: case b_lid_l: return .10f;
            default: return 1.f;
        }
    };
    auto add = [&](int bone, int colour, bool fur, float len, V a, V n, float open) {
        pos.push_back(q(a.x)); pos.push_back(q(a.y)); pos.push_back(q(a.z)); pos.push_back(0);
        for (float v : {n.x, n.y, n.z}) nor.push_back(int8_t(std::lround(std::clamp(v, -1.f, 1.f) * 127)));
        nor.push_back(int8_t(std::lround(std::clamp(open, 0.f, 1.f) * 127)));
        tag.push_back(uint8_t(bone)); tag.push_back(uint8_t(colour)); tag.push_back(uint8_t(fur ? 255 * len : 0)); tag.push_back(bone < boneCount ? 100 : 25);  // size of one unit
        furry.push_back(fur);
    };
    // Smooth eyes in place of the baked ones, whose irises show corners up close.
    auto ellipsoid = [&](int bone, int colour, V c, V r) {
        constexpr int N = 40, M = 20;
        const int start = int(furry.size());
        for (int i = 0; i <= M; ++i) for (int j = 0; j <= N; ++j) {
            const float a = pi * i / M, w = 2 * pi * j / N;
            const V n{std::sin(a) * std::cos(w), std::cos(a), std::sin(a) * std::sin(w)};
            add(bone, colour, false, 0, (c + V{n.x * r.x, n.y * r.y, n.z * r.z}) * .01f, unit({n.x / r.x, n.y / r.y, n.z / r.z}), 1);
        }
        for (int i = 0; i < M; ++i) for (int j = 0; j < N; ++j) {
            const int a = start + i * (N + 1) + j, b = a + N + 1;
            for (int k : {a, b + 1, b, a, a + 1, b + 1}) solid.push_back(uint16_t(k));
        }
    };
    for (int b = 0; b < boneCount; ++b) {
        if (bones[b].mesh < 0) continue;
        if (b == b_eye_r || b == b_eye_l) { ellipsoid(b, 5, {}, {19.1f, 16.2f, 19.1f}); continue; }
        if (b == b_iris_r || b == b_iris_l) { ellipsoid(b, 6, {0, -12, 0}, {10.9f, 5.5f, 10.9f}); continue; }
        if (b == b_pupil_r || b == b_pupil_l) { ellipsoid(b, 7, {0, -14, 0}, {7.4f, 4.4f, 7.4f}); continue; }
        if (b == b_glint_r || b == b_glint_l) { ellipsoid(b, 5, {-2.6f, -17.4f, 3.f}, {2.2f, 1.2f, 2.2f}); continue; }
        const Part& p = parts[bones[b].mesh];
        const int used = (bones[b].mesh + 1 < int(std::size(parts)) ? int(parts[bones[b].mesh + 1].vertex) : int(std::size(vertices))) - p.vertex;
        const int colour = bones[b].colour;
        const bool fur = (colour <= 1 || colour == 9) && b != b_fingers_r && b != b_fingers_l;
        const int start = int(furry.size());
        for (int i = 0; i < used; ++i) {
            const auto& v = vertices[p.vertex + i];
            const V a{v[0] * .01f, v[1] * .01f, v[2] * .01f}, n{v[3] * .01f, v[4] * .01f, v[5] * .01f};
            const bool bore = b == b_tip && Mesh::inBore(a, n);
            add(b, bore ? 10 : colour, fur && !bore, length(b), a * .01f, n, v[6] * .01f);
        }
        for (int i = 0; i < p.count * 3; ++i) solid.push_back(uint16_t(start + corners[p.triangle * 3 + i]));
    }
    for (int k = 0; k < kBalls; ++k) {
        const bool toe = k % 6 > 2;
        const int N = toe ? 14 : 24, M = N / 2, start = int(furry.size());
        for (int i = 0; i <= M; ++i) for (int j = 0; j <= N; ++j) {
            const float a = pi * i / M, c = 2 * pi * j / N;
            const V n{std::sin(a) * std::cos(c), std::cos(a), std::sin(a) * std::sin(c)};
            add(boneCount + k, toe ? 1 : 0, !toe, k % 6 == 2 ? .6f : .9f, n, n, 1);
        }
        for (int i = 0; i < M; ++i) for (int j = 0; j < N; ++j) {
            const int a = start + i * (N + 1) + j, b = a + N + 1;
            for (int c : {a, b + 1, b, a, a + 1, b + 1}) solid.push_back(uint16_t(c));
        }
    }

    // The coat thins out next to anything bare (eyes, collar, rings, toes), so
    // hair does not grow over the eyes.
    Mesh m;
    State s;
    s.material = 2;
    s.quality = 1;
    s.rotation = 0;
    s.reduced = true;
    m.build(s);
    const auto rest = balls(m);
    std::vector<V> world(furry.size());
    for (size_t i = 0; i < furry.size(); ++i) {
        const V a{pos[i * 4] / 16384.f, pos[i * 4 + 1] / 16384.f, pos[i * 4 + 2] / 16384.f};
        const int b = tag[i * 4];
        world[i] = apply(b < boneCount ? placed(m, b) : rest[b - boneCount], a);
    }
    for (size_t i = 0; i < furry.size(); ++i) {
        if (!furry[i]) continue;
        float near = 1;
        for (size_t k = 0; k < furry.size(); ++k) if (!furry[k]) { const V d = world[i] - world[k]; near = std::min(near, dot(d, d)); }
        tag[i * 4 + 2] = uint8_t(tag[i * 4 + 2] * (.18f + .82f * ease(std::sqrt(near) / .13f)));
    }
    for (size_t i = 0; i < solid.size(); i += 3)
        if (furry[solid[i]] && furry[solid[i + 1]] && furry[solid[i + 2]]) coat.insert(coat.end(), {solid[i], solid[i + 1], solid[i + 2]});

    struct Clip { const char* name; int emotion, action, bit; bool listening, resting; };
    const Clip clips[] = {{"calm", 0, 0, 0, false, false},     {"happy", 1, 0, 0, false, false}, {"scared", 4, 0, 0, false, false},
                          {"sad", 3, 0, 0, false, false},      {"sleepy", 6, 0, 0, false, true}, {"petted", 7, 0, 0, false, false},
                          {"earwave", 0, 7, 0, false, false}};
    constexpr int fps = 15, frames = 90;
    printf("// Generated by bench/fur-lab/tools/export-trumbo.sh. Do not edit.\nwindow.TRUMBO={fps:%d,frames:%d,bones:%d,earBones:[%d,%d,%d,%d],eyeBones:[%d,%d],vertices:%zu,\n", fps, frames, kBones, b_ear_r, b_ear_pad_r, b_ear_l, b_ear_pad_l, b_eye_r, b_eye_l, furry.size());
    printf("pos:'%s',\nnor:'%s',\ntag:'%s',\nsolid:'%s',\ncoat:'%s',\nclips:{\n", base64(pos.data(), pos.size() * 2).c_str(), base64(nor.data(), nor.size()).c_str(),
           base64(tag.data(), tag.size()).c_str(), base64(solid.data(), solid.size() * 2).c_str(), base64(coat.data(), coat.size() * 2).c_str());
    for (const Clip& c : clips) {
        std::vector<int16_t> out;
        Mesh mesh;
        State st;
        st.material = 2;
        st.rotation = 0;
        st.emotion = c.emotion;
        st.action = c.action;
        st.mood = 1;
        st.resting = c.resting;
        for (int f = -2 * fps; f < frames; ++f) {
            st.time = 6 + float(f) / fps;
            mesh.build(st);
            if (f < 0) continue;
            const auto extra = balls(mesh);
            for (int b = 0; b < kBones; ++b) {
                const Affine a = b < boneCount ? placed(mesh, b) : extra[b - boneCount];
                for (V v : {a.x, a.y, a.z, a.at}) { out.push_back(q(v.x)); out.push_back(q(v.y)); out.push_back(q(v.z)); }
            }
            for (const auto& e : mesh.lastEar) for (float v : {e.curl, e.fold, e.flop, e.reach * 100}) out.push_back(int16_t(std::lround(v * 100)));
        }
        printf("%s:'%s',\n", c.name, base64(out.data(), out.size() * 2).c_str());
    }
    printf("}};\n");
    fprintf(stderr, "%zu vertices, %zu triangles, %zu furry\n", furry.size(), solid.size() / 3, coat.size() / 3);
}
