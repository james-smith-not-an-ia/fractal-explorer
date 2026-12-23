// The parameters of a frame: the same block as fractal::GpuFrame (src/core/Scene.cppm). Vectors of four only, so that
// std140 lays them out as the C++ structure is.
layout(std140, set = 0, binding = 0) uniform Frame {
    vec4 size;         // width and height drawn, and their inverses
    vec4 window;       // width and height of the window, drawn scale, seconds
    ivec4 mode;        // kind, iterations, sample index, flags
    vec4 view;         // centre, half height, aspect
    uvec4 centreBits;  // the centre as two doubles
    uvec4 scaleBits;   // the half height as a double, reference length, precision
    vec4 shape;        // power, c, p
    vec4 shape2;       // scale, fold, two angles
    vec4 extra;        // c3, c4, twist, relaxation
    vec4 colour;       // density, offset, interior, bailout
    vec4 eye;          // position, tan(fov / 2)
    vec4 right;        // axis, aperture
    vec4 up;           // axis, focus distance
    vec4 forward;      // axis, detail
    vec4 light;        // direction, occlusion
    vec4 air;          // fog, glow, shadows
} frame;

// The rows of the image this dispatch draws, and whether it replaces the image or refines it.
layout(push_constant) uniform Band {
    int firstRow;
    int endRow;
    int replace;
    int unused;
} band;

layout(set = 0, binding = 1, rgba16f) uniform image2D target;
layout(set = 0, binding = 2) uniform sampler2D palette;

const int FLAG_SMOOTH = 1;
const int FLAG_JULIA = 2;
const float TAU = 6.283185307179586;

// The place of sample n within its pixel, in [-0.5, 0.5): the R2 sequence, whose first point is the centre.
vec2 jitter(int n) {
    return n == 0 ? vec2(0.0) : fract(vec2(0.7548776662466927, 0.5698402909980532) * float(n)) - 0.5;
}

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// The palette is a loop of sRGB colours; the image is accumulated in linear light.
vec3 paletteAt(float t) {
    const vec3 srgb = textureLod(palette, vec2(t, 0.5), 0.0).rgb;
    return pow(srgb, vec3(2.2));
}

// Averages this sample with those before it.
void store(ivec2 pixel, vec3 colour) {
    if (band.replace == 0 && frame.mode.z > 0) {
        const vec3 before = imageLoad(target, pixel).rgb;
        colour = mix(before, colour, 1.0 / float(frame.mode.z + 1));
    }
    imageStore(target, pixel, vec4(colour, 1.0));
}
