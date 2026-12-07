"""Run inside qrenderdoc: triggers one capture of a program started with
`renderdoccmd capture`. Writes the capture path to $RDC_LOG.

  qrenderdoc --python scripts/renderdoc/trigger_capture.py

See scripts/renderdoc/capture.sh.
"""

import os
import time

import renderdoc as rd  # provided by qrenderdoc

log_path = os.environ.get("RDC_LOG", "renderdoc-capture.log")
delay_s = float(os.environ.get("RDC_DELAY_S", "2"))

with open(log_path, "w", encoding="utf-8") as log:
    ident = rd.EnumerateRemoteTargets("", 0)
    if ident == 0:
        print("error: no program running under renderdoccmd", file=log)
        os._exit(1)
    control = rd.CreateTargetControl("", ident, "ckmpm-capture", True)
    print("target", control.GetTarget(), "ident", ident, file=log, flush=True)
    time.sleep(delay_s)
    control.TriggerCapture(1)
    start = time.time()
    code = 1
    while time.time() - start < 60:
        msg = control.ReceiveMessage(None)
        if msg.type == rd.TargetControlMessageType.NewCapture:
            print("capture", msg.newCapture.path, "frame",
                  msg.newCapture.frameNumber, file=log, flush=True)
            code = 0
            break
        if msg.type == rd.TargetControlMessageType.Disconnected:
            print("error: target disconnected", file=log, flush=True)
            break
    control.Shutdown()
# qrenderdoc keeps running after a --python script; leave without the UI.
os._exit(code)
