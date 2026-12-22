import os
import struct
import subprocess
import zipfile

ROOT = r"C:\Users\arda\Desktop\hirthack"
SRC_SO = os.path.join(ROOT, "extracted", "libil2cpp.so")
SRC_MAIN_SO = os.path.join(ROOT, "extracted", "lib", "arm64-v8a", "libmain.so")
MOD_SO = os.path.join(ROOT, "modmenu", "libmmod.so")

PATCHED_DIR = os.path.join(ROOT, "patched")
PATCHED_SO = os.path.join(PATCHED_DIR, "libil2cpp.so")
PATCHED_MAIN_SO = os.path.join(PATCHED_DIR, "libmain.so")

APKS_SRC = os.path.join(ROOT, "apks")
APKS_OUT = os.path.join(ROOT, "patched_apks")

SDK_BT = os.path.join(os.environ["LOCALAPPDATA"], "Android", "Sdk", "build-tools", "36.0.0")
ZIPALIGN = os.path.join(SDK_BT, "zipalign.exe")
APKSIGNER = os.path.join(SDK_BT, "apksigner.bat")
KEYTOOL = r"C:\Program Files\Android\Android Studio\jbr\bin\keytool.exe"
KEYSTORE = os.path.join(ROOT, "debug.keystore")

VA_TO_FILE_DELTA = 0x4000

RET = bytes.fromhex("c0035fd6")
RET_FALSE = bytes.fromhex("00008052c0035fd6")
RET_TRUE = bytes.fromhex("20008052c0035fd6")

# Permanent anti-tamper / security bypasses in libil2cpp.so;
# gameplay cheats are live-toggled by libmmod.so.
PATCHES = [
    ("Guvenlik.get_Bulgular() -> 0",          0x0204CDB4, RET_FALSE),
    ("Guvenlik.get_Etkin() -> false",         0x0204D0A0, RET_FALSE),
    ("Guvenlik.get_Degistirilmis() -> false", 0x0204D100, RET_FALSE),
    ("Guvenlik.Izin() -> true",               0x0204D178, RET_TRUE),
    ("Guvenlik.ImzaTanidik() -> true",        0x0204E0B4, RET_TRUE),
    ("Guvenlik.TamDenetim() -> ret",          0x0204F210, RET),
    ("Guvenlik.HizliDenetim() -> ret",        0x0204D228, RET),
    ("Butunluk.Boot() -> ret",                0x01F4BA08, RET),
    ("SaveData.DefterDenetle() -> true",      0x01E4225C, RET_TRUE),
    ("TestMenu.get_Etkin() -> true",          0x01FA46A0, RET_TRUE),
]


def patch_so():
    os.makedirs(PATCHED_DIR, exist_ok=True)
    with open(SRC_SO, "rb") as f:
        data = bytearray(f.read())

    for name, vaddr, patch in PATCHES:
        off = vaddr - VA_TO_FILE_DELTA
        if off < 0 or off + len(patch) > len(data):
            raise RuntimeError(f"Offset out of bounds for {name}: 0x{off:x}")
        orig = bytes(data[off:off + len(patch)])
        if orig == b"\x00" * len(patch):
            raise RuntimeError(f"Suspicious zero bytes at 0x{off:x} for {name}")
        data[off:off + len(patch)] = patch
        print(f"[PATCH] {name:<40} @ file 0x{off:08x}: {orig.hex()} -> {patch.hex()}")

    with open(PATCHED_SO, "wb") as f:
        f.write(data)
    print(f"Wrote patched libil2cpp.so ({len(data)} bytes)")


def patch_main_so():
    with open(SRC_MAIN_SO, "rb") as f:
        data = bytearray(f.read())

    # 1. Replace DT_SONAME (0x0e) with DT_NEEDED (0x01) in .dynamic (at 0xf38, 26 entries * 16 bytes)
    dyn_off = 0xF38
    patched_tag = False
    for i in range(26):
        off = dyn_off + i * 16
        d_tag, d_val = struct.unpack("<QQ", data[off:off + 16])
        if d_tag == 0x0E:  # DT_SONAME
            struct.pack_into("<QQ", data, off, 0x01, d_val)  # DT_NEEDED
            patched_tag = True
            print(f"[PATCH] libmain.so DT_SONAME -> DT_NEEDED @ 0x{off:x} (str_off=0x{d_val:x})")
            break
    if not patched_tag:
        raise RuntimeError("DT_SONAME not found in libmain.so")

    # 2. Replace "libmain.so\0" in .dynstr with "libmmod.so\0"
    idx = data.find(b"libmain.so\x00", 0x500, 0x500 + 183)
    if idx == -1:
        raise RuntimeError("libmain.so string not found in .dynstr")
    data[idx:idx + 11] = b"libmmod.so\x00"
    print(f"[PATCH] libmain.so .dynstr -> libmmod.so @ 0x{idx:x}")

    with open(PATCHED_MAIN_SO, "wb") as f:
        f.write(data)


def rebuild_and_sign_apks():
    os.makedirs(APKS_OUT, exist_ok=True)

    env = os.environ.copy()
    env["JAVA_HOME"] = r"C:\Program Files\Android\Android Studio\jbr"
    env["PATH"] = os.path.join(env["JAVA_HOME"], "bin") + os.pathsep + env.get("PATH", "")

    if not os.path.exists(KEYSTORE):
        subprocess.run([
            KEYTOOL, "-genkeypair", "-v",
            "-keystore", KEYSTORE,
            "-storepass", "android",
            "-keypass", "android",
            "-alias", "androiddebugkey",
            "-keyalg", "RSA", "-keysize", "2048",
            "-validity", "10000",
            "-dname", "CN=Android Debug,O=Android,C=US"
        ], check=True, env=env)

    apk_names = [
        "base.apk",
        "split_UnityDataAssetPack.apk",
        "split_config.arm64_v8a.apk",
        "split_config.xhdpi.apk",
    ]

    for apk_name in apk_names:
        out_apk = os.path.join(APKS_OUT, apk_name)
        # Skip already-signed non-native splits if they exist
        if apk_name != "split_config.arm64_v8a.apk" and os.path.exists(out_apk):
            print(f"Skipping already-signed {apk_name}")
            continue

        src_apk = os.path.join(APKS_SRC, apk_name)
        tmp_apk = os.path.join(APKS_OUT, f"tmp_{apk_name}")
        aligned_apk = os.path.join(APKS_OUT, f"aligned_{apk_name}")

        print(f"Repacking {apk_name}...")
        with zipfile.ZipFile(src_apk, "r") as zin, zipfile.ZipFile(tmp_apk, "w") as zout:
            for item in zin.infolist():
                if item.filename.startswith("META-INF/"):
                    continue
                if apk_name == "split_config.arm64_v8a.apk" and item.filename == "lib/arm64-v8a/libil2cpp.so":
                    content = open(PATCHED_SO, "rb").read()
                elif apk_name == "split_config.arm64_v8a.apk" and item.filename == "lib/arm64-v8a/libmain.so":
                    content = open(PATCHED_MAIN_SO, "rb").read()
                else:
                    content = zin.read(item.filename)

                zi = zipfile.ZipInfo(item.filename, date_time=item.date_time)
                zi.compress_type = item.compress_type
                zi.external_attr = item.external_attr
                zout.writestr(zi, content, compress_type=item.compress_type)

            if apk_name == "split_config.arm64_v8a.apk":
                mod_bytes = open(MOD_SO, "rb").read()
                zi = zipfile.ZipInfo("lib/arm64-v8a/libmmod.so")
                zi.compress_type = zipfile.ZIP_DEFLATED
                zout.writestr(zi, mod_bytes, compress_type=zipfile.ZIP_DEFLATED)
                print("Added lib/arm64-v8a/libmmod.so")

        subprocess.run([ZIPALIGN, "-p", "-f", "4", tmp_apk, aligned_apk], check=True)
        os.remove(tmp_apk)

        subprocess.run([
            APKSIGNER, "sign",
            "--ks", KEYSTORE,
            "--ks-pass", "pass:android",
            "--key-pass", "pass:android",
            "--ks-key-alias", "androiddebugkey",
            "--out", out_apk,
            aligned_apk
        ], check=True, env=env)
        os.remove(aligned_apk)
        print(f"Signed {out_apk}")


if __name__ == "__main__":
    patch_so()
    patch_main_so()
    rebuild_and_sign_apks()
    print("ALL DONE!")
