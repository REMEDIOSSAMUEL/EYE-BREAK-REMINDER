"""Set consistent release metadata without building or publishing anything."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
if len(sys.argv) != 2 or not re.fullmatch(r"\d+\.\d+\.\d+", sys.argv[1]):
    raise SystemExit("Usage: python3 scripts/set-version.py X.Y.Z")
new = sys.argv[1]
if any(int(part) > 65535 for part in new.split(".")):
    raise SystemExit("Each Windows version component must be at most 65535")
version_path = root / "VERSION"
version_bytes = version_path.read_bytes()
old = version_bytes.decode("utf-8").strip()
changes = []
for name in ["src/app.manifest", "src/resources.rc", "installer/setup.nsi", "README.md"]:
    path = root / name
    original = path.read_bytes().decode("utf-8")
    if name == "src/app.manifest":
        updated, count = re.subn(
            r'(?<=<assemblyIdentity name="EyeBreakReminder" version=")[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+',
            new + ".0",
            original,
            count=1,
        )
        if count != 1:
            raise SystemExit("Expected the application manifest identity version exactly once")
    elif name == "src/resources.rc":
        updated = original
        patterns = [
            (r'(?m)^(#define EB_VERSION_NUMBER )\d+,\d+,\d+,\d+$', r'\g<1>' + new.replace(".", ",") + ",0", 2),
            (r'(?m)^(#define EB_FILE_VERSION ")[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+(\\0")$', r'\g<1>' + new + r'.0\g<2>', 2),
            (r'(?m)^(#define EB_PRODUCT_VERSION ")[0-9]+\.[0-9]+\.[0-9]+(\\0")$', r'\g<1>' + new + r'\g<2>', 2),
        ]
        for pattern, replacement, expected in patterns:
            updated, count = re.subn(pattern, replacement, updated)
            if count != expected:
                raise SystemExit(f"Expected {expected} version declarations in {name}; found {count}")
    elif name == "installer/setup.nsi":
        updated = original
        for define, components, replacement in (
            ("EB_SETUP_VERSION", 4, new + ".0"),
            ("EB_PRODUCT_VERSION", 3, new),
        ):
            pattern = rf'(?m)^([ \t]*!define {define} ")[0-9]+(?:\.[0-9]+){{{components-1}}}("[ \t]*)$'
            updated, count = re.subn(pattern, rf"\g<1>{replacement}\g<2>", updated)
            if count != 2:
                raise SystemExit(f"Expected both conditional {define} declarations in {name}; found {count}")
    elif name == "README.md":
        updated, count = re.subn(
            rf"(?m)^(# Eye Break Reminder ){re.escape(old)}( — Windows 11 x64)(\r?)$",
            rf"\g<1>{new}\g<2>\g<3>",
            original,
            count=1,
        )
        if count != 1:
            raise SystemExit(f"Expected current product version title missing from {name}; reconcile metadata first")
    else:
        updated = original.replace(old, new).replace(old.replace(".", ",") + ",0", new.replace(".", ",") + ",0")
    changes.append((path, updated))
for path, updated in changes:
    path.write_bytes(updated.encode("utf-8"))
version_newline = b"\r\n" if b"\r\n" in version_bytes else b"\n"
version_path.write_bytes(new.encode("utf-8") + version_newline)
print(f"Version {old} -> {new}. Update CHANGELOG.md and verification notes before packaging.")
