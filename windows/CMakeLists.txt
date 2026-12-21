set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# KiTTY: the prebuilt archive under kitty/libs/ ships in both widths
# (bcrypt as *_64.a and *_32.a); pick by the pointer size the toolchain
# targets.
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(KITTY_LIBS_BITS 32)
else()
  set(KITTY_LIBS_BITS 64)
endif()

add_sources_from_current_dir(utils
  # KiTTY: the runtime lookup of APIs newer than the oldest Windows we load on,
  # and the record of what was missing. In `utils` because EVERY binary links
  # that - including the command-line tools, which is what lets network.c and
  # gss.c report a fallback they took without breaking klink/kscp/ksftp.
  ../kitty/kitty_oldwin.c
  ../kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  # KiTTY: the rename guard - a shipped program refuses to start under a file
  # name that does not begin with its product name. In `utils` for the same
  # reason as the file above: every binary links it, and each entry point calls
  # it with its own list of accepted names. The stock PuTTY targets link it too
  # and never call it, so the linker leaves the object out of them.
  ../kitty/kitty_renameguard.c
  # KiTTY: the Windows Event Log records of kitty.exe, klink/kscp/ksftp,
  # kittygen and the suite (kitty_eventids.h has the IDs). In `utils` for the
  # same reason: the SSH layers that report host keys and logins are shared
  # libraries every one of those programs links.
  ../kitty/kitty_winevent.c
  # KiTTY: the password fields of a running configuration, kept wrapped in
  # memory. In `utils` for the same reason as the two files above: the reading
  # and writing sites are in SHARED files (settings.c, cmdline.c, proxy/*.c,
  # utils/format_connection_setup_command.c) which compile into libraries built
  # WITHOUT MOD_PERSO, so they have to call it directly rather than through a
  # guard the preprocessor would delete. It needs no import library of its own:
  # CryptProtectMemory is resolved at runtime through kitty_oldwin.c, and the
  # -pwfile helpers it declares are implemented in kitty_secretstore.c, over in
  # `settings`, where the at-rest crypto and its crypt32 already are.
  ../kitty/kitty_pwmem.c
  utils/agent_mutex_name.c
  utils/agent_named_pipe_name.c
  utils/arm_arch_queries.c
  utils/aux_match_opt.c
  utils/blink_time.c
  utils/centre_window.c
  utils/cmdline_arg.c
  utils/cryptoapi.c
  utils/defaults.c
  utils/dll_hijacking_protection.c
  utils/dputs.c
  utils/escape_registry_key.c
  utils/filename.c
  utils/fontspec.c
  utils/getdlgitemtext_alloc.c
  utils/get_system_dir.c
  utils/get_username.c
  utils/gui-timing.c
  kitty_pace.c
  utils/interprocess_mutex.c
  utils/is_console_handle.c
  utils/load_system32_dll.c
  utils/ltime.c
  utils/makedlgitemborderless.c
  utils/make_spr_sw_abort_winerror.c
  utils/message_box.c
  utils/minefield.c
  utils/open_for_write_would_lose_data.c
  utils/pgp_fingerprints_msgbox.c
  utils/platform_get_x_display.c
  utils/registry.c
  utils/request_file.c
  utils/screenshot.c
  utils/security.c
  utils/shinydialogbox.c
  utils/split_into_argv.c
  utils/split_into_argv_w.c
  utils/subprocess_waiter.c
  utils/version.c
  utils/win_strerror.c
  unicode.c)
if(NOT HAVE_STRTOUMAX)
  add_sources_from_current_dir(utils utils/strtoumax.c)
endif()

# KiTTY: the startup signature self-check in kitty_renameguard.c, compiled in
# ONLY for a build that is going to be signed. OFF everywhere else on purpose -
# a dev or test build carries no signature, and a binary that demanded one of
# itself would refuse to start for the person building it.
#
# The release builds pass -DKITTY_RELEASE_SIGNED=ON; the test builds
# deliberately do not, and the release builds delete their build directory
# first, so the setting can never be inherited from a stale cache in either
# direction.
#
# On the `utils` target because that is where kitty_renameguard.c compiles; the
# executables see only the function, whose body is either there or is not.
option(KITTY_RELEASE_SIGNED
  "compile the Authenticode self-check into the binaries (signed release builds only)" OFF)
if(KITTY_RELEASE_SIGNED)
  target_compile_definitions(utils PRIVATE KITTY_RELEASE_SIGNED)
  message(STATUS "KITTY_RELEASE_SIGNED: the binaries will verify their own signature at startup")
endif()

# KiTTY: the offline integrity self-check (kitty/kitty_selfcheck.c): an
# Ed25519-signed SHA-256 stamp in the file's own .ktstamp section, checked at
# startup with PuTTY's own crypto - for the old Windows where Authenticode
# cannot judge. ONLY the 32-bit release build sets it
# and the local stamped test build; a dev or test build compiles the check to
# nothing, exactly like KITTY_RELEASE_SIGNED.
#
# Per TARGET, not on `utils`: the check needs `crypto`, which comes before
# `utils` in the single-pass static link and which psocks does not link at
# all. kitty_selfcheck_stamp.c (the .ktstamp block) and kitty_selfcheck.c (the
# startup check) are listed on all eight shipped targets, every one of which
# links crypto. kitty_selfcheck_target() below gives each of them the
# defines.
#
# The public key of the release is a generated header OUTSIDE the repository
# (a fresh pair per release, the private half destroyed after stamping): by
# default kitty_selfcheck_key.h in the build directory, or the file named by
# KITTY_SELFCHECK_KEY_HEADER. It is generated for the build and is never
# committed to the repository; it must exist before the build starts.
#
# KITTY_TEST_SELFCHECK_FAULT is for the local stamped TEST build only: it compiles
# in a fault switch (environment variable KITTY_TEST_SELFCHECK_FAULT) so the
# cannot-check paths can be driven, and a marker that keeps such a binary from
# ever being stamped for a release by mistake.
option(KITTY_SELFCHECK
  "compile the integrity stamp self-check into kitty/kitty_portable/plink/pscp/psftp (stamped builds only)" OFF)
# KiTTY: opt-in build switch that tees the Event Log to
# %USERPROFILE%\kitty_netdebug.log (windows/dialog.c). Off by default, so
# releases are unaffected. Worth having as a switch rather than a separate
# source variant: an intermittent disconnect, and any QA that has to know WHY
# something was refused, both need the log as a FILE that outlives the window.
# Declared here, before the targets, because kitty_terminal_common() applies it.
option(KITTY_NETDEBUG "Tee the Event Log to %USERPROFILE%\\kitty_netdebug.log" OFF)
option(KITTY_TEST_SELFCHECK_FAULT
  "TEST BUILDS ONLY: compile the self-check fault switch in (such a binary is never stamped for a release)" OFF)
set(KITTY_SELFCHECK_KEY_HEADER "${CMAKE_BINARY_DIR}/kitty_selfcheck_key.h" CACHE FILEPATH
  "generated header with KITTY_SELFCHECK_PUBKEY_BYTES; never committed to the repository")
if(KITTY_SELFCHECK)
  if(NOT EXISTS "${KITTY_SELFCHECK_KEY_HEADER}")
    message(FATAL_ERROR "KITTY_SELFCHECK is ON but the public-key header is missing: ${KITTY_SELFCHECK_KEY_HEADER} - generate it before the build")
  endif()
  message(STATUS "KITTY_SELFCHECK: all eight shipped binaries carry the stamp and verify it at startup (key: ${KITTY_SELFCHECK_KEY_HEADER})")
  if(KITTY_TEST_SELFCHECK_FAULT)
    message(STATUS "KITTY_TEST_SELFCHECK_FAULT: TEST BUILD - the fault switch is compiled in; these binaries are never stamped for a release")
  endif()
elseif(KITTY_TEST_SELFCHECK_FAULT)
  message(FATAL_ERROR "KITTY_TEST_SELFCHECK_FAULT needs KITTY_SELFCHECK=ON")
endif()
function(kitty_selfcheck_target target)
  if(KITTY_SELFCHECK)
    target_compile_definitions(${target} PRIVATE
      KITTY_SELFCHECK KITTY_SELFCHECK_KEY_HEADER="${KITTY_SELFCHECK_KEY_HEADER}")
    if(KITTY_TEST_SELFCHECK_FAULT)
      target_compile_definitions(${target} PRIVATE KITTY_TEST_SELFCHECK_FAULT)
    endif()
  endif()
endfunction()

# Everything the two terminals and the object library they share must carry
# IDENTICALLY. In one place because a definition that reaches one of them and
# not another is a silent behaviour difference, not a build error - the class
# that made the settings library read the wrong ini section for a week.
# MOD_PORTABLE is NOT here: it is the one difference, added to kitty_portable
# alone. The version strings stay spelled as the release bump's sed expects
# them (BUILD_VERSION="..." BUILD_TIME="...", adjacent).
function(kitty_terminal_common tgt)
  target_compile_definitions(${tgt} PRIVATE MOD_PERSO MOD_BACKGROUNDIMAGE MOD_PORTKNOCKING MOD_ZMODEM MOD_ADB MOD_FAR2L MOD_RECONNECT MOD_PRINTCLIP MOD_DISABLEALTGR MOD_PROXY MOD_TUTTYCOLOR MOD_LAUNCHER MASTER_PASSWORD="kitty" BUILD_VERSION="0.85.1.25" BUILD_TIME="2026-12-21")
  target_compile_options(${tgt} PRIVATE -fcommon)
  target_include_directories(${tgt} PRIVATE
    ${KITTY_DIR} ${KITTY_DIR}/far2l ${KITTY_DIR}/bcrypt
    ${KITTY_DIR}/url)
  kitty_selfcheck_target(${tgt})
  if(KITTY_NETDEBUG)
    target_compile_definitions(${tgt} PRIVATE MOD_NETDEBUG)
  endif()
endfunction()
add_sources_from_current_dir(eventloop
  cliloop.c handle-wait.c kitty_pace_frame.c)
add_sources_from_current_dir(console
  select-cli.c nohelp.c console.c)
add_sources_from_current_dir(settings
  storage.c)
# KiTTY: base64 codec used by storage.c's at-rest secret handling, split out to
# shrink storage.c's divergence from upstream. Added by absolute path since it
# lives in the kitty/ dir, not windows/.
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_b64.c)
# KiTTY: the fork half of storage.c - kitty_storage.c (runtime registry root,
# portable file backend) and kitty_secretstore.c (at-rest credential crypto) -
# split out of storage.c likewise.
# NOTE: like storage.c itself, BOTH must ALSO be listed in the puttygen,
# kittygen-cli and test_storage_roundtrip source lists below, or those
# targets fail to link.
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_storage.c)
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c)   # KiTTY: a file written whole or not at all (kitty_storage.c)
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_store_acl.c)   # KiTTY: owner-only rights for what the folder store creates
# KiTTY: a session name as a folder path, the name resolver and the session
# file check (hknet/KiTTY#55, #56). Listed beside kitty_storage.c everywhere.
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_sessionpath.c)
# KiTTY: the manual order of folders and sessions (Manage Sessions' drag and
# drop), read by every list. Listed beside kitty_sessionpath.c everywhere.
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_sessorder.c)
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_secretstore.c)
# KiTTY: the stored forms of a master-password value (MPW1/MPW2), parsed and
# composed in one place. Listed beside kitty_secretstore.c everywhere.
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_mpw_value.c)
# KiTTY: is a secret file readable by anyone but its user (-masterpwfile, cmdline.c)
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_fileperm.c)
# KiTTY: the kitty.ini resolver - storage.c and kitty_storage.c check through it whether
# the store is read-only (readonly=yes). The executables that list it too take
# their own copy; a static library member is only pulled in for a symbol
# nothing else defines.
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_inifile.c)
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_globalsettings.c)
# KiTTY: test builds only - what each program reads for its global settings
# (KITTY_TEST_SETTINGS_DUMP), the before/after record of the settings move
target_sources(settings PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_testdoor_settings.c)
# KiTTY: storage.c encrypts stored passwords at rest via DPAPI (CryptProtectData/
# CryptUnprotectData in crypt32) and decrypts legacy old-KiTTY passwords via the
# bcrypt archive. PUBLIC so every consumer (CLI tools incl.) links them; the
# bcrypt include dir lets storage.c see nbcrypt.h.
target_link_libraries(settings PUBLIC crypt32 ${CMAKE_SOURCE_DIR}/kitty/libs/bcrypt_${KITTY_LIBS_BITS}.a)
add_sources_from_current_dir(network
  network.c handle-socket.c named-pipe-client.c named-pipe-server.c local-proxy.c x11.c)
add_sources_from_current_dir(sshcommon
  noise.c)
add_sources_from_current_dir(sshclient
  agent-client.c gss.c sharing.c)
add_sources_from_current_dir(sftpclient
  sftp.c)
add_sources_from_current_dir(otherbackends
  serial.c)
add_sources_from_current_dir(agent
  agent-client.c)
add_sources_from_current_dir(guiterminal
  dialog.c controls.c config.c printing.c jump-list.c sizetip.c)
add_dependencies(guiterminal generated_licence_h) # dialog.c uses licence.h
# KiTTY: self-contained aux-window placement/position-memory helper, called from
# dialog.c's AboutProc (and reusable by the other suite exes).
target_sources(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_auxpos.c)
# KiTTY: shared title-suffix composer ((portable)/(RESTRICTED)/test label).
target_sources(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_title.c)
# KiTTY: dark mode for the dialogs, the configuration box among them. The
# theme's STORE is deliberately not here - kitty.exe reads it through its own
# ReadParameter(), the satellite binaries through kitty_theme_pref.c.
target_sources(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_theme.c)
# KiTTY: kitty_theme.c resolves the dark-mode entry points through
# kitty_oldwin.c, so the library carries it too. Without that, the stock putty
# target - which links guiterminal, but does not list the KiTTY sources
# itself - fails to link. The executables list it as well; a static
# library member is only pulled in for a symbol nothing else defines, so the
# duplicate costs nothing.
target_sources(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c)
target_sources(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c)
# KiTTY: edge anchoring for resizable dialogs - the configuration box's outer
# furniture here, kageant's three windows in the pageant target below.
target_sources(guiterminal PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_anchor.c)
# PUBLIC: kitty_theme.c subclasses controls, and SetWindowSubclass lives in
# comctl32. Declared on the library so every consumer inherits it rather than
# each executable discovering the missing symbols at link time.
target_link_libraries(guiterminal PUBLIC comctl32.lib)

# This object awkwardly needs to live in the network library as well
# as the eventloop library, in case it didn't get pulled in from the
# latter before handle-socket.c needed it.
add_library(handle-io OBJECT
  handle-io.c)
target_sources(eventloop PRIVATE $<TARGET_OBJECTS:handle-io>)
target_sources(network PRIVATE $<TARGET_OBJECTS:handle-io>)

add_library(guimisc STATIC
  select-gui.c)

add_executable(pageant
  pageant.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfcheck.c   # KiTTY: the integrity stamp check (KITTY_SELFCHECK)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfcheck_stamp.c   # KiTTY: the .ktstamp block the release fills
  help.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_auxpos.c   # KiTTY: About-box placement + memory
  ${CMAKE_SOURCE_DIR}/kitty/kitty_pageant.c   # KiTTY: kageant additions (split out of pageant.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_kageant_openssh.c   # KiTTY: the Windows OpenSSH client integration
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c   # KiTTY: a file written whole or not at all
  ${CMAKE_SOURCE_DIR}/kitty/kitty_kageant_audit.c   # KiTTY: the agent audit log
  ${CMAKE_SOURCE_DIR}/kitty/kitty_kageant_dest.c    # KiTTY: a session-bind destination as the log and the box show it
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hostkey_blob.c    # KiTTY: a stored host key's text -> its blob (the destination lookup)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_kageant_rules.c   # KiTTY: the destination rule file (DPAPI) and its editor's data
  ${CMAKE_SOURCE_DIR}/kitty/kitty_kageant_settings.c   # KiTTY: the agent settings facade
  ${CMAKE_SOURCE_DIR}/kitty/kitty_agentfwd.c   # KiTTY: forwarding to other agents (the core's jobs, pageant.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_kageant_decrypt.c   # KiTTY: the on-demand decryption in a worker
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sk_testkey.c   # KiTTY: test builds: a key file as the FIDO device
  ${CMAKE_SOURCE_DIR}/kitty/kitty_busy_input.c   # KiTTY: the windows during a long job (move yes, input no)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfstart.c   # KiTTY: the elevated copy is this file (settings, run as administrator)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_anchor.c    # KiTTY: edge anchoring for the resizable windows
  ${CMAKE_SOURCE_DIR}/kitty/kitty_authenticode.c  # KiTTY: shared verify for the New key launcher
  ${CMAKE_SOURCE_DIR}/kitty/kitty_update_state.c  # KiTTY: the STORED update answer - kageant asks no network (no wininet here, on purpose)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_notice.c    # KiTTY: shared near-the-clock notice window (replaces tray balloons)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_dlgbox.c  # KiTTY: the shared notice and confirmation boxes
  ${CMAKE_SOURCE_DIR}/kitty/kitty_title.c     # KiTTY: shared title-suffix composer
  ${CMAKE_SOURCE_DIR}/kitty/kitty_inifile.c  # KiTTY: kitty.ini resolver for satellite binaries
  ${CMAKE_SOURCE_DIR}/kitty/kitty_globalsettings.c   # KiTTY: the one reader and writer of the global settings
  ${CMAKE_SOURCE_DIR}/kitty/kitty_trustedagents.c   # KiTTY: Pipe clients, -trustclient (the trusted list)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_testdoor_settings.c  # KiTTY: test builds only, KITTY_TEST_SETTINGS_DUMP
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessionpath.c  # KiTTY: session paths + the folder-store walk (no settings library needed)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessorder.c    # KiTTY: the manual order of the Saved Sessions menu
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessmenu.c     # KiTTY: the Saved Sessions menu as the folder tree
  ${CMAKE_SOURCE_DIR}/kitty/kitty_startup_shortcut.c  # KiTTY: Startup-folder shortcut (portable autostart)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_protkey.c  # KiTTY: THE CryptProtectMemory key-blob wrapper - the agent core (pageant.c) uses this shared copy too now (a unix agent build would need this file added beside it)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c    # KiTTY: Windows Hello presence check (confirm-on-use gating)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c  # KiTTY: Hello-protected keys (sidecar, protect/unlock/enrol)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy_reg.c  # KiTTY: key file policy registry reader
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_ui.c    # KiTTY: the shared printout window
  ${CMAKE_SOURCE_DIR}/kitty/kitty_auditlog.c # KiTTY: the audit log's file sink
  ${CMAKE_SOURCE_DIR}/kitty/kitty_auditparse.c # KiTTY: reading its lines (test/test_auditparse.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_auditchain.c # KiTTY: its chain (test/test_auditchain.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_auditverify.c # KiTTY: -verifylog against the Windows Event Log
  ${CMAKE_SOURCE_DIR}/kitty/kitty_theme.c    # KiTTY: dark mode for the dialogs
  ${CMAKE_SOURCE_DIR}/kitty/kitty_theme_pref.c  # KiTTY: the app-wide theme setting
  pageant.rc)
add_dependencies(pageant generated_licence_h)
target_link_libraries(pageant
  guimisc agent keygen network crypto eventloop utils   # KiTTY: keygen = import.c (OpenSSH security-key files)
  uuid.lib   # KiTTY: CLSID_ShellLink / IID_IShellLink GUIDs (kitty_startup_shortcut.c)
  comctl32.lib   # KiTTY: InitCommonControlsEx for the key-list ListView
  wintrust crypt32 version   # KiTTY: kitty_authenticode.c (New key launcher gate)
  ${platform_libraries})  # order matters (single-pass static link): network ->
                          # eventloop (network.c's new schedule_timer pulls
                          # timing.c) -> utils (timing.c's timer_change_notify +
                          # gui-timing.c's run_timers resolve). pageant itself uses
                          # no timers, so timing.c isn't pulled earlier.
set_target_properties(pageant PROPERTIES WIN32_EXECUTABLE ON)
installed_program(pageant)
kitty_selfcheck_target(pageant)

add_sources_from_current_dir(plink no-jump-list.c nohelp.c plink.rc
  ../kitty/kitty_crashlog.c
  ../kitty/kitty_ppk_async.c       # KiTTY: Argon2 key decryption in a worker. Per target: constructor
  ../kitty/kitty_hello_console.c   # KiTTY: Windows Hello key files and FIDO security keys. Per target: constructor
  ../kitty/kitty_hello_terminal.c  # KiTTY: the asynchronous unlock and signature (kitty_hello_console_async_init)
  ../kitty/kitty_hello.c           # KiTTY: Windows Hello and webauthn.dll calls (as kittygen-cli)
  ../kitty/kitty_hello_host.c      # KiTTY: the anchor host window (kitty_hello_int.h)
  ../kitty/kitty_hello_container.c
  ../kitty/kitty_foreground.c
  ../kitty/kitty_hello_keys.c      # KiTTY: the .hello sidecar, unlock and translate
  ../kitty/kitty_keypolicy.c       # KiTTY: key file policy check (kitty_hello_keys.c)
  ../kitty/kitty_keypolicy_reg.c   # KiTTY: key file policy registry reader
  ../kitty/kitty_oldwin.c          # KiTTY: APIs newer than the oldest Windows we load on
  ../kitty/kitty_winkeys.c         # KiTTY: Windows' own keys (kitty_winkeys.h)
  ../kitty/kitty_sk_testkey.c      # KiTTY: test builds: a key file as the FIDO device
  ../kitty/kitty_termenv_console.c # KiTTY: the refused-variables NOTE, yellow on a console
  ../kitty/kitty_selfcheck.c       # KiTTY: the integrity stamp check (KITTY_SELFCHECK)
  ../kitty/kitty_selfcheck_stamp.c # KiTTY: the .ktstamp block the release fills
  ../kitty/kitty_hostkeys.c        # KiTTY: klink -knownhosts (the store, listed)
  ../kitty/kitty_hostkey_blob.c    # KiTTY: a stored key's text -> its blob (kitty_hostkeys.c)
  ../kitty/kitty_hostkey_scan.c    # KiTTY: klink -scan (our ssh-keyscan)
  ../kitty/kitty_inifile.c  # KiTTY: kitty.ini resolver (showforeignsessions)
  ../kitty/kitty_globalsettings.c   # KiTTY: the one reader and writer of the global settings
  ../kitty/kitty_testdoor_settings.c  # KiTTY: test builds only, KITTY_TEST_SETTINGS_DUMP
  ../kitty/kitty_console_store.c   # KiTTY: the folder store and KITTYPP_DIR, as kitty.exe has them
  ../kitty/kitty_winevent_cfg.c    # KiTTY: [KiTTY] clieventlog, the Event Log records' switch
  ../kitty/kitty_agentcheck.c      # KiTTY: [KiTTY] verifyagent, which program answers our agent requests
  ../kitty/kitty_trustedagents.c   # KiTTY: the administrator's trusted agents list
  ../kitty/kitty_agentcheck_console.c  # KiTTY: its line on standard error
  ../kitty/kitty_console_mpw.c     # KiTTY: the master-password prompt on the console
  ../kitty/kitty_mpw.c             # KiTTY: the master-password crypto (registers itself)
  ../kitty/kitty_showforeign_ini.c) # KiTTY: -load follows "show foreign sessions" like the GUI
add_dependencies(plink generated_licence_h)
kitty_selfcheck_target(plink)

add_sources_from_current_dir(pscp no-jump-list.c nohelp.c pscp.rc
  ../kitty/kitty_crashlog.c
  ../kitty/kitty_ppk_async.c       # KiTTY: Argon2 key decryption in a worker. Per target: constructor
  ../kitty/kitty_hello_console.c   # KiTTY: Windows Hello key files and FIDO security keys. Per target: constructor
  ../kitty/kitty_hello_terminal.c  # KiTTY: the asynchronous unlock and signature (kitty_hello_console_async_init)
  ../kitty/kitty_hello.c           # KiTTY: Windows Hello and webauthn.dll calls (as kittygen-cli)
  ../kitty/kitty_hello_host.c      # KiTTY: the anchor host window (kitty_hello_int.h)
  ../kitty/kitty_hello_container.c
  ../kitty/kitty_foreground.c
  ../kitty/kitty_hello_keys.c      # KiTTY: the .hello sidecar, unlock and translate
  ../kitty/kitty_keypolicy.c       # KiTTY: key file policy check (kitty_hello_keys.c)
  ../kitty/kitty_keypolicy_reg.c   # KiTTY: key file policy registry reader
  ../kitty/kitty_oldwin.c          # KiTTY: APIs newer than the oldest Windows we load on
  ../kitty/kitty_winkeys.c         # KiTTY: Windows' own keys (kitty_winkeys.h)
  ../kitty/kitty_sk_testkey.c      # KiTTY: test builds: a key file as the FIDO device
  ../kitty/kitty_hostkeys.c        # KiTTY: the store for the host key update
  ../kitty/kitty_hostkey_blob.c    # KiTTY: a stored key's text -> its blob (kitty_hostkeys.c)
  ../kitty/kitty_termenv_console.c # KiTTY: the refused-variables NOTE, yellow on a console
  ../kitty/kitty_selfcheck.c       # KiTTY: the integrity stamp check (KITTY_SELFCHECK)
  ../kitty/kitty_selfcheck_stamp.c # KiTTY: the .ktstamp block the release fills
  ../kitty/kitty_inifile.c  # KiTTY: kitty.ini resolver (showforeignsessions)
  ../kitty/kitty_globalsettings.c   # KiTTY: the one reader and writer of the global settings
  ../kitty/kitty_testdoor_settings.c  # KiTTY: test builds only, KITTY_TEST_SETTINGS_DUMP
  ../kitty/kitty_console_store.c   # KiTTY: the folder store and KITTYPP_DIR, as kitty.exe has them
  ../kitty/kitty_winevent_cfg.c    # KiTTY: [KiTTY] clieventlog, the Event Log records' switch
  ../kitty/kitty_agentcheck.c      # KiTTY: [KiTTY] verifyagent, which program answers our agent requests
  ../kitty/kitty_trustedagents.c   # KiTTY: the administrator's trusted agents list
  ../kitty/kitty_agentcheck_console.c  # KiTTY: its line on standard error
  ../kitty/kitty_console_mpw.c     # KiTTY: the master-password prompt on the console
  ../kitty/kitty_mpw.c             # KiTTY: the master-password crypto (registers itself)
  ../kitty/kitty_showforeign_ini.c) # KiTTY: -load follows "show foreign sessions" like the GUI
add_dependencies(pscp generated_licence_h)
kitty_selfcheck_target(pscp)

add_sources_from_current_dir(psftp no-jump-list.c nohelp.c psftp.rc
  ../kitty/kitty_crashlog.c
  ../kitty/kitty_ppk_async.c       # KiTTY: Argon2 key decryption in a worker. Per target: constructor
  ../kitty/kitty_hello_console.c   # KiTTY: Windows Hello key files and FIDO security keys. Per target: constructor
  ../kitty/kitty_hello_terminal.c  # KiTTY: the asynchronous unlock and signature (kitty_hello_console_async_init)
  ../kitty/kitty_hello.c           # KiTTY: Windows Hello and webauthn.dll calls (as kittygen-cli)
  ../kitty/kitty_hello_host.c      # KiTTY: the anchor host window (kitty_hello_int.h)
  ../kitty/kitty_hello_container.c
  ../kitty/kitty_foreground.c
  ../kitty/kitty_hello_keys.c      # KiTTY: the .hello sidecar, unlock and translate
  ../kitty/kitty_keypolicy.c       # KiTTY: key file policy check (kitty_hello_keys.c)
  ../kitty/kitty_keypolicy_reg.c   # KiTTY: key file policy registry reader
  ../kitty/kitty_oldwin.c          # KiTTY: APIs newer than the oldest Windows we load on
  ../kitty/kitty_winkeys.c         # KiTTY: Windows' own keys (kitty_winkeys.h)
  ../kitty/kitty_sk_testkey.c      # KiTTY: test builds: a key file as the FIDO device
  ../kitty/kitty_hostkeys.c        # KiTTY: the store for the host key update
  ../kitty/kitty_hostkey_blob.c    # KiTTY: a stored key's text -> its blob (kitty_hostkeys.c)
  ../kitty/kitty_termenv_console.c # KiTTY: the refused-variables NOTE, yellow on a console
  ../kitty/kitty_selfcheck.c       # KiTTY: the integrity stamp check (KITTY_SELFCHECK)
  ../kitty/kitty_selfcheck_stamp.c # KiTTY: the .ktstamp block the release fills
  ../kitty/kitty_inifile.c  # KiTTY: kitty.ini resolver (showforeignsessions)
  ../kitty/kitty_globalsettings.c   # KiTTY: the one reader and writer of the global settings
  ../kitty/kitty_testdoor_settings.c  # KiTTY: test builds only, KITTY_TEST_SETTINGS_DUMP
  ../kitty/kitty_console_store.c   # KiTTY: the folder store and KITTYPP_DIR, as kitty.exe has them
  ../kitty/kitty_winevent_cfg.c    # KiTTY: [KiTTY] clieventlog, the Event Log records' switch
  ../kitty/kitty_agentcheck.c      # KiTTY: [KiTTY] verifyagent, which program answers our agent requests
  ../kitty/kitty_trustedagents.c   # KiTTY: the administrator's trusted agents list
  ../kitty/kitty_agentcheck_console.c  # KiTTY: its line on standard error
  ../kitty/kitty_console_mpw.c     # KiTTY: the master-password prompt on the console
  ../kitty/kitty_mpw.c             # KiTTY: the master-password crypto (registers itself)
  ../kitty/kitty_showforeign_ini.c) # KiTTY: -load follows "show foreign sessions" like the GUI
add_dependencies(psftp generated_licence_h)
kitty_selfcheck_target(psftp)


add_sources_from_current_dir(psocks nohelp.c)

add_executable(putty
  window.c
  paint-gdi.c
  ${CMAKE_SOURCE_DIR}/stubs/no-hello-keys.c  # KiTTY feature: kitty.exe only
  putty.c
  help.c
  kitty_config_stubs.c
  ${CMAKE_SOURCE_DIR}/stubs/no-console.c
  putty.rc)
be_list(putty PuTTY SSH SERIAL OTHERBACKENDS)
add_dependencies(putty generated_licence_h)
target_link_libraries(putty
  guiterminal guimisc eventloop sshclient otherbackends settings network crypto
  utils
  ${platform_libraries})
set_target_properties(putty PROPERTIES WIN32_EXECUTABLE ON)
installed_program(putty)

add_executable(puttygen
  puttygen.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_busy_input.c   # KiTTY: the window during a key file load or save
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfcheck.c   # KiTTY: the integrity stamp check (KITTY_SELFCHECK)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfcheck_stamp.c   # KiTTY: the .ktstamp block the release fills
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c   # KiTTY: Hello-protected keys
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c  # KiTTY: the .hello sidecar
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy_reg.c  # KiTTY: key file policy registry reader
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_ui.c    # KiTTY: the shared printout window
  ${CMAKE_SOURCE_DIR}/callback.c   # KiTTY: kitty_hello.c's nested pump
  handle-wait.c                    # KiTTY: ditto
  ${CMAKE_SOURCE_DIR}/kitty/kitty_auxpos.c   # KiTTY: About-box placement + memory
  ${CMAKE_SOURCE_DIR}/kitty/kitty_title.c    # KiTTY: shared (portable)/(RESTRICTED)/test-label title composer
  ${CMAKE_SOURCE_DIR}/kitty/kitty_protkey.c  # KiTTY: shared CryptProtectMemory key holder (#4)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_theme.c    # KiTTY: dark mode for the dialogs
  ${CMAKE_SOURCE_DIR}/kitty/kitty_theme_pref.c  # KiTTY: the app-wide theme setting
  ${CMAKE_SOURCE_DIR}/kitty/kitty_inifile.c  # KiTTY: kitty.ini resolver (kitty_theme_pref.c reads it)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_globalsettings.c   # KiTTY: the one reader and writer of the global settings
  ${CMAKE_SOURCE_DIR}/kitty/kitty_testdoor_settings.c # KiTTY: test builds only, KITTY_TEST_SETTINGS_DUMP
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winevent_cfg.c # KiTTY: [KiTTY] kittygeneventlog
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  noise.c
  no-jump-list.c
  storage.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_b64.c   # base64 codec used by storage.c (split out of it)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_storage.c   # fork half of storage.c (split out of it)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c   # KiTTY: a file written whole or not at all
  ${CMAKE_SOURCE_DIR}/kitty/kitty_store_acl.c   # KiTTY: owner-only rights for what the store creates
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessionpath.c   # session names as paths (enumeration)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessorder.c     # the manual order (beside kitty_sessionpath.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_secretstore.c   # its at-rest credential crypto
  ${CMAKE_SOURCE_DIR}/kitty/kitty_mpw_value.c     # the stored MPW1/MPW2 forms
  help.c
  ${CMAKE_SOURCE_DIR}/sshpubk.c
  ${CMAKE_SOURCE_DIR}/sshrand.c
  controls.c
  kitty_msgbox_stub.c   # KiTTY: controls.c routes MessageBox; no themed boxes here
  ${CMAKE_SOURCE_DIR}/kitty/kitty_notice.c   # KiTTY: the themed startup notice (key protection)
  puttygen.rc)
add_dependencies(puttygen generated_licence_h)
target_link_libraries(puttygen
  keygen guimisc crypto utils
  comctl32.lib   # KiTTY: SetWindowSubclass, for kitty_theme.c's dialog theming
  ${platform_libraries} crypt32 ${CMAKE_SOURCE_DIR}/kitty/libs/bcrypt_${KITTY_LIBS_BITS}.a)  # storage.c password crypto (DPAPI + legacy bcrypt)
set_target_properties(puttygen PROPERTIES WIN32_EXECUTABLE ON)
installed_program(puttygen)
kitty_selfcheck_target(puttygen)

add_executable(kittygen-cli
  ${CMAKE_SOURCE_DIR}/cmdgen.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfcheck.c   # KiTTY: the integrity stamp check (KITTY_SELFCHECK)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_selfcheck_stamp.c   # KiTTY: the .ktstamp block the release fills
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c   # KiTTY: Hello-protected keys (container; no UI used here)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c  # KiTTY: the .hello sidecar writer
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy_reg.c  # KiTTY: key file policy registry reader
  ${CMAKE_SOURCE_DIR}/callback.c   # KiTTY: kitty_hello.c's nested pump (unused here, must link)
  handle-wait.c                    # KiTTY: ditto
  ${CMAKE_SOURCE_DIR}/kitty/kitty_protkey.c  # KiTTY: shared CryptProtectMemory key holder (#4)
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  noise.c
  storage.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_b64.c   # base64 codec used by storage.c (split out of it)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_storage.c   # fork half of storage.c (split out of it)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c   # KiTTY: a file written whole or not at all
  ${CMAKE_SOURCE_DIR}/kitty/kitty_store_acl.c   # KiTTY: owner-only rights for what the store creates
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessionpath.c   # session names as paths (enumeration)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessorder.c     # the manual order (beside kitty_sessionpath.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_secretstore.c   # its at-rest credential crypto
  ${CMAKE_SOURCE_DIR}/kitty/kitty_mpw_value.c     # the stored MPW1/MPW2 forms
  ${CMAKE_SOURCE_DIR}/kitty/kitty_inifile.c  # kitty.ini resolver: readonly=yes for the store
  ${CMAKE_SOURCE_DIR}/kitty/kitty_globalsettings.c   # KiTTY: the one reader and writer of the global settings
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winevent_cfg.c   # KiTTY: [KiTTY] kittygeneventlog
  ${CMAKE_SOURCE_DIR}/kitty/kitty_testdoor_settings.c   # KiTTY: test builds only, KITTY_TEST_SETTINGS_DUMP
  no-jump-list.c
  nohelp.c
  keygen-noise.c
  ${CMAKE_SOURCE_DIR}/sshpubk.c
  ${CMAKE_SOURCE_DIR}/sshrand.c
  kittygen-cli.rc)
add_dependencies(kittygen-cli generated_licence_h)
target_link_libraries(kittygen-cli
  keygen console crypto utils
  ${platform_libraries} crypt32 ${CMAKE_SOURCE_DIR}/kitty/libs/bcrypt_${KITTY_LIBS_BITS}.a)  # storage.c password crypto (DPAPI + legacy bcrypt)
# console subsystem - no WIN32_EXECUTABLE
# The target is kittygen-cli, the name the program ships under: no rename
# on the way to the test folders, the packages or the release.
installed_program(kittygen-cli)
kitty_selfcheck_target(kittygen-cli)

# KiTTY: kitty_pterm (upstream's pterm target) and kitty_tel (puttytel) are
# no longer built: kitty.exe runs a local program as its "Local" connection
# type (windows/conpty.c, added to the kitty targets below) and does telnet
# itself.

add_executable(test_split_into_argv
  test/test_split_into_argv.c)
target_compile_definitions(test_split_into_argv PRIVATE TEST)
target_link_libraries(test_split_into_argv utils ${platform_libraries})

add_executable(test_screenshot
  test/test_screenshot.c)
target_link_libraries(test_screenshot utils ${platform_libraries})

# KiTTY: storage at-rest crypto round-trip regression test (registry DPAPI +
# portable master-password paths through the real settings API). Compiles
# storage.c directly, like the keygen tools. Run on Windows; writes only a
# zz-* scratch session in the hive (deleted) and a %TEMP% tree (deleted).
add_executable(test_storage_roundtrip
  test/test_storage_roundtrip.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  noise.c
  storage.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_b64.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_storage.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c   # KiTTY: a file written whole or not at all
  ${CMAKE_SOURCE_DIR}/kitty/kitty_store_acl.c   # KiTTY: owner-only rights for what the store creates
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessionpath.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessorder.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_secretstore.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_mpw_value.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_mpw.c
  # the .ktx reader, so the old-export test drives the real parser rather than a
  # copy of it (design doc 8.17), plus the two files it needs: the legacy string
  # decoder and the mungestr/salt helpers it decodes through
  ${CMAKE_SOURCE_DIR}/kitty/kitty_settings_load.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crypt.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_common.c
  # str_rtrim for the .ktx reader, kitty_reg_sz_unescape (.sav values)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_tools.c
  no-jump-list.c
  ${CMAKE_SOURCE_DIR}/sshrand.c)
target_include_directories(test_storage_roundtrip PRIVATE
  ${CMAKE_SOURCE_DIR}/kitty ${CMAKE_SOURCE_DIR}/kitty/bcrypt)
# MOD_PERSO + MASTER_PASSWORD because the .ktx reader is KiTTY code and uses the
# compiled-in constant on its legacy decode path. Matching the shipping targets
# here matters: a test built with different defines would exercise a different
# decoder from the one users run.
# KITTY_SELFTEST_HOOKS: the test's own copy of kitty_secretstore.c gets the
# DPAPI-failure door (kitty_selftest_dpapi_fail); no shipped program has it.
target_compile_definitions(test_storage_roundtrip PRIVATE
  MOD_PERSO MASTER_PASSWORD="kitty" KITTY_SELFTEST_HOOKS)
# `utils` is named a SECOND time after `settings`: the static link is
# single-pass, and settings.c now calls kitty_pw_seal_all(), which lives in
# utils. Without the repeat that reference has nowhere left to resolve.
target_link_libraries(test_storage_roundtrip
  crypto utils settings utils ${platform_libraries}
  crypt32 ${CMAKE_SOURCE_DIR}/kitty/libs/bcrypt_${KITTY_LIBS_BITS}.a)

# KiTTY: the once-per-host mark for a refused COLORTERM / TERM_PROGRAM
# (kitty/kitty_termenv_hint.c) through the real folder store, in a %TEMP%
# tree (deleted). Never writes the registry.
add_executable(test_termenv_hint
  test/test_termenv_hint.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_termenv_hint.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  noise.c
  no-jump-list.c
  ${CMAKE_SOURCE_DIR}/sshrand.c)
target_include_directories(test_termenv_hint PRIVATE
  ${CMAKE_SOURCE_DIR}/kitty ${CMAKE_SOURCE_DIR}/kitty/bcrypt)
target_compile_definitions(test_termenv_hint PRIVATE MOD_PERSO)
target_link_libraries(test_termenv_hint
  crypto utils settings utils ${platform_libraries}
  crypt32 ${CMAKE_SOURCE_DIR}/kitty/libs/bcrypt_${KITTY_LIBS_BITS}.a)

# KiTTY: the readonly=yes gate of the kitty.ini resolver
# (kitty/kitty_inifile.c): the store's kitty.ini left byte-identical, another
# ini still written. A %TEMP% tree (deleted); never the registry.
add_executable(test_inifile
  test/test_inifile.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_inifile.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_globalsettings.c   # kitty_inifile.c reads kitty.ini through it
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sessionpath.c      # the settings module's KiTTYState parser
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c)      # the settings module's whole-file writes
target_include_directories(test_inifile PRIVATE ${CMAKE_SOURCE_DIR}/kitty)
target_link_libraries(test_inifile utils ${platform_libraries})

add_executable(test_lineedit
  ${CMAKE_SOURCE_DIR}/test/test_lineedit.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-logging.c
  ${CMAKE_SOURCE_DIR}/stubs/no-printing.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  no-jump-list.c)
target_link_libraries(test_lineedit
  guiterminal settings eventloop utils ${platform_libraries})

add_executable(test_terminal
  ${CMAKE_SOURCE_DIR}/test/test_terminal.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  ${CMAKE_SOURCE_DIR}/otherbackends/testback.c
  no-jump-list.c)
target_link_libraries(test_terminal
  guiterminal settings eventloop utils ${platform_libraries})

# Bulk-output benchmark: terminal.c and nothing else, so the same source can be
# built by different toolchains and timed. Same stub set as test_terminal.
add_executable(bench_term
  ${CMAKE_SOURCE_DIR}/test/bench_term.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  no-jump-list.c)
target_link_libraries(bench_term
  guiterminal settings eventloop utils ${platform_libraries})

# OSC 52 regression tests. terminal.c is compiled directly into this target, and
# with MOD_PERSO, for the same reason the kitty target does it: the OSC 52
# handler lives behind that define and guiterminal is built WITHOUT it, so a
# test that merely linked the library would silently exercise nothing at all.
add_executable(test_osc52
  ${CMAKE_SOURCE_DIR}/test/test_osc52.c
  ${CMAKE_SOURCE_DIR}/terminal/terminal.c
  ${CMAKE_SOURCE_DIR}/terminal/kitty_osc.c         # KiTTY: the OSC/DCS strings do_osc hands over
  ${CMAKE_SOURCE_DIR}/terminal/kitty_search.c      # KiTTY: search the scrollback (Ctrl+Shift+F)
  ${CMAKE_SOURCE_DIR}/terminal/kitty_reflow.c      # KiTTY: re-wrap on a width change
  ${CMAKE_SOURCE_DIR}/terminal/kitty_clipboard.c   # KiTTY: OSC 52 + OSC 5522
  # KiTTY: the OSC 133 prompt marks terminal.c sets (ps_osc133; base64 for the rest)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_progstatus.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_ctx3008.c   # KiTTY: OSC 3008 contexts, kitty_osc.c's
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oscnotify.c
  # KiTTY: far2l images (request 'i'), called from terminal.c under MOD_FAR2L
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_wic.c   # its WIC decoder
  # KiTTY: the kitty graphics protocol (APC _G), called from terminal.c under MOD_PERSO
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sixel.c   # KiTTY: Sixel, the decoder
  # far2l's own base64, and its include dir below: MOD_FAR2L makes terminal.c
  # include cdecode.h/cencode.h, which live under kitty/far2l/ and are not on the
  # default include path.
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cdecode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cencode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/far2l_proto.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  no-jump-list.c)
target_include_directories(test_osc52 PRIVATE ${CMAKE_SOURCE_DIR}/kitty/far2l)
# MOD_FAR2L as well as MOD_PERSO, so this target compiles terminal.c with the SAME
# defines the shipping kitty target does. Without it the far2l APC paths - including
# the accumulation-buffer ceiling that made large clipboard payloads vanish - are
# not compiled here at all, and a test of them would pass by testing nothing. The
# Terminal struct is unaffected either way: far2l's fields are unconditional
# storage precisely so these builds share one layout.
target_compile_definitions(test_osc52 PRIVATE MOD_PERSO MOD_FAR2L)
target_link_libraries(test_osc52
  guiterminal settings eventloop utils ${platform_libraries})

# KiTTY: rows below the cursor kept across a shrink-and-grow resize
# (test/test_resizekeep.c). terminal.c is compiled in with the same defines
# as test_osc52, for the same reason: guiterminal is built without MOD_PERSO.
add_executable(test_resizekeep
  ${CMAKE_SOURCE_DIR}/test/test_resizekeep.c
  ${CMAKE_SOURCE_DIR}/terminal/terminal.c
  ${CMAKE_SOURCE_DIR}/terminal/kitty_osc.c         # KiTTY: the OSC/DCS strings do_osc hands over
  ${CMAKE_SOURCE_DIR}/terminal/kitty_search.c      # KiTTY: search the scrollback (Ctrl+Shift+F)
  ${CMAKE_SOURCE_DIR}/terminal/kitty_reflow.c      # KiTTY: re-wrap on a width change
  ${CMAKE_SOURCE_DIR}/terminal/kitty_clipboard.c   # KiTTY: OSC 52 + OSC 5522
  # KiTTY: the OSC 133 prompt marks terminal.c sets (ps_osc133; base64 for the rest)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_progstatus.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_ctx3008.c   # KiTTY: OSC 3008 contexts, kitty_osc.c's
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oscnotify.c
  # KiTTY: far2l images (request 'i'), called from terminal.c under MOD_FAR2L
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_wic.c   # its WIC decoder
  # KiTTY: the kitty graphics protocol (APC _G), called from terminal.c under MOD_PERSO
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sixel.c   # KiTTY: Sixel, the decoder
  # far2l's own base64, and its include dir below: MOD_FAR2L makes terminal.c
  # include cdecode.h/cencode.h, which live under kitty/far2l/ and are not on the
  # default include path.
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cdecode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cencode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/far2l_proto.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  no-jump-list.c)
target_include_directories(test_resizekeep PRIVATE ${CMAKE_SOURCE_DIR}/kitty/far2l)
# MOD_FAR2L as well as MOD_PERSO, so this target compiles terminal.c with the SAME
# defines the shipping kitty target does. Without it the far2l APC paths - including
# the accumulation-buffer ceiling that made large clipboard payloads vanish - are
# not compiled here at all, and a test of them would pass by testing nothing. The
# Terminal struct is unaffected either way: far2l's fields are unconditional
# storage precisely so these builds share one layout.
target_compile_definitions(test_resizekeep PRIVATE MOD_PERSO MOD_FAR2L)
target_link_libraries(test_resizekeep
  guiterminal settings eventloop utils ${platform_libraries})

# far2l terminal extensions without a window (test/test_far2l.c): the
# request stack, client IDs, the clipboard read gate, chunked uploads, data
# IDs and the format conversions of kitty/far2l/far2l_proto.c.
add_executable(test_far2l
  ${CMAKE_SOURCE_DIR}/test/test_far2l.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/far2l_proto.c)
target_include_directories(test_far2l PRIVATE ${CMAKE_SOURCE_DIR}/kitty/far2l)
target_link_libraries(test_far2l utils ${platform_libraries})

# Pictures through the Windows Imaging Component without a window
# (test/test_wic.c): a PNG written and read back pixel for pixel, a PNG
# refused as a JPEG, a cut-off file and the size limits refused.
add_executable(test_wic
  ${CMAKE_SOURCE_DIR}/test/test_wic.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_wic.c)
target_include_directories(test_wic PRIVATE ${CMAKE_SOURCE_DIR}/kitty)
target_link_libraries(test_wic ${platform_libraries})

# A file written whole keeps the permissions and attributes of the file it
# replaces (test/test_atomicfile.c): a narrowed access list, an inheriting
# one, a hidden file, a new file.
add_executable(test_atomicfile
  ${CMAKE_SOURCE_DIR}/test/test_atomicfile.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c)
target_include_directories(test_atomicfile PRIVATE ${CMAKE_SOURCE_DIR}/kitty)
target_link_libraries(test_atomicfile ${platform_libraries})

# The folder store's owner-only rights (test/test_storeacl.c): the decision
# (exists, profile, share, FAT), the notice once per store with its record,
# and the access list a folder is made with.
add_executable(test_storeacl
  ${CMAKE_SOURCE_DIR}/test/test_storeacl.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_store_acl.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_atomicfile.c)
target_include_directories(test_storeacl PRIVATE ${CMAKE_SOURCE_DIR}/kitty)
target_link_libraries(test_storeacl ${platform_libraries})

# The plain-text fast path in term_out() against the ordinary path, cell for
# cell (test/test_textrun.c). Same build of terminal.c as test_osc52 and the
# kitty target - MOD_PERSO and MOD_FAR2L - since the fast path lives behind
# MOD_PERSO and guiterminal is built without it.
add_executable(test_textrun
  ${CMAKE_SOURCE_DIR}/test/test_textrun.c
  ${CMAKE_SOURCE_DIR}/terminal/terminal.c
  ${CMAKE_SOURCE_DIR}/terminal/kitty_osc.c         # KiTTY: the OSC/DCS strings do_osc hands over
  ${CMAKE_SOURCE_DIR}/terminal/kitty_search.c      # KiTTY: search the scrollback (Ctrl+Shift+F)
  ${CMAKE_SOURCE_DIR}/terminal/kitty_reflow.c      # KiTTY: re-wrap on a width change
  ${CMAKE_SOURCE_DIR}/terminal/kitty_clipboard.c   # KiTTY: OSC 52 + OSC 5522
  # KiTTY: the OSC 133 prompt marks terminal.c sets (ps_osc133; base64 for the rest)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_progstatus.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_ctx3008.c   # KiTTY: OSC 3008 contexts, kitty_osc.c's
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oscnotify.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image.c        # KiTTY: far2l images, as test_osc52
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_wic.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx.c               # KiTTY: kitty graphics, as test_osc52
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sixel.c             # KiTTY: Sixel, as test_osc52
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cdecode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cencode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/far2l_proto.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  no-jump-list.c)
target_include_directories(test_textrun PRIVATE ${CMAKE_SOURCE_DIR}/kitty/far2l)
# KITTY_TEST_HOOKS: the switches the test flips (terminal.h) exist in this
# build only.
target_compile_definitions(test_textrun PRIVATE MOD_PERSO MOD_FAR2L KITTY_TEST_HOOKS)
target_link_libraries(test_textrun
  guiterminal settings eventloop utils ${platform_libraries})

# A new width re-wraps the main screen and the scrollback
# (test/test_reflow.c): written at one width and resized must read as
# written at the other. Same build of terminal.c as test_textrun, whose
# switches (KITTY_TEST_HOOKS) it uses to keep the scrollback compressed or
# not.
add_executable(test_reflow
  ${CMAKE_SOURCE_DIR}/test/test_reflow.c
  ${CMAKE_SOURCE_DIR}/terminal/terminal.c
  ${CMAKE_SOURCE_DIR}/terminal/kitty_osc.c         # KiTTY: the OSC/DCS strings do_osc hands over
  ${CMAKE_SOURCE_DIR}/terminal/kitty_search.c      # KiTTY: search the scrollback (Ctrl+Shift+F)
  ${CMAKE_SOURCE_DIR}/terminal/kitty_reflow.c      # KiTTY: re-wrap on a width change
  ${CMAKE_SOURCE_DIR}/terminal/kitty_clipboard.c   # KiTTY: OSC 52 + OSC 5522
  # KiTTY: the OSC 133 prompt marks terminal.c sets (ps_osc133; base64 for the rest)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_progstatus.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_ctx3008.c   # KiTTY: OSC 3008 contexts, kitty_osc.c's
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oscnotify.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image.c        # KiTTY: far2l images, as test_osc52
  ${CMAKE_SOURCE_DIR}/kitty/kitty_far2l_image_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_wic.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx.c               # KiTTY: kitty graphics, as test_osc52
  ${CMAKE_SOURCE_DIR}/kitty/kitty_gfx_term.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sixel.c             # KiTTY: Sixel, as test_osc52
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cdecode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/cencode.c
  ${CMAKE_SOURCE_DIR}/kitty/far2l/far2l_proto.c
  ${CMAKE_SOURCE_DIR}/stubs/no-gss.c
  ${CMAKE_SOURCE_DIR}/stubs/no-storage.c
  ${CMAKE_SOURCE_DIR}/stubs/no-timing.c
  no-jump-list.c)
target_include_directories(test_reflow PRIVATE ${CMAKE_SOURCE_DIR}/kitty/far2l)
# KITTY_TEST_HOOKS: the switches the test flips (terminal.h) exist in this
# build only.
target_compile_definitions(test_reflow PRIVATE MOD_PERSO MOD_FAR2L KITTY_TEST_HOOKS)
target_link_libraries(test_reflow
  guiterminal settings eventloop utils ${platform_libraries})

# The master password's Argon2id cost, checked against the limits PuTTY 0.85
# enforces for PPK parameters (argon2_params_bad). Ours are compile-time
# constants, so nothing validates them at run time - and the MPW1 envelope does
# not record them, so a tuning pass would not merely be unvalidated, it would
# lock every existing stored secret out. Links crypto for argon2_params_bad.
add_executable(test_mpw_params
  ${CMAKE_SOURCE_DIR}/test/test_mpw_params.c)
target_link_libraries(test_mpw_params
  crypto utils ${platform_libraries})

# The Hello-wrapped-secret container: everything below the Hello UI
# (compose/parse, both GCM wraps, the recorded-Argon2-cost validation),
# driven with fixed KEKs so it runs headless. The WinRT half of
# kitty_hello.c is compiled in but never called - it loads combase.dll
# dynamically, so linking it costs the test nothing.
add_executable(test_hello_container
  ${CMAKE_SOURCE_DIR}/test/test_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check (kitty_hello_keys.c)
  ${CMAKE_SOURCE_DIR}/sshpubk.c)
# KITTY_HELLO_DIAG unlocks the hands-on diagnostics (selftest, the
# WebAuthn probe modes, stage tracing) in kitty_hello.c - ONLY here, so
# none of that code or its strings exists in a shipping binary.
target_compile_definitions(test_hello_container PRIVATE KITTY_HELLO_DIAG)
target_link_libraries(test_hello_container
  eventloop crypto utils ${platform_libraries})

add_sources_from_current_dir(test_conf no-jump-list.c handle-wait.c)

# ===================== KiTTY target =====================
set(KITTY_DIR ${CMAKE_SOURCE_DIR}/kitty)
# Stage timers for "where did the time go" builds. OFF by default; the header
# compiles to nothing at all when it is off, so this costs a normal build
# nothing. See kitty/kitty_perf.h for what the buckets mean.
option(KITTY_PERF "instrument kitty.exe with per-stage timers" OFF)
if(KITTY_PERF)
  message(STATUS "KITTY_PERF: kitty.exe will write %TEMP%/kitty_perf.txt at exit")
endif()

# The kitty/ sources BOTH terminals compile identically: MOD_PORTABLE is
# tested by six files only (kitty_onetime.c, kitty_launcher.c, kitty_registry.c,
# kitty_updater.c, kitty_common.c, kitty_startup.c - checked below), and no
# header branches on it, so the rest is the same object twice. An OBJECT
# library compiles it once per width and both terminals take every object
# of it, exactly as listing the sources did; a static library would link
# only what resolves a symbol, which this tree's -fcommon globals do not.
set(KITTY_CORE_SOURCES
  ${KITTY_DIR}/far2l/cdecode.c
  ${KITTY_DIR}/far2l/cencode.c
  ${KITTY_DIR}/far2l/far2l_proto.c   # KiTTY: the far2l request stack, read gate, chunks, data IDs (no window)
  ${KITTY_DIR}/kitty_far2l.c         # KiTTY: far2l's clipboard and permission box (the seams in kitty_far2l.h)
  ${KITTY_DIR}/kitty.c
  ${KITTY_DIR}/kitty_params.c   # the application-wide flags, delays, paths and the kitty.ini parameter table
  ${KITTY_DIR}/kitty_termenv_hint.c   # KiTTY: "this host refused COLORTERM / TERM_PROGRAM" shown once, in the store
  ${KITTY_DIR}/kitty_commands.c   # the /commands console (once pasted into kitty.c as text)
  ${KITTY_DIR}/kitty_broadcast.c
  ${KITTY_DIR}/kitty_portfwd.c
  ${KITTY_DIR}/kitty_regbackup.c
  ${KITTY_DIR}/kitty_crypt.c
  ${KITTY_DIR}/kitty_mpw.c
  ${KITTY_DIR}/kitty_mpw_gui.c
  ${KITTY_DIR}/kitty_image.c
  ${KITTY_DIR}/kitty_proxy.c
  ${KITTY_DIR}/kitty_proxy_gui.c
  ${KITTY_DIR}/kitty_workplace.c
  ${KITTY_DIR}/kitty_notice.c
  ${KITTY_DIR}/kitty_hk00_ui.c  # KiTTY: the host key update's question and notice
  ${KITTY_DIR}/kitty_notes.c    # KiTTY: the application notification (uses the parameter store)
  ${KITTY_DIR}/kitty_store.c
  ${KITTY_DIR}/kitty_tools.c
  ${KITTY_DIR}/blocnote/notepad.c
  ${KITTY_DIR}/kitty_win.c
  ${KITTY_DIR}/kitty_winutil.c
  ${KITTY_DIR}/kitty_selfstart.c  # KiTTY: kitty.exe starting kitty.exe, the file identity check
  ${KITTY_DIR}/kitty_dlgbox.c
  ${KITTY_DIR}/kitty_demotpl.c   # KiTTY: the -demo-templates walk (kitty.exe only)
  ${KITTY_DIR}/kitty_crashlog.c   # KiTTY: crash log; per-target on purpose, see the other listings
  ${KITTY_DIR}/kitty_authenticode.c   # KiTTY: shared Authenticode trust + CN gate
  ${KITTY_DIR}/kitty_agentcheck.c     # KiTTY: [KiTTY] verifyagent, which program answers our agent requests
  ${KITTY_DIR}/kitty_trustedagents.c  # KiTTY: the administrator's trusted agents list
  ${KITTY_DIR}/winfont_fallback.c
  ${KITTY_DIR}/url/urlhack.c
  ${KITTY_DIR}/url/re_lib/regexp.c
  ${KITTY_DIR}/kitty_url.c
  ${KITTY_DIR}/kitty_bridge.c
  ${KITTY_DIR}/kitty_exportbundle.c
  ${KITTY_DIR}/kitty_storemove.c
  ${KITTY_DIR}/kitty_settings_forced.c
  ${KITTY_DIR}/kitty_settings_load.c
  ${KITTY_DIR}/kitty_logkeep.c   # KiTTY: log retention, called from logging.c (listed per terminal target below)
  ${KITTY_DIR}/kitty_reconnect.c   # KiTTY: reconnect by failure condition (hknet/KiTTY#66)
  ${KITTY_DIR}/kitty_migrate.c
  ${KITTY_DIR}/kitty_sessionrename.c   # KiTTY: move/rename a session and what hangs off its name (#55)
  ${KITTY_DIR}/kitty_sessorg.c   # KiTTY: Organize sessions, Arrange, the folder-delete box (#55)
  ${KITTY_DIR}/kitty_urlsession.c   # KiTTY: a link opens a matching saved session (cyd01/KiTTY#540)
  ${KITTY_DIR}/kitty_tags.c   # KiTTY: session tags - Session > Startup, Manage Sessions' tag pane (#60)
  ${KITTY_DIR}/kitty_serialports.c   # KiTTY: the serial ports, the serial drop-downs, quick connect to a serial line (#86)
  ${KITTY_DIR}/kitty_serialmenu.c    # KiTTY: the terminal window's Serial submenu and Find speed (#86)
  ${KITTY_DIR}/kitty_hostkeys.c
  ${KITTY_DIR}/kitty_hostkey_blob.c   # KiTTY: a stored key's text -> its blob (kitty_hostkeys.c, kageant)
  ${KITTY_DIR}/kitty_hostkey_verify.c
  ${KITTY_DIR}/kitty_selfcheck.c   # KiTTY: the integrity stamp check; per target, needs crypto (see KITTY_SELFCHECK above)
  ${KITTY_DIR}/kitty_selfcheck_stamp.c   # KiTTY: the .ktstamp block the release fills
  ${KITTY_DIR}/kitty_theme_pref.c   # KiTTY: the theme preference read straight from the stores - the dialog hook goes in BEFORE InitWinMain, when ReadParameter has nothing loaded yet
  ${KITTY_DIR}/kitty_inifile.c   # KiTTY: the kitty.ini resolver kitty_theme_pref.c reads through
  ${KITTY_DIR}/kitty_userpath.c
  ${KITTY_DIR}/kitty_zmodem.c
  ${KITTY_DIR}/kitty_adb.c
  ${KITTY_DIR}/kitty_rutty.c
  ${KITTY_DIR}/kitty_scriptbridge.c   # KiTTY: the script bridge - other programs drive the script engine (WM_COPYDATA)
  ${KITTY_DIR}/kitty_config.c   # the sequencer; the panels are in the four files below
  ${KITTY_DIR}/kitty_config_upstream.c
  ${KITTY_DIR}/kitty_config_shared.c
  ${KITTY_DIR}/kitty_config_session.c
  ${KITTY_DIR}/kitty_config_accels.c   # KiTTY: the access keys of the configuration box, from one table
  ${KITTY_DIR}/kitty_commentview.c    # KiTTY: the Session panel's comment box - wrapped, links that open
  ${KITTY_DIR}/kitty_commentlinks.c   # KiTTY: its links and wrapping, no window (test_commentlinks)
  ${KITTY_DIR}/kitty_config_app.c
  ${KITTY_DIR}/kitty_config_apps.c   # KiTTY: Security > Applications (the program files beside this one, checked)
  ${KITTY_DIR}/kitty_config_trusted.c   # KiTTY: Security > Trusted Agents (the administrator's list of foreign agents)
  ${KITTY_DIR}/kitty_colours.c
  ${KITTY_DIR}/kitty_inputbox.c
  ${KITTY_DIR}/kitty_osc52.c
  ${KITTY_DIR}/kitty_reply.c         # KiTTY: the terminal replies to the host (kitty_term_send_reply)
  ${KITTY_DIR}/kitty_far2l_image.c        # KiTTY: far2l images - the store and the request parser
  ${KITTY_DIR}/kitty_far2l_image_term.c   # KiTTY: far2l images - the terminal side
  ${KITTY_DIR}/kitty_gfx.c        # KiTTY: kitty graphics protocol (APC _G) - the store, parser and placements
  ${KITTY_DIR}/kitty_gfx_term.c   # KiTTY: kitty graphics protocol - the terminal side
  ${KITTY_DIR}/kitty_sixel.c      # KiTTY: Sixel graphics - the decoder, into the same store
  ${KITTY_DIR}/kitty_wic.c   # KiTTY: PNG/JPEG through WIC - far2l images, background image, /screenshot
  ${KITTY_DIR}/kitty_transfer.c
  ${KITTY_DIR}/kitty_hostnotify.c   # KiTTY: notifications from the host (OSC 9, 777, 99) and taskbar progress (OSC 9;4)
  ${KITTY_DIR}/kitty_oscnotify.c    # KiTTY: their parsing and decisions, no Win32 (test/test_oscnotify.c)
  ${KITTY_DIR}/kitty_progstatus.c   # KiTTY: program status (OSC 7501) and prompt marks (OSC 133), no Win32 (test/test_progstatus.c)
  ${KITTY_DIR}/kitty_ctx3008.c      # KiTTY: OSC 3008 hierarchical contexts, no Win32 (test/test_ctx3008.c)
  ${KITTY_DIR}/kitty_psoverlay.c    # KiTTY: the program status overlay (OSC 7501), top right in the window
  ${KITTY_DIR}/kitty_ctxcrumb.c     # KiTTY: the OSC 3008 breadcrumb, top left in the window
  ${KITTY_DIR}/kitty_switchnotice.c # KiTTY: one line at the top for a moment: OSC 3008 user switch, OSC 7501 job switch
  ${KITTY_DIR}/kitty_evclass.c      # KiTTY: which terminal Event Log lines are NOTABLE (the Event Log notifier)
  ${KITTY_DIR}/kitty_overlay_draw.c # KiTTY: shapes for the layered overlays (status panel, breadcrumb, switch notices)
  ${KITTY_DIR}/kitty_searchbar.c    # KiTTY: the scrollback search's find bar (Ctrl+Shift+F)
  ${KITTY_DIR}/kitty_modkeys.c      # KiTTY: xterm modifyOtherKeys encoding for window.c, no Win32 (test/test_modkeys.c)
  ${KITTY_DIR}/kitty_kittykeys.c    # KiTTY: kitty keyboard protocol encoding for window.c, no Win32 (test/test_kittykeys.c)
  ${KITTY_DIR}/kitty_specialmenu.c
  ${KITTY_DIR}/kitty_sessicon.c    # KiTTY: session icons in the launcher menu and Manage Sessions (hknet/KiTTY#62)
  ${KITTY_DIR}/kitty_iconpick.c    # KiTTY: the icon picker of Window > Title & Icon (hknet/KiTTY#62)
  ${KITTY_DIR}/kitty_menuslots.c    # KiTTY: the payloads behind its IDM_USERCMD+n entries, no Win32 (test/test_menuslots.c)
  ${KITTY_DIR}/kitty_shortcuts.c
  ${KITTY_DIR}/kitty_xfer.c
  ${KITTY_DIR}/kitty_droppath.c     # KiTTY: the remote paths typed after a drop upload, no Win32 (test/test_droppath.c)
  ${KITTY_DIR}/kitty_sendesc.c      # KiTTY: the \k / \x operand of SendKeyboardPlus, no Win32 (test/test_sendesc.c)
  ${KITTY_DIR}/kitty_secretmask.c   # KiTTY: secrets masked out of a shown command line, no Win32 (test/test_secretmask.c)
  ${KITTY_DIR}/kitty_zone.c         # KiTTY: Windows' zone policy for a .ktx file (ProcessUrlAction)
  ${KITTY_DIR}/kitty_startup_shortcut.c
)
# No file outside the six may test MOD_PORTABLE: it would land in the
# shared object and the portable build would silently get the other half.
file(GLOB KITTY_CORE_SCAN ${KITTY_DIR}/*.c)
set(KITTY_CORE_BAD "")
foreach(f ${KITTY_CORE_SCAN})
  file(READ ${f} _c)
  if(_c MATCHES "MOD_PORTABLE")
    get_filename_component(_n ${f} NAME)
    if(NOT _n MATCHES "^(kitty_launcher|kitty_registry|kitty_updater|kitty_common|kitty_startup|kitty_onetime)\\.c$")
      list(APPEND KITTY_CORE_BAD ${f})
    endif()
  endif()
endforeach()
if(KITTY_CORE_BAD)
  message(FATAL_ERROR "MOD_PORTABLE is tested by files that are compiled once for both terminals: ${KITTY_CORE_BAD}. Move them out of KITTY_CORE_SOURCES in windows/CMakeLists.txt.")
endif()
# KiTTY: kitty.exe's event log message table (kitty_events.mc, one message
# per event ID of kitty/kitty_eventids.h). The system MSI registers kitty.exe
# as the EventMessageFile of every KiTTY++ source, so the Event Viewer shows
# each record's fields one per line. windmc sits beside the toolchain's
# windres.
string(REPLACE "windres" "windmc" KITTY_WINDMC "${CMAKE_RC_COMPILER}")
add_custom_command(
  OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kitty_events.rc ${CMAKE_CURRENT_BINARY_DIR}/MSG00409.bin
  COMMAND ${KITTY_WINDMC} -r ${CMAKE_CURRENT_BINARY_DIR} -h ${CMAKE_CURRENT_BINARY_DIR}
          ${CMAKE_CURRENT_SOURCE_DIR}/kitty_events.mc
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/kitty_events.mc
  VERBATIM)
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/kitty_events.rc PROPERTIES
  GENERATED TRUE COMPILE_OPTIONS "-I${CMAKE_CURRENT_BINARY_DIR}")
# The same table again as language neutral: windmc cannot write language 0.
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/kitty_events_neutral.rc PROPERTIES
  COMPILE_OPTIONS "-I${CMAKE_CURRENT_BINARY_DIR}"
  OBJECT_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/MSG00409.bin)
add_library(kittycore OBJECT ${KITTY_CORE_SOURCES})
add_dependencies(kittycore generated_licence_h)
kitty_terminal_common(kittycore)

add_executable(kitty
  $<TARGET_OBJECTS:kittycore>   # the kitty/ sources both terminals share, compiled once
  window.c
  paint-gdi.c
  paint-d2d.c                                       # KiTTY: the Direct2D painter, [KiTTY] renderer=d2d
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c          # KiTTY: Hello-protected key files
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c     # KiTTY: sidecar + translate
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check (kitty_hello_keys.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_terminal.c # KiTTY: the terminal's hook glue
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sk_testkey.c     # KiTTY: test builds: a key file as the FIDO device
  ${CMAKE_SOURCE_DIR}/kitty/kitty_ppk_async.c      # KiTTY: Argon2 key decryption in a worker. Per target: constructor
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winpos.c         # KiTTY: window position per session and monitor layout
  putty.c
  help.c
  # terminal.c compiled directly into the kitty target (not via guiterminal)

  # so it can carry MOD_FAR2L; the directly-listed object takes precedence over
  # guiterminal's terminal.o, leaving other binaries untouched.
  ${CMAKE_SOURCE_DIR}/terminal/terminal.c
  ${CMAKE_SOURCE_DIR}/terminal/kitty_osc.c         # KiTTY: the OSC/DCS strings do_osc hands over
  ${CMAKE_SOURCE_DIR}/terminal/kitty_search.c      # KiTTY: search the scrollback (Ctrl+Shift+F)
  ${CMAKE_SOURCE_DIR}/terminal/kitty_reflow.c      # KiTTY: re-wrap on a width change
  ${CMAKE_SOURCE_DIR}/terminal/kitty_clipboard.c   # KiTTY: OSC 52 + OSC 5522
  # cmdline.c likewise, so its MOD_PERSO section (the "ssh:" URL form) is
  # actually compiled: the settings library is built without MOD_PERSO, where
  # such a block would be silently dead.
  ${CMAKE_SOURCE_DIR}/cmdline.c
  # logging.c likewise, for the per-line LogTimestamp: it reaches other binaries
  # through the utils library, built without MOD_PERSO.
  ${CMAKE_SOURCE_DIR}/logging.c
  # serial.c likewise, for the Serial submenu's hooks and the report of a
  # refused setting: it reaches other binaries through the otherbackends
  # library, built without MOD_PERSO.
  serial.c
  # NOTE: config.c is deliberately NOT here. The kitty/kitty_config*.c set
  # below is a full KiTTY replacement for it, compiled with MOD_PERSO, and it
  # already wins at link time. Adding config.c as well gives "multiple
  # definition of setup_config_box". Config-box changes go in those files
  # (kitty_config.c is the sequencer; _session.c, _app.c, _upstream.c and
  # _shared.c hold the panels) - a MOD_PERSO block added to config.c is dead
  # code twice over.
  ${CMAKE_SOURCE_DIR}/stubs/no-console.c
  kitty.rc
  ${KITTY_DIR}/kitty_launcher.c   # the tray launcher and the child-process starters (likewise)
  ${KITTY_DIR}/kitty_startup.c
  ${KITTY_DIR}/kitty_onetime.c    # KiTTY: the one-time steps of the start (kitty_onetime.h)
  ${KITTY_DIR}/kitty_common.c
  ${KITTY_DIR}/kitty_registry.c
  ${KITTY_DIR}/blocnote/notepad.rc
  ${KITTY_DIR}/kitty_updater.c
  ${KITTY_DIR}/mini/mini.c)
be_list(kitty KiTTY SSH SERIAL OTHERBACKENDS)
# kitty's backend list also includes the ADB backend (MOD_ADB) - applied to the
# per-target be-list object so other binaries' be_list.c is unaffected.
target_compile_definitions(kitty-be-list PRIVATE MOD_ADB=1)
# KiTTY: the "Local" connection type (hknet/KiTTY#84) - a local program
# through the Windows pseudo-console, windows/conpty.c. MOD_CONPTY puts it in
# the backend list (and lets putty.c take -e). The pseudo-console API itself
# is resolved at run time, so the binary still starts on Windows without it.
if(NOT HAVE_CONPTY)
  message(FATAL_ERROR "kitty needs the ConPTY declarations (CreatePseudoConsole) in the Windows headers for its Local connection type")
endif()
target_sources(kitty PRIVATE conpty.c ${KITTY_DIR}/kitty_envblock.c)
target_compile_definitions(kitty PRIVATE MOD_CONPTY)
target_compile_definitions(kitty-be-list PRIVATE MOD_CONPTY=1)
set_source_files_properties(${KITTY_DIR}/blocnote/notepad.c PROPERTIES COMPILE_DEFINITIONS NOMAIN)
set_source_files_properties(${KITTY_DIR}/blocnote/notepad.rc PROPERTIES COMPILE_DEFINITIONS NOTEPAD_EMBEDDED)
add_dependencies(kitty generated_licence_h)
target_sources(kitty PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/kitty_events.rc)   # KiTTY: the event log message table
target_sources(kitty PRIVATE kitty_events_neutral.rc)   # KiTTY: and its language-neutral copy
kitty_selfcheck_target(kitty)
kitty_terminal_common(kitty)
if(KITTY_O2_HOT_O3)
  # The paint path stays at -O3 in an -O2 build (see the top-level option).
  set_source_files_properties(window.c PROPERTIES COMPILE_OPTIONS "-O3")
endif()
if(KITTY_PERF)
  # The SAME timers in upstream's own binary. guiterminal already carries the
  # define, so putty.exe's terminal.c is instrumented either way - it just needs
  # the accumulator linked in to have somewhere to count. This is what separates
  # "our MOD_PERSO/MOD_FAR2L additions cost the time" from "this file is simply
  # slower when built for Windows": same payload, same timer, two binaries.
  target_sources(putty PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_perf.c)
  target_compile_definitions(putty PRIVATE KITTY_PERF)
endif()

if(KITTY_PERF)
  # Stage timers (kitty/kitty_perf.h). The define has to reach every file that
  # carries a timer, and terminal.c/network.c reach the binary through the
  # guiterminal and network libraries rather than through this target.
  target_sources(kitty PRIVATE ${CMAKE_SOURCE_DIR}/kitty/kitty_perf.c)
  target_compile_definitions(kitty PRIVATE KITTY_PERF)
  target_link_libraries(kitty psapi)
  target_compile_definitions(guiterminal PRIVATE KITTY_PERF)
  target_compile_definitions(guimisc PRIVATE KITTY_PERF)
  target_compile_definitions(network PRIVATE KITTY_PERF)
endif()
# KiTTY: every function a KiTTY source file exports must be declared in a
# header (the header of the file that defines it), never as a bare prototype
# in the .c file that calls it - that is how two callers came to disagree
# with a definition's signature. -Wmissing-prototypes keeps it that way for
# the KiTTY-owned sources; the shared PuTTY files are left alone (upstream has
# a few of its own, and they are upstream's to change).
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  file(GLOB KITTY_OWN_SOURCES CONFIGURE_DEPENDS
    ${KITTY_DIR}/*.c ${CMAKE_CURRENT_SOURCE_DIR}/kitty_*.c)
  set_source_files_properties(${KITTY_OWN_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-Wmissing-prototypes")
endif()

target_link_libraries(kitty
  guiterminal guimisc eventloop sshclient otherbackends settings network crypto utils
  ${KITTY_DIR}/libs/bcrypt_${KITTY_LIBS_BITS}.a
  ${platform_libraries} wininet wintrust crypt32 msi version urlmon
  uuid.lib)   # KiTTY: CLSID_ShellLink GUIDs (kitty_startup_shortcut.c, launcher autostart)
set_target_properties(kitty PROPERTIES WIN32_EXECUTABLE ON)

# KiTTY (hknet/KiTTY#62): kitty++.icl, the session icons 0-49 and their dark
# forms, resources only (windows/kittypp_icons.rc). No code of ours:
# the terminals load it as data. Built and shipped beside kitty.exe.
add_library(kittypp_icons SHARED kittypp_icons.rc)
set_target_properties(kittypp_icons PROPERTIES OUTPUT_NAME "kitty++" PREFIX "" SUFFIX ".icl" LINKER_LANGUAGE C)
# A pure resource DLL: no C runtime, no start-up code, no TLS, no imports,
# entry point 0 (GNU ld takes "-e 0" as an address). The mingw start-up code
# it carried before never ran (every reader loads it as data:
# kitty_params.c, kitty_sessicon.c), but an unsigned DLL with a little code,
# a TLS callback and a large blob was what several virus scanners flagged.
target_link_options(kittypp_icons PRIVATE -s -nostdlib -nostartfiles -Wl,-e,0)
add_dependencies(kitty kittypp_icons)

# ===================== KiTTY PORTABLE target =====================
# Identical to the kitty target above, but with MOD_PORTABLE also defined so
# the binary defaults to file/dir storage (savemode=dir) instead of the
# registry. Produces build-*/kitty_portable.exe.
add_executable(kitty_portable
  $<TARGET_OBJECTS:kittycore>   # the kitty/ sources both terminals share, compiled once
  window.c
  paint-gdi.c
  paint-d2d.c                                       # KiTTY: the Direct2D painter, [KiTTY] renderer=d2d
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c          # KiTTY: Hello-protected key files
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c     # KiTTY: sidecar + translate
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check (kitty_hello_keys.c)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_terminal.c # KiTTY: the terminal's hook glue
  ${CMAKE_SOURCE_DIR}/kitty/kitty_sk_testkey.c     # KiTTY: test builds: a key file as the FIDO device
  ${CMAKE_SOURCE_DIR}/kitty/kitty_ppk_async.c      # KiTTY: Argon2 key decryption in a worker. Per target: constructor
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winpos.c         # KiTTY: window position per session and monitor layout
  putty.c
  help.c
  ${CMAKE_SOURCE_DIR}/terminal/terminal.c
  ${CMAKE_SOURCE_DIR}/terminal/kitty_osc.c         # KiTTY: the OSC/DCS strings do_osc hands over
  ${CMAKE_SOURCE_DIR}/terminal/kitty_search.c      # KiTTY: search the scrollback (Ctrl+Shift+F)
  ${CMAKE_SOURCE_DIR}/terminal/kitty_reflow.c      # KiTTY: re-wrap on a width change
  ${CMAKE_SOURCE_DIR}/terminal/kitty_clipboard.c   # KiTTY: OSC 52 + OSC 5522
  # cmdline.c: see the comment on the kitty target above (and the note there on
  # why config.c must NOT be listed)
  ${CMAKE_SOURCE_DIR}/cmdline.c
  ${CMAKE_SOURCE_DIR}/logging.c
  serial.c   # see the kitty target above
  ${CMAKE_SOURCE_DIR}/stubs/no-console.c
  kitty.rc
  ${KITTY_DIR}/kitty_launcher.c   # the tray launcher and the child-process starters (likewise)
  ${KITTY_DIR}/kitty_startup.c
  ${KITTY_DIR}/kitty_onetime.c    # KiTTY: the one-time steps of the start (kitty_onetime.h)
  ${KITTY_DIR}/kitty_common.c
  ${KITTY_DIR}/kitty_registry.c
  ${KITTY_DIR}/blocnote/notepad.rc
  ${KITTY_DIR}/kitty_updater.c
  ${KITTY_DIR}/mini/mini.c)
be_list(kitty_portable KiTTY SSH SERIAL OTHERBACKENDS)
target_compile_definitions(kitty_portable-be-list PRIVATE MOD_ADB=1)
target_sources(kitty_portable PRIVATE conpty.c ${KITTY_DIR}/kitty_envblock.c)   # the Local type, see the kitty target above
target_compile_definitions(kitty_portable PRIVATE MOD_CONPTY)
target_compile_definitions(kitty_portable-be-list PRIVATE MOD_CONPTY=1)
add_dependencies(kitty_portable generated_licence_h)
kitty_selfcheck_target(kitty_portable)
kitty_terminal_common(kitty_portable)
target_compile_definitions(kitty_portable PRIVATE MOD_PORTABLE)   # the ONE difference from the kitty target

set(KITTY_TEST_BUILD_LABEL "" CACHE STRING "Visible label for ad-hoc KiTTY test/debug builds (shown in About boxes); leave empty for releases")
# The label goes into a GENERATED HEADER (cmake/kitty_buildlabel.h.in), which
# only the files that show the label include. As a target-wide definition a
# fresh label - one per test build, by rule - rebuilt 247 objects per width;
# per-source definitions are no better, because they are written into the
# target's flags file, which every object depends on.
configure_file(${CMAKE_SOURCE_DIR}/cmake/kitty_buildlabel.h.in
               ${GENERATED_SOURCES_DIR}/kitty_buildlabel.h)
# ...and a file that uses the label without including that header would show
# nothing, silently. The configure step refuses it.
file(GLOB_RECURSE KITTY_LABEL_SCAN ${KITTY_DIR}/*.c ${CMAKE_CURRENT_SOURCE_DIR}/*.c
     ${CMAKE_SOURCE_DIR}/terminal/*.c)
set(KITTY_LABEL_MISSING "")
foreach(f ${KITTY_LABEL_SCAN})
  file(READ ${f} _contents)
  if(_contents MATCHES "KITTY_TEST_BUILD_LABEL" AND
     NOT _contents MATCHES "kitty_buildlabel\\.h")
    list(APPEND KITTY_LABEL_MISSING ${f})
  endif()
endforeach()
if(KITTY_LABEL_MISSING)
  message(FATAL_ERROR "KITTY_TEST_BUILD_LABEL is used without including kitty_buildlabel.h: ${KITTY_LABEL_MISSING}")
endif()

# (the switch itself is declared before the targets, with the other options -
# kitty_terminal_common() reads it)

target_link_libraries(kitty_portable
  guiterminal guimisc eventloop sshclient otherbackends settings network crypto utils
  ${KITTY_DIR}/libs/bcrypt_${KITTY_LIBS_BITS}.a
  ${platform_libraries} wininet wintrust crypt32 msi version urlmon
  uuid.lib)   # KiTTY: CLSID_ShellLink GUIDs (kitty_startup_shortcut.c, launcher autostart)
set_target_properties(kitty_portable PROPERTIES WIN32_EXECUTABLE ON)
add_dependencies(kitty_portable kittypp_icons)   # kitty++.icl beside it (hknet/KiTTY#62)

# ===================================================================
# MOD_PERSO COVERAGE CHECK - fail the build, not the user
# ===================================================================
#
# The single most expensive recurring mistake in this port: writing KiTTY code
# inside "#ifdef MOD_PERSO" in a SHARED PuTTY source file that reaches the
# executable through a library built WITHOUT that define. The preprocessor
# deletes the code, the build is clean, zero warnings, and the feature simply is
# not there. It has cost this project cmdline.c, terminal.c and - most recently -
# config.c, where a guard meant to stop a saved session being destroyed was
# deployed, declared working, and then destroyed a saved session.
#
# Comments were written each time saying "remember this". Comments do not fail
# builds. This does.
#
# The rule: any shared source file (repo root, terminal/, windows/ - anything
# outside kitty/, which is always compiled with the define) that contains a
# "#ifdef MOD_PERSO" style guard MUST be listed directly in the kitty target's
# sources, where the per-target define reaches it. If it is not, configuring
# stops here with an explanation.
#
# Deliberately NOT a fix-it-for-you: adding a file to the executable changes
# which objects win at link time, and that is a decision to take deliberately.
# The alternative, when the code does not really need the define, is to drop the
# guard entirely - see kitty_dlg_confirm() in controls.c and the note in
# dialog.c.
file(GLOB _kitty_shared_sources
  "${CMAKE_SOURCE_DIR}/*.c"
  "${CMAKE_SOURCE_DIR}/terminal/*.c"
  "${CMAKE_SOURCE_DIR}/windows/*.c"
  # proxy/ and ssh/ were added later: the check had missed them, and
  # proxy/sshproxy.c then needed a KiTTY change. It compiles into the shared `crypto` library, so a
  # MOD_PERSO guard there would have been dead exactly like config.c's was.
  "${CMAKE_SOURCE_DIR}/proxy/*.c"
  "${CMAKE_SOURCE_DIR}/ssh/*.c")

get_target_property(_kitty_target_sources kitty SOURCES)
set(_kitty_covered "")
foreach(_src ${_kitty_target_sources})
  get_filename_component(_abs "${_src}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  list(APPEND _kitty_covered "${_abs}")
endforeach()

set(_kitty_uncovered "")
foreach(_src ${_kitty_shared_sources})
  file(READ "${_src}" _content)
  # A real preprocessor guard, not a passing mention in a comment. ANCHORED to
  # the start of a line (whitespace only before the #), because a directive must
  # begin its line while a comment about one is preceded by " * " or "/* ".
  # Without the anchor this check flagged proxy/sshproxy.c for a COMMENT
  # explaining why it deliberately does not use the guard - the check tripping
  # over its own documentation.
  if(_content MATCHES "(^|\n)[ \t]*#[ \t]*if(n?def[ \t]+MOD_PERSO|[ \t]+[^\n]*defined[ \t]*\\([ \t]*MOD_PERSO)")
    get_filename_component(_abs "${_src}" ABSOLUTE)
    if(NOT "${_abs}" IN_LIST _kitty_covered)
      list(APPEND _kitty_uncovered "${_abs}")
    endif()
  endif()
endforeach()

if(_kitty_uncovered)
  string(REPLACE ";" "\n    " _kitty_uncovered_pretty "${_kitty_uncovered}")
  message(FATAL_ERROR
    "MOD_PERSO coverage check failed.\n\n"
    "These shared source files contain '#ifdef MOD_PERSO' but are NOT compiled\n"
    "directly into the kitty target, so they reach the binary through a library\n"
    "built WITHOUT MOD_PERSO. Every guarded line in them is silently deleted by\n"
    "the preprocessor - the build succeeds and the code is not there:\n\n"
    "    ${_kitty_uncovered_pretty}\n\n"
    "Fix it one of two ways:\n"
    "  1. Add the file to BOTH the kitty and kitty_portable target source lists\n"
    "     (see cmdline.c and config.c there for the pattern), or\n"
    "  2. Drop the MOD_PERSO guard if the code does not need it - see\n"
    "     kitty_dlg_confirm() in windows/controls.c.\n")
endif()

# KiTTY hands-on diagnostic (never shipped): the PRF assertion in kageant's
# clothes - GUI subsystem, kageant's manifest, dll_hijacking_protection() -
# to separate process-shape differences from agent runtime state.
add_executable(test_hello_gui
  ${CMAKE_SOURCE_DIR}/test/test_hello_gui.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_host.c   # KiTTY: the anchor host window (kitty_hello_int.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_oldwin.c   # KiTTY: APIs newer than the oldest Windows we load on
  ${CMAKE_SOURCE_DIR}/kitty/kitty_winkeys.c   # KiTTY: Windows' own keys (kitty_winkeys.h)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_crashlog.c   # KiTTY: crash log beside the exe; MUST be listed per-target - as an archive member the linker drops it (nothing references a bare constructor)
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_container.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_foreground.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_hello_keys.c
  ${CMAKE_SOURCE_DIR}/kitty/kitty_keypolicy.c      # KiTTY: key file policy check (kitty_hello_keys.c)
  ${CMAKE_SOURCE_DIR}/sshpubk.c
  test_hello_gui.rc)
target_compile_definitions(test_hello_gui PRIVATE KITTY_HELLO_DIAG)
set_target_properties(test_hello_gui PROPERTIES WIN32_EXECUTABLE ON)
target_link_libraries(test_hello_gui
  eventloop crypto utils ${platform_libraries})

# KiTTY: a changed .ico rebuilds every resource script that embeds it.
# CMake finds no .ico in an .rc by itself: an incremental build kept the old
# pictures in plink, pscp and psftp. Each .rc here gets the .ico files it
# names as OBJECT_DEPENDS, in this directory and in the top one (plink, pscp
# and psftp are defined there). An edit of an .rc reads its list again.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.18)
  file(GLOB kitty_rc_files ${CMAKE_CURRENT_SOURCE_DIR}/*.rc)
  foreach(rc ${kitty_rc_files})
    file(STRINGS ${rc} rc_lines REGEX "\"[^\"]+\\.ico\"")
    set(rc_icons)
    foreach(line ${rc_lines})
      string(REGEX REPLACE ".*\"([^\"]+\\.ico)\".*" "\\1" ico "${line}")
      if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${ico})
        list(APPEND rc_icons ${CMAKE_CURRENT_SOURCE_DIR}/${ico})
      endif()
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${rc})
    if(rc_icons)
      set_source_files_properties(${rc}
        DIRECTORY ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}
        PROPERTIES OBJECT_DEPENDS "${rc_icons}")
    endif()
  endforeach()
endif()
