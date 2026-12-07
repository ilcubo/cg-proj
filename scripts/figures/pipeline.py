#!/usr/bin/env python3
"""Draw the G-link dispatch order and the viewer handoff as a vector diagram."""

import os
from pathlib import Path
import subprocess

OUTPUT = Path(__file__).resolve().parents[2] / "deliverables" / "figures"

STAGES = (
    ("clear_grid", "Zero grid and bin heads", "grid[], bin_head[]"),
    ("material", "Stress and bin insertion", "pA[], bin_head[],", "bin_next[]"),
    ("p2g", "Gather mass, momentum", "pA[], bin lists → grid[]"),
    ("grid_update", "Velocity, gravity, walls", "grid[] → grid[]"),
    ("g2p", "Gather and advect", "grid[] → px[], pv[],", "pC[], pF[]"),
)
GRID_PASSES = {"clear_grid", "p2g", "grid_update"}

HEADER = """<svg xmlns="http://www.w3.org/2000/svg" width="1120" height="402"
     viewBox="0 0 1120 402" role="img" aria-labelledby="title description">
  <title id="title">G-link simulation pipeline and point rendering</title>
  <desc id="description">Ordered compute stages with their storage buffers.
    Q uses one grid. CK dispatches clear, P2G, and grid update once per staggered
    grid, with one material dispatch and one G2P dispatch. The viewer reads particle
    positions in the vertex stage after the last substep.</desc>
  <defs>
    <marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5"
            markerWidth="7" markerHeight="7" orient="auto">
      <path d="M 0,0 L 10,5 L 0,10 Z" fill="#536b80"/>
    </marker>
  </defs>
  <rect width="1120" height="402" fill="white"/>
  <g font-family="DejaVu Sans, sans-serif" fill="#182b3e">
    <text x="20" y="33" font-size="24" font-weight="bold">Simulation pipeline · G-link</text>
    <text x="20" y="67" font-size="13" font-weight="bold">VULKAN COMPUTE · REPEAT EACH SUBSTEP</text>
    <text x="925" y="67" font-size="13" font-weight="bold">VIEWER · AFTER BATCH</text>
    <text x="20" y="231" font-size="17" fill="#2564aa" font-weight="bold">Q</text>
    <text x="20" y="282" font-size="17" fill="#bc4d16" font-weight="bold">CK</text>
"""

FOOTER = """    <path d="M 890,79 V 311" stroke="#a7b6c5" stroke-dasharray="4 4"/>
    <rect x="919" y="96" width="180" height="202" rx="9"
          fill="#f2f5f8" stroke="#a7b6c5"/>
    <text x="1009" y="136" font-size="17" font-weight="bold" text-anchor="middle">points render</text>
    <text x="1009" y="167" font-size="12" text-anchor="middle">Draw particle impostors</text>
    <text x="1009" y="213" font-size="13" text-anchor="middle">px[] → vertex shader</text>
    <text x="1009" y="237" font-size="13" text-anchor="middle">Color and depth</text>
    <text x="1009" y="322" font-size="12" text-anchor="middle">Compute → vertex barrier</text>
    <text x="20" y="352" font-size="13">Compute synchronization: a global storage-memory barrier precedes each dispatch.</text>
    <text x="20" y="377" font-size="13">Q uses one grid. CK uses staggered grids + and −. Material and G2P each dispatch once.</text>
  </g>
</svg>
"""


def arrow(start, end, y):
    return (
        f'    <path d="M {start},{y} H {end}" fill="none" stroke="#536b80" '
        'stroke-width="1.6" marker-end="url(#arrow)"/>\n'
    )


def main():
    elements = [HEADER]
    for index, (name, operation, *buffers) in enumerate(STAGES):
        x = 55 + index * 166
        center = x + 75
        elements.append(f"""    <rect x="{x}" y="96" width="150" height="104" rx="8"
          fill="#f2f5f8" stroke="#a7b6c5"/>
    <text x="{center}" y="123" text-anchor="middle" font-size="15" font-weight="bold">{name}</text>
    <text x="{center}" y="147" text-anchor="middle" font-size="11">{operation}</text>
""")
        for line, buffer in enumerate(buffers):
            y = 171 + line * 17
            elements.append(
                f'    <text x="{center}" y="{y}" text-anchor="middle" '
                f'font-size="12">{buffer}</text>\n'
            )
        per_grid = name in GRID_PASSES
        q_label = "Grid" if per_grid else "Particles"
        ck_label = "Grid + → Grid −" if per_grid else "Particles"
        for y, fill, stroke, label in (
            (210, "#dfeaf8", "#2564aa", q_label),
            (261, "#fbe5d7", "#bc4d16", ck_label),
        ):
            elements.append(f"""    <rect x="{x}" y="{y}" width="150" height="36" rx="7"
          fill="{fill}" stroke="{stroke}"/>
    <text x="{center}" y="{y + 23}" text-anchor="middle" font-size="13" fill="{stroke}">{label}</text>
""")
            end = 916 if index == len(STAGES) - 1 else x + 164
            elements.append(arrow(x + 151, end, y + 18))

    OUTPUT.mkdir(parents=True, exist_ok=True)
    svg = OUTPUT / "pipeline.svg"
    svg.write_text("".join(elements) + FOOTER, encoding="utf-8")
    environment = {**os.environ, "SOURCE_DATE_EPOCH": "0"}
    for extension in ("pdf", "png"):
        subprocess.run(
            ["rsvg-convert", "--format", extension, "--output",
             str(OUTPUT / f"pipeline.{extension}"), str(svg)],
            check=True,
            env=environment,
        )


if __name__ == "__main__":
    main()
