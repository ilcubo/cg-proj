#version 460
// Domain-wall wireframe colour, computed in linear space and encoded to sRGB
// for the UNORM swapchain (docs/methods/rendering.md, option 2).
layout(location = 0) in float v_bright;
layout(location = 0) out vec4 out_color;

vec3 linear_to_srgb(vec3 c) {
  const vec3 lo = c * 12.92;
  const vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
  return mix(hi, lo, lessThanEqual(c, vec3(0.0031308)));
}

void main() {
  out_color =
      vec4(linear_to_srgb(clamp(vec3(0.28, 0.32, 0.38) * v_bright, 0.0, 1.0)),
           1.0);
}
