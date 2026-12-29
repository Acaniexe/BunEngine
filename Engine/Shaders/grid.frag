#version 450

layout(set = 0, binding = 0) uniform Camera {
    mat4 view;
    mat4 projection;
    vec4 lightPos;
    mat4 invViewProj;
    vec4 cameraPos;
} camera;

layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;

vec2 gridLines(vec2 p, float scale)
{
    vec2 c = p / scale;
    vec2 d = max(fwidth(c), vec2(1e-5));
    vec2 g = abs(fract(c - 0.5) - 0.5) / d;
    vec2 line = 1.0 - min(g, vec2(1.0));
    float fade = clamp(1.0 - max(d.x, d.y) * 4.0, 0.0, 1.0);
    return line * fade;
}

float lineMask(float distToLine, float pixelSize, float halfWidth)
{
    return clamp(halfWidth + 0.5 - distToLine / pixelSize, 0.0, 1.0);
}

void main()
{
    vec4 n = camera.invViewProj * vec4(ndc, 0.0, 1.0);
    vec4 f = camera.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 nearP = n.xyz / n.w;
    vec3 farP  = f.xyz / f.w;
    vec3 dir   = farP - nearP;

    float denom = abs(dir.y) > 1e-6 ? dir.y : 1e-6;
    float t = -nearP.y / denom;
    bool valid = t > 0.0 && t < 1.0;
    vec3 pos = nearP + dir * clamp(t, 0.0, 1.0);

    vec2 l = gridLines(pos.xz, 1.0)   * 0.25
           + gridLines(pos.xz, 10.0)  * 0.45
           + gridLines(pos.xz, 100.0) * 0.65;
    l = min(l, vec2(0.8));
    float a = max(l.x, l.y);

    float dist     = length(pos - camera.cameraPos.xyz);
    float facing   = abs(dir.y) / length(dir);
    float gridFade = (1.0 - smoothstep(40.0, 95.0, dist)) * smoothstep(0.0, 0.12, facing);
    float axisFade = (1.0 - smoothstep(90.0, 99.0, dist)) * smoothstep(0.0, 0.05, facing);

    float axisX = lineMask(abs(pos.z), fwidth(pos.z), 1.5);
    float axisZ = lineMask(abs(pos.x), fwidth(pos.x), 1.5);

    vec3 redLight = vec3(1.00, 0.10, 0.10);
    vec3 redDark = vec3(0.12, 0.00, 0.00);
    vec3 blueLight = vec3(0.15, 0.41, 1.00);
    vec3 blueDark = vec3(0.00, 0.05, 0.35);

    vec3 col = vec3(0.55);
    float alpha = a * gridFade;

    col = mix(col, mix(redDark, redLight, step(0.0, pos.x)), axisX);
    alpha = max(alpha, axisX * 1.0 * axisFade);
    col = mix(col, mix(blueDark, blueLight, step(0.0, pos.z)), axisZ);
    alpha = max(alpha, axisZ * 1.0 * axisFade);

    float follow = smoothstep(60.0, 100.0, length(camera.cameraPos.xyz));
    float fs = camera.cameraPos.y > 50.0 ? 100.0 : 10.0;
    vec2 snap = floor(camera.cameraPos.xz / fs + 0.5) * fs;

    float lineX = lineMask(abs(pos.z - snap.y), fwidth(pos.z), 1.5);
    float lineZ = lineMask(abs(pos.x - snap.x), fwidth(pos.x), 1.5);

    col = mix(col, mix(redDark, redLight, step(snap.x, pos.x)), lineX * follow);
    alpha = max(alpha, lineX * follow * 1.0 * axisFade);
    col = mix(col, mix(blueDark, blueLight, step(snap.y, pos.z)), lineZ * follow);
    alpha = max(alpha, lineZ * follow * 1.0 * axisFade);

    if (!valid || alpha < 0.002) discard;

    vec4 clip = camera.projection * camera.view * vec4(pos, 1.0);
    gl_FragDepth = clip.z / clip.w;

    outColor = vec4(col, alpha);
}