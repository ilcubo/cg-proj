"""Run inside qrenderdoc: replays $RDC_FILE and writes its action tree, with
debug-label regions and per-command GPU durations, to $RDC_OUT; then a
per-label total (ms and share of the frame).

  RDC_FILE=frame.rdc RDC_OUT=actions.txt qrenderdoc --python scripts/renderdoc/list_actions.py
"""

import collections
import os

import renderdoc as rd  # provided by qrenderdoc

capture_path = os.environ["RDC_FILE"]
out_path = os.environ.get("RDC_OUT", "actions.txt")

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

    def walk(actions, depth, label):
        for a in actions:
            name = a.GetName(sf)
            is_label = len(a.children) > 0 and not name.startswith("=>")
            ms = durations.get(a.eventId)
            text = "%s%5d %s" % ("  " * depth, a.eventId, name)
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
    frame = sum(totals.values())
    print("\n# per label: regions, GPU ms, share", file=out)
    for name, ms in totals.items():
        print("%-12s %3d %8.4f %5.1f %%" % (name, regions[name], ms,
                                           100.0 * ms / frame), file=out)
    print("%-12s %3s %8.4f" % ("total", "", frame), file=out)
    ctrl.Shutdown()
    cap.Shutdown()
os._exit(0)
