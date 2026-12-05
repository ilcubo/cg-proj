#version 460
// Particles as small screen-space squares: 6 vertices per particle, position
// pulled from the particle buffer (vec4 per particle, xyz in metres).
layout(std430, set = 0, binding = 0) readonly buffer Positions {
  vec4 positions[];
};

layout(push_constant) uniform Push {
  mat4 view_proj;
  vec2 half_size_ndc;  // half the square's size in NDC units (x, y)
}
pc;

layout(location = 0) out float v_height;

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
}
