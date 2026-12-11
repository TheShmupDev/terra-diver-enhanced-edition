    static constexpr const char* pvm_fragment = R"GLSL(#version 120
uniform sampler2D source;
uniform vec4 dims;
uniform float phase;
vec3 readPixel(vec2 pos, vec2 size) {
    return pow(texture2D(source, (pos + .5) / size).rgb, vec3(2.4));
}
)GLSL"
#include "crt_pvm_shader.inc"
R"GLSL(
void main() {
    gl_FragColor = vec4(pvmColor(floor(gl_FragCoord.xy), dims, phase), 1.);
}
)GLSL";
