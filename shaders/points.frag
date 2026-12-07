#version 460
// Particle shading, computed in linear space and encoded to sRGB here:
// the swapchain is UNORM (docs/methods/rendering.md, option 2; opaque output).
layout(push_constant) uniform Push {
  mat4 view_proj;
  vec4 color_lo;  // linear RGB at bottom; .a > 0.5 enables shaded sphere disc
  vec4 color_hi;  // linear RGB at top
  vec2 half_size_ndc;
  vec2 pad;
}
pc;

layout(location = 0) in float v_height;
layout(location = 1) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

vec3 linear_to_srgb(vec3 c) {
  const vec3 lo = c * 12.92;
  const vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
  return mix(hi, lo, lessThanEqual(c, vec3(0.0031308)));
}

void main() {
  const float t = clamp(v_height, 0.0, 1.0);
  const vec3 base = mix(pc.color_lo.rgb, pc.color_hi.rgb, t);
  vec3 linear = base;
  float alpha = 1.0;
  if (pc.color_lo.a > 0.5) {
    const float r2 = dot(v_uv, v_uv);
    // Binary disc mask via pipeline blend (no `discard` -> no Vulkan 1.3
    // shaderDemoteToHelperInvocation requirement, and zero partial-alpha sRGB blend).
    if (r2 > 1.0) {
      alpha = 0.0;
    } else {
      // v_uv.y follows Vulkan clip space (downward), so invert Y for light-up.
      const vec3 n = vec3(v_uv.x, -v_uv.y, sqrt(max(0.0, 1.0 - r2)));
      const float diff = max(dot(n, normalize(vec3(0.42, 0.78, 0.46))), 0.0);
      const float rim = 0.06 * pow(1.0 - n.z, 2.0);
      linear = clamp(base * (0.38 + 0.62 * diff) + vec3(rim), 0.0, 1.0);
    }
  }
  out_color = vec4(linear_to_srgb(linear), alpha);
}
