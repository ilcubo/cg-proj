#version 460
// Flat colour by height, computed in linear space and encoded to sRGB here:
// the swapchain is UNORM (docs/methods/rendering.md, option 2; opaque output).
layout(location = 0) in float v_height;
layout(location = 0) out vec4 out_color;

vec3 linear_to_srgb(vec3 c) {
  const vec3 lo = c * 12.92;
  const vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
  return mix(hi, lo, lessThanEqual(c, vec3(0.0031308)));
}

void main() {
  const float t = clamp(v_height, 0.0, 1.0);
  const vec3 linear = mix(vec3(0.05, 0.25, 0.80), vec3(0.95, 0.45, 0.10), t);
  out_color = vec4(linear_to_srgb(linear), 1.0);
}
