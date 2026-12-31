"""Check local Markdown paths, heading links and public download references."""

from pathlib import Path
import hashlib
import re
import subprocess
from urllib.parse import unquote, urlsplit


root = Path(__file__).resolve().parents[1]
entries = subprocess.check_output(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=root)
files = {root / name for name in entries.decode().split("\0") if name}
links = re.compile(r"\]\(<?([^\s)>]+)")
errors = []

# Ignore examples in fenced blocks. The guides use plain ATX headings.
pages = {
    path: re.sub(r"(?ms)^ *```[^\n]*\n.*?^ *```[^\n]*", "", path.read_text())
    for path in files if path.suffix == ".md" and path.is_file()
}
anchors = {
    path: {re.sub(r"[^\w -]", "", title.lower()).replace(" ", "-")
           for title in re.findall(r"^#{1,6} +(.+)$", prose, re.M)}
    for path, prose in pages.items()
}
download = "https://github.com/mdmarinato/littleseed/releases/download/"
manifests = {
    file.parent.name: {row.split()[-1] for row in file.read_text().splitlines() if row.strip()}
    for file in (root / "downloads").glob("v*/SHA256SUMS.txt")
}
# Keep release guides, local digests and public assets on the same tag.
public = {root / "README.md", root / "downloads/README.md", root / "docs/install.md", root / "docs/README.md"}
versions = set()
for source, prose in sorted(pages.items()):
    for link in links.findall(prose):
        target = urlsplit(link)
        if source in public:
            manual = re.match(r"https://github\.com/mdmarinato/littleseed/(?:blob|tree)/(v[\d.]+)/docs", link)
            if manual:
                versions.add(manual[1])
        if source in public and link.startswith(download):
            version, _, asset = link[len(download):].partition("/")
            versions.add(version)
            if version not in manifests or asset not in {"SHA256SUMS.txt", *manifests[version]}:
                errors.append(f"{source.relative_to(root)}: unrecorded download {link}")
        if target.scheme or target.netloc:
            continue
        path = unquote(target.path)
        base = root if path.startswith("/") else source.parent
        destination = (base / path.lstrip("/")).resolve() if path else source
        if source in public and destination.parent.parent == root / "downloads":
            versions.add(destination.parent.name)
        fragment = unquote(target.fragment)
        if not destination.is_relative_to(root) or not destination.exists() or (
            fragment and destination in pages and fragment not in anchors[destination]
        ):
            errors.append(f"{source.relative_to(root)}: {link}")

candidate = "<!-- source-candidate-no-assets -->" in (root / "downloads/README.md").read_text()
ota = "<!-- ota-only -->" in (root / "downloads/README.md").read_text()
if candidate or ota:
    legacy_assets = {".bin", ".fwsc", ".elf", ".wav", ".mp3", ".flac", ".ogg", ".mid", ".midi", ".zip", ".seed"}
    if (candidate and versions) or any(p.suffix.lower() in legacy_assets for p in files):
        errors.append("Inconsistent release marker or unexpected firmware/music archive")
    if any((root / "data/references" / old) in files for old in (
            "casepeat_subculture_midi_database.json", "rhythm-studies-01.json", "rhythm-studies-02.json")):
        errors.append("Source tree contains retired reference datasets")
if candidate:
    simulator = (root / "simulator/page.html").read_text()
    if "releases/latest/download/" in simulator or "source candidate · no firmware download" not in simulator:
        errors.append("Source candidate simulator must not offer old firmware")
elif len(versions) != 1:
    errors.append(f"Expected one release version across downloads, checksums and manuals, found {sorted(versions)}")
else:
    version = next(iter(versions))
    folder = root / "downloads" / version
    simulator = (root / "simulator/page.html").read_text()
    if 'href="https://github.com/mdmarinato/littleseed/releases/latest/download/littleseed.bin"' not in simulator:
        errors.append("simulator/page.html: expected the latest stable firmware link")
    firmware = folder / "littleseed.bin"
    sums = folder / "SHA256SUMS.txt"
    if ota:
        expected_manifest = "fe770b1be690f93d5a83e0aee8de721e9ff6e1c4178d963553e5c7d3eb79490a"
        assets = {"LittleSeed-0.9.0-relink.zip", "NOTICES.md", "littleseed.bin"}
        if (version != "v0.9.0" or manifests.get(version) != assets
                or hashlib.sha256(sums.read_bytes()).hexdigest() != expected_manifest):
            errors.append("OTA inventory or manifest does not match the public release")
        else:
            digests = {name: digest for digest, name in map(str.split, sums.read_text().splitlines())}
            notices = root / "tools/ota-release/NOTICES.md"
            if hashlib.sha256(notices.read_bytes()).hexdigest() != digests["NOTICES.md"]:
                errors.append("OTA notices differ from the public release")
            for guide in ("README.md", "docs/install.md", "downloads/README.md", "downloads/v0.9.0/README.md"):
                text = (root / guide).read_text()
                if digests["littleseed.bin"] not in text or download + version + "/littleseed.bin" not in text:
                    errors.append(f"{guide}: wrong or missing OTA application or digest")
    elif not firmware.is_file() or not sums.is_file():
        errors.append(f"{version}: missing firmware or checksums")
    else:
        expected = hashlib.sha256(firmware.read_bytes()).hexdigest() + "  littleseed.bin"
        entries = [line for line in sums.read_text().splitlines() if line.endswith("  littleseed.bin")]
        if entries != [expected]:
            errors.append(f"{version}: firmware checksum mismatch or duplicate entry")

if errors:
    raise SystemExit("Invalid references:\n" + "\n".join(errors))
print("Local Markdown links and public download references verified.")
