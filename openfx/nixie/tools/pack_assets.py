#!/usr/bin/env python3
"""Pre-crop base_off.exr and delta_0..9.exr to their union alpha bounding box.

Reads lossless 16-bit half-float RGBA scanline ZIP EXRs and writes bit-exact
cropped lossless half-float ZIP EXRs using only the Python standard library.
"""

import argparse
import math
import os
import struct
import sys
import zlib

EXR_MAGIC = 0x01312F76
DIGIT_EXR_FILES = ["base_off.exr"] + [f"delta_{i}.exr" for i in range(10)]
SEP_EXR_FILES = ["colon_off.exr", "colon_delta.exr", "decimal_off.exr", "decimal_delta.exr"]


def _undo_zip_filter(raw_bytes: bytes) -> bytes:
    buf = bytearray(raw_bytes)
    n = len(buf)
    for i in range(1, n):
        buf[i] = (buf[i - 1] + buf[i] - 128) & 0xFF
    half = (n + 1) // 2
    out = bytearray(n)
    out[0::2] = buf[:half]
    out[1::2] = buf[half:]
    return bytes(out)


def _apply_zip_filter(raw_bytes: bytes) -> bytes:
    n = len(raw_bytes)
    reordered = bytearray(n)
    half = (n + 1) // 2
    reordered[:half] = raw_bytes[0::2]
    reordered[half:] = raw_bytes[1::2]
    out = bytearray(n)
    if n > 0:
        out[0] = reordered[0]
        p = reordered[0]
        for i in range(1, n):
            cur = reordered[i]
            out[i] = (cur - p + 128) & 0xFF
            p = cur
    return bytes(out)


def read_exr_half_rgba(path: str):
    with open(path, "rb") as f:
        data = f.read()

    magic, version = struct.unpack("<II", data[:8])
    if magic != EXR_MAGIC:
        raise ValueError(f"{path}: invalid EXR magic {hex(magic)}")

    pos = 8
    chans = []
    dw = None
    compression = None
    color_interop = None
    while data[pos] != 0:
        end = data.index(0, pos)
        name = data[pos:end].decode("latin1")
        pos = end + 1
        end = data.index(0, pos)
        atype = data[pos:end].decode("latin1")
        pos = end + 1
        size = struct.unpack("<I", data[pos : pos + 4])[0]
        pos += 4
        val = data[pos : pos + size]
        pos += size
        if name == "dataWindow" and atype == "box2i":
            dw = struct.unpack("<4i", val)
        elif name == "compression":
            compression = val[0]
        elif name == "colorInteropID":
            color_interop = val.decode("latin1")
        elif name == "channels" and atype == "chlist":
            cpos = 0
            while val[cpos] != 0:
                cend = val.index(0, cpos)
                cname = val[cpos:cend].decode("latin1")
                cpos = cend + 1
                ptype = struct.unpack("<i", val[cpos : cpos + 4])[0]
                cpos += 16
                chans.append((cname, ptype))

    pos += 1  # header terminator
    if dw is None:
        raise ValueError(f"{path}: missing dataWindow")
    if [c[0] for c in chans] != ["A", "B", "G", "R"]:
        raise ValueError(f"{path}: expected channels ['A','B','G','R'], got {chans}")
    if any(c[1] != 1 for c in chans):
        raise ValueError(f"{path}: expected HALF (1) pixel type, got {chans}")
    if compression not in (0, 2, 3):
        raise ValueError(f"{path}: unsupported compression {compression}")

    w = dw[2] - dw[0] + 1
    h = dw[3] - dw[1] + 1
    lines_per_block = 16 if compression == 3 else 1
    nchunks = (h + lines_per_block - 1) // lines_per_block
    offsets = struct.unpack(f"<{nchunks}Q", data[pos : pos + 8 * nchunks])

    # Store per-scanline raw half bytes for each channel: dict[chan] -> list of bytes (len 2*w)
    channel_lines = {c: [b""] * h for c in ("A", "B", "G", "R")}
    stride = w * 2

    for off in offsets:
        y, packed_size = struct.unpack("<ii", data[off : off + 8])
        lines_in_chunk = min(lines_per_block, h - y)
        expected_uncompressed = lines_in_chunk * 4 * stride
        chunk_payload = data[off + 8 : off + 8 + packed_size]
        if compression in (2, 3) and packed_size < expected_uncompressed:
            raw = _undo_zip_filter(zlib.decompress(chunk_payload))
        else:
            raw = chunk_payload
        if len(raw) != expected_uncompressed:
            raise ValueError(f"{path}: chunk y={y} decoded length mismatch")

        for ly in range(lines_in_chunk):
            lo = ly * 4 * stride
            channel_lines["A"][y + ly] = raw[lo : lo + stride]
            channel_lines["B"][y + ly] = raw[lo + stride : lo + 2 * stride]
            channel_lines["G"][y + ly] = raw[lo + 2 * stride : lo + 3 * stride]
            channel_lines["R"][y + ly] = raw[lo + 3 * stride : lo + 4 * stride]

    return {
        "width": w,
        "height": h,
        "color_interop": color_interop or "lin_rec709_scene",
        "channels": channel_lines,
    }


def _pack_attr(name: str, atype: str, value_bytes: bytes) -> bytes:
    return (
        name.encode("latin1")
        + b"\x00"
        + atype.encode("latin1")
        + b"\x00"
        + struct.pack("<I", len(value_bytes))
        + value_bytes
    )


def write_exr_half_rgba_zip(path: str, w: int, h: int, channels: dict, color_interop: str):
    chlist = bytearray()
    for cname in ("A", "B", "G", "R"):
        chlist += cname.encode("latin1") + b"\x00"
        chlist += struct.pack("<iB3xII", 1, 0, 1, 1)  # HALF, linear=0, xSam=1, ySam=1
    chlist += b"\x00"

    header = bytearray()
    header += struct.pack("<II", EXR_MAGIC, 2)
    header += _pack_attr("channels", "chlist", bytes(chlist))
    header += _pack_attr("colorInteropID", "string", color_interop.encode("latin1"))
    header += _pack_attr("compression", "compression", struct.pack("<B", 3))  # ZIP (16 lines)
    header += _pack_attr("dataWindow", "box2i", struct.pack("<4i", 0, 0, w - 1, h - 1))
    header += _pack_attr("displayWindow", "box2i", struct.pack("<4i", 0, 0, w - 1, h - 1))
    header += _pack_attr("lineOrder", "lineOrder", struct.pack("<B", 0))  # INCREASING_Y
    header += _pack_attr("pixelAspectRatio", "float", struct.pack("<f", 1.0))
    header += _pack_attr("screenWindowCenter", "v2f", struct.pack("<2f", 0.0, 0.0))
    header += _pack_attr("screenWindowWidth", "float", struct.pack("<f", 1.0))
    header += b"\x00"

    nchunks = (h + 15) // 16
    chunks = []
    for ci in range(nchunks):
        y = ci * 16
        lines_in_chunk = min(16, h - y)
        raw = bytearray()
        for ly in range(lines_in_chunk):
            raw += channels["A"][y + ly]
            raw += channels["B"][y + ly]
            raw += channels["G"][y + ly]
            raw += channels["R"][y + ly]
        raw_bytes = bytes(raw)
        comp = zlib.compress(_apply_zip_filter(raw_bytes), level=6)
        payload = comp if len(comp) < len(raw_bytes) else raw_bytes
        chunks.append((y, payload))

    offset_table_size = 8 * nchunks
    cur_offset = len(header) + offset_table_size
    offsets = []
    for _, payload in chunks:
        offsets.append(cur_offset)
        cur_offset += 8 + len(payload)

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(header)
        f.write(struct.pack(f"<{nchunks}Q", *offsets))
        for y, payload in chunks:
            f.write(struct.pack("<ii", y, len(payload)))
            f.write(payload)


def compute_stats_and_bbox(img: dict, alpha_threshold: float):
    w, h = img["width"], img["height"]
    xmin, xmax, ymin, ymax = w, -1, h, -1
    max_rgb = [0.0, 0.0, 0.0]
    nans = infs = negs = 0
    fmt = f"<{w}e"

    for y in range(h):
        a_vals = struct.unpack(fmt, img["channels"]["A"][y])
        r_vals = struct.unpack(fmt, img["channels"]["R"][y])
        g_vals = struct.unpack(fmt, img["channels"]["G"][y])
        b_vals = struct.unpack(fmt, img["channels"]["B"][y])

        row_has_alpha = False
        for x in range(w):
            a = a_vals[x]
            r = r_vals[x]
            g = g_vals[x]
            b = b_vals[x]
            if math.isnan(a) or math.isnan(r) or math.isnan(g) or math.isnan(b):
                nans += 1
            if math.isinf(a) or math.isinf(r) or math.isinf(g) or math.isinf(b):
                infs += 1
            if r < -1e-5 or g < -1e-5 or b < -1e-5 or a < -1e-5:
                negs += 1
            if r > max_rgb[0]:
                max_rgb[0] = r
            if g > max_rgb[1]:
                max_rgb[1] = g
            if b > max_rgb[2]:
                max_rgb[2] = b
            if a > alpha_threshold:
                row_has_alpha = True
                if x < xmin:
                    xmin = x
                if x > xmax:
                    xmax = x
        if row_has_alpha:
            if y < ymin:
                ymin = y
            if y > ymax:
                ymax = y

    return (xmin, ymin, xmax, ymax), tuple(max_rgb), (nans, infs, negs)


def main():
    parser = argparse.ArgumentParser(description="Pre-crop and pack nixie EXR assets.")
    parser.add_argument("--input", required=True, help="Source EXR asset directory")
    parser.add_argument("--output", required=True, help="Output directory for cropped EXRs")
    parser.add_argument("--margin", type=int, default=8, help="Transparent safety margin in pixels")
    parser.add_argument("--alpha-threshold", type=float, default=1e-4, help="Alpha threshold for bbox")
    parser.add_argument("--stamp", help="Optional stamp file to write upon completion")
    args = parser.parse_args()

    loaded_digits = {}
    ref_size = None
    digit_bbox = [10**9, 10**9, -1, -1]
    src_peaks = {}

    for fname in DIGIT_EXR_FILES:
        src_path = os.path.join(args.input, fname)
        if not os.path.isfile(src_path):
            print(f"ERROR: missing required digit EXR file: {src_path}", file=sys.stderr)
            return 1
        img = read_exr_half_rgba(src_path)
        size = (img["width"], img["height"])
        if ref_size is None:
            ref_size = size
        elif size != ref_size:
            print(f"ERROR: {fname} dimensions {size} != {ref_size}", file=sys.stderr)
            return 1
        bbox, peak, errs = compute_stats_and_bbox(img, args.alpha_threshold)
        if errs != (0, 0, 0):
            print(f"ERROR: {fname} has invalid pixels (nan,inf,neg)={errs}", file=sys.stderr)
            return 1
        digit_bbox[0] = min(digit_bbox[0], bbox[0])
        digit_bbox[1] = min(digit_bbox[1], bbox[1])
        digit_bbox[2] = max(digit_bbox[2], bbox[2])
        digit_bbox[3] = max(digit_bbox[3], bbox[3])
        src_peaks[fname] = peak
        loaded_digits[fname] = img

    loaded_seps = {}
    sep_bbox = [10**9, 10**9, -1, -1]
    for fname in SEP_EXR_FILES:
        src_path = os.path.join(args.input, fname)
        if not os.path.isfile(src_path):
            print(f"ERROR: missing required separator EXR file: {src_path}", file=sys.stderr)
            return 1
        img = read_exr_half_rgba(src_path)
        size = (img["width"], img["height"])
        if size != ref_size:
            print(f"ERROR: {fname} dimensions {size} != {ref_size}", file=sys.stderr)
            return 1
        bbox, peak, errs = compute_stats_and_bbox(img, args.alpha_threshold)
        if errs != (0, 0, 0):
            print(f"ERROR: {fname} has invalid pixels (nan,inf,neg)={errs}", file=sys.stderr)
            return 1
        sep_bbox[0] = min(sep_bbox[0], bbox[0])
        sep_bbox[1] = min(sep_bbox[1], bbox[1])
        sep_bbox[2] = max(sep_bbox[2], bbox[2])
        sep_bbox[3] = max(sep_bbox[3], bbox[3])
        src_peaks[fname] = peak
        loaded_seps[fname] = img

    src_w, src_h = ref_size
    dx0 = max(0, digit_bbox[0] - args.margin)
    dy0 = max(0, digit_bbox[1] - args.margin)
    dx1 = min(src_w - 1, digit_bbox[2] + args.margin)
    dy1 = min(src_h - 1, digit_bbox[3] + args.margin)
    digit_w = dx1 - dx0 + 1
    digit_h = dy1 - dy0 + 1

    # Separators crop tightly horizontally while preserving the EXACT vertical crop [dy0..dy1]
    # of the digit tubes so Blender camera vertical alignment is preserved identically.
    sx0 = max(0, sep_bbox[0] - args.margin)
    sx1 = min(src_w - 1, sep_bbox[2] + args.margin)
    sep_w = sx1 - sx0 + 1
    sep_h = digit_h

    print(f"Digit union bbox: {tuple(digit_bbox)} -> cropped {digit_w}x{digit_h} (origin {dx0},{dy0}, margin {args.margin}px)")
    print(f"Sep union bbox:   {tuple(sep_bbox)} -> cropped {sep_w}x{sep_h} (origin {sx0},{dy0}, vertical camera-aligned)")

    os.makedirs(args.output, exist_ok=True)

    def crop_and_verify(fname, img, x0, y0, x1, y1, out_w, out_h):
        byte_x0 = x0 * 2
        byte_x1 = (x1 + 1) * 2
        cropped_ch = {
            c: [img["channels"][c][y][byte_x0:byte_x1] for y in range(y0, y1 + 1)]
            for c in ("A", "B", "G", "R")
        }
        out_path = os.path.join(args.output, fname)
        write_exr_half_rgba_zip(out_path, out_w, out_h, cropped_ch, img["color_interop"])

        verify_img = read_exr_half_rgba(out_path)
        if (verify_img["width"], verify_img["height"]) != (out_w, out_h):
            raise RuntimeError(f"output {fname} dimension mismatch")
        _, out_peak, out_errs = compute_stats_and_bbox(verify_img, args.alpha_threshold)
        if out_errs != (0, 0, 0):
            raise RuntimeError(f"output {fname} invalid pixels {out_errs}")
        if out_peak != src_peaks[fname]:
            raise RuntimeError(f"output {fname} peak radiance changed: {src_peaks[fname]} -> {out_peak}")

    for fname in DIGIT_EXR_FILES:
        crop_and_verify(fname, loaded_digits[fname], dx0, dy0, dx1, dy1, digit_w, digit_h)
    for fname in SEP_EXR_FILES:
        crop_and_verify(fname, loaded_seps[fname], sx0, dy0, sx1, dy1, sep_w, sep_h)

    total = len(DIGIT_EXR_FILES) + len(SEP_EXR_FILES)
    print(f"Successfully packed and verified {total} EXRs (digits {digit_w}x{digit_h}, seps {sep_w}x{sep_h}) in {args.output}")
    if args.stamp:
        with open(args.stamp, "w") as sf:
            sf.write(f"digits={digit_w}x{digit_h} seps={sep_w}x{sep_h}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
