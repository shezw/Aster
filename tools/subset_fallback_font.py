#!/usr/bin/env python3
"""Generate a minimal (< 10 KiB) ASCII + common-punctuation TrueType fallback font
subset from NotoSans-Regular.ttf (OFL-1.1) as a pure C11 byte array.

Zero external Python dependencies (uses only stdlib struct).
"""
import argparse
import struct
from pathlib import Path


def tbl_checksum(b: bytes) -> int:
    pad = b + b"\x00" * ((4 - len(b) % 4) % 4)
    return sum(struct.unpack(f">{len(pad) // 4}I", pad)) & 0xFFFFFFFF


def subset_ttf(src: bytes) -> tuple[bytes, int]:
    sfnt, num_tables = struct.unpack(">IH", src[:6])
    if sfnt != 0x00010000:
        raise ValueError("Source must be a TrueType (0x00010000) sfnt font")
    tables = {}
    for i in range(num_tables):
        tag, _csum, off, length = struct.unpack(">4sIII", src[12 + i * 16 : 28 + i * 16])
        tables[tag] = src[off : off + length]

    head = bytearray(tables[b"head"])
    index_to_loc_fmt = struct.unpack(">h", head[50:52])[0]
    maxp = bytearray(tables[b"maxp"])
    num_glyphs = struct.unpack(">H", maxp[4:6])[0]
    hhea = bytearray(tables[b"hhea"])
    num_hmetrics = struct.unpack(">H", hhea[34:36])[0]

    loca = tables[b"loca"]
    if index_to_loc_fmt == 0:
        offsets = [struct.unpack(">H", loca[i * 2 : i * 2 + 2])[0] * 2 for i in range(num_glyphs + 1)]
    else:
        offsets = [struct.unpack(">I", loca[i * 4 : i * 4 + 4])[0] for i in range(num_glyphs + 1)]

    hmtx = tables[b"hmtx"]
    metrics = []
    last_adv = 0
    for g in range(num_glyphs):
        if g < num_hmetrics:
            adv, lsb = struct.unpack(">Hh", hmtx[g * 4 : g * 4 + 4])
            last_adv = adv
        else:
            pos = num_hmetrics * 4 + (g - num_hmetrics) * 2
            (lsb,) = struct.unpack(">h", hmtx[pos : pos + 2])
            adv = last_adv
        metrics.append((adv, lsb))

    cmap = tables[b"cmap"]
    _ver, cmap_n = struct.unpack(">HH", cmap[:4])
    sub_off = None
    for i in range(cmap_n):
        plat, enc, off = struct.unpack(">HHI", cmap[4 + i * 8 : 12 + i * 8])
        (fmt,) = struct.unpack(">H", cmap[off : off + 2])
        if fmt == 4 and ((plat == 3 and enc == 1) or plat == 0):
            sub_off = off
            if plat == 3:
                break
    if sub_off is None:
        raise ValueError("Format 4 Unicode cmap subtable not found")

    (seg_count_x2,) = struct.unpack(">H", cmap[sub_off + 6 : sub_off + 8])
    seg_count = seg_count_x2 // 2
    end_codes = struct.unpack(f">{seg_count}H", cmap[sub_off + 14 : sub_off + 14 + seg_count_x2])
    start_codes = struct.unpack(
        f">{seg_count}H", cmap[sub_off + 16 + seg_count_x2 : sub_off + 16 + 2 * seg_count_x2]
    )
    id_deltas = struct.unpack(
        f">{seg_count}h", cmap[sub_off + 16 + 2 * seg_count_x2 : sub_off + 16 + 3 * seg_count_x2]
    )
    id_range_pos = sub_off + 16 + 3 * seg_count_x2
    id_range_offs = struct.unpack(f">{seg_count}H", cmap[id_range_pos : id_range_pos + seg_count_x2])

    def lookup_gid(cp: int) -> int:
        for i in range(seg_count):
            if start_codes[i] <= cp <= end_codes[i]:
                if id_range_offs[i] == 0:
                    return (cp + id_deltas[i]) & 0xFFFF
                pos = id_range_pos + i * 2 + id_range_offs[i] + (cp - start_codes[i]) * 2
                (g,) = struct.unpack(">H", cmap[pos : pos + 2])
                return (g + id_deltas[i]) & 0xFFFF if g else 0
        return 0

    wanted_cps = list(range(0x20, 0x7F)) + [
        0x00A0,  # NBSP
        0x00B0,  # °
        0x00B1,  # ±
        0x00B7,  # ·
        0x00D7,  # ×
        0x00F7,  # ÷
        0x2013,  # –
        0x2014,  # —
        0x2022,  # •
        0x2026,  # …
    ]

    cp_to_old_gid = {}
    keep_gids = [0]
    keep_set = {0}
    for cp in wanted_cps:
        g = lookup_gid(cp)
        if g:
            cp_to_old_gid[cp] = g
            if g not in keep_set:
                keep_set.add(g)
                keep_gids.append(g)

    glyf = tables[b"glyf"]

    # Transitively include component glyphs referenced by composite glyphs.
    idx = 0
    while idx < len(keep_gids):
        g = keep_gids[idx]
        idx += 1
        gbytes = glyf[offsets[g] : offsets[g + 1]]
        if len(gbytes) >= 10:
            (n_contours,) = struct.unpack(">h", gbytes[:2])
            if n_contours < 0:
                p = 10
                while True:
                    flags, comp_gid = struct.unpack(">HH", gbytes[p : p + 4])
                    if comp_gid not in keep_set:
                        keep_set.add(comp_gid)
                        keep_gids.append(comp_gid)
                    p += 4
                    p += 4 if (flags & 1) else 2
                    if flags & 8:
                        p += 2
                    elif flags & 64:
                        p += 4
                    elif flags & 128:
                        p += 8
                    if not (flags & 32):
                        break

    old_to_new = {old: new for new, old in enumerate(keep_gids)}
    new_num_glyphs = len(keep_gids)

    def strip_simple_glyph(gbytes: bytes) -> bytes:
        if len(gbytes) < 10:
            return gbytes
        (n_contours,) = struct.unpack(">h", gbytes[:2])
        if n_contours <= 0:
            return b""
        end_pts_end = 10 + 2 * n_contours
        (inst_len,) = struct.unpack(">H", gbytes[end_pts_end : end_pts_end + 2])
        return gbytes[:end_pts_end] + struct.pack(">H", 0) + gbytes[end_pts_end + 2 + inst_len :]

    def rewrite_composite(gbytes: bytes) -> bytes:
        out = bytearray(gbytes[:10])
        p = 10
        while True:
            flags, comp_gid = struct.unpack(">HH", gbytes[p : p + 4])
            new_flags = flags & ~0x0100  # strip WE_HAVE_INSTRUCTIONS
            out += struct.pack(">HH", new_flags, old_to_new[comp_gid])
            p += 4
            arg_sz = 4 if (flags & 1) else 2
            out += gbytes[p : p + arg_sz]
            p += arg_sz
            if flags & 8:
                out += gbytes[p : p + 2]
                p += 2
            elif flags & 64:
                out += gbytes[p : p + 4]
                p += 4
            elif flags & 128:
                out += gbytes[p : p + 8]
                p += 8
            if not (flags & 32):
                break
        return bytes(out)

    new_glyf = bytearray()
    new_offsets = []
    new_hmtx = bytearray()
    for old_g in keep_gids:
        new_offsets.append(len(new_glyf))
        gbytes = glyf[offsets[old_g] : offsets[old_g + 1]]
        if len(gbytes) >= 10:
            (n_contours,) = struct.unpack(">h", gbytes[:2])
            gb = rewrite_composite(gbytes) if n_contours < 0 else strip_simple_glyph(gbytes)
            while len(gb) & 3:
                gb += b"\x00"
            new_glyf += gb
        adv, lsb = metrics[old_g]
        new_hmtx += struct.pack(">Hh", adv, lsb)
    new_offsets.append(len(new_glyf))

    assert new_offsets[-1] < 131072 and all((o & 1) == 0 for o in new_offsets)
    new_loca = b"".join(struct.pack(">H", o // 2) for o in new_offsets)

    # Build format 4 cmap subtable
    pairs = sorted((cp, old_to_new[old_g]) for cp, old_g in cp_to_old_gid.items())
    segs = []
    for cp, gid in pairs:
        if segs and cp == segs[-1][1] + 1 and (gid - cp) == (segs[-1][2] - segs[-1][0]):
            segs[-1] = (segs[-1][0], cp, segs[-1][2])
        else:
            segs.append((cp, cp, gid))
    segs.append((0xFFFF, 0xFFFF, 0))
    sc = len(segs)
    sr = 2 * (1 << (sc.bit_length() - 1))
    es = sc.bit_length() - 1
    rs = 2 * sc - sr
    deltas = []
    for s, _e, g in segs:
        d = 1 if s == 0xFFFF else (g - s) & 0xFFFF
        if d >= 0x8000:
            d -= 0x10000
        deltas.append(d)
    sub = struct.pack(">HHHHHHH", 4, 16 + 8 * sc, 0, sc * 2, sr, es, rs)
    sub += b"".join(struct.pack(">H", e) for _s, e, _g in segs)
    sub += struct.pack(">H", 0)
    sub += b"".join(struct.pack(">H", s) for s, _e, _g in segs)
    sub += b"".join(struct.pack(">h", d) for d in deltas)
    sub += b"".join(struct.pack(">H", 0) for _ in segs)
    new_cmap = struct.pack(">HH", 0, 1) + struct.pack(">HHI", 3, 1, 12) + sub

    # Minimal name table (Windows Unicode BMP English)
    strings = [
        (1, "Aster Sans"),
        (2, "Regular"),
        (4, "Aster Sans Regular"),
        (6, "AsterSans-Regular"),
    ]
    str_blob = bytearray()
    recs = []
    for nid, s in strings:
        enc = s.encode("utf-16-be")
        recs.append((3, 1, 0x0409, nid, len(enc), len(str_blob)))
        str_blob += enc
    new_name = (
        struct.pack(">HHH", 0, len(recs), 6 + 12 * len(recs))
        + b"".join(struct.pack(">HHHHHH", *r) for r in recs)
        + bytes(str_blob)
    )

    # Patch head / hhea / maxp / post (32-byte v3 header) / OS/2
    struct.pack_into(">I", head, 8, 0)
    struct.pack_into(">h", head, 50, 0)  # indexToLocFormat = short (16-bit)
    struct.pack_into(">H", hhea, 34, new_num_glyphs)
    struct.pack_into(">H", maxp, 4, new_num_glyphs)
    struct.pack_into(">H", maxp, 26, 0)  # maxSizeOfInstructions = 0
    new_post = struct.pack(">IihhIIIII", 0x00030000, 0, -100, 50, 0, 0, 0, 0, 0)
    assert len(new_post) == 32
    new_os2 = bytearray(tables[b"OS/2"])

    out_tables = {
        b"OS/2": bytes(new_os2),
        b"cmap": new_cmap,
        b"glyf": bytes(new_glyf),
        b"head": bytes(head),
        b"hhea": bytes(hhea),
        b"hmtx": bytes(new_hmtx),
        b"loca": new_loca,
        b"maxp": bytes(maxp),
        b"name": new_name,
        b"post": new_post,
    }

    tags = sorted(out_tables.keys())
    nt = len(tags)
    sr_t = 16 * (1 << (nt.bit_length() - 1))
    es_t = nt.bit_length() - 1
    rs_t = 16 * nt - sr_t
    offset = 12 + 16 * nt
    directory = bytearray(struct.pack(">IHHHH", 0x00010000, nt, sr_t, es_t, rs_t))
    body = bytearray()
    head_off = 0
    for t in tags:
        b = out_tables[t]
        if t == b"head":
            head_off = offset
        directory += struct.pack(">4sIII", t, tbl_checksum(b), offset, len(b))
        pad = b + b"\x00" * ((4 - len(b) % 4) % 4)
        body += pad
        offset += len(pad)

    full = bytearray(directory + body)
    adj = (0xB1B0AFBA - tbl_checksum(bytes(full))) & 0xFFFFFFFF
    struct.pack_into(">I", full, head_off + 8, adj)
    return bytes(full), new_num_glyphs


def emit_c(ttf: bytes, glyph_count: int, out_c: Path):
    lines = [
        "/* Aster | A S T E R | Built-in minimal fallback font (Noto Sans Regular ASCII subset) | 2026-12-12",
        " * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com",
        " * Font data derived from Noto Sans Regular (SIL Open Font License 1.1).",
        f" * Generated by tools/subset_fallback_font.py ({glyph_count} glyphs, {len(ttf)} bytes). */",
        '#include "builtin_font.h"',
        '#include "aster/text.h"',
        "",
        "const unsigned char aster_builtin_fallback_font_ttf[] = {",
    ]
    for i in range(0, len(ttf), 16):
        chunk = ttf[i : i + 16]
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.append("};")
    lines.append(
        "const size_t aster_builtin_fallback_font_ttf_len = sizeof(aster_builtin_fallback_font_ttf);"
    )
    lines.append("")
    lines.append("AsterStatus aster_text_add_builtin_font(AsterText *text, uint32_t *font_id)")
    lines.append("{")
    lines.append("    return aster_text_add_font_memory(text, aster_builtin_fallback_font_ttf,")
    lines.append("                                      aster_builtin_fallback_font_ttf_len, NULL, font_id);")
    lines.append("}")
    lines.append("")
    out_c.write_text("\n".join(lines), encoding="utf-8")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input_ttf", type=Path)
    ap.add_argument("output_c", type=Path)
    args = ap.parse_args()
    ttf, n = subset_ttf(args.input_ttf.read_bytes())
    emit_c(ttf, n, args.output_c)
    print(f"Wrote {args.output_c}: {n} glyphs, {len(ttf)} bytes ({len(ttf)/1024:.2f} KiB)")


if __name__ == "__main__":
    main()
