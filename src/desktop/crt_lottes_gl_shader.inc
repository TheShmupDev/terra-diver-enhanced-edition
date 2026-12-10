// Same separated three/five-tap filters and beam footprint as crt_lottes.cpp.
// Pack both horizontal surfaces into one floating-point texture.
static constexpr const char* full_horizontal = R"GLSL(#version 120
uniform sampler2D source;
uniform vec4 dims;
void main() {
    vec2 p = floor(gl_FragCoord.xy);
    bool five = p.y >= dims.y;
    float row = p.y - (five ? dims.y : 0.);
    float at = (p.x + .5) * dims.x / dims.z;
    float cell = floor(at);
    float phase = floor(fract(at) * 128. + .5) / 128.;
    vec3 sum = vec3(0.);
    float weight = 0.;
    for (int i = -2; i <= 2; ++i) {
        if (!five && (i == -2 || i == 2)) continue;
        float d = .5 - phase + float(i);
        float k = exp2(-3. * d * d), col = cell + float(i);
        if (col >= 0. && col < dims.x)
            sum += k * texture2D(source, (vec2(col, row) + .5) / dims.xy).rgb;
        weight += k;
    }
    gl_FragColor = vec4(sum / weight, 1.);
}
)GLSL";

static constexpr const char* full_vertical = R"GLSL(#version 120
uniform sampler2D source;
uniform vec4 dims;
uniform float phase;
uniform float taps;
vec3 line(float x, float y, bool five) {
    if (y < 0. || y >= dims.y) return vec3(0.);
    return texture2D(source, (vec2(x, y + (five ? dims.y : 0.)) + .5) / vec2(dims.z, dims.y * 2.)).rgb;
}
void main() {
    vec2 p = floor(gl_FragCoord.xy);
    float offset = dims.w == 2. * dims.y ? -.25 : 0.;
    vec3 c = vec3(0.);
    for (int k = 0; k < 32; ++k) {
        if (float(k) >= taps) break;
        float at = (p.y + (float(k) + .5) / taps) * dims.y / dims.w + offset;
        float row = clamp(floor(at), 0., dims.y - 1.);
        float dp = .5 - floor(fract(at) * 128. + .5) / 128.;
        vec3 d = vec3(-1.,0.,1.) + dp;
        vec3 v = exp2(-8. * d * d);
        c += line(p.x, row - 1., false) * v.x + line(p.x, row, true) * v.y +
             line(p.x, row + 1., false) * v.z;
    }
    float stripe = mod(p.x + phase, 3.);
    c *= (1.5 - step(vec3(.5), abs(vec3(0.,1.,2.) - stripe))) * 2. / taps;
    c = floor(clamp(c, 0., 1.) * 4096. + .5) / 4096.;
    gl_FragColor = vec4(mix(12.92*c, 1.055*pow(c, vec3(1./2.4))-.055, step(vec3(.0031308),c)), 1.);
}
)GLSL";
