CROSS_CXX ?= x86_64-w64-mingw32-g++
WINDRES ?= x86_64-w64-mingw32-windres
MAKENSIS ?= makensis
HOST_CXX ?= g++
PYTHON ?= python3
STRIP ?= x86_64-w64-mingw32-strip
UPDATER_SMOKE_ARGS ?=
EBR_TEST_PREVIOUS_APP ?= build/gui-test/baseline-test-executable.exe
FLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -municode -mwindows -static -static-libgcc -static-libstdc++ -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE
LIBS = -lcomctl32 -lcomdlg32 -ldwmapi -lwtsapi32 -lwinmm -lgdiplus -lshell32 -lole32 -loleaut32 -luuid -ladvapi32 -luxtheme -lwinhttp -lversion -lbcrypt
APP_HEADERS = src/direct_text.hpp src/fluent.hpp src/tray_icon.hpp src/fluent_overview.inc src/statistics.hpp src/statistics_dashboard.inc src/statistics_calendar.inc src/core.hpp src/fullscreen.hpp src/input_idle.hpp src/theme.hpp src/update_checker.hpp src/update_manifest.hpp src/update_signature_win.hpp src/update_trust.hpp src/update_client.hpp src/update_coordinator.hpp src/update_accessibility.hpp src/update_presentation.hpp src/windows_services.hpp src/web_application.inc src/web_surface_model.hpp src/web_surface.html
.PHONY: all test windows-test package gui-test local-render-test tray-icon-test storage-recovery-test updater-metadata-test package-source-policy-test update-signing-tool-test windows-standard-user-event-contract-test installer-transaction-test updater-fixture-contract-test updater-windows-test updater-test-artifacts github-updater-smoke clean
all: test release/EyeBreakReminder.exe
release:
	mkdir -p release
build:
	mkdir -p build
release/resources.o: src/resources.rc src/app.manifest src/web_surface.html $(wildcard assets/*.ico assets/*.wav) | release
	$(WINDRES) src/resources.rc -O coff -o $@
release/EyeBreakReminder.exe: src/app.cpp $(APP_HEADERS) release/resources.o
	$(CROSS_CXX) $(FLAGS) src/app.cpp release/resources.o -o $@ $(LIBS) -Wl,--dynamicbase,--nxcompat,--high-entropy-va,--no-insert-timestamp
	$(STRIP) --preserve-dates $@
build/gui-test: | build
	mkdir -p $@
build/gui-test/EyeBreakReminder.exe: src/app.cpp $(APP_HEADERS) release/resources.o | build/gui-test
	$(CROSS_CXX) $(FLAGS) -DEYEBREAK_TEST_BUILD src/app.cpp release/resources.o -o $@ $(LIBS) -Wl,--dynamicbase,--nxcompat,--high-entropy-va,--no-insert-timestamp
	$(STRIP) --preserve-dates $@
gui-test: build/gui-test/EyeBreakReminder.exe
build/local-render-test: | build
	mkdir -p $@
build/local-render-test/EyeBreakReminder.exe: src/app.cpp $(APP_HEADERS) release/resources.o | build/local-render-test
	$(CROSS_CXX) $(FLAGS) -DEYEBREAK_LOCAL_RENDER_BUILD src/app.cpp release/resources.o -o $@ $(LIBS) -Wl,--dynamicbase,--nxcompat,--high-entropy-va,--no-insert-timestamp
local-render-test: build/local-render-test/EyeBreakReminder.exe
build/github-updater-smoke.exe: tests/github_updater_smoke.cpp src/update_checker.hpp src/update_manifest.hpp src/update_signature_win.hpp src/update_trust.hpp src/update_client.hpp | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror $< -o $@ -lwinhttp -lbcrypt
github-updater-smoke: build/github-updater-smoke.exe
	./build/github-updater-smoke.exe $(UPDATER_SMOKE_ARGS)
build/updater-windows-tests.exe: tests/updater_windows_tests.cpp src/update_checker.hpp src/update_manifest.hpp src/update_signature_win.hpp src/update_trust.hpp src/update_client.hpp src/update_coordinator.hpp src/windows_services.hpp | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -static -static-libgcc -static-libstdc++ -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE $< -o $@ -lwinhttp -lbcrypt -lole32 -lversion
build/updater-production-policy-test.exe: tests/updater_production_url_policy.cpp src/update_checker.hpp src/update_manifest.hpp src/update_signature_win.hpp src/update_trust.hpp src/update_client.hpp | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -static -static-libgcc -static-libstdc++ -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DUNICODE -D_UNICODE $< -o $@ -lwinhttp -lbcrypt
updater-windows-test: build/updater-windows-tests.exe build/updater-production-policy-test.exe build/gui-test/EyeBreakReminder.exe
	test -f "$(EBR_TEST_PREVIOUS_APP)" || { echo "Missing isolated v1.4.0 updater baseline: $(EBR_TEST_PREVIOUS_APP)"; exit 2; }
	mkdir -p build/v2.1.1-verification/tmp
	EBR_TEST_ROOT="$$(cygpath -aw "build/v2.1.1-verification/updater-windows-tests.$$$$")" EBR_TEST_PREVIOUS_APP="$$(cygpath -aw "$(EBR_TEST_PREVIOUS_APP)")" ./build/updater-windows-tests.exe
	EBR_TEST_ROOT="$$(cygpath -aw "build/v2.1.1-verification/updater-repeat-sha256.$$$$")" ./build/updater-windows-tests.exe --repeat-sha256
	EBR_TEST_ROOT="$$(cygpath -aw "build/v2.1.1-verification/updater-invalid-temp.$$$$")" ./build/updater-windows-tests.exe --invalid-temp-root
	TEMP="$$(cygpath -aw build/v2.1.1-verification/tmp)" TMP="$$(cygpath -aw build/v2.1.1-verification/tmp)" TMPDIR="$$(cygpath -aw build/v2.1.1-verification/tmp)" ./build/updater-windows-tests.exe --dns-failure-only
	./build/updater-production-policy-test.exe
build/updater-failing-installer-resources.o: tests/updater_failing_installer.rc | build
	$(WINDRES) $< -O coff -o $@
build/updater-failing-installer.exe: tests/updater_failing_installer.cpp build/updater-failing-installer-resources.o | build
	$(CROSS_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -municode -mwindows -static -static-libgcc -static-libstdc++ $^ -o $@ -ladvapi32
updater-test-artifacts: build/updater-failing-installer.exe
tests/core-tests: tests/core_tests.cpp src/core.hpp src/fullscreen.hpp src/input_idle.hpp src/update_presentation.hpp
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror $< -o $@
build/tray-icon-tests.exe: tests/tray_icon_tests.cpp src/tray_icon.hpp src/core.hpp src/theme.hpp release/resources.o | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DUNICODE -D_UNICODE $< release/resources.o -o $@ -lgdiplus -lgdi32 -luser32 -lole32
tray-icon-test: build/tray-icon-tests.exe
	./build/tray-icon-tests.exe build/tray-icon-contact-sheet.png build/tray-icon-state-sheet.png
build/statistics-tests: tests/statistics_tests.cpp src/statistics.hpp src/core.hpp src/theme.hpp src/windows_services.hpp | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror $< -o $@
test: tests/core-tests build/statistics-tests build/updater-metadata-tests package-source-policy-test update-signing-tool-test windows-standard-user-event-contract-test installer-transaction-test updater-fixture-contract-test
	./tests/core-tests
	./build/statistics-tests
	./build/updater-metadata-tests

build/storage-recovery-tests.exe: tests/storage_recovery_tests.cpp src/windows_services.hpp src/core.hpp | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 $< -o $@ -lole32
storage-recovery-test: build/storage-recovery-tests.exe
	mkdir -p build/v2.1.1-verification/tmp
	EBR_TEST_ROOT="$$(cygpath -aw "build/v2.1.1-verification/tmp/storage-recovery.$$$$")" ./build/storage-recovery-tests.exe
windows-test: test tray-icon-test storage-recovery-test
build/updater-metadata-tests: tests/updater_metadata_tests.cpp src/update_checker.hpp src/update_manifest.hpp src/update_signature_win.hpp src/update_trust.hpp | build
	$(HOST_CXX) -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror $< -o $@
updater-metadata-test: build/updater-metadata-tests
	./build/updater-metadata-tests
package-source-policy-test:
	$(PYTHON) tests/package_source_policy_tests.py
update-signing-tool-test:
	$(PYTHON) tests/update_signing_tool_tests.py
windows-standard-user-event-contract-test:
	$(PYTHON) tests/windows_standard_user_event_contract_tests.py
installer-transaction-test:
	$(PYTHON) tests/installer_transaction_tests.py
updater-fixture-contract-test:
	$(PYTHON) tests/updater_fixture_contract_tests.py
release/EyeBreakReminder-Setup-x64.exe: release/EyeBreakReminder.exe installer/setup.nsi README.md docs/PRIVACY.md docs/VERIFICATION.md $(wildcard assets/installer-*.bmp)
	$(MAKENSIS) -NOCD installer/setup.nsi
package: all release/EyeBreakReminder-Setup-x64.exe
	$(PYTHON) scripts/package.py
	$(PYTHON) scripts/verify.py
clean:
	rm -f release/*.exe release/*.o release/*.zip release/EyeBreakReminder-SHA256.txt tests/core-tests build/statistics-tests
