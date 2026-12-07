#version 460
// Particles as screen-space quads (squares or shaded sphere impostors):
// 6 vertices per particle, position pulled from the particle buffer (vec4 per
// particle, xyz in metres).
layout(std430, set = 0, binding = 0) readonly buffer Positions {
  vec4 positions[];
};

layout(push_constant) uniform Push {
  mat4 view_proj;
  vec4 color_lo;  // linear RGB at bottom; .a > 0.5 enables shaded sphere disc
  vec4 color_hi;  // linear RGB at top
  vec2 half_size_ndc;  // half the quad's size in NDC units (x, y)
  vec2 pad;
}
pc;

layout(location = 0) out float v_height;
layout(location = 1) out vec2 v_uv;

const vec2 kCorners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1),
                                vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

void main() {
  const uint particle = uint(gl_VertexIndex) / 6u;
  const vec2 corner = kCorners[uint(gl_VertexIndex) % 6u];
  const vec3 x = positions[particle].xyz;
  vec4 clip = pc.view_proj * vec4(x, 1.0);
  clip.xy += corner * pc.half_size_ndc * clip.w;
  gl_Position = clip;
  v_height = x.y;
  v_uv = corner;
}
