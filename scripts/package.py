"""Package only the actual compiled Windows files and complete source."""
from pathlib import Path
import zipfile, hashlib, argparse
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--release-dir',type=Path,default=root/'release')
parser.add_argument('--webview2',action='store_true')
args=parser.parse_args()
release=args.release_dir
# Original output directory for legacy callers is the default above.
for name in ['EyeBreakReminder.exe','EyeBreakReminder-Setup-x64.exe']:
 if not (release/name).is_file():raise RuntimeError('Build required: '+name)
with zipfile.ZipFile(release/'EyeBreakReminder-Portable-x64.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9) as archive:
 archive.write(release/'EyeBreakReminder.exe','EyeBreakReminder.exe')
 archive.write(root/'README.md','README.md')
 for name in ['PRIVACY.md','VERIFICATION.md','THIRD-PARTY-LICENSES.txt']:
  archive.write(root/'docs'/name,name)
 if args.webview2:
  archive.write(root/'docs/WEBVIEW2-LOADER-LICENSE.txt','WEBVIEW2-LOADER-LICENSE.txt')
 trust=(root/'src'/'update_trust.hpp').read_text(encoding='ascii')
 if 'inline constexpr bool ProductionUpdateKeyProvisioned=false;' in trust:
  status='DEVELOPMENT CANDIDATE. Authenticode is unsigned and the production update-manifest trust key is not provisioned. This build refuses update offers and is not for production release.\n'
 elif 'inline constexpr bool ProductionUpdateKeyProvisioned=true;' in trust:
  status='The production update-manifest trust key is embedded. Authenticode status is separate and must be verified independently. Release manifest and signature must accompany this payload.\n'
 else:
  raise RuntimeError('Cannot determine the production update trust state; refusing to label the package.')
 archive.writestr('SIGNING-STATUS.txt',status)
# Build outputs, local tool folders and signing secrets never belong in the source archive (mirrors .gitignore). The test
# binary is tests/core-tests on Linux and tests/core-tests.exe when MinGW builds it on Windows.
EXCLUDED_DIRS={'release','build','dist','__pycache__'}
EXCLUDED_SUFFIXES={'.exe','.dll','.o','.obj','.pdb','.zip','.tmp','.pyc','.pfx','.pem','.p12','.key'}
def in_source(relative):
 # A linked worktree stores its Git metadata in a root .git text file. Never
 # ship that machine-specific pointer, while keeping the public CI workflow.
 if relative==Path('.git'):return False
 if any(p in EXCLUDED_DIRS or (p.startswith('.') and p!='.github') for p in relative.parts[:-1]):return False
 # Candidate-specific screenshots/logs belong to retained CI evidence, not the
 # reusable source distribution; the current verification report cites its
 # immutable artifact instead of copying stale run identities into the archive.
 if relative.as_posix().startswith(('docs/evidence/v1.3.0-final-pre-release/','docs/evidence/v1.3.0-exhaustive-final/')):return False
 # Final verification reports can cite this archive's digest. Exclude them so
 # the manifest stays reproducible and the source ZIP never becomes self-referential.
 if relative in {Path('docs/FINAL_PRE_RELEASE_VERIFICATION.md'),Path('docs/V1.2.1_HOTFIX_VERIFICATION.md'),Path('docs/V1.3.0_FINAL_PRE_RELEASE_VERIFICATION.md'),Path('docs/V1.3.0_EXHAUSTIVE_FINAL_TEST_REPORT.md'),Path('docs/V1.3.0_COMPLETION_PROGRESS.md'),Path('docs/V1.3.0_AUTONOMOUS_COMPLETION_PROGRESS.md'),Path('docs/V1.3.0_FINAL_COMPLETION_AUDIT.md'),Path('docs/V1.4.0_FINAL_PRE_RELEASE_VERIFICATION.md'),Path('docs/V1.4.0_COMPLETION_PROGRESS.md'),Path('docs/V1.4.0_AUTONOMOUS_COMPLETION_PROGRESS.md'),Path('docs/V1.4.0_FINAL_COMPLETION_AUDIT.md'),Path('docs/V1.4.0_ACCEPTANCE_MATRIX.json'),Path('docs/V2.1.1_RELEASE_READINESS.md'),Path('docs/V2.1.1_RELEASE_PROVENANCE.md'),Path('docs/evidence/v1.3.0-exhaustive-final/acceptance-matrix.json')}:return False
 return relative!=Path('tests/core-tests') and relative.suffix.lower() not in EXCLUDED_SUFFIXES
with zipfile.ZipFile(release/'EyeBreakReminder-Source.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9) as archive:
 for path in sorted(root.rglob('*')):
  relative=path.relative_to(root)
  if not path.is_file() or not in_source(relative):continue
  archive.write(path,Path('EyeBreakReminder')/relative)
names=['EyeBreakReminder.exe','EyeBreakReminder-Setup-x64.exe','EyeBreakReminder-Portable-x64.zip','EyeBreakReminder-Source.zip']
(release/'EyeBreakReminder-SHA256.txt').write_text(''.join(hashlib.sha256((release/name).read_bytes()).hexdigest()+'  '+name+'\n' for name in names))
for name in names:print(name,(release/name).stat().st_size,'bytes')
