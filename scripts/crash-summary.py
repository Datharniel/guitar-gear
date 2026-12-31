"""The useful part of an Apple crash report (.ips): the reason and the crashed thread."""
import json
import sys

text = open(sys.argv[1], encoding="utf-8").read()
report = json.loads(text[text.index("\n") + 1:])
print("Exception:", report.get("exception"), report.get("termination"))
print("Messages:", report.get("asi"))
images = report.get("usedImages", [])
for name, frames in (("last exception", report.get("lastExceptionBacktrace")),
                     ("crashed thread", next((t["frames"] for t in report["threads"] if t.get("triggered")), None))):
    print(f"-- {name}")
    for f in (frames or [])[:40]:
        print("  ", images[f["imageIndex"]].get("name"), f.get("symbol", hex(f["imageOffset"])), f.get("sourceFile", ""), f.get("sourceLine", ""))
