#version 450
// The image the window shows: the fractal, under each panel of the page the same fractal blurred and bent as thick glass
// would, and over both the page itself, which is transparent wherever it draws nothing.
layout(set = 0, binding = 0) uniform sampler2D refined;  // the image being refined, at the size of the window
layout(set = 0, binding = 1) uniform sampler2D draft;    // the image drawn while something moves, smaller
layout(set = 0, binding = 2) uniform sampler2D blurred;
layout(set = 0, binding = 3) uniform sampler2D page;     // premultiplied sRGB, as the browser paints it
layout(std140, set = 0, binding = 4) uniform Compose {
    vec4 window;       // size in pixels and its inverse
    vec4 source;       // the part of the draft that holds an image; rows of `refined` that are drawn; 1 when the page is shown
    vec4 counts;       // panels, pixels per CSS pixel, seconds, 1 while the refined image is not complete
    vec4 pageSize;     // of the page's texture, in pixels
    vec4 panels[48];   // per panel: rectangle; radius, blur, tint, edge; tint colour
} compose;
layout(location = 0) out vec4 result;

float roundedBox(vec2 from, vec2 halfSize, float radius) {
    const vec2 q = abs(from) - halfSize + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

vec3 encode(vec3 linear) { return pow(clamp(linear, 0.0, 1.0), vec3(1.0 / 2.2)); }

void main() {
    const vec2 at = gl_FragCoord.xy;
    const vec2 uv = at * compose.window.zw;
    // The draft fills a part of its image: the filter must not reach the texels beyond, left by a larger one.
    const vec2 inDraft = min(uv * compose.source.xy, compose.source.xy - 0.5 / vec2(textureSize(draft, 0)));
    vec3 scene = at.y < compose.source.z ? textureLod(refined, uv, 0.0).rgb : textureLod(draft, inDraft, 0.0).rgb;
    vec3 colour = encode(scene);

    const float ratio = compose.counts.y;
    const int panels = int(compose.counts.x);
    for (int i = 0; i < panels; ++i) {
        const vec4 rect = compose.panels[i * 3] * ratio, shape = compose.panels[i * 3 + 1], tint = compose.panels[i * 3 + 2];
        const vec2 halfSize = rect.zw * 0.5, centre = rect.xy + halfSize, from = at - centre;
        const float radius = min(shape.x * ratio, min(halfSize.x, halfSize.y));
        const float distance_ = roundedBox(from, halfSize, radius);
        // The shadow a panel casts on the scene around it.
        if (distance_ < 80.0 * ratio) colour *= 1.0 - 0.34 * shape.w * exp(-max(distance_, 0.0) * 0.05 / ratio);
        if (distance_ > 0.5) continue;
        // Near its edge the glass is a lens: what is behind is pulled towards the middle.
        const float edge = clamp(1.0 + distance_ / (22.0 * ratio), 0.0, 1.0);
        const vec2 bent = at - normalize(from + 1.0e-4) * edge * edge * edge * 16.0 * ratio * shape.y;
        vec3 behind = encode(textureLod(blurred, bent * compose.window.zw, 0.0).rgb);
        behind = mix(encode(scene), behind, clamp(shape.y, 0.0, 1.0));
        behind = mix(vec3(dot(behind, vec3(0.299, 0.587, 0.114))), behind, 1.22);
        vec3 glass = mix(behind, tint.rgb, tint.a * shape.z) + 0.03 * (1.0 - uv.y);
        // A rim that catches the light from the upper left.
        const float rim = smoothstep(2.2 * ratio, 0.0, -distance_);
        const float lit = clamp(0.5 - 0.9 * dot(normalize(from + 1.0e-4), normalize(vec2(0.5, 0.86))), 0.0, 1.0);
        glass += rim * (0.04 + 0.3 * lit);
        colour = mix(colour, glass, clamp(0.5 - distance_, 0.0, 1.0) * shape.w);
    }
    colour += (hash(at + compose.counts.z) - 0.5) / 255.0;

    // The page over it. An image of another size than the window's is shown unscaled, from the top left.
    if (compose.source.w > 0.5 && at.x < compose.pageSize.x && at.y < compose.pageSize.y) {
        const vec4 ui = texelFetch(page, ivec2(at), 0);
        colour = ui.rgb + colour * (1.0 - ui.a);
    }
    result = vec4(colour, 1.0);
}
