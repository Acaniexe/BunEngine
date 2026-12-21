#version 450

layout(set = 0, binding = 0) uniform Camera {
    mat4 view;
    mat4 projection;
    vec4 lightPos;
    mat4 invViewProj;
    vec4 cameraPos ;
} camera;

layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;

float gridLayer(vec2 p, float scale)
{
    vec2 c = p / scale;
    vec2 d = max(fwidth(c), vec2(1e-5));
    vec2 g = abs(fract(c - 0.5) - 0.5) / d;
    float line = 1.0 - min(min(g.x, g.y), 1.0);
    float fade = clamp(1.0 - max(d.x, d.y) * 4.0, 0.0, 1.0);
    return line * fade;
}

void main()
{
    vec4 n = camera.invViewProj * vec4(ndc, 0.0, 1.0);
    vec4 f = camera.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 nearP = n.xyz / n.w;
    vec3 farP = f.xyz / f.w;
    vec3 dir = farP - nearP;

    float denom = abs(dir.y) > 1e-6 ? dir.y : 1e-6;
    float t = -nearP.y / denom;
    bool valid = t > 0.0 && t < 1.0;
    vec3 pos = nearP + dir * clamp(t, 0.0, 1.0);

    float a = gridLayer(pos.xz, 1.0) * 0.25
            + gridLayer(pos.xz, 10.0) * 0.45
            +gridLayer(pos.xz, 100.0) * 0.65;
    a = min(a, 0.8);

    float dist = length(pos - camera.cameraPos.xyz);
    float facing = abs(dir.y) / length(dir);
    float gridFade = (1.0 - smoothstep(40.0, 95.0, dist)) * smoothstep(0.0, 0.12, facing);
    float axisFade = (1.0 - smoothstep(90.0, 99.0, dist)) * smoothstep(0.0, 0.05, facing);

    float axisX = 1.0 - clamp(abs(pos.z) / (fwidth(pos.z) * 1.2), 0.0, 1.0);
    float axisZ = 1.0 - clamp(abs(pos.x) / (fwidth(pos.x) * 1.2), 0.0, 1.0);

    vec3 col = vec3(0.55);
    float alpha = a * gridFade;
    col = mix(col, vec3(0.95, 0.25, 0.25), axisX);
    alpha = max(alpha, axisX * 0.9 * axisFade);
    col = mix(col, vec3(0.30, 0.55, 1.00), axisZ);
    alpha = max(alpha, axisZ * 0.9 * axisFade);

    if (!valid || alpha < 0.002) discard;

    vec4 clip = camera.projection * camera.view * vec4(pos, 1.0);
    gl_FragDepth = clip.z / clip.w;

    outColor = vec4(col, alpha);
}
