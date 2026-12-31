#!/usr/bin/env python3
"""Build a strictly scoped, verified OTA-only distribution from fresh stock outputs."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess as sp
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REVIEW = json.loads((HERE / "review.json").read_text())
SOURCE = REVIEW["revision"]
KIT = "LittleSeed-0.9.0-relink.zip"
FONT = "libraries/M5GFX/lgfx/v1/lgfx_fonts.cpp.o"


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def hashfile(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def copy(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dst)


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n")


def exclude_unused_font_data(obj):
    # Only Font0 and its GLCD vtable are used in the stock link. In the
    # supplementary object, clear unused font data without moving sections.
    # The relink must still reproduce the original stock ELF and image.
    keep = {".rodata._ZTVN4lgfx2v18GLCDfontE", ".rodata._ZN4lgfx2v15fonts5Font0E",
            ".rodata._ZN4lgfx2v15fontsL10font0_infoE", ".rodata._ZN4lgfx2v15fontsL4fontE"}
    rows = sp.check_output(["readelf", "-SW", obj], text=True).splitlines()
    buf = bytearray(obj.read_bytes())
    found = set()
    for row in rows:
        m = re.match(r"\s*\[\s*\d+\]\s+(\.rodata\S*)\s+PROGBITS\s+\w+\s+(\w+)\s+(\w+)", row)
        if not m:
            continue
        if m[1] in keep:
            found.add(m[1])
            continue
        off, size = int(m[2], 16), int(m[3], 16)
        buf[off:off + size] = bytes(size)
    require(found == keep, "Review fonts for changed graphics library")
    obj.write_bytes(buf)


def prepare(source, esp, libs, work):
    build = source / "build"
    compiled = build / "arduino/compiled"
    tools = esp / "tools"
    hw = esp / "hardware/esp32/3.3.10"
    sdk = tools / "esp32s3-libs/3.3.10"
    kit = work / "relink"
    kit.mkdir()
    sp.run([sys.executable, source / "tools/firmware-provenance.py", "verify",
            "--artifact", build], cwd=source, check=True)
    sp.run([sys.executable, source / "tools/package-release.py", "--check-version",
            "v0.9.0", build / "littleseed.bin"], cwd=source, check=True)
    record = json.loads((build / "firmware-provenance.json").read_text())
    require(record["source"]["commit"] == SOURCE and record["source"]["native_sources"] ==
            REVIEW["native_sources"], "Wrong release source")
    require(record["board"] == REVIEW["board"] and record["libraries"] == REVIEW["libraries"]
            and record["factory_data_sha256"] == REVIEW["factory"], "Unreviewed build input")
    require(record["toolchain"]["compiler_executables"] == REVIEW["compiler"], "Wrong compiler")
    for name, digest in REVIEW["packages"].items():
        require(record["toolchain"]["archives"][name]["metadata_sha256"] == digest, name)
    for flag in ("c_flags", "cpp_flags", "ld_flags"):
        require("-fplugin" not in (sdk / "flags" / flag).read_text(), "Unexpected compiler plugin")
    sp.run([sys.executable, HERE / "inspect-map.py", compiled, kit / "stock-inputs.json"], check=True)
    ar = json.loads((kit / "stock-inputs.json").read_text())["archives"]
    hashes = {name: x["sha256"] for name, x in ar.items() if name != "build/core/core.a"}
    del ar["build/core/core.a"]["sha256"]
    require(ar == REVIEW["archive_inputs"], "Retained members or SDK archives changed")
    for name in ["esp-x32/2601/bin/xtensa-esp32s3-elf-g++", "esptool_py/5.3.0/esptool",
                 "esp32s3-libs/3.3.10/flags/*", "esp32s3-libs/3.3.10/ld/*",
                 "esp32s3-libs/3.3.10/dio_qspi/*.ld"]:
        for path in tools.glob(name):
            if path.is_file():
                hashes[str(path.relative_to(tools))] = hashfile(path)
    write_json(kit / "tool-inputs.json", hashes)
    order = []
    for line in (compiled / "seed.ino.map").read_text().splitlines():
        if not (line.startswith("LOAD " + str(compiled) + "/") and line.endswith(".o")):
            continue
        src = Path(line[5:])
        rel = str(src.resolve().relative_to(compiled))
        if "/Fonts/" in rel:
            continue
        dst = kit / "objects" / rel
        copy(src, dst)
        if rel == FONT:
            exclude_unused_font_data(dst)
        order.append([rel, hashfile(dst)])
    require(len(order) == 100 and FONT in dict(order), "Unexpected object set")
    write_json(kit / "link-order.json", order)
    copy(compiled / "core/core.a", kit / "objects/core/core.a")
    for label in ("cores/esp32", "variants/esp32s3", "libraries/Preferences"):
        shutil.copytree(hw / label, kit / "arduino" / label)
    for name in ["platform.txt", "boards.txt", "CMakeLists.txt", "Kconfig.projbuild",
                 "idf_component.yml", "package.json", "tools/partitions/default.csv"]:
        copy(hw / name, kit / "arduino" / name)
    for src in (hw / "tools").glob("*.py"):
        copy(src, kit / "arduino/tools" / src.name)
    for name in ("sdkconfig", "versions.txt"):
        copy(sdk / name, kit / "SDK" / name)
    shutil.copytree(sdk / "flags", kit / "SDK/flags")
    copy(build / "factory_data.h", kit / "generated/factory_data.h")
    copy(build / "firmware-provenance.json", kit / "firmware-provenance.json")
    copy(source / "LICENSE", kit / "LICENSE")
    sp.run(["git", "-C", source, "archive", "--format=tar.gz", "--prefix=littleseed/",
            "-o", kit / "littleseed-0.9.0-source.tar.gz", SOURCE, "--", "firmware", "tools",
            "tests", "data", "LICENSE", "Makefile", "docs/development.md", "docs/licenses.md",
            ".github/workflows/ci.yml"], check=True)
    shutil.copytree(HERE / "notices", kit / "notices")
    for name in ["relink.py", "test-core.sh", "NOTICES.md", "review.json", "runtime-sources.json",
                 "package.py", "inspect-map.py"]:
        copy(HERE / name, kit / name)
    copy(HERE / "notices/Arduino-LGPL-2.1.md", kit / "arduino/LICENSE.md")
    for name in ["gcc", "newlib"]:
        shutil.copytree(tools / "esp-x32/2601/share/licenses" / name, kit / "notices/toolchain" / name)
    for name in ["M5GFX", "M5Unified"]:
        copy(libs / name / "LICENSE", kit / "notices" / name / "LICENSE")
    for src in (libs / "M5Cardputer/src").rglob("*"):
        if src.is_file():
            copy(src, kit / "notices/M5Cardputer" / src.relative_to(libs / "M5Cardputer"))
    sp.run([sys.executable, kit / "relink.py", tools, work / "stock-link"], check=True)
    require((work / "stock-link/app.bin").read_bytes() == (build / "littleseed.bin").read_bytes(),
            "Relink differs from stock")
    sp.run(["bash", kit / "test-core.sh", esp, work / "changed-link"], check=True)
    return kit


def package(source, kit, stage):
    stage.mkdir()
    copy(source / "build/littleseed.bin", stage / "littleseed.bin")
    copy(kit / "NOTICES.md", stage / "NOTICES.md")
    with zipfile.ZipFile(stage / KIT, "w", zipfile.ZIP_DEFLATED) as out:
        for f in sorted(kit.rglob("*")):
            if f.is_file():
                require(f.suffix.lower() not in {".bin", ".elf", ".fwsc", ".wav", ".mid", ".exe"},
                        "Unapproved nested asset")
                out.write(f, f.relative_to(kit.parent))
    manifest = "".join(f"{hashfile(p)}  {p.name}\n" for p in sorted(stage.iterdir()))
    (stage / "SHA256SUMS.txt").write_text(manifest)
    require(sorted(x.name for x in stage.iterdir()) == sorted(REVIEW["scope"]), "Wrong release list")
    sp.run(["sha256sum", "--strict", "-c", "SHA256SUMS.txt"], cwd=stage, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("source", "esp", "libraries", "work"):
        parser.add_argument(name, type=lambda x: Path(x).resolve())
    args = parser.parse_args()
    args.work.mkdir(exist_ok=False)
    materials = prepare(args.source, args.esp, args.libraries, args.work)
    package(args.source, materials, args.work / "release")
