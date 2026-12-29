// ORION Media Center - OpenGL backend for the 2D draw list.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/gl_batch.hpp"

#include "gfx/gl_program.hpp"

#include <algorithm>
#include <cmath>

namespace hui::gfx
{

namespace
{

constexpr const char *kVertex = R"(
layout(location = 0) in vec4 a_rect;
layout(location = 1) in vec4 a_top;
layout(location = 2) in vec4 a_bottom;
layout(location = 3) in vec4 a_border;
layout(location = 4) in vec4 a_params;
layout(location = 5) in vec4 a_extra;
layout(location = 0) uniform vec4 u_viewport; // scale, offset x, offset y, 1 on a plane
layout(location = 1) uniform vec2 u_surface;
// The rows of the map from a plane to the screen (gfx::Plane; no plane: every
// point is where it is), and beside the first how much of it one output pixel
// covers at the most.
layout(location = 9) uniform vec4 u_plane[3];
out vec2 v_local;
out vec2 v_virtual;
out vec2 v_uv;
out float v_t;
out vec3 v_plane;
flat out vec2 v_half;
flat out vec4 v_top;
flat out vec4 v_bottom;
flat out vec4 v_border;
flat out vec4 v_params;
flat out vec4 v_extra;
const vec2 kCorners[6] = vec2[6](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
                                 vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));
void main()
{
    vec2 corner = kCorners[gl_VertexID];
    int shape = int(a_params.w + 0.5);
    vec2 size = a_rect.zw;
    // Grow shapes by their softness plus one output pixel for anti-aliasing;
    // glyph and image quads map texels exactly and are not grown.
    float pad = (shape == 1 || shape == 3) ? 0.0 : a_params.z + u_plane[0].w;
    vec2 local = mix(vec2(-pad), size + vec2(pad), corner);
    vec2 centred = local - 0.5 * size;
    vec2 virt = a_rect.xy + local;
    // Rounded rectangles, shadows and triangles may turn about their centre: the quad
    // rotates, the distance field keeps working in the unrotated frame.
    bool box = shape == 0 || shape == 2 || shape == 5;
    if (box && a_extra.x != 0.0)
    {
        float c = cos(a_extra.x);
        float s = sin(a_extra.x);
        virt = a_rect.xy + 0.5 * size + vec2(c * centred.x - s * centred.y,
                                             s * centred.x + c * centred.y);
    }
    v_plane = vec3(corner, 1.0);
    if (shape == 9)
    {
        // A quad: the corners, clockwise from the top left, are in the rect
        // and border slots. A rectangle seen in perspective has its depth at
        // each corner in how its diagonals cut each other: a corner whose
        // diagonal is cut short of its middle is nearer. Weighting the
        // plane's coordinates by that (q) and dividing again per pixel gives
        // the projective mapping, so the picture does not bend at the
        // diagonal as two flat triangles would.
        vec2 p0 = a_rect.xy;
        vec2 p1 = a_rect.zw;
        vec2 p2 = a_border.xy;
        vec2 p3 = a_border.zw;
        vec2 d0 = p2 - p0;
        vec2 d1 = p3 - p1;
        vec2 e = p1 - p0;
        float den = d0.x * d1.y - d0.y * d1.x;
        float t = 0.5;
        float s = 0.5;
        if (abs(den) > 1e-6)
        {
            t = (e.x * d1.y - e.y * d1.x) / den;
            s = (e.x * d0.y - e.y * d0.x) / den;
        }
        if (t <= 0.01 || t >= 0.99 || s <= 0.01 || s >= 0.99)
        {
            t = 0.5;
            s = 0.5;
        }
        // kCorners: (0,0) top left, (1,0) top right, (1,1) bottom right, (0,1) bottom left.
        float q;
        if (corner.y < 0.5)
        {
            virt = corner.x < 0.5 ? p0 : p1;
            q = corner.x < 0.5 ? 1.0 / (1.0 - t) : 1.0 / (1.0 - s);
        }
        else
        {
            virt = corner.x < 0.5 ? p3 : p2;
            q = corner.x < 0.5 ? 1.0 / s : 1.0 / t;
        }
        v_plane = vec3(corner * q, q);
    }
    v_virtual = virt;
    v_local = centred;
    v_half = 0.5 * size;
    v_t = (shape == 0 && a_extra.y > 0.5) ? clamp(local.x / max(size.x, 1e-3), 0.0, 1.0)
                                          : clamp(local.y / max(size.y, 1e-3), 0.0, 1.0);
    v_uv = mix(a_extra.xy, a_extra.zw, corner);
    v_top = a_top;
    v_bottom = a_bottom;
    v_border = a_border;
    v_params = a_params;
    v_extra = a_extra;
    // Left undivided: the GPU divides, and spreads what the corners carry as
    // over the plane.
    vec3 on = vec3(virt, 1.0);
    vec3 seen = vec3(dot(u_plane[0].xyz, on), dot(u_plane[1].xyz, on), dot(u_plane[2].xyz, on));
    vec2 surface = seen.xy * u_viewport.x + u_viewport.yz * seen.z;
    vec2 ndc = surface / u_surface * 2.0 - seen.z;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, seen.z);
}
)";

constexpr const char *kFragment = R"(
layout(location = 0) uniform vec4 u_viewport;
layout(location = 2) uniform sampler2D u_texture;
layout(location = 3) uniform sampler2D u_fonts[6];
layout(location = 12) uniform vec4 u_cut; // the clip on a plane: left, top, right, bottom
in vec2 v_local;
in vec2 v_virtual;
in vec2 v_uv;
in float v_t;
in vec3 v_plane;
flat in vec2 v_half;
flat in vec4 v_top;
flat in vec4 v_bottom;
flat in vec4 v_border;
flat in vec4 v_params;
flat in vec4 v_extra;
out vec4 frag_color;

// How much of the distance d one output pixel covers. On a plane that depends
// on where and which way: it is how d changes from one pixel to the next, and
// never less or more than the plane itself changes there (on a ridge between
// two sides d stands still).
float pixel(float d)
{
    if (u_viewport.w < 0.5)
        return 1.0 / u_viewport.x;
    vec2 across = dFdx(v_virtual);
    vec2 down = dFdy(v_virtual);
    float area = abs(across.x * down.y - across.y * down.x);
    float all = dot(across, across) + dot(down, down);
    float most = sqrt(0.5 * (all + sqrt(max(all * all - 4.0 * area * area, 0.0))));
    return clamp(length(vec2(dFdx(d), dFdy(d))), area / max(most, 1e-9), max(most, 1e-9));
}

// A picture on a plane is often drawn far smaller than it is, and has one
// size only: the mean of four places in the pixel.
vec4 picture(vec2 at)
{
    if (u_viewport.w < 0.5)
        return texture(u_texture, at);
    vec2 across = 0.25 * dFdx(at);
    vec2 down = 0.25 * dFdy(at);
    return 0.25 * (texture(u_texture, at - across - down) + texture(u_texture, at + across - down) +
                   texture(u_texture, at - across + down) + texture(u_texture, at + across + down));
}

float round_box(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float triangle(vec2 p, vec2 p0, vec2 p1, vec2 p2)
{
    vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    vec2 q0 = v0 - e0 * clamp(dot(v0, e0) / dot(e0, e0), 0.0, 1.0);
    vec2 q1 = v1 - e1 * clamp(dot(v1, e1) / dot(e1, e1), 0.0, 1.0);
    vec2 q2 = v2 - e2 * clamp(dot(v2, e2) / dot(e2, e2), 0.0, 1.0);
    float s = sign(e0.x * e2.y - e0.y * e2.x);
    vec2 d = min(min(vec2(dot(q0, q0), s * (v0.x * e0.y - v0.y * e0.x)),
                     vec2(dot(q1, q1), s * (v1.x * e1.y - v1.y * e1.x))),
                 vec2(dot(q2, q2), s * (v2.x * e2.y - v2.y * e2.x)));
    return -sqrt(d.x) * sign(d.y);
}

float star5(vec2 p, float r, float rf)
{
    const vec2 k1 = vec2(0.809016994375, -0.587785252292);
    const vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}

void main()
{
    int shape = int(v_params.w + 0.5);
    vec4 fill = mix(v_top, v_bottom, v_t);
    vec4 color;
    if (shape == 0)
    {
        float radius = min(v_params.x, min(v_half.x, v_half.y));
        float d = round_box(v_local, v_half, radius);
        float px = pixel(d);
        color = fill;
        if (v_params.y > 0.0)
        {
            float inner = clamp(0.5 - (d + v_params.y) / px, 0.0, 1.0);
            color = mix(v_border, fill, inner);
        }
        color.a *= clamp(0.5 - d / px, 0.0, 1.0);
    }
    else if (shape == 1)
    {
        // The font atlases stay bound to their own units; the slot picks one.
        int slot = int(v_params.z + 0.5);
        float sdf;
        if (slot == 1)
            sdf = texture(u_fonts[0], v_uv).r;
        else if (slot == 2)
            sdf = texture(u_fonts[1], v_uv).r;
        else if (slot == 3)
            sdf = texture(u_fonts[2], v_uv).r;
        else if (slot == 4)
            sdf = texture(u_fonts[3], v_uv).r;
        else if (slot == 5)
            sdf = texture(u_fonts[4], v_uv).r;
        else if (slot == 6)
            sdf = texture(u_fonts[5], v_uv).r;
        else
            sdf = texture(u_texture, v_uv).r;
        float distance = (sdf - 0.5) * 2.0 * v_params.x;
        // A halo is there from the letter's edge to as far as the field goes.
        float there = v_params.y > 0.5 ? smoothstep(-1.0, -0.25, distance / v_params.x)
                                       : clamp(distance / pixel(distance) + 0.5, 0.0, 1.0);
        color = vec4(fill.rgb, fill.a * there);
    }
    else if (shape == 2)
    {
        float radius = min(v_params.x, min(v_half.x, v_half.y));
        float d = round_box(v_local, v_half, radius);
        color = vec4(fill.rgb, fill.a * (1.0 - smoothstep(-v_params.z, v_params.z, d)));
    }
    else if (shape == 3)
    {
        color = picture(v_uv) * fill;
        if (v_params.x > 0.0)
        {
            float radius = min(v_params.x, min(v_half.x, v_half.y));
            float d = round_box(v_local, v_half, radius);
            color.a *= clamp(0.5 - d / pixel(d), 0.0, 1.0);
        }
    }
    else if (shape == 4)
    {
        vec2 pa = v_virtual - v_extra.xy;
        vec2 ba = v_extra.zw - v_extra.xy;
        float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
        float d = length(pa - ba * h) - 0.5 * v_params.y;
        color = vec4(fill.rgb, fill.a * clamp(0.5 - d / pixel(d), 0.0, 1.0));
    }
    else if (shape == 9)
    {
        // A quad: the place on its plane, then the picture there. The edge
        // fades over one output pixel, measured on the plane.
        vec2 st = v_plane.xy / v_plane.z;
        vec4 tint = mix(v_top, v_bottom, clamp(st.y, 0.0, 1.0));
        color = v_params.x > 0.5 ? texture(u_texture, mix(v_extra.xy, v_extra.zw, st)) * tint
                                 : tint;
        vec2 step = max(fwidth(st), vec2(1e-6));
        vec2 inside = min(st, 1.0 - st) / step;
        color.a *= clamp(min(inside.x, inside.y) + 0.5, 0.0, 1.0);
        // Round corners: an ellipse on the plane in each, its radii the
        // parts of the width and height given; outside it, faded over a pixel.
        vec2 r = v_params.yz;
        if (r.x > 0.0 && r.y > 0.0)
        {
            vec2 c = max(abs(st - 0.5) - (0.5 - r), 0.0) / r;
            float out_px = (length(c) - 1.0) * min(r.x / step.x, r.y / step.y);
            color.a *= clamp(0.5 - out_px, 0.0, 1.0);
        }
    }
    else if (shape == 8)
    {
        // Box with 45 degree corner cuts: the box distance, limited by the
        // diagonal plane through each corner.
        float cut = min(v_params.x, min(v_half.x, v_half.y));
        vec2 q = abs(v_local) - v_half;
        float box = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        float d = max(box, (q.x + q.y + cut) * 0.70710678);
        float px = pixel(d);
        color = fill;
        if (v_params.y > 0.0)
        {
            float inner = clamp(0.5 - (d + v_params.y) / px, 0.0, 1.0);
            color = mix(v_border, fill, inner);
        }
        color.a *= clamp(0.5 - d / px, 0.0, 1.0);
    }
    else if (shape == 7)
    {
        // Ring sector, after Inigo Quilez's arc: turn the sector upright,
        // fold it on its axis, then measure to the ring or to its end.
        float rb = 0.5 * v_params.y;
        float ra = min(v_half.x, v_half.y) - rb;
        float half_sweep = 0.5 * v_extra.x;
        float mid = v_params.x + half_sweep;
        float cm = cos(mid);
        float sm = sin(mid);
        vec2 p = vec2(v_local.x, -v_local.y);
        p = vec2(abs(p.x * cm - p.y * sm), p.x * sm + p.y * cm);
        vec2 sc = vec2(sin(half_sweep), cos(half_sweep));
        float ring = abs(length(p) - ra);
        float d;
        if (v_extra.y > 0.5)
            d = max(ring - rb, p.x * sc.y - p.y * sc.x);
        else
            d = ((sc.y * p.x > sc.x * p.y) ? length(p - sc * ra) : ring) - rb;
        color = vec4(fill.rgb, fill.a * clamp(0.5 - d / pixel(d), 0.0, 1.0));
    }
    else if (shape == 6)
    {
        vec2 p = vec2(v_local.x, -v_local.y);
        float d = star5(p, min(v_half.x, v_half.y), 0.45);
        float px = pixel(d);
        if (v_params.y > 0.0)
            d = abs(d + 0.5 * v_params.y) - 0.5 * v_params.y;
        color = vec4(fill.rgb, fill.a * clamp(0.5 - d / px, 0.0, 1.0));
    }
    else
    {
        float d = triangle(v_local, vec2(0.0, -v_half.y), vec2(-v_half.x, v_half.y),
                           vec2(v_half.x, v_half.y));
        float px = pixel(d);
        if (v_params.y > 0.0)
            d = abs(d + 0.5 * v_params.y) - 0.5 * v_params.y;
        color = vec4(fill.rgb, fill.a * clamp(0.5 - d / px, 0.0, 1.0));
    }
    if (u_viewport.w > 0.5)
    {
        // The clip pushed on the plane, its sides faded over a pixel.
        vec2 step = vec2(length(vec2(dFdx(v_virtual.x), dFdy(v_virtual.x))),
                         length(vec2(dFdx(v_virtual.y), dFdy(v_virtual.y))));
        vec2 inside = min(v_virtual - u_cut.xy, u_cut.zw - v_virtual) / max(step, vec2(1e-9));
        color.a *= clamp(min(inside.x, inside.y) + 0.5, 0.0, 1.0);
    }
    if (color.a <= 0.0)
        discard;
    frag_color = color;
}
)";

constexpr const char *kMeshVertex = R"(
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 0) uniform vec4 u_viewport;
layout(location = 1) uniform vec2 u_surface;
out vec4 v_color;
void main()
{
    vec2 surface = a_position * u_viewport.x + u_viewport.yz;
    vec2 ndc = surface / u_surface * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_color = a_color;
}
)";

constexpr const char *kMeshFragment = R"(
in vec4 v_color;
out vec4 frag_color;
void main()
{
    frag_color = v_color;
}
)";

// The clip of a plane nothing is clipped on.
constexpr float kFar = 1e6f;

// Where the shapes drawn from now on lie: on a plane, or where they say.
void set_plane(const Viewport &viewport, const Plane *plane, const Run &run)
{
    const Plane flat;
    const auto &m = plane != nullptr ? plane->map : flat.map;
    const float pixel = (plane != nullptr ? plane->spread : 1.0f) / viewport.scale;
    const float rows[12] = {m[0][0], m[0][1], m[0][2], pixel,   m[1][0], m[1][1],
                            m[1][2], 0.0f,    m[2][0], m[2][1], m[2][2], 0.0f};
    glUniform4f(0, viewport.scale, viewport.offset_x, viewport.offset_y,
                plane != nullptr ? 1.0f : 0.0f);
    glUniform4fv(9, 3, rows);
    if (run.cut)
        glUniform4f(12, run.inside.x, run.inside.y, run.inside.x + run.inside.w,
                    run.inside.y + run.inside.h);
    else
        glUniform4f(12, -kFar, -kFar, kFar, kFar);
}

} // namespace

GlBatch::~GlBatch()
{
    release();
}

void GlBatch::release()
{
    if (buffer_ != 0)
        glDeleteBuffers(1, &buffer_);
    if (vao_ != 0)
        glDeleteVertexArrays(1, &vao_);
    if (program_ != 0)
        glDeleteProgram(program_);
    if (mesh_buffer_ != 0)
        glDeleteBuffers(1, &mesh_buffer_);
    if (mesh_vao_ != 0)
        glDeleteVertexArrays(1, &mesh_vao_);
    if (mesh_program_ != 0)
        glDeleteProgram(mesh_program_);
    if (font_count_ != 0)
        glDeleteTextures(static_cast<GLsizei>(font_count_), font_textures_);
    for (GLuint &texture : font_textures_)
        texture = 0;
    font_count_ = 0;
    buffer_ = vao_ = program_ = mesh_buffer_ = mesh_vao_ = mesh_program_ = 0;
    capacity_ = 0;
    mesh_capacity_ = 0;
}

bool GlBatch::init()
{
    program_ = build_program("batch2d", kVertex, kFragment);
    mesh_program_ = build_program("mesh2d", kMeshVertex, kMeshFragment);
    if (program_ == 0 || mesh_program_ == 0)
        return false;
    glGenVertexArrays(1, &mesh_vao_);
    glGenBuffers(1, &mesh_buffer_);
    glBindVertexArray(mesh_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, mesh_buffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(MeshVertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(MeshVertex),
                          reinterpret_cast<const void *>(static_cast<std::uintptr_t>(8)));
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &buffer_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    constexpr GLsizei stride = sizeof(Instance);
    for (GLuint attribute = 0; attribute < 6; ++attribute)
    {
        glEnableVertexAttribArray(attribute);
        glVertexAttribPointer(
            attribute, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void *>(static_cast<std::uintptr_t>(attribute * 16)));
        glVertexAttribDivisor(attribute, 1);
    }
    glBindVertexArray(0);
    return true;
}

std::uint32_t GlBatch::create_font_texture(const Font &font)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, font.atlas_width(), font.atlas_height(), 0, GL_RED,
                 GL_UNSIGNED_BYTE, font.atlas().data());
    // One level only: mip chains leave ps5-opengl's batched fast path.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (font_count_ < kFontSlots)
    {
        font_textures_[font_count_] = texture;
        ++font_count_;
        return kFontHandleBase | font_count_;
    }
    return texture;
}

std::uint32_t GlBatch::create_texture(int width, int height, const std::uint8_t *rgba)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (rgba != nullptr)
        uploads_.sent(static_cast<std::size_t>(width) * 4 * static_cast<std::size_t>(height));
    return texture;
}

void GlBatch::send_rows(std::uint32_t texture, int width, int first, int rows,
                        const std::uint8_t *rgba)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, first, width, rows, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    uploads_.sent(static_cast<std::size_t>(width) * 4 * static_cast<std::size_t>(rows));
}

void GlBatch::delete_texture(std::uint32_t texture)
{
    const GLuint name = texture;
    if (name != 0)
        glDeleteTextures(1, &name);
}

void GlBatch::draw(const DrawList &list, const Viewport &viewport, int surface_width,
                   int surface_height)
{
    draw_calls_ = 0;
    const auto &instances = list.instances();
    const auto &mesh = list.mesh_vertices();
    if (instances.empty() && mesh.empty())
        return;
    // Orphan, then fill: re-specifying storage avoids waiting on the GPU's
    // reads of the previous frame (ps5-opengl drains on same-size reuse).
    if (!instances.empty())
    {
        glBindBuffer(GL_ARRAY_BUFFER, buffer_);
        capacity_ = std::max(capacity_, instances.size());
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity_ * sizeof(Instance)),
                     nullptr, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(instances.size() * sizeof(Instance)),
                        instances.data());
    }
    if (!mesh.empty())
    {
        glBindBuffer(GL_ARRAY_BUFFER, mesh_buffer_);
        mesh_capacity_ = std::max(mesh_capacity_, mesh.size());
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh_capacity_ * sizeof(MeshVertex)),
                     nullptr, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        static_cast<GLsizeiptr>(mesh.size() * sizeof(MeshVertex)), mesh.data());
    }

    glViewport(0, 0, surface_width, surface_height);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    for (GLuint program : {program_, mesh_program_})
    {
        glUseProgram(program);
        glUniform4f(0, viewport.scale, viewport.offset_x, viewport.offset_y, 0.0f);
        glUniform2f(1, static_cast<float>(surface_width), static_cast<float>(surface_height));
    }
    glUseProgram(program_);
    set_plane(viewport, nullptr, Run{});
    glUniform1i(2, 0);
    // Font atlases on units 1..4 for the whole frame; unit 0 changes per run.
    const GLint font_units[kFontSlots] = {1, 2, 3, 4, 5, 6};
    glUniform1iv(3, static_cast<GLsizei>(kFontSlots), font_units);
    for (std::uint32_t slot = 0; slot < font_count_; ++slot)
    {
        glActiveTexture(GL_TEXTURE1 + slot);
        glBindTexture(GL_TEXTURE_2D, font_textures_[slot]);
    }
    glActiveTexture(GL_TEXTURE0);

    GLuint bound_texture = 0;
    bool scissor = false;
    bool mesh_bound = false;
    std::uint32_t plane = 0;
    glBindVertexArray(vao_);
    for (const Run &run : list.runs())
    {
        if (run.count == 0 || (run.plane != 0 && !list.planes()[run.plane - 1].seen))
            continue;
        if (run.mesh != mesh_bound)
        {
            mesh_bound = run.mesh;
            glUseProgram(mesh_bound ? mesh_program_ : program_);
            glBindVertexArray(mesh_bound ? mesh_vao_ : vao_);
        }
        // A mesh is on the screen already (DrawList::polygon).
        if (!run.mesh && (run.plane != 0 || plane != 0))
        {
            plane = run.plane;
            set_plane(viewport, plane != 0 ? &list.planes()[plane - 1] : nullptr, run);
        }
        if (run.texture != 0 && run.texture != bound_texture)
        {
            glBindTexture(GL_TEXTURE_2D, run.texture);
            bound_texture = run.texture;
        }
        if (run.clipped)
        {
            const float x0 = std::floor(run.clip.x * viewport.scale + viewport.offset_x);
            const float y0 = std::floor(run.clip.y * viewport.scale + viewport.offset_y);
            const float x1 =
                std::ceil((run.clip.x + run.clip.w) * viewport.scale + viewport.offset_x);
            const float y1 =
                std::ceil((run.clip.y + run.clip.h) * viewport.scale + viewport.offset_y);
            if (!scissor)
                glEnable(GL_SCISSOR_TEST);
            scissor = true;
            glScissor(static_cast<GLint>(x0), surface_height - static_cast<GLint>(y1),
                      static_cast<GLsizei>(std::max(0.0f, x1 - x0)),
                      static_cast<GLsizei>(std::max(0.0f, y1 - y0)));
        }
        else if (scissor)
        {
            glDisable(GL_SCISSOR_TEST);
            scissor = false;
        }
        if (run.mesh)
            glDrawArrays(GL_TRIANGLES, static_cast<GLint>(run.first),
                         static_cast<GLsizei>(run.count));
        else
            glDrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(run.count),
                                              run.first);
        ++draw_calls_;
    }
    if (scissor)
        glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(0);
}

} // namespace hui::gfx
