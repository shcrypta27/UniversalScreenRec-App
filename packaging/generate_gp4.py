import os

def main():
    pkg_dir = os.path.abspath("pkg-app")
    gp4_path = os.path.join("packaging", "UniversalScreenRec.gp4")

    eboot_path = os.path.join(pkg_dir, "eboot.bin")
    sfo_path = os.path.join(pkg_dir, "sce_sys", "param.sfo")
    icon_path = os.path.join(pkg_dir, "sce_sys", "icon0.png")

    files_xml = []
    if os.path.exists(eboot_path):
        files_xml.append(f'    <file targ_path="eboot.bin" orig_path="{eboot_path}" />')
    if os.path.exists(sfo_path):
        files_xml.append(f'    <file targ_path="sce_sys/param.sfo" orig_path="{sfo_path}" />')
    if os.path.exists(icon_path):
        files_xml.append(f'    <file targ_path="sce_sys/icon0.png" orig_path="{icon_path}" />')

    files_block = "\n".join(files_xml)

    gp4_content = f'''<?xml version="1.0" encoding="utf-8" standalone="yes"?>
<psproject fmt="gp4" version="1000">
  <volume>
    <volume_type>pkg_ps4_app</volume_type>
    <volume_id>PS4VOLUME</volume_id>
    <volume_ts>2026-01-01 00:00:00</volume_ts>
    <package content_id="UP9000-USRC00001_00-UNIVERSALSCRNREC" passcode="00000000000000000000000000000000" storage_type="digital50" app_type="full" />
    <chunk_info chunk_count="1" scenario_count="1">
      <chunks>
        <chunk id="0" layer_no="0" label="Chunk #0" />
      </chunks>
      <scenarios default_id="0">
        <scenario id="0" type="sp" initial_chunk_count="1" label="Scenario #0">0</scenario>
      </scenarios>
    </chunk_info>
  </volume>
  <files img_no="0">
{files_block}
  </files>
  <rootdir>
    <dir targ_name="sce_sys" />
  </rootdir>
</psproject>
'''

    with open(gp4_path, "w", encoding="utf-8") as f:
        f.write(gp4_content)
    print(f"Gegenereerd: {gp4_path}")

if __name__ == "__main__":
    main()
