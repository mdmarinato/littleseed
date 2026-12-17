"""Check local Markdown paths, heading links and public download references."""

from pathlib import Path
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
versions = set()
for source, prose in sorted(pages.items()):
    for link in links.findall(prose):
        target = urlsplit(link)
        if link.startswith(download) and source in (root / "README.md", root / "docs/install.md"):
            version, _, asset = link[len(download):].partition("/")
            versions.add(version)
            if version not in manifests or asset not in {"SHA256SUMS.txt", *manifests[version]}:
                errors.append(f"{source.relative_to(root)}: unrecorded download {link}")
        if target.scheme or target.netloc:
            continue
        path = unquote(target.path)
        base = root if path.startswith("/") else source.parent
        destination = (base / path.lstrip("/")).resolve() if path else source
        fragment = unquote(target.fragment)
        if not destination.exists() or (fragment and destination in pages and fragment not in anchors[destination]):
            errors.append(f"{source.relative_to(root)}: {link}")

if len(versions) != 1:
    errors.append(f"Expected one public download version in README and install guide, found {sorted(versions)}")
if errors:
    raise SystemExit("Invalid references:\n" + "\n".join(errors))
print("Local Markdown links and public download references verified.")
