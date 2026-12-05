#version 460
// 12-edge axis-aligned wireframe box (24 vertices, LINE_LIST topology).
layout(push_constant) uniform Push {
  mat4 view_proj;
  vec4 box_lo;
  vec4 box_hi;
}
pc;

const uint kEdges[24] = uint[](0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u,  // X edges
                               0u, 2u, 1u, 3u, 4u, 6u, 5u, 7u,  // Y edges
                               0u, 4u, 1u, 5u, 2u, 6u, 3u, 7u   // Z edges
);

void main() {
  const uint c = kEdges[uint(gl_VertexIndex)];
  const vec3 t =
      vec3(float(c & 1u), float((c >> 1u) & 1u), float((c >> 2u) & 1u));
  const vec3 pos = mix(pc.box_lo.xyz, pc.box_hi.xyz, t);
  gl_Position = pc.view_proj * vec4(pos, 1.0);
}
