"""Guard the NSIS payload staging and commit order without executing an installer."""
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
script = (ROOT / "installer" / "setup.nsi").read_text(encoding="utf-8")
start = script.index('Section "Eye Break Reminder (required)" MainSection')
end = script.index('Section /o "Desktop shortcut"', start)
section = script[start:end]
failure = section.index("install_files_failed:")
commit_names = ("StageReadme", "StagePrivacy", "StageVerification", "StageUninstaller", "StageExe")
expected_stage = (
    'File "/oname=$StageExe" "${EB_APPLICATION_EXE}"',
    'File "/oname=$StageReadme" "${EB_PROJECT_ROOT}\\README.md"',
    'File "/oname=$StagePrivacy" "${EB_PROJECT_ROOT}\\docs\\PRIVACY.md"',
    'File "/oname=$StageVerification" "${EB_PROJECT_ROOT}\\docs\\VERIFICATION.md"',
    'WriteUninstaller "$StageUninstaller"',
)
checks = []


def check(condition: bool, message: str) -> None:
    checks.append((condition, message))


for variable in commit_names:
    check(re.search(rf"^Var {variable}$", script, re.MULTILINE) is not None,
          f"{variable} has installer-owned staging state")

staged_positions = [section.find(operation) for operation in expected_stage]
first_destination_commit = section.find('System::Call \'kernel32::MoveFileExW')
check(all(position >= 0 for position in staged_positions), "all required payloads and uninstaller are staged")
check(first_destination_commit >= 0 and all(position < first_destination_commit for position in staged_positions),
      "all payload extraction completes before any installed file is replaced")

move_lines = [line.strip() for line in section[:failure].splitlines()
              if "MoveFileExW" in line and '"$INSTDIR\\' in line]
destinations = [re.search(r'w "\$INSTDIR\\([^\"]+)"', line).group(1)
                for line in move_lines if re.search(r'w "\$INSTDIR\\([^\"]+)"', line)]
check(destinations == ["README.md", "PRIVACY.md", "VERIFICATION.md", "Uninstall.exe", "EyeBreakReminder.exe"],
      "the executable is the final installed payload commit")

exe_commit = section.find('System::Call \'kernel32::MoveFileExW(w "$StageExe"')
check(exe_commit >= 0, "the staged executable has an atomic replacement step")
if exe_commit >= 0:
    executable_commit_end = section.find('StrCpy $StageExe ""', exe_commit)
    after_executable_commit = section[executable_commit_end + len('StrCpy $StageExe ""'):failure]
    check(not re.search(r"^\s*(?:File|WriteUninstaller)\b", after_executable_commit, re.MULTILINE),
          "no later payload extraction or uninstaller generation can fail after executable replacement")
    check("IfErrors install_files_failed" not in after_executable_commit,
          "no late installer failure branch reports failure after executable replacement")

handler = section[failure:]
for variable in commit_names:
    check(f'Delete "${variable}"' in handler, f"failure cleanup removes the staged {variable} file")
check("SetErrorLevel 22" in handler and re.search(r"^\s*Abort\s*$", handler, re.MULTILINE) is not None,
      "file-stage failures are reported with the established nonzero installer result")

abort_handler = re.search(r"Function EBR_InstallAbortCleanup\s*(.*?)\s*FunctionEnd", script, re.DOTALL)
check("!define MUI_CUSTOMFUNCTION_ABORT EBR_InstallAbortCleanup" in script and abort_handler is not None,
      "interactive cancellation is connected to its cleanup handler")
if abort_handler:
    for variable in commit_names:
        check(f'Delete "${variable}"' in abort_handler.group(1),
              f"interactive cancellation removes staged {variable}")

for passed, message in checks:
    print(f"{'PASS' if passed else 'FAIL'}: {message}")
if not all(passed for passed, _ in checks):
    sys.exit(1)
print(f"PASS: {len(checks)} installer transaction policy assertions")
