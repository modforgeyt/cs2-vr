#pragma once

// How the belt is lit. Compiled on the player's machine by Windows' own compiler, so the plain
// subset of the language that any version of it takes. Part of MirvVrProps.cpp.

namespace MirvVrProps {

const char kModelShader[] = R"(
cbuffer Frame : register(b0) {
    row_major float4x4 screen;
    float4 eye;          // where it is; w: 1 for shadows, 2 for smooth ones
    float4 sun;          // towards the light; w: how strong
    float4 sunColour;    // w: how strong what comes from around is
    row_major float4x4 fromSun;
    row_major float4x4 fromSky;
    float4 body;         // the middle of the belt; w: 1 if there is one
    float4 picture;      // x: 1 if colours have to be written as the eye sees them, y: how fine the shadows' maps are, z, w: the picture's size
    float4 ahead;        // the way the eye looks; w: 1 if what the game drew nearer hides things
};
cbuffer Item : register(b1) {
    row_major float4x4 world;
    float4 tint;         // w: how solid
    float4 glow;         // of what a hand is at; w: how much
    float4 own;          // x: glows by itself, y: hangs on the body, z: seen through above this, from close by; w: a flame
    float4 more;         // x: can be hidden by what the game drew, y: not drawn this close to the eye
};
cbuffer Bones : register(b2) { float4 bones[168]; };     // three rows for each of the 56
Texture2DArray stuffColour : register(t0);
Texture2DArray stuffSurface : register(t1);
Texture2D around : register(t2);
Texture2D sunMap : register(t3);
Texture2D skyMap : register(t4);
Texture2D gameColour : register(t5);
Texture2D gameNormal : register(t6);
Texture2D gameRough : register(t7);
Texture2D gameOpen : register(t8);
Texture2D world9 : register(t9);         // how far away what the game drew is, in metres
SamplerState again : register(s0);
SamplerState edge : register(s1);

struct In { float3 at : POSITION; float3 n : NORMAL; float4 t : TANGENT; float2 uv : TEXCOORD0; float4 tint : COLOR0; float4 kind : COLOR1; };
struct Mid { float4 at : SV_Position; float3 room : TEXCOORD0; float3 n : NORMAL; float4 t : TANGENT; float2 uv : TEXCOORD1; float4 tint : COLOR0; float4 kind : COLOR1; };

Mid vs(In i) {
    Mid o;
    float4 p = mul(world, float4(i.at, 1));
    o.room = p.xyz;
    o.at = mul(screen, float4(p.xyz, 1));
    o.n = mul((float3x3)world, i.n);
    o.t = float4(mul((float3x3)world, i.t.xyz), i.t.w);
    o.uv = i.uv;
    o.tint = i.tint;
    o.kind = i.kind * 255.0;
    return o;
}
float4 vsShadow(In i) : SV_Position { return mul(screen, float4(mul(world, float4(i.at, 1)).xyz, 1)); }


// Skin, moved by up to four bones.
struct Skinned { float3 at : POSITION; float3 n : NORMAL; float4 t : TANGENT; float2 uv : TEXCOORD0; float4 tint : COLOR0; float4 kind : COLOR1; uint4 bone : BLENDINDICES; float4 share : BLENDWEIGHT; };
void Bent(Skinned i, out float4 a, out float4 b, out float4 c) {
    uint4 at = i.bone * 3;
    a = bones[at.x] * i.share.x + bones[at.y] * i.share.y + bones[at.z] * i.share.z + bones[at.w] * i.share.w;
    b = bones[at.x + 1] * i.share.x + bones[at.y + 1] * i.share.y + bones[at.z + 1] * i.share.z + bones[at.w + 1] * i.share.w;
    c = bones[at.x + 2] * i.share.x + bones[at.y + 2] * i.share.y + bones[at.z + 2] * i.share.z + bones[at.w + 2] * i.share.w;
}
Mid vsBody(Skinned i) {
    Mid o;
    float4 a, b, c;
    Bent(i, a, b, c);
    float4 p = float4(i.at, 1);
    o.room = float3(dot(a, p), dot(b, p), dot(c, p));
    o.at = mul(screen, float4(o.room, 1));
    o.n = float3(dot(a.xyz, i.n), dot(b.xyz, i.n), dot(c.xyz, i.n));
    o.t = float4(dot(a.xyz, i.t.xyz), dot(b.xyz, i.t.xyz), dot(c.xyz, i.t.xyz), i.t.w);
    o.uv = i.uv;
    o.tint = i.tint;
    o.kind = i.kind * 255.0;
    return o;
}
float4 vsBodyShadow(Skinned i) : SV_Position {
    float4 a, b, c;
    Bent(i, a, b, c);
    float4 p = float4(i.at, 1);
    return mul(screen, float4(dot(a, p), dot(b, p), dot(c, p), 1));
}

// All directions on one square: straight up is its middle and straight down its corners.
float2 Direction(float3 d) {
    d /= abs(d.x) + abs(d.y) + abs(d.z);
    float2 p = d.xz;
    if (d.y < 0.0) p = (1.0 - abs(d.zx)) * (step(0.0, d.xz) * 2.0 - 1.0);
    return p * 0.5 + 0.5;
}

float Open(Texture2D map, float3 p, float wide, float slack, bool fine) {
    // How much of a patch of the map lies behind this point.
    float2 at = p.xy * float2(0.5, -0.5) + 0.5;
    if (at.x < 0.01 || at.y < 0.01 || at.x > 0.99 || at.y > 0.99) return 1.0;
    float n = frac(sin(dot(at, float2(1291.7, 7823.3))) * 4375.5) * 0.7;
    float2 a = float2(cos(n), sin(n)) * wide, b = float2(-a.y, a.x);
    float z = p.z - slack, s = 0;
    s += step(z, map.SampleLevel(edge, at + a, 0).r);
    s += step(z, map.SampleLevel(edge, at - a, 0).r);
    s += step(z, map.SampleLevel(edge, at + b, 0).r);
    s += step(z, map.SampleLevel(edge, at - b, 0).r);
    if (!fine) return s * 0.25;
    s += step(z, map.SampleLevel(edge, at, 0).r);
    s += step(z, map.SampleLevel(edge, at + (a + b) * 0.55, 0).r);
    s += step(z, map.SampleLevel(edge, at - (a + b) * 0.55, 0).r);
    s += step(z, map.SampleLevel(edge, at + (a - b) * 0.55, 0).r);
    s += step(z, map.SampleLevel(edge, at - (a - b) * 0.55, 0).r);
    return s / 9.0;
}

float4 Shade(Mid i, float3 albedo, float3 bump, float rough, float metal, float open, float shine) {
    float solid = tint.w, near = length(eye.xyz - i.room);
    if (ahead.w > 0.5 && more.x > 0.5) {
        float deep = dot(i.room - eye.xyz, ahead.xyz);
        solid *= saturate((world9.SampleLevel(edge, i.at.xy / picture.zw, 0).r + 0.012 - deep) / 0.012);
    }
    if (more.y > 0.0) solid *= smoothstep(more.y, more.y * 1.5, near);
    clip(solid - 0.004);
    float3 v = normalize(eye.xyz - i.room);
    float3 g = normalize(i.n);
    float3 t = normalize(i.t.xyz - g * dot(g, i.t.xyz));
    float3 b = cross(g, t) * i.t.w;
    float3 n = normalize(t * bump.x + b * bump.y + g * bump.z);
    // A bump that is smaller than a point on the screen makes the surface rougher instead.
    float3 dx = ddx(n), dy = ddy(n);
    rough = saturate(sqrt(rough * rough + min(0.18, 0.35 * (dot(dx, dx) + dot(dy, dy)))));
    float nv = max(0.02, dot(n, v));

    float3 toSun = mul(fromSun, float4(i.room + g * 0.0016, 1)).xyz, toSky = mul(fromSky, float4(i.room + g * 0.004, 1)).xyz;
    float lit = 1, sky = 1;
    if (eye.w > 0.5) {
        lit = Open(sunMap, toSun, 0.0022 * picture.y, 0.0012 * picture.y, eye.w > 1.5);
        // The map of them ends a little way from the player, and they with it, softly.
        float2 far = abs(toSun.xy);
        lit = lerp(1.0, lit, saturate((1.0 - max(far.x, far.y)) * 5.0));
        sky = 0.50 + 0.50 * Open(skyMap, toSky, 0.030 * picture.y, 0.006 * picture.y, eye.w > 1.5);
    }
    // The body itself, which is not drawn: what faces it gets little.
    float2 off = i.room.xz - body.xz;
    float away = length(off);
    float2 outward = off / max(0.01, away);
    float faces = dot(n.xz, outward);
    float inside = own.y * saturate(0.5 - 0.75 * faces) * saturate(1.6 - 4.0 * (away - 0.17));
    open *= sky * (1.0 - 0.30 * inside);

    float3 f0 = lerp(float3(0.04, 0.04, 0.04) * shine, albedo, metal);
    float3 plain = albedo * (1.0 - metal);
    // From all round: what the headset has been showing lately.
    float3 diffuse = 0.035 + around.SampleLevel(edge, Direction(n), 3.2).rgb;
    float3 r = reflect(-v, n);
    float3 mirror = around.SampleLevel(edge, Direction(r), rough * 4.0).rgb;
    float4 c = rough * float4(-1.0, -0.0275, -0.572, 0.022) + float4(1.0, 0.0425, 1.04, -0.04);
    float a004 = min(c.x * c.x, exp2(-9.28 * nv)) * c.x + c.y;
    float2 ab = float2(-1.04, 1.04) * a004 + c.zw;
    float3 colour = sunColour.w * open * (plain * diffuse + mirror * (f0 * ab.x + ab.y) * saturate(open + 0.15 + metal * 0.1));

    // From one side.
    float3 l = sun.xyz, h = normalize(v + l);
    float nl = saturate(dot(n, l)), nh = saturate(dot(n, h)), vh = saturate(dot(v, h));
    float a = max(0.03, rough * rough), a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0;
    float k = (rough + 1.0) * (rough + 1.0) * 0.125;
    float3 fresnel = f0 + (1.0 - f0) * pow(saturate(1.0 - vh), 5.0);
    float3 spark = fresnel * min(8.0, a2 / (3.14159 * d * d) * 0.25 / ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k)));
    float away2 = saturate(1.0 - 0.7 * inside);
    float3 mean = around.SampleLevel(edge, float2(0.5, 0.5), 5.0).rgb;
    colour += sunColour.rgb * (0.20 + 6.0 * mean) * sun.w * nl * lit * away2 * (plain + spark * 3.14159 * 0.45);

    // The rim of what a hand is at, and what shines by itself.
    float rim = pow(1.0 - nv, 2.5);
    colour = lerp(colour, colour * 0.9 + glow.rgb * (0.030 + 0.55 * rim), glow.w);
    float self = max(own.x, i.kind.z / 255.0);
    float3 shining = albedo * 1.6;
    if (own.w > 0.5) shining = lerp(albedo * 1.3, float3(1.7, 1.25, 0.62), nv * nv * nv);       // a flame, bright inside
    colour = lerp(colour, shining, self);
    colour = colour / (1.0 + 0.12 * max(colour.r, max(colour.g, colour.b)));
    if (picture.x > 0.5) colour = pow(max(colour, 0.0), 1.0 / 2.2);
    // The straps over the shoulders are seen through from close by, so that they never hide the
    // hip from whoever wears them.
    if (own.w > 0.5) solid *= smoothstep(0.0, 0.55, nv);
    if (own.z > 0.0) solid *= max(smoothstep(0.65, 0.95, near), 1.0 - smoothstep(0.0, 0.07, i.room.y - body.y - own.z));
    return float4(saturate(colour) * solid, solid);
}

float3 Seen(float3 c) { return pow(max(c, 0.0), 2.2); }

// Our own things: the stuff each point is made of says how it looks, and its worn edges show
// what is under it.
float4 psOwn(Mid i) : SV_Target {
    float stuff = floor(i.kind.x + 0.5);
    float4 c = stuffColour.Sample(again, float3(i.uv, stuff)), s = stuffSurface.Sample(again, float3(i.uv, stuff));
    float3 albedo = Seen(c.rgb) * Seen(i.tint.rgb) * tint.rgb;
    float rough = c.a, metal = s.z;
    float2 b = s.xy * 2.0 - 1.0;
    float worn = saturate((i.kind.y / 255.0 - 0.62 + (s.w - 0.5) * 0.8 + (c.a - 0.5) * 0.4) * 3.0);
    if (stuff < 0.5) { albedo = lerp(albedo, float3(0.36, 0.36, 0.37), worn * 0.75); rough = lerp(rough, 0.26, worn); }
    else if (stuff < 1.5) { albedo = lerp(albedo, albedo * 1.9 + 0.006, worn * 0.6); rough = lerp(rough, 0.36, worn * 0.7); }
    else if (stuff < 3.5) { albedo = lerp(albedo, albedo * 1.7 + 0.012, worn * 0.7); }
    else if (stuff < 4.5) { albedo = lerp(albedo, albedo * 1.6 + float3(0.050, 0.030, 0.014), worn); rough = lerp(rough, 0.74, worn); }
    else if (stuff < 5.5) { albedo = lerp(albedo, albedo * 1.25 + 0.03, worn * 0.7); }
    else if (stuff < 6.5) { rough = lerp(rough, 0.18, worn * 0.8); albedo = lerp(albedo, float3(0.80, 0.58, 0.26), worn * 0.5); }
    else if (stuff < 7.5) { albedo = lerp(albedo, float3(0.30, 0.17, 0.085), worn * 0.45); }
    else if (stuff > 9.5 && stuff < 10.5) { albedo = lerp(albedo, float3(0.20, 0.20, 0.20), worn); metal = lerp(metal, 0.9, worn); rough = lerp(rough, 0.35, worn); }
    else if (stuff > 13.5 && stuff < 14.5) { albedo = lerp(albedo, albedo * 1.7 + 0.020, worn * 0.8); }
    else if (stuff > 14.5 && stuff < 15.5) { albedo = lerp(albedo, albedo * 1.35 + 0.012, worn * 0.7); }
    float3 bump = float3(b, sqrt(saturate(1.0 - dot(b, b))));
    return Shade(i, albedo, bump, rough, metal, i.tint.a * lerp(0.55, 1.0, s.w), 1.0);
}

// CS2's own models, with CS2's own pictures on them.
float4 psGame(Mid i) : SV_Target {
    float4 c = gameColour.Sample(again, i.uv), m = gameRough.Sample(again, i.uv);
    float3 e = gameNormal.Sample(again, i.uv).xyz;
    float2 q = float2(e.x + e.y - 1.003922, e.x - e.y);
    float3 bump = normalize(float3(q, 1.0 - abs(q.x) - abs(q.y)));
    bump.y = -bump.y;
    #ifdef MANY
    // Out of a picture that the card itself has made linear: a skin of CS2's.
    const float3 colour = c.rgb;
#else
    const float3 colour = Seen(c.rgb);
#endif
    return Shade(i, colour * tint.rgb, bump, clamp(i.kind.x > 0.5 ? e.z : m.r, 0.05, 1.0), m.g, gameOpen.Sample(again, i.uv).r, 1.0);
}
)";

// The whole picture at once: joining what was drawn to it, and keeping a small picture of
// what is all round.
const char kPictureShader[] = R"(
cbuffer Around : register(b0) {
    float4 rows[3];      // into the eye
    float4 window;       // left, right, up, down
    float4 how;          // how much of the new, the width of the picture in points, 1 if its colours are as seen, 1 to start afresh
};
Texture2D picture : register(t0);
Texture2D before : register(t1);
#ifdef MANY
Texture2DMS<float4> before4 : register(t2);
#else
Texture2D before4 : register(t2);
#endif
SamplerState again : register(s0);
SamplerState edge : register(s1);
struct Mid { float4 at : SV_Position; float2 uv : TEXCOORD0; };
Mid vs(uint n : SV_VertexID) {
    Mid o;
    float2 p = float2(n == 1 ? 3.0 : -1.0, n == 2 ? 3.0 : -1.0);
    o.at = float4(p, 0, 1);
    o.uv = p * float2(0.5, -0.5) + 0.5;
    return o;
}
float4 psWorld(Mid i) : SV_Target {
    // window: the nearest and the furthest number, and the distances they stand for. how: the
    // same distances for the gun, which has the numbers below the nearest to itself.
    // rows[0]: the part of it with the picture.
    int2 at = int2(rows[0].xy + i.uv * rows[0].zw);
#ifdef MANY
    float raw = 1.0;
    for (int n = 0; n < (int)rows[1].x; n++) raw = min(raw, before4.Load(at, n).r);
#else
    float raw = before4.Load(int3(at, 0)).r;
#endif
    bool hand = raw < window.x;
    float d = hand ? raw / window.x : saturate((raw - window.x) / (window.y - window.x));
    float2 span = hand ? how.xy : window.zw;
    return float4(span.x * span.y / max(1e-4, span.y - d * (span.y - span.x)), 0, 0, 1);
}
float4 psJoin(Mid i) : SV_Target { return picture.SampleLevel(edge, i.uv, 0); }
float4 psAround(Mid i) : SV_Target {
    float2 q = i.uv * 2.0 - 1.0;
    float3 d = float3(q.x, 1.0 - abs(q.x) - abs(q.y), q.y);
    if (d.y < 0.0) d.xz = (1.0 - abs(q.yx)) * (step(0.0, q.xy) * 2.0 - 1.0);
    d = normalize(d);
    float3 e = float3(dot(rows[0].xyz, d), dot(rows[1].xyz, d), dot(rows[2].xyz, d));
    float3 was = before.SampleLevel(edge, i.uv, 0).rgb;
    float3 usual = lerp(float3(0.10, 0.10, 0.10), float3(0.42, 0.42, 0.42), smoothstep(-0.5, 0.9, d.y));
    // What was never looked at takes the middle colour of the picture there is.
    float3 mean = picture.SampleLevel(edge, float2(0.5, 0.5), 20).rgb;
    if (how.z > 0.5) mean = pow(max(mean, 0.0), 2.2);
    if (how.z > 1.5) mean = float3(0.50, 0.51, 0.53);        // the lamps of our own room
    usual = usual * (0.35 + 1.6 * mean);
    if (how.w > 0.5) was = usual;
    was = lerp(was, usual, how.x * 0.10);
    if (e.z > -0.05) return float4(was, 1);
    float2 p = e.xy / -e.z;
    float2 uv = float2((p.x - window.x) / (window.y - window.x), (window.z - p.y) / (window.z - window.w));
    if (uv.x < 0.02 || uv.y < 0.02 || uv.x > 0.98 || uv.y > 0.98) return float4(was, 1);
    float3 now = picture.SampleLevel(edge, uv, max(0.0, log2(how.y / 14.0))).rgb;
    if (how.z > 0.5) now = pow(max(now, 0.0), 2.2);
    // Bright things light more than a screen can show them.
    now *= 1.0 + 1.5 * saturate(max(now.r, max(now.g, now.b)) * 2.0 - 1.0);
    return float4(lerp(was, now, how.x), 1);
}
)";

} // namespace MirvVrProps
