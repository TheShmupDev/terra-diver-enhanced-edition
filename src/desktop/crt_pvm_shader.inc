// PVM preset derived from EasyMode's CRT Aperture (GPL). See licenses/CRT-filters.txt.
// One fragment/compute pass. Both APIs supply raw gamma-encoded nearest samples,
// the source and output sizes, and the physical grille phase.
R"PVM(
vec3 glowWeights(float d) {
    vec3 a = (vec3(-1., 0., 1.) - d) * 2.;
    vec3 w = exp2(-a * a);
    return w / (w.x + w.y + w.z);
}
vec3 glowRow(vec3 a, vec3 b, vec3 c, vec3 w) {
    return a*w.x + b*w.y + c*w.z;
}
// The two outer Lanczos taps repeat their nearest inner tap. At 3x
// sharpness the inner pair also coincide over the middle of each cell.
float neighbour(float dist, float sharpness) {
    float t = max(0., .5 - (.5 - abs(dist)) * sharpness);
    vec4 x = max(abs(vec4(1., 0., -1., -2.) + t) * 3.141592654, 1e-5);
    vec4 w = sin(x) * sin(.5*x) / (x*x);
    return (w.z + w.w) / (w.x + w.y + w.z + w.w);
}
vec3 pvmColor(vec2 p, vec4 size, float phase) {
    float scale = max(1., floor(size.w / size.y));
    vec2 pos = (p + .5) * size.xy / size.zw;
    if (mod(scale, 2.) == 0.) pos.y -= .5 / scale;
    // Stabilise the scanline boundary at exact even multiples.
    pos.y = max(pos.y, floor(pos.y + .00003));
    vec2 base = floor(pos), d = pos - base - .5;
    vec3 wx = glowWeights(d.x), wy = glowWeights(d.y);
    vec3 left = readPixel(base + vec2(-1.,0.), size.xy);
    vec3 mid = readPixel(base, size.xy);
    vec3 right = readPixel(base + vec2(1.,0.), size.xy);
    vec3 glow = glowRow(left, mid, right, wx) * wy.y;
    glow += glowRow(readPixel(base + vec2(-1.,-1.), size.xy),
                    readPixel(base + vec2(0.,-1.), size.xy),
                    readPixel(base + vec2(1.,-1.), size.xy), wx) * wy.x;
    glow += glowRow(readPixel(base + vec2(-1.,1.), size.xy),
                    readPixel(base + vec2(0.,1.), size.xy),
                    readPixel(base + vec2(1.,1.), size.xy), wx) * wy.z;
    vec3 delta = (d.x < 0. ? left : right) - mid;
    vec3 soft = max(mid + delta * neighbour(d.x, 1.), 0.);
    vec3 sharp = max(mid + delta * neighbour(d.x, 3.), 0.);
    vec3 beam = .5 + pow(soft, vec3(.4,.4,.4));
    vec3 t = clamp(1. - abs(d.y * 2.) / beam, 0., 1.);
    vec3 color = sqrt(soft * sharp) * (t*t*(3.-2.*t)) / beam;
    glow = clamp(glow - color, 0., 1.);
    color += .055 * glow * glow;
    float stripe = floor(mod(p.x + phase, 3.) + .5);
    color *= vec3(stripe == 0. ? 1.2 : .9, stripe == 1. ? 1.2 : .9, stripe == 2. ? 1.2 : .9);
    return pow((color + .025 * glow) * 1.5, vec3(1./2.4,1./2.4,1./2.4));
}
)PVM"
