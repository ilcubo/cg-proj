"""Run inside qrenderdoc: replays $RDC_FILE and writes to $RDC_OUT
- its action tree: debug-label regions, dispatches and draws with their
  workgroup counts and replayed GPU time, and every pipeline barrier in place
  (source stage/access -> destination stage/access);
- a count of each distinct barrier;
- the replayed GPU time per label (structure check only: replay times each
  command in isolation, so use ckmpm's timestamp queries for performance).

No display needed:
  RDC_FILE=capture.rdc RDC_OUT=actions.txt QT_QPA_PLATFORM=offscreen \
    qrenderdoc --python scripts/renderdoc/list_actions.py
(Windows PowerShell: set $env:RDC_FILE, $env:RDC_OUT, $env:QT_QPA_PLATFORM,
then run qrenderdoc.exe --python ...). Tested with RenderDoc 1.46.
"""

import collections
import os

import renderdoc as rd  # provided by qrenderdoc

capture_path = os.environ["RDC_FILE"]
out_path = os.environ.get("RDC_OUT", "actions.txt")


def short(flags):
    """VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | ... -> COMPUTE_SHADER|..."""
    text = flags.AsString() if flags is not None else ""
    if not text or text == "0":
        return "NONE"
    parts = [p.strip() for p in text.split("|")]
    for prefix in ("VK_PIPELINE_STAGE_2_", "VK_ACCESS_2_"):
        parts = [p[len(prefix):] if p.startswith(prefix) else p for p in parts]
    return "|".join(p[:-4] if p.endswith("_BIT") else p for p in parts)


def barrier_text(chunk):
    """One line per barrier in a vkCmdPipelineBarrier2 chunk."""
    info = chunk.FindChild("DependencyInfo") or chunk.GetChild(1)
    lines = []
    for kind, label in (("pMemoryBarriers", "memory"),
                        ("pBufferMemoryBarriers", "buffer"),
                        ("pImageMemoryBarriers", "image")):
        arr = info.FindChild(kind)
        if arr is None:
            continue
        for i in range(arr.NumChildren()):
            b = arr.GetChild(i)
            lines.append("%s %s/%s -> %s/%s" % (
                label, short(b.FindChild("srcStageMask")),
                short(b.FindChild("srcAccessMask")),
                short(b.FindChild("dstStageMask")),
                short(b.FindChild("dstAccessMask"))))
    return lines


with open(out_path, "w", encoding="utf-8") as out:
    cap = rd.OpenCaptureFile()
    if cap.OpenFile(capture_path, "", None) != rd.ResultCode.Succeeded:
        print("error: cannot open", capture_path, file=out)
        os._exit(1)
    result, ctrl = cap.OpenCapture(rd.ReplayOptions(), None)
    if result != rd.ResultCode.Succeeded:
        print("error: cannot replay", capture_path, result, file=out)
        os._exit(1)
    durations = {}
    if rd.GPUCounter.EventGPUDuration in ctrl.EnumerateCounters():
        for r in ctrl.FetchCounters([rd.GPUCounter.EventGPUDuration]):
            durations[r.eventId] = r.value.d * 1000.0  # ms
    sf = ctrl.GetStructuredFile()
    totals = collections.defaultdict(float)
    regions = collections.Counter()
    barriers = collections.Counter()

    def walk(actions, depth, label):
        for a in actions:
            pad = "  " * depth
            for ev in a.events:
                chunk = sf.chunks[ev.chunkIndex]
                if chunk.name == "vkCmdPipelineBarrier2":
                    for line in barrier_text(chunk):
                        barriers[line] += 1
                        print("%s%5d   barrier: %s" % (pad, ev.eventId, line),
                              file=out)
            name = a.GetName(sf)
            is_label = len(a.children) > 0 and not name.startswith("=>")
            ms = durations.get(a.eventId)
            text = "%s%5d %s" % (pad, a.eventId, name)
            if a.flags & rd.ActionFlags.Dispatch:
                text += "  groups=%s" % (tuple(a.dispatchDimension),)
            if ms is not None:
                text += "  %.4f ms" % ms
                if label:
                    totals[label] += ms
            print(text, file=out)
            if is_label:
                regions[name] += 1
            walk(a.children, depth + 1, name if is_label else label)

    walk(ctrl.GetRootActions(), 0, None)

    print("\n# barriers: count, source stage/access -> destination stage/access",
          file=out)
    for line, n in barriers.most_common():
        print("%5d  %s" % (n, line), file=out)

    frame = sum(totals.values())
    print("\n# per label (replayed, structure only): regions, GPU ms, share",
          file=out)
    for name, ms in totals.items():
        print("%-12s %3d %8.4f %5.1f %%" % (name, regions[name], ms,
                                           100.0 * ms / frame if frame else 0.0),
              file=out)
    print("%-12s %3s %8.4f" % ("total", "", frame), file=out)
    ctrl.Shutdown()
    cap.Shutdown()
os._exit(0)
