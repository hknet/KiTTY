cmake_minimum_required(VERSION 3.7...3.28)
project(putty LANGUAGES C)

set(CMAKE_C_STANDARD 99)

include(cmake/setup.cmake)

# KiTTY: the self-checking test programs are registered with CTest, so
# `ctest --test-dir <build dir>` runs them and fails on the first one that
# fails, instead of each being an executable somebody has to remember. Two
# things a plain add_test sweep would get wrong:
#  - This tree is usually CROSS-compiled (Windows programs built on Linux),
#    and ctest cannot run those on a bare Linux host. So tests are registered
#    only for a native build, unless KITTY_CTEST_CROSS says the host can run
#    them (WSL runs a Windows exe through its interop layer; wine would do).
#  - test_storage_roundtrip writes a scratch session into the CURRENT USER's
#    registry hive and a TEMP tree (both removed on the way out). That is fine
#    on a release gate and wrong in a contributor's build, so it is registered
#    only when KITTY_CTEST_MACHINE_STATE asks for it, under the label
#    machine-state (`ctest -L machine-state` runs just those).
# The registration itself is at the end of this file, after every test target
# exists; kitty_add_test() skips a name that is not a target on this platform.
enable_testing()
option(KITTY_CTEST_CROSS
       "Register the tests with CTest even when cross-compiling (the host can run the built programs)" OFF)
option(KITTY_CTEST_MACHINE_STATE
       "Also register the tests that touch this machine's registry and TEMP (label machine-state)" OFF)
function(kitty_add_test name)
  if(CMAKE_CROSSCOMPILING AND NOT KITTY_CTEST_CROSS)
    return()
  endif()
  if(NOT TARGET ${name})
    return()
  endif()
  add_test(NAME ${name} COMMAND ${name})
  if(ARGN)
    set_tests_properties(${name} PROPERTIES LABELS "${ARGN}")
  endif()
endfunction()

# KiTTY: build at -O2 with -O3 kept on the code that carries the hot loops:
# the terminal (guiterminal: terminal.c, bidi.c, the line editor), the
# utilities and charset conversion the character path runs through, the
# crypto (per packet on every SSH byte), and the window's paint path
# (windows/window.c). -O3's extra inlining and unrolling pay off there; in
# the dialogs, the settings readers and the agent they only add code.
# Measured: pinning terminal.c alone left bulk output 30 %
# slower, because the loop is wider than one file. The -O2 is set here,
# before any subdirectory, so every target sees it; the -O3 goes on as a
# per-target / per-source option below, which the compiler applies after
# the -O2, so the last one wins.
option(KITTY_O2_HOT_O3
       "-O2 everywhere except the terminal, utils, charset, crypto and window.c, which stay at -O3" OFF)
if(KITTY_O2_HOT_O3)
  string(REPLACE "-O3" "-O2" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")
endif()

# Scan the docs directory first, so that when we start calling
# installed_program(), we'll know if we have man pages available
add_subdirectory(doc)

add_compile_definitions(HAVE_CMAKE_H)

include_directories(terminal)

add_library(utils STATIC
  ${GENERATED_COMMIT_C})
add_dependencies(utils cmake_commit_c)
add_subdirectory(utils)
add_subdirectory(stubs)

add_library(logging OBJECT
  logging.c utils/logeventf.c)

add_library(eventloop STATIC
  callback.c timing.c)

add_library(console STATIC
  clicons.c console.c)

add_library(settings STATIC
  cmdline.c settings.c)

add_library(crypto STATIC
  proxy/cproxy.c proxy/sshproxy.c)
add_subdirectory(crypto)

add_library(network STATIC
  errsock.c x11disp.c
  $<TARGET_OBJECTS:logging>
  proxy/proxy.c
  proxy/http.c
  proxy/socks4.c
  proxy/socks5.c
  proxy/telnet.c
  proxy/newmain.c
  proxy/local.c
  proxy/interactor.c
  kitty/kitty_knock.c          # KiTTY: port knocking, kitty.exe and the tools
  kitty/kitty_knockparse.c)    # KiTTY: the knock sequence, read and checked

add_library(keygen STATIC
  import.c)
add_subdirectory(keygen)

add_library(agent STATIC
  sshpubk.c pageant.c aqsync.c
  kitty/kitty_agentrestrict.c  # KiTTY: ssh-add -h, the rules pageant.c checks
  kitty/kitty_knownhosts.c     # KiTTY: OpenSSH's known_hosts, read on opt-in
  kitty/kitty_certinfo.c)      # KiTTY: what kageant shows of a certificate

add_library(guiterminal STATIC
  terminal/terminal.c terminal/bidi.c
  ldisc.c terminal/lineedit.c config.c dialog.c
  $<TARGET_OBJECTS:logging>)

# KiTTY: the config box's activation trace (windows/dialog.c) - what named the
# cause of hknet/KiTTY#38, a click falling through the box to the window
# behind. Kept in the tree for the next window that loses its place, compiled
# in only when asked for, so a released binary carries none of it. The define
# belongs on THIS target: dialog.c is part of guiterminal, so setting it over
# in windows/ reached nothing (found by a check that saw a "trace" build with
# no trace in it).
option(KITTY_CFGBOX_ACTIVATION_TRACE
       "compile the config box's activation trace into the GUI targets" OFF)
if(KITTY_CFGBOX_ACTIVATION_TRACE)
  message(STATUS "KITTY_CFGBOX_ACTIVATION_TRACE on: set KITTY_CFGBOX_ACTIVATION_DEBUG=1 at run time to write %TEMP%/kitty_cfgbox_activation.log")
  target_compile_definitions(guiterminal PRIVATE KITTY_CFGBOX_ACTIVATION_TRACE)
endif()

add_library(noterminal STATIC
  stubs/no-term.c ldisc.c)

add_library(all-backends OBJECT
  pinger.c)

add_library(sftpclient STATIC
  psftpcommon.c)
add_subdirectory(ssh)

add_library(otherbackends STATIC
  $<TARGET_OBJECTS:all-backends>
  $<TARGET_OBJECTS:logging>)
add_subdirectory(otherbackends)

add_executable(testcrypt
  test/testcrypt.c sshpubk.c ssh/crc-attack-detector.c)
target_link_libraries(testcrypt
  keygen crypto utils ${platform_libraries})

add_executable(test_bpp
  test/test_bpp.c
  kitty/kitty_inifile.c    # ssh/common.c checks readonly=yes (kitty_store_readonly)
  kitty/kitty_globalsettings.c   # kitty_inifile.c reads kitty.ini through it
  kitty/kitty_sessionpath.c      # the settings module's KiTTYState parser
  kitty/kitty_atomicfile.c       # the settings module's whole-file writes
  test/test_random.c
  callback.c
  stubs/no-logging.c
  stubs/no-network.c
  stubs/no-agent.c
  stubs/no-ldisc.c
  stubs/no-timing.c
  stubs/no-storage.c
  stubs/no-ca-config.c
  proxy/noproxy.c)
target_link_libraries(test_bpp
  sshclient crypto network utils ${platform_libraries})

add_executable(test_host_strfoo
  utils/host_strchr_internal.c)
target_compile_definitions(test_host_strfoo PRIVATE TEST)
target_link_libraries(test_host_strfoo utils ${platform_libraries})

add_executable(test_decode_utf8
  utils/decode_utf8.c)
target_compile_definitions(test_decode_utf8 PRIVATE TEST)
target_link_libraries(test_decode_utf8 utils ${platform_libraries})

add_executable(test_unicode_norm
  utils/unicode-norm.c)
target_compile_definitions(test_unicode_norm PRIVATE TEST)
target_link_libraries(test_unicode_norm utils ${platform_libraries})

add_executable(test_tree234
  utils/tree234.c)
target_compile_definitions(test_tree234 PRIVATE TEST)
target_link_libraries(test_tree234 utils ${platform_libraries})

add_executable(test_wildcard
  utils/wildcard.c)
target_compile_definitions(test_wildcard PRIVATE TEST)
target_link_libraries(test_wildcard utils ${platform_libraries})

# KiTTY: unit test for the OSC 7 remote-cwd path validator (self-contained;
# the validators live in kitty/kitty_osc7_parse.h, shared with kitty.c).
add_executable(test_osc7
  test/test_osc7.c)

# KiTTY: unit test for Get File's clipboard check (self-contained; the code
# lives in kitty/kitty_getfile_parse.h, shared with kitty/kitty_xfer.c and
# kitty/kitty.c).
add_executable(test_getfile
  test/test_getfile.c)

# KiTTY: unit test for the host matching of OSC 8 file:// links
# (self-contained; the code lives in kitty/kitty_hostmatch.h, shared with
# kitty/kitty_url.c, kitty/kitty_xfer.c and terminal/kitty_osc.c).
add_executable(test_hostmatch
  test/test_hostmatch.c)

# KiTTY: unit test for the scrollback search's matcher (self-contained; the
# code lives in kitty/kitty_search_match.h, shared with
# terminal/kitty_search.c).
add_executable(test_search
  test/test_search.c)

# KiTTY: unit test for the links in a session comment and its wrapping
# (kitty/kitty_commentlinks.c, which the Session panel's comment box draws
# from), with the terminal's own expression engine.
add_executable(test_commentlinks
  test/test_commentlinks.c
  kitty/kitty_commentlinks.c
  kitty/url/re_lib/regexp.c)

# KiTTY: unit test for the OSC 5113 file-transfer command parser and the
# file-name rules (self-contained; the code lives in kitty/kitty_transfer.h,
# shared with kitty/kitty_transfer.c).
add_executable(test_transfer_parse
  test/test_transfer_parse.c)

# KiTTY: unit test for desktop notifications from the host (OSC 9, 777, 99)
# and taskbar progress (OSC 9;4): parsing, limits, decisions and replies
# (self-contained; the code lives in kitty/kitty_oscnotify.c, which the
# terminal targets compile too).
add_executable(test_oscnotify
  test/test_oscnotify.c
  kitty/kitty_oscnotify.c)

# KiTTY: unit test for program status reports (OSC 7501) and the shell's
# prompt marks (OSC 133): parsing, limits, the record store and the window's
# summary (kitty/kitty_progstatus.c; base64 from kitty_oscnotify.c).
add_executable(test_progstatus
  test/test_progstatus.c
  kitty/kitty_progstatus.c
  kitty/kitty_oscnotify.c)

# KiTTY: unit test for OSC 3008 hierarchical context signalling: parsing,
# the limits and the context stack (kitty/kitty_ctx3008.c).
add_executable(test_ctx3008
  test/test_ctx3008.c
  kitty/kitty_ctx3008.c)

# KiTTY: unit test for the xterm modifyOtherKeys encoding (kitty/kitty_modkeys.c,
# shared with windows/window.c): which modified keys become CSI 27;mod;code~.
add_executable(test_modkeys
  test/test_modkeys.c
  kitty/kitty_modkeys.c)

# KiTTY: unit test for the key file policies (kitty/kitty_keypolicy.c,
# kittygen, kittygen-cli, kageant): parsing, contradictions, the check.
add_executable(test_keypolicy
  test/test_keypolicy.c
  kitty/kitty_keypolicy.c)

# KiTTY: unit test for the text typed after a drag-and-drop upload
# (kitty/kitty_droppath.c, shared with kitty/kitty_xfer.c): the remote path in
# each target case, its shell quoting, plain and bracketed.
add_executable(test_droppath
  test/test_droppath.c
  kitty/kitty_droppath.c)

# KiTTY: unit test for an append into a strbuf that holds text
# (utils/dupprintf.c dupvprintf_inner): a piece longer than the space left
# but shorter than the buffer was cut and taken as complete.
add_executable(test_strbuf_catf
  test/test_strbuf_catf.c)
target_link_libraries(test_strbuf_catf utils ${platform_libraries})

# KiTTY: unit test for the two hex digits of the \k and \x escapes of
# SendKeyboardPlus (kitty/kitty_sendesc.c): never read past the text's end.
add_executable(test_sendesc
  test/test_sendesc.c
  kitty/kitty_sendesc.c)

# KiTTY: unit test for the secrets masked out of a command line before it is
# shown or logged (kitty/kitty_secretmask.c), in each form a hand-off writes.
add_executable(test_secretmask
  test/test_secretmask.c
  kitty/kitty_secretmask.c)

# KiTTY: unit test for reading the agent log's lines (kitty/kitty_auditparse.c,
# in kageant's viewer): which lines are the old backslash-escaped form, their
# conversion, and the field reader on current lines.
add_executable(test_auditparse
  test/test_auditparse.c
  kitty/kitty_auditparse.c)

# KiTTY: unit test for the agent log's signed chain (kitty/kitty_auditchain.c,
# in kageant): records built and verified, and every tamper case - an edit,
# a deleted, reordered or inserted line, a cut with and without an anchor, a
# foreign key, the whole file replaced, rotation with a generation gone, the
# keep count, a crash fragment, a mixed old/new file. `--bench` times 1000
# Ed25519 signatures.
add_executable(test_auditchain
  test/test_auditchain.c
  kitty/kitty_auditchain.c)
target_link_libraries(test_auditchain crypto utils ${platform_libraries})

# KiTTY: unit test for the event ID table (kitty/kitty_eventids.h): every ID
# in its block under its block's source, kitty.exe's and the console tools'
# shared offsets alike. tools/check-kitty-events.py checks the .mc against it.
add_executable(test_eventids
  test/test_eventids.c)

# KiTTY: unit test for the class of a terminal Event Log line
# (kitty/kitty_evclass.c): the lines the Event Log notifier shows.
add_executable(test_evclass
  test/test_evclass.c
  kitty/kitty_evclass.c)

# KiTTY: unit test for the title report filter (kitty/kitty_titlereport.h):
# control characters dropped from the title sent back to the host.
add_executable(test_titlereport
  test/test_titlereport.c)

# KiTTY: unit test for the check of an old RSA host key value
# (kitty/kitty_rsa_oldkey.h): a malformed value is not converted.
add_executable(test_rsa_oldkey
  test/test_rsa_oldkey.c)

# KiTTY: unit test for the user name check of an ssh:// link
# (kitty/kitty_urluser.h): a control character refuses the user name.
add_executable(test_urluser
  test/test_urluser.c)

# KiTTY: unit test for accept-new (kitty/kitty_hostkey_acceptnew.c, in
# sshcommon for ssh/common.c): which host keys are stored without a question,
# the kitty.ini switch, the record and its text.
add_executable(test_acceptnew
  test/test_acceptnew.c
  kitty/kitty_hostkey_acceptnew.c)

# KiTTY: unit test for the command line's jump host (kitty/kitty_jumphost.c,
# in utils for cmdline.c and proxy/sshproxy.c): the -J parser, the jump
# host's key settings copied into the first link only, and the proxy
# settings klink -scan carries. Linked with utils only.
add_executable(test_jumphost
  test/test_jumphost.c)
target_link_libraries(test_jumphost utils ${platform_libraries})

# KiTTY: unit test for the host key update (kitty/kitty_hostkeys00.c, in
# sshcommon for kitty/kitty_hostkeys00_ssh.c): which connections may update
# the store, the data a proof signs, what each key of the server's list
# leads to, and the record texts.
add_executable(test_hostkeys00
  test/test_hostkeys00.c
  kitty/kitty_hostkeys00.c)

# KiTTY: unit test for session-bind@openssh.com (kitty/kitty_agentbind.c,
# in sshcommon for ssh/userauth2-client.c and ssh/portfwd.c): the message
# byte for byte, the agent's answer, and skipping that answer in front
# of a forwarded agent stream.
# KiTTY: unit test for ML-DSA (crypto/mldsa.c, FIPS 204): the NTT table,
# Decompose for every value mod q, one NIST keyGen answer per parameter
# set, sign/verify round trips with changed inputs. The NIST vectors run
# in test/cryptsuite.py (testMLDSA).
add_executable(test_mldsa
  test/test_mldsa.c)
target_link_libraries(test_mldsa crypto utils ${platform_libraries})

# KiTTY: a stored ML-DSA host key's text back into its blob
add_executable(test_hostkey_blob
  test/test_hostkey_blob.c
  kitty/kitty_hostkey_blob.c
  sshpubk.c)
target_link_libraries(test_hostkey_blob crypto utils ${platform_libraries})

# KiTTY: the stored forms of a master-password value (kitty_mpw_value.c).
add_executable(test_mpw_value
  test/test_mpw_value.c
  kitty/kitty_mpw_value.c
  kitty/kitty_b64.c)
target_link_libraries(test_mpw_value utils ${platform_libraries})

add_executable(test_agentbind
  test/test_agentbind.c
  kitty/kitty_agentbind.c)

# KiTTY: unit test for destination-restricted keys (kitty/kitty_agentrestrict.c,
# in the agent library for pageant.c): ssh-add -h's constraint and OpenSSH's
# checks on it, the walk of a connection's session-binds, the sign check's
# userauth data, the rule store and its file bytes, damaged ones included.
# sshpubk.c and crypto for the key types.
add_executable(test_agentrestrict
  test/test_agentrestrict.c
  kitty/kitty_agentrestrict.c
  kitty/kitty_knownhosts.c
  sshpubk.c)
target_link_libraries(test_agentrestrict crypto utils ${platform_libraries})

# KiTTY: unit test for what kageant shows of a certificate
# (kitty/kitty_certinfo.c, in the agent library): the fields read from
# the blob, the state in local calendar days, the Certificate column.
add_executable(test_certinfo
  test/test_certinfo.c
  kitty/kitty_certinfo.c
  sshpubk.c)
target_link_libraries(test_certinfo crypto utils ${platform_libraries})

# KiTTY: unit test for FIDO security keys (crypto/sk-keys.c): OpenSSH's
# own vectors parse and verify, key files load, a device's answer becomes
# a signature, every refusal gives its reason.
add_executable(test_sk
  test/test_sk.c
  import.c
  sshpubk.c)
target_link_libraries(test_sk crypto utils ${platform_libraries})

# KiTTY: unit test for the port-knocking sequence (kitty/kitty_knockparse.c,
# in the network library): the entry forms, the separators, the port range,
# the pause limit, the entry shown when one is not valid.
add_executable(test_knock
  test/test_knock.c
  kitty/kitty_knockparse.c)
target_link_libraries(test_knock utils ${platform_libraries})

# KiTTY: unit test for the environment a connection sends
# (kitty/kitty_termenv.c, in utils for ssh/mainchan.c and telnet.c): the
# session's variables merged with the COLORTERM / TERM_PROGRAM defaults.
add_executable(test_termenv
  test/test_termenv.c
  kitty/kitty_termenv.c)

# KiTTY: unit test for the environment block of a Local (ConPTY) session's
# program (kitty/kitty_envblock.c): variables set and removed, WSLENV
# extended, sorted, double NUL.
add_executable(test_envblock
  test/test_envblock.c
  kitty/kitty_envblock.c)

# KiTTY: unit test for the kitty keyboard protocol encoding
# (kitty/kitty_kittykeys.c, shared with windows/window.c): the bytes of each
# key at each enhancement flag, and which keys stay legacy.
add_executable(test_kittykeys
  test/test_kittykeys.c
  kitty/kitty_kittykeys.c)

# KiTTY: unit test for the far2l key and mouse event encoding (self-contained;
# the encoder lives in kitty/kitty_far2l_input.h, shared with windows/window.c).
add_executable(test_far2l_keys
  test/test_far2l_keys.c)

# KiTTY: unit test for far2l images - request parsing, geometry, transforms,
# the store's cap (kitty/kitty_far2l_image.c is plain C, no Windows headers).
add_executable(test_far2l_images
  test/test_far2l_images.c
  kitty/kitty_far2l_image.c)

# KiTTY: unit test for the kitty graphics protocol core - parser, chunks,
# store, placements, deletion, replies, line movement (kitty/kitty_gfx.c is
# plain C, no Windows headers).
add_executable(test_gfx
  test/test_gfx.c
  kitty/kitty_gfx.c)

# KiTTY: unit test for the Sixel decoder - palette, HLS, RGB, repeats,
# bands, raster attributes, transparency, registers, caps (kitty/kitty_sixel.c
# is plain C, no Windows headers).
add_executable(test_sixel
  test/test_sixel.c
  kitty/kitty_sixel.c)

add_executable(test_cert_expr
  utils/cert-expr.c)
target_compile_definitions(test_cert_expr PRIVATE TEST)
target_link_libraries(test_cert_expr utils ${platform_libraries})

add_executable(bidi_gettype
  terminal/bidi_gettype.c)
target_link_libraries(bidi_gettype guiterminal utils ${platform_libraries})

add_executable(bidi_test
  terminal/bidi_test.c)
target_link_libraries(bidi_test guiterminal utils ${platform_libraries})

add_executable(plink
  ${platform}/plink.c
  kitty/kitty_knock_cli.c      # KiTTY: knocking before the connect
  stubs/no-lineedit.c)
# Note: if we ever port Plink to a platform where we can't implement a
# serial backend, this be_list command will need to become platform-
# dependent, so that it only sets the SERIAL option on platforms where
# that backend exists. For the moment, though, we have serial port
# backends for both our platforms, so we can do this unconditionally.
be_list(plink Plink SSH SERIAL OTHERBACKENDS)
target_link_libraries(plink
  eventloop noterminal console sshclient otherbackends settings network crypto
  utils
  ${platform_libraries})
installed_program(plink)

add_executable(pscp
  pscp.c
  kitty/kitty_knock_cli.c)     # KiTTY: knocking before the connect
be_list(pscp PSCP SSH)
target_link_libraries(pscp
  sftpclient eventloop console sshclient settings network crypto utils
  ${platform_libraries})
installed_program(pscp)

add_executable(psftp
  psftp.c
  kitty/kitty_knock_cli.c)     # KiTTY: knocking before the connect
be_list(psftp PSFTP SSH)
target_link_libraries(psftp
  sftpclient eventloop console sshclient settings network crypto utils
  ${platform_libraries})
installed_program(psftp)

add_executable(psocks
  kitty/kitty_inifile.c    # windows/console.c checks readonly=yes (kitty_store_readonly)
  kitty/kitty_globalsettings.c   # kitty_inifile.c reads kitty.ini through it
  kitty/kitty_sessionpath.c      # the settings module's KiTTYState parser
  kitty/kitty_atomicfile.c       # the settings module's whole-file writes
  ${platform}/psocks.c
  psocks.c
  stubs/no-rand.c
  proxy/nocproxy.c
  proxy/nosshproxy.c
  ssh/portfwd.c
  kitty/kitty_agentbind.c) # ssh/portfwd.c skips the session-bind answer
target_link_libraries(psocks
  eventloop console network utils
  ${platform_libraries})

add_executable(test_conf
  test/test_conf.c
  stubs/no-agent.c
  stubs/no-callback.c
  stubs/no-gss.c
  stubs/no-ldisc.c
  stubs/no-network.c
  stubs/no-timing.c
  proxy/noproxy.c # FIXME: move this to stubs
)
be_list(test_conf TestConf SSH SERIAL OTHERBACKENDS)
target_link_libraries(test_conf sshclient otherbackends settings network crypto utils ${platform_libraries})
# KiTTY: every free() of the test goes through its __wrap_free, which counts
# blocks freed while still holding a watched password (test_password_wiped).
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  target_link_options(test_conf PRIVATE -Wl,--wrap=free)
endif()

# KiTTY: the session list's baseline behaviour - enumeration, order, the Folder
# attribute, the name round-trip. Hermetic: it puts the storage layer into file
# mode against a temp directory, so it never reads or writes real sessions.
add_executable(test_sessionlist
  test/test_sessionlist.c
  stubs/no-agent.c
  stubs/no-callback.c
  stubs/no-gss.c
  stubs/no-ldisc.c
  stubs/no-network.c
  stubs/no-timing.c
  proxy/noproxy.c
)
be_list(test_sessionlist TestSessionList SSH SERIAL OTHERBACKENDS)
target_link_libraries(test_sessionlist
  sshclient otherbackends settings network crypto utils ${platform_libraries})

# KiTTY: session names as folder paths and the session file suffix
# (hknet/KiTTY#55, #56) - the escapes, the name lookup, the suffix and the
# session-file check, plus the folder store's nested layout against a temp
# directory. Hermetic like test_sessionlist.
add_executable(test_sessionpath
  test/test_sessionpath.c
  kitty/kitty_sessionrename.c   # the rename, against the fixture store
  stubs/no-agent.c
  stubs/no-callback.c
  stubs/no-gss.c
  stubs/no-ldisc.c
  stubs/no-network.c
  stubs/no-timing.c
  proxy/noproxy.c
)
be_list(test_sessionpath TestSessionPath SSH SERIAL OTHERBACKENDS)
target_link_libraries(test_sessionpath
  sshclient otherbackends settings network crypto utils ${platform_libraries})

# KiTTY: kageant's Saved Sessions menu as the folder tree (hknet/KiTTY#55).
# Linked as kageant links these two files - utils only, no settings library -
# so a store dependency creeping into them fails here first.
add_executable(test_sessmenu
  test/test_sessmenu.c
  kitty/kitty_sessmenu.c
  kitty/kitty_sessionpath.c
  kitty/kitty_sessorder.c      # the manual order of the menu
  kitty/kitty_atomicfile.c
  kitty/kitty_inifile.c    # kitty_sessionpath.c's registry writers check readonly=yes
  kitty/kitty_globalsettings.c)   # kitty_inifile.c reads kitty.ini through it
target_link_libraries(test_sessmenu utils ${platform_libraries})

# KiTTY: the manual order of folders and sessions (Manage Sessions' drag and
# drop): the resolver, the planner, the .kittyorder parser and its in-place
# edit against golden before/after texts, a folder store under %TEMP% and a
# registry key below HKCU that the test creates and removes. Linked as
# kageant links the order (no settings library).
add_executable(test_sessorder
  test/test_sessorder.c
  kitty/kitty_sessorder.c
  kitty/kitty_sessionpath.c
  kitty/kitty_atomicfile.c
  kitty/kitty_inifile.c
  kitty/kitty_globalsettings.c)   # kitty_inifile.c reads kitty.ini through it
target_link_libraries(test_sessorder utils ${platform_libraries})

# KiTTY: the payload table behind the launcher's session menu and the User
# Command menu (IDM_USERCMD + n): growth, ceiling, the count of the entries
# left out across nested folders (hknet/KiTTY#55). No Win32, no PuTTY.
add_executable(test_menuslots
  test/test_menuslots.c
  kitty/kitty_menuslots.c)

foreach(subdir ${platform} ${extra_dirs})
  add_subdirectory(${subdir})
endforeach()

# KiTTY: CTest registration (see the note by enable_testing at the top). Every
# name here is a program that runs with no arguments and reports by exit code.
# Left out on purpose: testcrypt (driven by test/cryptsuite.py), bidi_test
# and test_screenshot (take arguments), test_hello_gui (a hands-on diagnostic
# window), bench_term (a benchmark, not a test). test_unicode_norm: only with
# KITTY_UNICODE_TEST_DATA (Unicode's NormalizationTest.txt, not in the tree).
foreach(t
    test_host_strfoo test_decode_utf8 test_tree234
    test_wildcard test_cert_expr test_bpp test_lineedit test_terminal
    test_resizekeep
    test_osc7 test_transfer_parse test_conf test_sessionlist test_osc52
    test_sessionpath test_sessmenu test_menuslots test_sessorder
    test_textrun test_mpw_params test_mpw_value test_hello_container
    test_far2l test_oscnotify test_progstatus test_modkeys test_kittykeys
    test_termenv test_envblock test_droppath test_keypolicy test_sendesc test_strbuf_catf test_secretmask test_getfile test_hostmatch test_search test_acceptnew test_jumphost test_hostkeys00
    test_agentbind test_agentrestrict test_certinfo test_sk test_mldsa
    test_hostkey_blob
    test_auditparse test_auditchain test_eventids test_evclass test_urluser test_rsa_oldkey test_titlereport
    test_commentlinks test_split_into_argv)
  kitty_add_test(${t})
endforeach()
# KiTTY: the folder of Unicode's NormalizationTest.txt (version of
# unicode/version.h), as the test program opens it. Empty: no test.
set(KITTY_UNICODE_TEST_DATA "" CACHE STRING
    "Folder with Unicode's NormalizationTest.txt for test_unicode_norm")
if(KITTY_UNICODE_TEST_DATA AND TARGET test_unicode_norm AND
   (NOT CMAKE_CROSSCOMPILING OR KITTY_CTEST_CROSS))
  add_test(NAME test_unicode_norm COMMAND test_unicode_norm
           "${KITTY_UNICODE_TEST_DATA}/NormalizationTest.txt")
endif()
kitty_add_test(test_far2l_keys)   # KiTTY: far2l key and mouse events
kitty_add_test(test_far2l_images) # KiTTY: far2l images
kitty_add_test(test_gfx)          # KiTTY: kitty graphics protocol core
kitty_add_test(test_sixel)        # KiTTY: Sixel decoder
if(KITTY_CTEST_MACHINE_STATE)
  kitty_add_test(test_storage_roundtrip machine-state)
  kitty_add_test(test_termenv_hint machine-state)   # a %TEMP% folder store only
  kitty_add_test(test_inifile machine-state)        # a %TEMP% kitty.ini only
endif()

# Nasty bodge: we'd like to run this command inside unix/CMakeLists,
# adding the 'charset' library to everything that links with utils.
# But that wasn't allowed until cmake 3.13 (see cmake policy CMP0073),
# and we still have a min cmake version less than that. So we do it
# here instead.
if(platform STREQUAL unix)
  target_link_libraries(utils charset)
endif()

# KiTTY: the -O3 half of KITTY_O2_HOT_O3 (see the option near the top).
# Here, after every subdirectory, because charset is defined by the
# platform tree; window.c gets its own -O3 in windows/.
if(KITTY_O2_HOT_O3)
  foreach(hot guiterminal utils charset crypto)
    if(TARGET ${hot})
      target_compile_options(${hot} PRIVATE -O3)
    endif()
  endforeach()
endif()

# KiTTY: keep the two kitty.ini templates honest at BUILD time rather than at
# release time. The failure it catches is "added an ini key, forgot the
# template" - and its mirror, a template key that nothing reads: `winrol=yes`
# sat in the compiled-in template matching nothing at all, because a key no
# code asks for cannot show up as a missing one.
# find_program, not find_package(Python3), because FindPython3 needs cmake 3.12
# and this tree still declares 3.7. Absent python = check skipped, the same way
# doc/CMakeLists.txt skips the manual without Halibut, so nobody's build breaks
# over a lint.
find_program(KITTY_INI_CHECK_PYTHON NAMES python3 python)
if(KITTY_INI_CHECK_PYTHON)
  # The check reads every ini key literal in these, so they are its inputs.
  if(CMAKE_VERSION VERSION_LESS 3.12)
    file(GLOB KITTY_INI_CHECK_SOURCES
      ${CMAKE_CURRENT_SOURCE_DIR}/kitty/*.c ${CMAKE_CURRENT_SOURCE_DIR}/windows/*.c)
  else()
    file(GLOB KITTY_INI_CHECK_SOURCES CONFIGURE_DEPENDS
      ${CMAKE_CURRENT_SOURCE_DIR}/kitty/*.c ${CMAKE_CURRENT_SOURCE_DIR}/windows/*.c)
  endif()
  # Stamped, so an incremental build that touched none of the inputs does not
  # re-scan ~90 source files for nothing.
  set(KITTY_INI_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_ini_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_INI_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-ini-example.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_INI_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-ini-example.py
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_ini.h
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/examples/kitty.ini.example
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/kitty-ini-keys-baseline.txt
            ${KITTY_INI_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking kitty.ini templates against the options the source reads")
  add_custom_target(check_kitty_ini ALL DEPENDS ${KITTY_INI_CHECK_STAMP})

  # The Group Policy template and the policy table of docs/GROUP-POLICY.md
  # as tools/gen-admx.py writes them: a hand edit of one of them, or a new
  # policy without the guide's row, fails the build. So does a policy of the
  # last release that a GPO could no longer use (docs/policy-baseline.txt).
  set(KITTY_ADMX_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_admx_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_ADMX_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen-admx.py --check
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_ADMX_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen-admx.py
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/policy/kittypp.admx
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/policy/en-US/kittypp.adml
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/GROUP-POLICY.md
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/policy-baseline.txt
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking the Group Policy template and its table in docs/GROUP-POLICY.md")
  add_custom_target(check_admx ALL DEPENDS ${KITTY_ADMX_CHECK_STAMP})

  # FEATURES.md's table of contents against its headings: a section added
  # without its TOC line could not be found from the top.
  # tools/gen-features-toc.py rewrites the TOC.
  set(KITTY_FEATURES_TOC_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_features_toc.stamp)
  add_custom_command(
    OUTPUT ${KITTY_FEATURES_TOC_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-features-toc.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_FEATURES_TOC_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-features-toc.py
            ${CMAKE_CURRENT_SOURCE_DIR}/FEATURES.md
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking the FEATURES.md table of contents against its headings")
  add_custom_target(check_features_toc ALL DEPENDS ${KITTY_FEATURES_TOC_STAMP})

  # Menu command ids. The mistakes this catches do not break the build - they
  # produce a menu item or a shortcut that silently does nothing, which is only
  # found by using the feature. See the comment in the script.
  set(KITTY_MENUID_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_menuid_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_MENUID_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-menu-ids.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_MENUID_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-menu-ids.py
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty.h
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/kitty_rc_additions.h
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/window.c
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking menu command ids for duplicates and 0x10 spacing")
  add_custom_target(check_menu_ids ALL DEPENDS ${KITTY_MENUID_CHECK_STAMP})

  # Every .c and .h of the source tree, for the two checks below that read
  # them all and so depend on all of them: the top level and each source
  # folder, globbed again at every build (CONFIGURE_DEPENDS) so a new file
  # is covered without a manual re-run of cmake. Build folders are not
  # globbed.
  file(GLOB KITTY_CONF_CHECK_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
  foreach(kitty_conf_dir charset contrib crypto keygen kitty otherbackends
          proxy ssh stubs terminal test unicode unix utils windows)
    file(GLOB_RECURSE kitty_conf_dir_sources CONFIGURE_DEPENDS
      ${CMAKE_CURRENT_SOURCE_DIR}/${kitty_conf_dir}/*.c
      ${CMAKE_CURRENT_SOURCE_DIR}/${kitty_conf_dir}/*.h)
    list(APPEND KITTY_CONF_CHECK_SOURCES ${kitty_conf_dir_sources})
  endforeach()

  # The event message table, the manual's appendix (doc/eventids.but) and
  # its Markdown copy (docs/EVENT-IDS.md) against the event ID table: an ID
  # reported with no message, or a message or an appendix row whose fields
  # are in another order than the event data, builds and shows a wrong or
  # missing description in the Event Viewer, or sends a SIEM rule to the
  # wrong position. And the sources against it: no record with the event
  # ID 0, no agent log kind without an ID, no suite ID without a row.
  set(KITTY_EVENTS_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_events_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_EVENTS_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-events.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_EVENTS_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-events.py
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_eventids.h
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/kitty_events.mc
            ${CMAKE_CURRENT_SOURCE_DIR}/doc/eventids.but
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/EVENT-IDS.md
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/WINDOWS-EVENT-LOG.md
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/event-fields-baseline.txt
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_auditlog.c
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking the event messages, the manual's appendix and docs/EVENT-IDS.md against the event ID table, and the sources' Event Log calls")
  add_custom_target(check_kitty_events ALL DEPENDS ${KITTY_EVENTS_CHECK_STAMP})

  # docs/AGENTS-GUIDE.md and docs/AGENTIC-USE.md against the usage text of
  # the tools: AI agents run the command lines as written. A switch a tool
  # does not know ends the run with "unknown option". Every switch a page
  # passes to klink, kscp, ksftp, kitty.exe or kageant must be in that
  # tool's usage text. The script's self-test runs first.
  set(KITTY_AGENTS_GUIDE_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_agents_guide.stamp)
  add_custom_command(
    OUTPUT ${KITTY_AGENTS_GUIDE_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-agents-guide.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_AGENTS_GUIDE_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-agents-guide.py
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/AGENTS-GUIDE.md
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/AGENTIC-USE.md
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/plink.c
            ${CMAKE_CURRENT_SOURCE_DIR}/pscp.c
            ${CMAKE_CURRENT_SOURCE_DIR}/psftp.c
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_text.h
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_help.h
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking the switches of docs/AGENTS-GUIDE.md and docs/AGENTIC-USE.md against the tools' usage text")
  add_custom_target(check_agents_guide ALL DEPENDS ${KITTY_AGENTS_GUIDE_STAMP})

  # Conf accessors against their keys' types (conf.h): a conf_get_str on an
  # STR_AMBI key such as CONF_username, or any accessor of another type,
  # compiles without a warning and ends the program with utils/conf.c's
  # assertion when the call runs. The check reads every .c and .h of the
  # source tree (KITTY_CONF_CHECK_SOURCES above).
  set(KITTY_CONF_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_conf_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_CONF_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-conf-types.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_CONF_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-conf-types.py
            ${CMAKE_CURRENT_SOURCE_DIR}/conf.h
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking Conf accessor calls against the key types in conf.h")
  add_custom_target(check_conf_types ALL DEPENDS ${KITTY_CONF_CHECK_STAMP})

  # Dialog accelerators. Same class of mistake as the menu ids: it builds, it
  # looks right, and the only symptom is a key that presses the wrong control.
  # "&Add Key" and "Stop &agent" shared Alt+A in kageant's key list until a user
  # hit it - and Alt+A pressed Stop agent.
  file(GLOB KITTY_ACCEL_CHECK_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/windows/*.rc)
  set(KITTY_ACCEL_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_accel_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_ACCEL_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-dialog-accelerators.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_ACCEL_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-dialog-accelerators.py
            ${KITTY_ACCEL_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking dialog accelerators for duplicates within a dialog")
  add_custom_target(check_dialog_accelerators ALL
                    DEPENDS ${KITTY_ACCEL_CHECK_STAMP})

  # docs/SESSION-FILES.md, every session key, is generated from conf.h,
  # conf-enums.h, the panels and the help; it must match them. The selftest
  # proves the comparison fails on a stale file. Regenerate with
  # tools/gen-session-files-doc.py.
  file(GLOB KITTY_SESSION_DOC_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/kitty/*.h ${CMAKE_CURRENT_SOURCE_DIR}/windows/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_config*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/doc/*.but
    ${CMAKE_CURRENT_SOURCE_DIR}/docs/session-keys/*.json)
  set(KITTY_SESSION_DOC_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_session_doc.stamp)
  add_custom_command(
    OUTPUT ${KITTY_SESSION_DOC_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen-session-files-doc.py --selftest
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen-session-files-doc.py --check
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_SESSION_DOC_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen-session-files-doc.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/session-key-descriptions.txt
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/SESSION-FILES.md
            ${CMAKE_CURRENT_SOURCE_DIR}/conf.h
            ${CMAKE_CURRENT_SOURCE_DIR}/conf-enums.h
            ${CMAKE_CURRENT_SOURCE_DIR}/settings.c
            ${CMAKE_CURRENT_SOURCE_DIR}/be_list.c
            ${CMAKE_CURRENT_SOURCE_DIR}/config.c
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/config.c
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/gss.c
            ${CMAKE_CURRENT_SOURCE_DIR}/putty.h
            ${CMAKE_CURRENT_SOURCE_DIR}/ssh.h
            ${CMAKE_CURRENT_SOURCE_DIR}/terminal/terminal.h
            ${CMAKE_CURRENT_SOURCE_DIR}/misc.h
            ${CMAKE_CURRENT_SOURCE_DIR}/defs.h
            ${CMAKE_CURRENT_SOURCE_DIR}/ssh/gss.h
            ${KITTY_SESSION_DOC_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking docs/SESSION-FILES.md against the session keys in the source")
  add_custom_target(check_session_files_doc ALL
                    DEPENDS ${KITTY_SESSION_DOC_STAMP})

  # Fixed character arrays of 256 bytes or more, or sized with MAX_PATH: a
  # path or a value from outside longer than the array is cut or overflows
  # it, silently. Each one must go (memory sized to the value) or be listed
  # with the reason its size is safe in tools/fixed-arrays.allow; a listed
  # array that no longer exists fails too. Every .c and .h of the tree is
  # read (the same glob as the Conf check). The self-test runs first, on
  # planted sources.
  set(KITTY_FIXARR_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_fixarr_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_FIXARR_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-fixed-arrays.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-fixed-arrays.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_FIXARR_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-fixed-arrays.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/fixed-arrays.allow
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking fixed character arrays against tools/fixed-arrays.allow")
  add_custom_target(check_fixed_arrays ALL DEPENDS ${KITTY_FIXARR_CHECK_STAMP})

  # A global setting read from one store and written to the other: param
  # (ReadParameter* / WriteParameter, the hive in registry mode) or file
  # (kitty.ini only). Such a setting does not stick, or a stale hive value
  # shadows the file. Also two param keys of different sections with one
  # name (the hive is flat). Also a call with a variable key that neither a
  # known accessor nor a "store-pairs:" marker places. A kept exception is
  # listed in tools/store-pairs.allow. A stale line fails. Every .c and .h of
  # the tree is read (the same glob as the Conf check). The self-test runs
  # first, on planted sources.
  set(KITTY_STOREPAIRS_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_storepairs_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_STOREPAIRS_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-store-pairs.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-store-pairs.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_STOREPAIRS_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-store-pairs.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/store-pairs.allow
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking that each global setting is read from the store it is written to")
  add_custom_target(check_store_pairs ALL DEPENDS ${KITTY_STOREPAIRS_CHECK_STAMP})

  # A trace switch or a test door read from the environment outside
  # #ifdef KITTY_TEST_BUILD_LABEL: a release build would carry it. The
  # readers: getenv, GetEnvironmentVariable*, ExpandEnvironmentStrings* of
  # a literal. Also every function that hands a parameter to one of them as
  # the variable. A variable a release reads on purpose (Windows' own, an
  # admin's, KITTY_INI_FILE) is listed with a reason in
  # tools/test-doors.allow. A stale line fails. The self-test runs first,
  # on planted sources.
  set(KITTY_TESTDOORS_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_testdoors_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_TESTDOORS_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-test-doors.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-test-doors.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_TESTDOORS_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-test-doors.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/test-doors.allow
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking environment reads against tools/test-doors.allow")
  add_custom_target(check_test_doors ALL DEPENDS ${KITTY_TESTDOORS_CHECK_STAMP})

  # A registry call outside the settings module (kitty/kitty_globalsettings.c)
  # in a function not listed with its store in tools/raw-registry.allow: the
  # programs' own settings and state are read and written in one place. A
  # stale line fails. The self-test runs first, on planted sources.
  set(KITTY_RAWREG_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_rawreg_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_RAWREG_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-raw-registry.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-raw-registry.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_RAWREG_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-raw-registry.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/raw-registry.allow
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking registry calls against tools/raw-registry.allow")
  add_custom_target(check_raw_registry ALL DEPENDS ${KITTY_RAWREG_CHECK_STAMP})

  # The settings files, kitty.exe's kitty.ini wrappers on a global section and
  # the store's decisions (readonly, conf=no, a policy, a recommendation)
  # outside the settings module, in a function not listed with its reason in
  # tools/settings-access.allow. A stale line fails. Self-test first.
  set(KITTY_SETACC_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_setacc_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_SETACC_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-settings-access.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-settings-access.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_SETACC_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-settings-access.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-raw-registry.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/settings-access.allow
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking settings access against tools/settings-access.allow")
  add_custom_target(check_settings_access ALL DEPENDS ${KITTY_SETACC_CHECK_STAMP})

  # A command of the terminal window's menus without a shortcut action (no
  # key can reach it), or an action whose menu command is on no menu. The
  # menus: windows/window.c and the kitty menu builders it calls. The
  # actions: sc_actions[] of kitty/kitty_shortcuts.c. A kept exception is
  # listed in tools/menu-shortcuts.allow. A stale line fails. The reserved
  # id ranges come from tools/check-menu-ids.py. The self-test runs first,
  # on planted sources.
  set(KITTY_MENUSC_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_menushortcuts_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_MENUSC_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-menu-shortcuts.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-menu-shortcuts.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_MENUSC_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-menu-shortcuts.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-menu-ids.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/menu-shortcuts.allow
            ${CMAKE_CURRENT_SOURCE_DIR}/windows/window.c
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_specialmenu.c
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_win.c
            ${CMAKE_CURRENT_SOURCE_DIR}/kitty/kitty_shortcuts.c
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking the terminal window's menu commands against the shortcut actions")
  add_custom_target(check_menu_shortcuts ALL DEPENDS ${KITTY_MENUSC_CHECK_STAMP})

  # A buffer wiped and then freed: memset(p, ...) directly before free(p) or
  # sfree(p) is a dead store the compiler may drop, so the secret stays in
  # freed memory; smemclr cannot be dropped. Any fill value counts, and so
  # does any SecureZeroMemory (smemclr is the one wipe of the tree). A buffer
  # with no secret is listed in tools/secure-wipe.allow; a stale line fails.
  # The self-test runs first, on planted sources.
  set(KITTY_SECWIPE_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_secwipe_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_SECWIPE_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-secure-wipe.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-secure-wipe.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_SECWIPE_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-secure-wipe.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/secure-wipe.allow
            ${KITTY_CONF_CHECK_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking wipes before free against tools/secure-wipe.allow")
  add_custom_target(check_secure_wipe ALL DEPENDS ${KITTY_SECWIPE_CHECK_STAMP})

  # The UI texts: a KT_ define of kitty/kitty_text.h used nowhere, two KT_
  # defines with the same text, a text with say/ask/tell/names as a verb, a
  # bare "KiTTY" that is not KiTTY++, and a string literal handed directly
  # to MessageBox*, SetWindowText*, SetDlgItemText*, AppendMenu*,
  # InsertMenu* or a ctrl_* constructor in kitty/*.c. Each finding must be
  # listed with a reason in tools/kitty-text.allow; a listed line that
  # matches nothing fails too. Uses are counted in every .c, .h and .rc of
  # the tree. The self-test runs first, on planted sources.
  file(GLOB_RECURSE KITTY_KTEXT_CHECK_RC CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/kitty/*.rc
    ${CMAKE_CURRENT_SOURCE_DIR}/windows/*.rc)
  set(KITTY_KTEXT_CHECK_STAMP ${CMAKE_CURRENT_BINARY_DIR}/kitty_ktext_check.stamp)
  add_custom_command(
    OUTPUT ${KITTY_KTEXT_CHECK_STAMP}
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-text.py --self-test
    COMMAND ${KITTY_INI_CHECK_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-text.py
    COMMAND ${CMAKE_COMMAND} -E touch ${KITTY_KTEXT_CHECK_STAMP}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-kitty-text.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tools/kitty-text.allow
            ${KITTY_CONF_CHECK_SOURCES}
            ${KITTY_KTEXT_CHECK_RC}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Checking UI texts against tools/kitty-text.allow")
  add_custom_target(check_kitty_text ALL DEPENDS ${KITTY_KTEXT_CHECK_STAMP})
  # Every tools/check-*.py above is a dependency of utils, so every program -
  # the release builds' explicit target lists included - runs them all, and a
  # failing check stops the build. Each keeps its stamp: unchanged inputs do
  # not run it again.
  add_dependencies(utils
    check_kitty_ini check_features_toc check_menu_ids check_kitty_events
    check_conf_types check_dialog_accelerators check_fixed_arrays
    check_kitty_text check_secure_wipe check_store_pairs check_menu_shortcuts
    check_test_doors check_raw_registry check_settings_access)
endif()

configure_file(cmake/cmake.h.in ${GENERATED_SOURCES_DIR}/cmake.h)
