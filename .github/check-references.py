"""Check local inline Markdown links."""

from pathlib import Path
import re
import subprocess
from urllib.parse import unquote, urlsplit


root = Path(__file__).resolve().parents[1]
tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=root)
files = [root / name for name in tracked.decode().split("\0") if name]
links = re.compile(r"\]\(<?([^\s)>]+)")
errors = []

for source in sorted(path for path in files if path.suffix == ".md"):
    prose = re.sub(r"(?ms)^ *```[^\n]*\n.*?^ *```[^\n]*", "", source.read_text())
    for link in links.findall(prose):
        target = urlsplit(link)
        if not target.scheme and not target.netloc and target.path:
            path = unquote(target.path)
            destination = root / path.lstrip("/") if path.startswith("/") else source.parent / path
            if not destination.exists():
                errors.append(f"{source.relative_to(root)}: {link}")

if errors:
    raise SystemExit("Missing local references:\n" + "\n".join(errors))
print("Local Markdown links verified.")
