import os
import struct

def build_sfo(entries):
    entries.sort(key=lambda x: x[0])
    count = len(entries)
    header_size = 20
    index_table_size = count * 16

    key_table = bytearray()
    data_table = bytearray()
    index_entries = []

    for key, fmt, max_len, val in entries:
        key_offset = len(key_table)
        key_table.extend(key.encode("utf-8") + b"\x00")

        data_offset = len(data_table)
        if fmt == 0x0204:  # UTF-8 string
            raw = val.encode("utf-8") + b"\x00"
            used_len = len(raw)
            padded = raw.ljust(max_len, b"\x00")
            data_table.extend(padded)
        elif fmt == 0x0404:  # uint32
            used_len = 4
            max_len = 4
            data_table.extend(struct.pack("<I", val))

        index_entries.append((key_offset, fmt, used_len, max_len, data_offset))

    while len(key_table) % 4 != 0:
        key_table.append(0)

    key_table_offset = header_size + index_table_size
    data_table_offset = key_table_offset + len(key_table)

    out = bytearray()
    out.extend(struct.pack("<IIIII", 0x46535000, 0x00000101, key_table_offset, data_table_offset, count))

    for idx in index_entries:
        out.extend(struct.pack("<HHIII", *idx))

    out.extend(key_table)
    out.extend(data_table)
    return bytes(out)

def main():
    sfo_entries = [
        ("APP_TYPE", 0x0404, 4, 1),
        ("APP_VER", 0x0204, 8, "01.00"),
        ("ATTRIBUTE", 0x0404, 4, 0),
        ("CATEGORY", 0x0204, 4, "gd"),
        ("CONTENT_ID", 0x0204, 48, "UP9000-USRC00001_00-UNIVERSALSCRNREC"),
        ("DOWNLOAD_DATA_SIZE", 0x0404, 4, 0),
        ("SYSTEM_VER", 0x0404, 4, 0x05050000),
        ("TITLE", 0x0204, 128, "UniversalScreenRec"),
        ("TITLE_ID", 0x0204, 12, "USRC00001"),
        ("VERSION", 0x0204, 8, "01.00"),
    ]

    out_path = os.path.join("pkg-app", "sce_sys", "param.sfo")
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(build_sfo(sfo_entries))
    print(f"Gegenereerd: {out_path}")

if __name__ == "__main__":
    main()
