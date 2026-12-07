#!/usr/bin/env python3
"""
Create OTA Package for LAUNCHER 3.0.0
Generates a .ota.zip file compatible with M5Stack Launcher store
"""

import os
import sys
import json
import zipfile
import hashlib
import argparse
import subprocess
from datetime import datetime
from pathlib import Path

# Configuration
FIRMWARE_NAME = "little-seed"
LAUNCHER_VERSION = 30000
SUPPORTED_DEVICES = ["cardputer-adv"]

def run_cmd(cmd, cwd=None):
    """Run command and return (success, output)"""
    try:
        result = subprocess.run(cmd, shell=True, cwd=cwd, capture_output=True, text=True)
        return result.returncode == 0, result.stdout + result.stderr
    except Exception as e:
        return False, str(e)

def get_git_version():
    """Get version from git tags or commit"""
    success, output = run_cmd("git describe --tags --always --dirty")
    if success and output.strip():
        return output.strip()
    return "1.0.0-dev"

def get_build_info():
    """Get build metadata"""
    return {
        "build_date": datetime.utcnow().isoformat() + "Z",
        "builder": os.getenv("USER", "unknown"),
        "git_commit": run_cmd("git rev-parse HEAD")[1].strip() if run_cmd("git rev-parse HEAD")[0] else "unknown",
    }

def calculate_sha256(filepath):
    """Calculate SHA256 of file"""
    sha256 = hashlib.sha256()
    with open(filepath, "rb") as f:
        for chunk in iter(lambda: f.read(8192), b""):
            sha256.update(chunk)
    return sha256.hexdigest()

def find_firmware_bin(build_dir):
    """Find the firmware binary in build directory"""
    # PlatformIO
    for pattern in ["**/*.bin", "**/firmware.bin"]:
        for f in Path(build_dir).glob(pattern):
            if f.is_file() and f.stat().st_size > 10000:  # At least 10KB
                return f
    return None

def create_manifest(version, firmware_bin, build_info, output_dir):
    """Create LAUNCHER 3.0.0 manifest.json"""
    
    firmware_size = firmware_bin.stat().st_size
    firmware_sha256 = calculate_sha256(firmware_bin)
    
    manifest = {
        "format_version": "1.0",
        "launcher_version": LAUNCHER_VERSION,
        "device": "cardputer-adv",
        "firmware": {
            "name": FIRMWARE_NAME,
            "version": version,
            "channel": "stable",
            "size": firmware_size,
            "checksum": firmware_sha256,
            "checksum_type": "sha256",
            "url": f"https://ota.littleseed.dev/firmware/{FIRMWARE_NAME}-{version}.bin",
            "notes": f"Little Seed by mdmarinato - Musical firmware for Cardputer ADV\n- 4-operator FM Synthesis engine\n- 16-voice polyphony\n- MIDI USB Device/Host + BLE\n- Pattern sequencer\n- Virtual keyboard + touch UI\n- Preset management\n- OTA updates via Launcher 3.0.0",
            "mandatory": False,
            "min_launcher_version": LAUNCHER_VERSION,
            "supported_devices": SUPPORTED_DEVICES,
            "build_info": build_info
        },
        "assets": {
            "icon": "assets/icon.png",
            "banner": "assets/banner.png",
            "screenshots": [
                "assets/screenshot1.png",
                "assets/screenshot2.png"
            ]
        },
        "changelog": [
            {
                "version": version,
                "date": datetime.utcnow().strftime("%Y-%m-%d"),
                "changes": [
                    "Initial release",
                    "4-operator FM synthesis",
                    "16-voice polyphony",
                    "MIDI USB Device/Host + BLE",
                    "Pattern sequencer",
                    "Virtual keyboard + touch UI",
                    "Preset management",
                    "OTA update support"
                ]
            }
        ]
    }
    
    manifest_path = output_dir / "manifest.json"
    with open(manifest_path, "w") as f:
        json.dump(manifest, f, indent=2)
    
    print(f"[OTA] Manifest created: {manifest_path}")
    print(f"[OTA] Firmware: {firmware_bin.name} ({firmware_size} bytes, SHA256: {firmware_sha256[:16]}...)")
    
    return manifest_path

def create_ota_package(build_dir, output_dir, version=None):
    """Create complete OTA package"""
    
    build_path = Path(build_dir)
    output_path = Path(output_dir)
    output_path.mkdir(parents=True, exist_ok=True)
    
    # Find firmware binary
    firmware_bin = find_firmware_bin(build_path)
    if not firmware_bin:
        print(f"[ERROR] No firmware binary found in {build_dir}")
        return False
    
    # Determine version
    if not version:
        version = get_git_version()
    
    print(f"[OTA] Creating package for version: {version}")
    print(f"[OTA] Firmware: {firmware_bin}")
    
    # Get build info
    build_info = get_build_info()
    
    # Create manifest
    manifest_path = create_manifest(version, firmware_bin, build_info, output_path)
    
    # Copy firmware binary to output with versioned name
    firmware_dest = output_path / f"{FIRMWARE_NAME}-{version}.bin"
    import shutil
    shutil.copy2(firmware_bin, firmware_dest)
    print(f"[OTA] Firmware copied to: {firmware_dest}")
    
    # Create assets directory structure
    assets_dir = output_path / "assets"
    assets_dir.mkdir(exist_ok=True)
    
    # Create placeholder assets (user should replace with real ones)
    for asset_name in ["icon.png", "banner.png", "screenshot1.png", "screenshot2.png"]:
        asset_path = assets_dir / asset_name
        if not asset_path.exists():
            # Create minimal placeholder
            with open(asset_path, "w") as f:
                f.write("PLACEHOLDER")
            print(f"[OTA] Created placeholder: {asset_name}")
    
    # Create OTA zip
    zip_name = f"{FIRMWARE_NAME}-{version}.ota.zip"
    zip_path = output_path / zip_name
    
    with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED) as zf:
        # Add manifest
        zf.write(manifest_path, "manifest.json")
        
        # Add firmware
        zf.write(firmware_dest, f"firmware/{FIRMWARE_NAME}-{version}.bin")
        
        # Add assets
        for asset in assets_dir.iterdir():
            if asset.is_file():
                zf.write(asset, f"assets/{asset.name}")
    
    print(f"\n[OTA] Package created: {zip_path}")
    print(f"[OTA] Size: {zip_path.stat().st_size / 1024:.1f} KB")
    
    # Verify package
    print("\n[OTA] Verifying package...")
    with zipfile.ZipFile(zip_path, 'r') as zf:
        for info in zf.infolist():
            print(f"  {info.filename} ({info.file_size} bytes)")
    
    # Generate installation instructions
    instructions = f"""
# OTA Package Installation

## For LAUNCHER 3.0.0 Store Submission

1. Upload `{zip_name}` to the M5Stack Launcher store
2. Fill in metadata:
   - Name: Little Seed by mdmarinato
   - Version: {version}
   - Device: Cardputer ADV
   - Category: Music / Instruments

## For Manual Installation (M5Burner)

1. Extract `{FIRMWARE_NAME}-{version}.bin` from the zip
2. Open M5Burner
3. Select Cardputer ADV
4. Flash the .bin file

## For Development (Direct Flash)

```bash
# PlatformIO
pio run -e cardputer-adv -t upload

# ESP-IDF
idf.py -p /dev/ttyUSB0 flash
```

## Verification

SHA256: {calculate_sha256(firmware_dest)}
Size: {firmware_dest.stat().st_size} bytes
"""
    
    instr_path = output_path / "INSTALL.md"
    with open(instr_path, "w") as f:
        f.write(instructions)
    
    print(f"[OTA] Instructions: {instr_path}")
    return True

def main():
    parser = argparse.ArgumentParser(description="Create OTA package for LAUNCHER 3.0.0")
    parser.add_argument("--build-dir", default="build", help="Build directory containing firmware.bin")
    parser.add_argument("--output-dir", default="build/ota", help="Output directory for OTA package")
    parser.add_argument("--version", help="Firmware version (default: git describe)")
    parser.add_argument("--clean", action="store_true", help="Clean output directory first")
    
    args = parser.parse_args()
    
    if args.clean:
        import shutil
        if Path(args.output_dir).exists():
            shutil.rmtree(args.output_dir)
    
    success = create_ota_package(args.build_dir, args.output_dir, args.version)
    
    if success:
        print("\n✅ OTA package created successfully!")
        print(f"📦 Ready for LAUNCHER 3.0.0 store submission")
        return 0
    else:
        print("\n❌ Failed to create OTA package")
        return 1

if __name__ == "__main__":
    sys.exit(main())