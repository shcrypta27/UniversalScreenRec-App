import os
import struct
import zlib

def make_png(width, height, r, g, b):
    raw_data = bytearray()
    row = bytes([0] + [r, g, b, 255] * width)
    for _ in range(height):
        raw_data.extend(row)

    def chunk(tag, data):
        return (struct.pack("!I", len(data)) +
                tag + data +
                struct.pack("!I", zlib.crc32(tag + data) & 0xffffffff))

    ihdr = struct.pack("!IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" +
            chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(bytes(raw_data), 9)) +
            chunk(b"IEND", b""))

def main():
    out_path = os.path.join("pkg-app", "sce_sys", "icon0.png")
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(make_png(512, 512, 20, 60, 140))
    print(f"Gegenereerd: {out_path}")

if __name__ == "__main__":
    main()
