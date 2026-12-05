"""Verify real Windows PE files/resources and packaged bytes; no Windows runtime test."""
from pathlib import Path
import struct, hashlib, json, zipfile, argparse, xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--release-dir',type=Path,default=ROOT/'release')
parser.add_argument('--webview2',action='store_true')
args=parser.parse_args()
RELEASE=args.release_dir
checks=0

def require(value,message):
 global checks
 if not value: raise RuntimeError(message)
 checks+=1

class PE:
 def __init__(self,path):
  self.path=path;self.data=path.read_bytes();d=self.data
  require(d[:2]==b'MZ',f'{path.name}: DOS signature')
  self.pe=struct.unpack_from('<I',d,0x3c)[0]
  require(d[self.pe:self.pe+4]==b'PE\0\0',f'{path.name}: PE signature')
  self.timestamp=struct.unpack_from('<I',d,self.pe+8)[0]
  self.machine,self.count=struct.unpack_from('<HH',d,self.pe+4)
  self.optional=self.pe+24;self.optional_size=struct.unpack_from('<H',d,self.pe+20)[0]
  self.magic=struct.unpack_from('<H',d,self.optional)[0]
  require(self.magic in (0x10b,0x20b),f'{path.name}: optional header')
  self.subsystem,self.flags=struct.unpack_from('<HH',d,self.optional+68)
  self.directories=self.optional+(112 if self.magic==0x20b else 96)
  self.sections=[]
  for i in range(self.count):
   at=self.optional+self.optional_size+i*40
   name=d[at:at+8].rstrip(b'\0').decode('ascii')
   virtual_size,rva,size,offset=struct.unpack_from('<IIII',d,at+8)
   self.sections.append((name,rva,virtual_size,size,offset))
 def directory(self,index):return struct.unpack_from('<II',self.data,self.directories+index*8)
 def offset(self,rva):
  for _,at,virtual,size,offset in self.sections:
   if at<=rva<at+max(virtual,size):
    delta=rva-at
    require(delta<size,'RVA outside section raw bytes')
    return offset+delta
  raise RuntimeError(f'Unmapped RVA {rva:x}')
 def imports(self):
  rva,size=self.directory(1)
  if not rva:return []
  at=self.offset(rva);result=[]
  while True:
   entry=struct.unpack_from('<IIIII',self.data,at)
   if not any(entry):break
   start=self.offset(entry[3]);end=self.data.index(b'\0',start)
   result.append(self.data[start:end].decode('ascii'));at+=20
  return result
 def resources(self):
  rva,size=self.directory(2)
  require(rva!=0,'Resources embedded')
  base=self.offset(rva);out={}
  def walk(relative,path):
   named,ids=struct.unpack_from('<HH',self.data,base+relative+12)
   for i in range(named+ids):
    name,target=struct.unpack_from('<II',self.data,base+relative+16+i*8)
    if name&0x80000000:
     loc=base+(name&0x7fffffff);n=struct.unpack_from('<H',self.data,loc)[0]
     key=self.data[loc+2:loc+2+2*n].decode('utf-16le')
    else:key=name
    route=path+(key,)
    if target&0x80000000:walk(target&0x7fffffff,route)
    else:
     data_rva,length,_,_=struct.unpack_from('<IIII',self.data,base+target)
     raw=self.offset(data_rva);out[route]=self.data[raw:raw+length]
  walk(0,());return out

app=PE(RELEASE/'EyeBreakReminder.exe')
require(app.machine==0x8664 and app.magic==0x20b,'Application must be x64 PE32+')
if args.webview2:
 rva,size=app.directory(6)
 require(rva!=0 and size%28==0,'MSVC debug directory identifies deterministic linking')
 offset=app.offset(rva)
 require(any(struct.unpack_from('<I',app.data,offset+i+12)[0]==16 for i in range(0,size,28)),
         'MSVC reproducible-build marker (IMAGE_DEBUG_TYPE_REPRO)')
else:
 require(app.timestamp==0,'Application PE timestamp is normalized for deterministic builds')
require(app.subsystem==2,'Application must use Windows GUI subsystem')
require(app.flags&0x160==0x160,'ASLR, NX and high-entropy VA flags')
require(app.directory(4)==(0,0),'Expected unsigned release')
imports=app.imports()
allowed={'advapi32.dll','bcrypt.dll','comctl32.dll','comdlg32.dll','dwmapi.dll','gdi32.dll','gdiplus.dll','kernel32.dll','msvcrt.dll','ole32.dll','oleaut32.dll','shell32.dll','user32.dll','wtsapi32.dll','winmm.dll','uxtheme.dll','winhttp.dll','version.dll'}
if args.webview2: allowed.add('shlwapi.dll')
require(all(d.lower() in allowed or d.lower().startswith(('api-ms-win-','ext-ms-win-')) for d in imports),'Only built-in Windows DLLs and OS API-set contracts')
require('comdlg32.dll' in {d.lower() for d in imports},'Native Windows common-dialog library is linked for ChooseColorW')
require(not any('libgcc' in d.lower() or 'libstdc++' in d.lower() for d in imports),'No external GCC/C++ runtime DLLs')
resources=app.resources()
def resource(kind,name):
 matches=[v for k,v in resources.items() if k[0]==kind and k[1]==name]
 require(len(matches)==1,f'Embedded resource {kind}/{name}')
 return matches[0]
manifest=resource(24,1);ET.fromstring(manifest)
require(b'level="asInvoker"' in manifest,'Standard-user manifest')
require(b'PerMonitorV2' in manifest and b'processorArchitecture="amd64"' in manifest,'DPI/x64 manifest')
require(b'Microsoft.Windows.Common-Controls' in manifest,'Visual styles activation manifest')
version=resource(16,1)
release_version=(ROOT/'VERSION').read_text().strip()
if args.webview2:
 require(resource(10,300)==(ROOT/'src/web_surface.html').read_bytes(),'Embedded local browser document matches source')
 require(resource(10,301)==(ROOT/'docs/WEBVIEW2-LOADER-LICENSE.txt').read_bytes(),'Embedded WebView2 loader licence matches source')
for value in ['Eye Break Reminder',release_version,release_version+'.0']:
 require(value.encode('utf-16le') in version,'Version metadata '+value)
require('CompanyName'.encode('utf-16le') not in version and 'LegalCopyright'.encode('utf-16le') not in version,'No invented publisher/copyright')
group=resource(14,1);reserved,kind,count=struct.unpack_from('<HHH',group)
require(kind==1 and count==9,'Nine embedded icon images')
sizes=set()
for i in range(count):
 width,height=struct.unpack_from('<BB',group,6+i*14);sizes.add((width or 256,height or 256))
require(sizes=={(n,n) for n in [16,20,24,32,40,48,64,128,256]},'Embedded icon dimensions')
for i,name in enumerate(['Gentle','Bell','Chime','Clear','Soft']):
 require(resource(10,101+i)==(ROOT/'assets'/f'{name}.wav').read_bytes(),'Embedded sound bytes '+name)
installer_path=RELEASE/'EyeBreakReminder-Setup-x64.exe'
if installer_path.exists():
 installer=PE(installer_path)
 require(installer.subsystem==2,'Installer uses Windows GUI subsystem')
 require(installer.machine==0x14c,'NSIS standard x86 bootstrap architecture reported honestly')
 require(installer.directory(4)==(0,0),'Installer unsigned')
 script=(ROOT/'installer/setup.nsi').read_text()
 require('IsNativeAMD64' in script and '22000' in script,'Installer restricts native Windows 11 x64')
 require('RequestExecutionLevel user' in script,'Per-user non-elevated installer')
 require('"DisplayVersion" "${EB_PRODUCT_VERSION}"' in script,'Installed Apps version follows the installer product version')
for name in ['EyeBreakReminder-Portable-x64.zip','EyeBreakReminder-Source.zip']:
 path=RELEASE/name
 if path.exists():
  with zipfile.ZipFile(path) as archive:
   require(archive.testzip() is None,'Archive CRCs '+name)
   names=archive.namelist()
   if 'Portable' in name:
    require(archive.read('EyeBreakReminder.exe')==app.data,'Portable executable matches actual verified build')
   else:
    require('EyeBreakReminder/src/app.cpp' in names and 'EyeBreakReminder/tests/core_tests.cpp' in names,'Complete source/tests in archive')
    require('EyeBreakReminder/.git' not in names,'Source archive excludes the local Git pointer file')
    require('EyeBreakReminder/.github/workflows/windows-pre-release-validation.yml' in names,'Source archive includes the public Windows validation workflow')
    require('EyeBreakReminder/.github/workflows/windows-v1.4.0-updater-acceptance.yml' in names,'Source archive includes the integrated updater release acceptance workflow')
    require('EyeBreakReminder/.github/workflows/windows-v1.4.0-update-failure-edges.yml' in names,'Source archive includes the manual signed-transaction, recovery and development-candidate build/audit workflow')
    require('EyeBreakReminder/docs/UPDATE_SIGNING_AND_KEY_MANAGEMENT.md' in names,'Source archive includes the offline update-signing and key-management procedure')
    require('EyeBreakReminder/tests/windows_v1_4_updater_acceptance.ps1' in names,'Source archive includes disposable installed/portable updater acceptance')
    require('EyeBreakReminder/tests/windows_v1_3_to_v1_4_upgrade_acceptance.ps1' in names,'Source archive includes the actual v1.3.0-to-v1.4.0 upgrade acceptance')
    require('EyeBreakReminder/scripts/prepare-updater-test-fixtures.ps1' in names,'Source archive includes reproducible local update fixture preparation')
    require('EyeBreakReminder/.github/workflows/windows-v1.2.1-hotfix-validation.yml' in names,'Source archive includes the USER-object hotfix validation workflow')
    require('EyeBreakReminder/tests/windows_break_user_resource_soak.ps1' in names,'Source archive includes the comparative scheduled resource soak')
    require('EyeBreakReminder/docs/FINAL_PRE_RELEASE_VERIFICATION.md' not in names,'Final verification report is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V1.2.1_HOTFIX_VERIFICATION.md' not in names,'Hotfix verification report is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V1.3.0_FINAL_PRE_RELEASE_VERIFICATION.md' not in names,'v1.3.0 final pre-release report is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V1.4.0_FINAL_PRE_RELEASE_VERIFICATION.md' not in names,'v1.4.0 final pre-release report is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V1.4.0_AUTONOMOUS_COMPLETION_PROGRESS.md' not in names,'v1.4.0 live progress log is excluded from the reusable source archive')
    require('EyeBreakReminder/docs/V1.4.0_ACCEPTANCE_MATRIX.json' not in names,'v1.4.0 live acceptance matrix is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V1.4.0_FINAL_COMPLETION_AUDIT.md' not in names,'v1.4.0 final audit is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V2.1.1_RELEASE_READINESS.md' not in names,'Current v2.1.1 readiness evidence is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V2.1.1_RELEASE_PROVENANCE.md' not in names,'Current v2.1.1 artifact provenance is excluded to avoid a self-referential source ZIP digest')
    require('EyeBreakReminder/docs/V1.4.0_COMPLETION_PROGRESS.md' not in names,'Operational v1.4.0 progress notes are excluded from the public source archive')
    require('EyeBreakReminder/docs/V1.3.0_COMPLETION_PROGRESS.md' not in names,'Operational completion progress log is excluded from the public source snapshot')
    require('EyeBreakReminder/docs/V1.3.0_AUTONOMOUS_COMPLETION_PROGRESS.md' not in names,'Autonomous completion progress log is excluded from the public source snapshot')
    require('EyeBreakReminder/docs/V1.3.0_FINAL_COMPLETION_AUDIT.md' not in names,'Final completion audit is excluded to avoid a self-referential source ZIP digest')
    require(not any('/release/' in p or p.endswith('/core-tests') for p in names),'Source archive excludes build outputs')
    # No compiled test binary (Linux or Windows name), other binaries, archives, temporary files, signing secrets or tool folders.
    banned=('.exe','.dll','.o','.obj','.pdb','.zip','.tmp','.pyc','.pfx','.pem','.p12','.key')
    require(not any(p.lower().endswith(banned) or any(part in {'build','dist','__pycache__'} or (part.startswith('.') and part!='.github') for part in p.split('/')[1:-1]) for p in names),'Source archive has no binaries, build outputs, secrets or tool folders')
    # Everything needed to build, test and package is present: sources, test sources, scripts, installer, assets, documentation.
    excluded_reports={Path('docs/FINAL_PRE_RELEASE_VERIFICATION.md'),Path('docs/V1.2.1_HOTFIX_VERIFICATION.md'),Path('docs/V1.3.0_FINAL_PRE_RELEASE_VERIFICATION.md'),Path('docs/V1.3.0_EXHAUSTIVE_FINAL_TEST_REPORT.md'),Path('docs/V1.3.0_COMPLETION_PROGRESS.md'),Path('docs/V1.3.0_AUTONOMOUS_COMPLETION_PROGRESS.md'),Path('docs/V1.3.0_FINAL_COMPLETION_AUDIT.md'),Path('docs/V1.4.0_FINAL_PRE_RELEASE_VERIFICATION.md'),Path('docs/V1.4.0_COMPLETION_PROGRESS.md'),Path('docs/V1.4.0_AUTONOMOUS_COMPLETION_PROGRESS.md'),Path('docs/V1.4.0_ACCEPTANCE_MATRIX.json'),Path('docs/V1.4.0_FINAL_COMPLETION_AUDIT.md'),Path('docs/V2.1.1_RELEASE_READINESS.md'),Path('docs/V2.1.1_RELEASE_PROVENANCE.md'),Path('docs/evidence/v1.3.0-exhaustive-final/acceptance-matrix.json')}
    excluded_evidence_prefixes=('docs/evidence/v1.3.0-final-pre-release/','docs/evidence/v1.3.0-exhaustive-final/')
    def is_excluded_evidence(relative):return any(relative.as_posix().startswith(prefix) for prefix in excluded_evidence_prefixes)
    require(not any(name.startswith(tuple('EyeBreakReminder/'+p for p in excluded_evidence_prefixes)) for name in names),'Source archive excludes candidate-specific v1.3.0 run evidence with older artifact identities')
    shipped={str(f.relative_to(ROOT)).replace('\\','/') for d in ['src','scripts','installer','assets','docs'] for f in (ROOT/d).rglob('*') if f.is_file() and not f.name.lower().endswith(banned) and '__pycache__' not in f.parts and f.relative_to(ROOT) not in excluded_reports and not is_excluded_evidence(f.relative_to(ROOT))}
    shipped|={'tests/core_tests.cpp','tests/github_updater_smoke.cpp','tests/updater_windows_tests.cpp','tests/updater_failing_installer.cpp','tests/updater_failing_installer.rc','tests/windows_v1_4_updater_acceptance.ps1','tests/windows_v1_3_to_v1_4_upgrade_acceptance.ps1','Makefile','VERSION','README.md','CHANGELOG.md','CONTRIBUTING.md','.editorconfig','.gitattributes','.gitignore'}
    missing=sorted(p for p in shipped if 'EyeBreakReminder/'+p not in names)
    require(not missing,'Source archive is missing '+', '.join(missing))
    excluded_dirs={'release','build','dist','__pycache__'}
    excluded_suffixes={'.exe','.dll','.o','.obj','.pdb','.zip','.tmp','.pyc','.pfx','.pem','.p12','.key'}
    def include_source(relative):
     parts=relative.parts
     if relative==Path('.git'):return False
     if any(p in excluded_dirs or (p.startswith('.') and p!='.github') for p in parts[:-1]):return False
     if relative in excluded_reports:return False
     if is_excluded_evidence(relative):return False
     if relative==Path('tests/core-tests') or relative.suffix.lower() in excluded_suffixes:return False
     return True
    expected_source={str(path.relative_to(ROOT)).replace('\\','/') for path in ROOT.rglob('*') if path.is_file() and include_source(path.relative_to(ROOT))}
    actual_source={name[len('EyeBreakReminder/'):] for name in names if name.startswith('EyeBreakReminder/')}
    require(actual_source==expected_source,'Source ZIP file list exactly matches the package policy for this checked-out source snapshot')
    for relative in sorted(expected_source):
     require(archive.read('EyeBreakReminder/'+relative)==(ROOT/Path(relative)).read_bytes(),'Source ZIP bytes match checked-out source '+relative)
hashes=RELEASE/'EyeBreakReminder-SHA256.txt'
if hashes.exists():
 for line in hashes.read_text().splitlines():
  digest,name=line.split('  ',1)
  require(hashlib.sha256((RELEASE/name).read_bytes()).hexdigest()==digest,'SHA256 '+name)
report={'application':'EyeBreakReminder.exe','machine':'AMD64 / x64','subsystem':'Windows GUI','windows_dll_imports':imports,'embedded_icon_sizes':sorted(sizes),'embedded_alarm_count':5,'unsigned':True,'runtime_tested_by_this_script':False,'binary_and_package_assertions_passed':checks}
(RELEASE/'BINARY-VERIFICATION.json').write_text(json.dumps(report,indent=2)+'\n')
print(f'PASS: {checks} binary/package assertions. Actual x64 Windows GUI executable; ChooseColorW common-dialog library linked; 5 embedded sounds; 9 icon sizes. Runtime checks are reported separately.')
