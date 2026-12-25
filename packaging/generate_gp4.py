#!/usr/bin/env python3
"""Generate a minimal GP4 project for the UniversalScreenRec PS4 app."""
from pathlib import Path
from datetime import datetime, timezone
from xml.sax.saxutils import escape

ROOT = Path(__file__).resolve().parents[1]
PKG = ROOT / "pkg-app"
OUT = ROOT / "packaging" / "UniversalScreenRec.gp4"
CONTENT_ID = "UP9000-USRC00001_00-UNIVERSALSCRNREC"


def main() -> None:
    required = {
        "eboot.bin": PKG / "eboot.bin",
        "sce_sys/param.sfo": PKG / "sce_sys" / "param.sfo",
        "sce_sys/icon0.png": PKG / "sce_sys" / "icon0.png",
    }
    missing = [target for target, source in required.items() if not source.is_file()]
    if missing:
        raise SystemExit("Missing package input(s): " + ", ".join(missing))

    files = "\n".join(
        f'    <file targ_path="{escape(target)}" orig_path="{escape(str(source.resolve()))}" />'
        for target, source in required.items()
    )
    timestamp = datetime.now(timezone.utc).strftime("%Y-%m-%d %H:%M:%S")
    content = f'''<?xml version="1.0" encoding="utf-8" standalone="yes"?>
<psproject fmt="gp4" version="1000">
  <volume>
    <volume_type>pkg_ps4_app</volume_type>
    <volume_id>PS4VOLUME</volume_id>
    <volume_ts>{timestamp}</volume_ts>
    <package content_id="{CONTENT_ID}" passcode="00000000000000000000000000000000" storage_type="digital50" app_type="full" />
    <chunk_info chunk_count="1" scenario_count="1">
      <chunks><chunk id="0" layer_no="0" label="Chunk #0" /></chunks>
      <scenarios><scenario id="0" type="sp" initial_chunk_count="1" label="Scenario #0">0</scenario></scenarios>
    </chunk_info>
  </volume>
  <files img_no="0">
{files}
  </files>
  <rootdir><dir targ_name="sce_sys" /></rootdir>
</psproject>
'''
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(content, encoding="utf-8")
    print(f"Generated {OUT}")


if __name__ == "__main__":
    main()
