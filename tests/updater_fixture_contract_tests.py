"""Keep the updater integration target bound to its documented old-version fixture."""
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parents[1]
makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
preparation = (ROOT / "scripts" / "prepare-updater-test-fixtures.ps1").read_text(encoding="utf-8")
test_source = (ROOT / "tests" / "updater_windows_tests.cpp").read_text(encoding="utf-8")
fixture_builder = (ROOT / "tests" / "build_production_update_fixture.ps1").read_text(encoding="utf-8")
installer_source = (ROOT / "installer" / "setup.nsi").read_text(encoding="utf-8")
target_start = makefile.index("updater-windows-test:")
target_end = makefile.find("\n\n", target_start)
target = makefile[target_start:target_end]

checks = [
    ("EBR_TEST_PREVIOUS_APP ?= build/gui-test/baseline-test-executable.exe" in makefile,
     "Make defaults to the preserved v1.4.0 fixture"),
    ('test -f "$(EBR_TEST_PREVIOUS_APP)"' in target,
     "updater target fails clearly if the disposable old-version fixture is missing"),
    ('cygpath -aw "$(EBR_TEST_PREVIOUS_APP)"' in target,
     "updater test receives the explicitly selected fixture path"),
    ('Copy-Item -LiteralPath $baselineTestExecutable -Destination (Join-Path $release \'EyeBreakReminder.exe\')' in preparation,
     "fixture preparation preserves a copy of the v1.4.0 baseline before building the newer fixture"),
    ('copiedVersion==L"1.4.0"||copiedVersion==L"1.4.0.0"' in test_source,
     "updater test independently verifies the fixture product version"),
    ("'/oname=$StageExe'" in fixture_builder and 'expectedInstalledFileDirective' in fixture_builder,
     "updater fixture builder accepts the installer-owned staged executable name"),
    ('File "/oname=$StageExe" "${EB_APPLICATION_EXE}"' in installer_source and '"/oname=$4"' not in fixture_builder,
     "test-only successor installer embeds the selected executable using the current staging directive"),
    ('EBR_TEST_PREVIOUS_APP="$$(cygpath -aw build/gui-test/EyeBreakReminder.exe)"' not in target,
     "updater target does not pass the current GUI candidate as an old-version baseline"),
]

for passed, message in checks:
    print(f"{'PASS' if passed else 'FAIL'}: {message}")
if not all(passed for passed, _ in checks):
    sys.exit(1)
print(f"PASS: {len(checks)} updater fixture contract assertions")
