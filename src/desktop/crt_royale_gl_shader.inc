// Fixed CRT Royale fragment passes, derived from crt-royale-reshade
// (GPL-2.0-or-later) and this project's reference D3D11/CPU implementation.
// See licenses/CRT-filters.txt.
R"GLSL(
uniform sampler2D a, b, c, lut, columns, rows;
uniform vec4 dims;  // full width/height, low width/height
uniform vec4 sizes; // source width/height, taps, bloom radius
uniform vec4 shape; // output x/y mod 4, border size/compress
uniform vec4 gain;  // beam center, inverse delta, amplification, contrast
uniform vec3 blend; // diffusion, bloom, extra spill
uniform float scatter[5], bloom[22];
vec3 get(sampler2D t, vec2 p, vec2 dim) {
    return texture2D(t, (clamp(p, vec2(0.), dim - 1.) + .5) / dim).rgb;
}
vec3 low(sampler2D t, vec2 p) {
    vec2 u = (p + shape.xy + .5) * .25 - .5;
    vec2 i = floor(u), f = fract(u);
    vec3 sa = mix(get(t, i, dims.zw), get(t, i + vec2(0.,1.), dims.zw), f.y);
    vec3 sb = mix(get(t, i + vec2(1.,0.), dims.zw), get(t, i + vec2(1.,1.), dims.zw), f.y);
    return mix(sa, sb, f.x);
}
vec4 col(float x) { return texture2D(columns, vec2((x + .5) / dims.x, .5)); }
float beamVal(float sum, float phase) {
    return texture2D(lut, (vec2(sum, phase) + .5) / vec2(766.,65.)).r;
}
vec3 down(vec2 p) {
    return get(a,p,dims.xy) + (get(a,p+vec2(0.,1.),dims.xy)+get(a,p+vec2(0.,2.),dims.xy))*2. +
           get(a,p+vec2(0.,3.),dims.xy);
}
void main() {
    vec2 p = floor(gl_FragCoord.xy);
#if PASS == 0
    vec4 x = col(p.x);
    vec3 beam = vec3(0.);
    for (int k = 0; k < 32; ++k) {
        if (float(k) >= sizes.z) break;
        vec2 tap = texture2D(rows, (vec2(float(k),p.y)+.5)/vec2(sizes.z,dims.y)).rg;
        vec3 rgb = floor((get(a,vec2(x.r,tap.r),sizes.xy)+get(a,vec2(x.g,tap.r),sizes.xy)+
                          get(a,vec2(x.b,tap.r),sizes.xy))*255.+.5);
        beam += vec3(beamVal(rgb.r,tap.g), beamVal(rgb.g,tap.g), beamVal(rgb.b,tap.g))/sizes.z;
    }
    gl_FragColor=vec4(beam,1.);
#elif PASS == 1
    vec2 t = p * 4. - shape.xy;
    vec3 area = (down(t) + down(t + vec2(3.,0.)) + (down(t+vec2(1.,0.))+down(t+vec2(2.,0.)))*2.)/36.;
    gl_FragColor=vec4(area,1.);
#elif PASS == 2 || PASS == 3
    vec3 s = get(a,p,dims.zw)*scatter[0];
    for (int k=1;k<=4;++k) {
#if PASS == 2
        vec2 d=vec2(0.,float(k));
#else
        vec2 d=vec2(float(k),0.);
#endif
        s += (get(a,p-d,dims.zw)+get(a,p+d,dims.zw))*scatter[k];
    }
    gl_FragColor=vec4(s,1.);
#elif PASS == 4
    vec3 beam=get(b,p,dims.xy)*(col(p.x).a*gain.z), area=low(a,p)*gain.w;
    vec3 excess=beam+max(vec3(0.),area-beam*gain.x)-1.;
    vec3 spill=clamp(excess*gain.y,vec3(0.),beam);
    vec3 glow=blend.y*beam+blend.z*spill;
    gl_FragData[0]=vec4(glow,1.);
    gl_FragData[1]=vec4(beam-glow,1.);
#elif PASS == 5 || PASS == 6
    vec3 blurred=get(a,p,dims.xy)*bloom[0];
    for (int k=1;k<=21;++k) {
        if (float(k)>sizes.w) break;
#if PASS == 5
        vec2 d=vec2(float(k),0.);
#else
        vec2 d=vec2(0.,float(k));
#endif
        blurred += (get(a,p-d,dims.xy)+get(a,p+d,dims.xy))*bloom[k];
    }
#if PASS == 5
    gl_FragColor=vec4(blurred,1.);
#else
    vec3 rgb=mix(get(b,p,dims.xy)+blurred,low(c,p)*gain.w,blend.x);
    vec2 uv=(p+.5)/dims.xy;
    vec2 edge=max(vec2(0.),1.-min(uv,1.-uv)*normalize(dims.xy)/shape.z);
    if (edge.x>0. || edge.y>0.) {
        float t=max(0.,1.-length(edge));
        rgb *= min(1.,shape.w*t*t);
    }
    rgb=floor(clamp(rgb,0.,1.)*4096.+.5)/4096.;
    gl_FragColor=vec4(mix(rgb*4.5,1.099*pow(rgb,vec3(.45))-.099,step(vec3(.018),rgb)),1.);
#endif
#endif
}
)GLSL"
