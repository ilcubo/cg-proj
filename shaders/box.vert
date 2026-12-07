#version 460
// 12-edge axis-aligned wireframe box (24 vertices, LINE_LIST topology) plus an
// optional 8x8 floor grid on y = box_lo.y (28 extra vertices = 52 total).
layout(push_constant) uniform Push {
  mat4 view_proj;
  vec4 box_lo;  // .w > 0.5 draws grounded floor grid + emphasized bottom edges
  vec4 box_hi;
}
pc;

layout(location = 0) out float v_bright;

const uint kEdges[24] = uint[](0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u,  // X edges
                               0u, 2u, 1u, 3u, 4u, 6u, 5u, 7u,  // Y edges
                               0u, 4u, 1u, 5u, 2u, 6u, 3u, 7u   // Z edges
);

void main() {
  const uint idx = uint(gl_VertexIndex);
  vec3 t = vec3(0.0);
  float bright = 1.0;
  if (idx < 24u) {
    const uint c = kEdges[idx];
    t = vec3(float(c & 1u), float((c >> 1u) & 1u), float((c >> 2u) & 1u));
    if (pc.box_lo.w > 0.5) {
      const uint pair = idx / 2u;
      const uint a = kEdges[2u * pair];
      const uint b = kEdges[(2u * pair) + 1u];
      const bool on_floor = ((a & 2u) == 0u) && ((b & 2u) == 0u);
      bright = on_floor ? 1.15 : 0.72;
    }
  } else {
    // 14 interior floor lines (7 parallel to Z, 7 parallel to X) on y = 0.
    const uint line_idx = (idx - 24u) / 2u;
    const float end_t = float(idx & 1u);
    if (line_idx < 7u) {
      t = vec3(float(line_idx + 1u) / 8.0, 0.0, end_t);
    } else {
      t = vec3(end_t, 0.0, float(line_idx - 6u) / 8.0);
    }
    bright = 0.42;
  }
  const vec3 pos = mix(pc.box_lo.xyz, pc.box_hi.xyz, t);
  gl_Position = pc.view_proj * vec4(pos, 1.0);
  v_bright = bright;
}
