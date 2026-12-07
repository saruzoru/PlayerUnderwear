"""Generate PlayerUnderwear.esp (ESL-flagged) for Custom - Underwear.dll for player.

Usage:
    python build_esp.py [output_esp_path]

Defaults to writing:
    ..\\Release\\Custom - Underwear.dll for player\\PlayerUnderwear.esp
"""
import os
import struct
import sys


DEFAULT_RACE = 0x00000019
SLOT_BODY = 1 << 2          # 32
SLOT_FOREARMS = 1 << 4      # 34
SLOT_CALVES = 1 << 8        # 38

# Local FormIDs (1 master = Skyrim.esm -> mod index 0x01, ESL range 0x800..0xFFF)
MOD_IDX = 0x01000000
KYWD_CBPC_AS_NAKED_L = MOD_IDX | 0x800
KYWD_CBPC_AS_NAKED_R = MOD_IDX | 0x801
KYWD_CBPC_NO_PUSHUP_L = MOD_IDX | 0x802
KYWD_CBPC_NO_PUSHUP_R = MOD_IDX | 0x803

TXST_DEFAULT_F = MOD_IDX | 0x810
TXST_DEFAULT_M = MOD_IDX | 0x811
TXST_BLUE_F = MOD_IDX | 0x812
TXST_BLUE_M = MOD_IDX | 0x813
TXST_GREEN_F = MOD_IDX | 0x814
TXST_GREEN_M = MOD_IDX | 0x815
TXST_RED_F = MOD_IDX | 0x816
TXST_RED_M = MOD_IDX | 0x817

ARMA_UNDERWEAR = MOD_IDX | 0x820
ARMO_UNDERWEAR = MOD_IDX | 0x830


def sub(sig: bytes, data: bytes) -> bytes:
    return sig + struct.pack("<H", len(data)) + data


def zstr(s: str) -> bytes:
    return s.encode("cp1252") + b"\x00"


def lstr(s: str) -> bytes:
    """Localized/plain string subrecord (FULL) when TES4 is not localized."""
    return zstr(s)


def record(sig: bytes, formid: int, payload: bytes, flags: int = 0) -> bytes:
    return sig + struct.pack("<IIIIHH", len(payload), flags, formid, 0, 44, 0) + payload


def grup(label: bytes, recs: list[bytes]) -> bytes:
    body = b"".join(recs)
    return b"GRUP" + struct.pack("<I4sIHHHH", 24 + len(body), label, 0, 0, 0, 0, 0) + body


def kywd_rec(formid: int, edid: str) -> bytes:
    p = sub(b"EDID", zstr(edid))
    return record(b"KYWD", formid, p)


def txst_rec(formid: int, edid: str, diffuse: str, normal: str) -> bytes:
    p = sub(b"EDID", zstr(edid))
    p += sub(b"OBND", b"\x00" * 12)
    p += sub(b"TX00", zstr(diffuse))
    p += sub(b"TX01", zstr(normal))
    p += sub(b"DNAM", struct.pack("<H", 0))
    return record(b"TXST", formid, p)


def mods_blob(entries: list[tuple[str, int, int]]) -> bytes:
    out = [struct.pack("<I", len(entries))]
    for name3d, txst_id, index3d in entries:
        bname = name3d.encode("cp1252")
        out.append(struct.pack("<I", len(bname)))
        out.append(bname)
        out.append(struct.pack("<II", txst_id, index3d))
    return b"".join(out)


def arma_rec() -> bytes:
    slots = SLOT_BODY | SLOT_FOREARMS | SLOT_CALVES  # 0x00000114 -> [32, 34, 38]
    p = sub(b"EDID", zstr("PUW_PlayerUnderwearAA"))
    p += sub(b"BOD2", struct.pack("<II", slots, 2))  # armorType = 2 (Clothing)
    p += sub(b"RNAM", struct.pack("<I", DEFAULT_RACE))
    p += sub(b"DNAM", bytes([5, 5, 2, 2, 0, 0, 0, 0]) + struct.pack("<f", 0.0))
    p += sub(b"MOD2", zstr(r"underwear\male_underwear_1.nif"))
    p += sub(b"MO2S", mods_blob([("MaleUnderwear_1", TXST_DEFAULT_M, 0)]))
    p += sub(b"MOD3", zstr(r"underwear\female_underwear_1.nif"))
    p += sub(b"MO3S", mods_blob([
        ("Bra", TXST_DEFAULT_F, 1),
        ("Panty", TXST_DEFAULT_F, 2),
    ]))
    p += sub(b"MOD4", zstr(r"Actors\Character\Character Assets\1stPersonMaleBody_1.NIF"))
    p += sub(b"MOD5", zstr(r"Actors\Character\Character Assets\1stPersonFemaleBody_1.nif"))
    return record(b"ARMA", ARMA_UNDERWEAR, p)


def armo_rec() -> bytes:
    kwds = [
        KYWD_CBPC_AS_NAKED_L,
        KYWD_CBPC_AS_NAKED_R,
        KYWD_CBPC_NO_PUSHUP_L,
        KYWD_CBPC_NO_PUSHUP_R,
    ]
    p = sub(b"EDID", zstr("PUW_PlayerUnderwear"))
    p += sub(b"OBND", b"\x00" * 12)
    p += sub(b"FULL", lstr("Underwear"))
    p += sub(b"MOD2", zstr(r"underwear\male_underwear_ground.nif"))
    p += sub(b"MOD4", zstr(r"underwear\female_underwear_ground.nif"))
    p += sub(b"BOD2", struct.pack("<II", SLOT_BODY, 2))  # Slot 32 ONLY on disk, Clothing
    p += sub(b"YNAM", struct.pack("<I", 0x0003E879))
    p += sub(b"ZNAM", struct.pack("<I", 0x0003E909))
    p += sub(b"RNAM", struct.pack("<I", DEFAULT_RACE))
    p += sub(b"KSIZ", struct.pack("<I", len(kwds)))
    p += sub(b"KWDA", struct.pack(f"<{len(kwds)}I", *kwds))
    p += sub(b"DESC", b"\x00")
    p += sub(b"MODL", struct.pack("<I", ARMA_UNDERWEAR))
    p += sub(b"DATA", struct.pack("<If", 0, 0.0))  # value=0, weight=0.0
    p += sub(b"DNAM", struct.pack("<I", 0))         # armor rating=0
    return record(b"ARMO", ARMO_UNDERWEAR, p)


def build_esp(out_path: str) -> None:
    kywds = [
        kywd_rec(KYWD_CBPC_AS_NAKED_L, "CBPCAsNakedL"),
        kywd_rec(KYWD_CBPC_AS_NAKED_R, "CBPCAsNakedR"),
        kywd_rec(KYWD_CBPC_NO_PUSHUP_L, "CBPCNoPushUpL"),
        kywd_rec(KYWD_CBPC_NO_PUSHUP_R, "CBPCNoPushUpR"),
    ]
    txsts = [
        txst_rec(TXST_DEFAULT_F, "PUW_TexDefaultF", r"underwear\femaleunderwear.dds", r"underwear\femaleunderwear_n.dds"),
        txst_rec(TXST_DEFAULT_M, "PUW_TexDefaultM", r"underwear\maleunderwear.dds", r"underwear\maleunderwear_n.dds"),
        txst_rec(TXST_BLUE_F, "PUW_TexBlueF", r"underwear\femaleunderwear_blue.dds", r"underwear\femaleunderwear_n.dds"),
        txst_rec(TXST_BLUE_M, "PUW_TexBlueM", r"underwear\maleunderwear_blue.dds", r"underwear\maleunderwear_n.dds"),
        txst_rec(TXST_GREEN_F, "PUW_TexGreenF", r"underwear\femaleunderwear_green.dds", r"underwear\femaleunderwear_n.dds"),
        txst_rec(TXST_GREEN_M, "PUW_TexGreenM", r"underwear\maleunderwear_green.dds", r"underwear\maleunderwear_n.dds"),
        txst_rec(TXST_RED_F, "PUW_TexRedF", r"underwear\femaleunderwear_red.dds", r"underwear\femaleunderwear_n.dds"),
        txst_rec(TXST_RED_M, "PUW_TexRedM", r"underwear\maleunderwear_red.dds", r"underwear\maleunderwear_n.dds"),
    ]
    armas = [arma_rec()]
    armos = [armo_rec()]

    grups = [
        grup(b"KYWD", kywds),
        grup(b"TXST", txsts),
        grup(b"ARMA", armas),
        grup(b"ARMO", armos),
    ]
    num_records = len(kywds) + len(txsts) + len(armas) + len(armos) + len(grups)
    next_id = 0x831

    hdr = sub(b"HEDR", struct.pack("<fII", 1.71, num_records, next_id))
    hdr += sub(b"CNAM", zstr("Saruzoru"))
    hdr += sub(b"SNAM", zstr("Player-only auto-underwear managed by PlayerUnderwear.dll"))
    hdr += sub(b"MAST", zstr("Skyrim.esm"))
    hdr += sub(b"DATA", struct.pack("<Q", 0))
    tes4 = record(b"TES4", 0, hdr, flags=0x200)  # ESL-flagged

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(tes4 + b"".join(grups))


if __name__ == "__main__":
    default_out = os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "Release",
        "Custom - Underwear.dll for player",
        "PlayerUnderwear.esp",
    )
    out = sys.argv[1] if len(sys.argv) > 1 else default_out
    build_esp(out)
    print(f"Wrote {out} ({os.path.getsize(out)} bytes)")
