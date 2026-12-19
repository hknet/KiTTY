#!/usr/bin/env python3
"""Check the two kitty.ini templates against the global options the source reads.

There are two copies of "the template" and they drift apart independently:

  docs/examples/kitty.ini.example   an inert sample file, shipped alongside the
                                    binaries and linked from the docs.
  kitty/kitty_ini.h                 the compiled-in copy, and the one that
                                    matters: it is what KiTTY WRITES when it
                                    creates a kitty.ini for the first time, so a
                                    key misspelt here is a key no user can set.

The checks:

  1. FATAL  every global option the source reads is mentioned in the example
            file (the original check).
  2. FATAL  every key the compiled-in template writes is actually read by the
            source. This is the direction that catches a typo: `winrol=yes`
            sat in the template for years matching nothing, because a key
            nobody reads cannot fail check 1.
  3. FATAL  keys the source reads that the compiled-in template never mentions.
            The compiled-in copy is generated from the sample by
            tools/gen-kitty-ini-template.py, so the two agree by construction -
            this catches a sample that was never regenerated into the header.

  5. FATAL  a NEW key that its section's row in KITTY-INI.md's "Sections at
            a glance" table does not name. That table is what a reader scans
            first, and it went stale silently: the [Agent] row still listed
            the pre-Hello settings a release after hellocacheseconds shipped.
  6. FATAL  a NEW key mentioned in NEITHER docs/KITTY-INI.md NOR FEATURES.md.
            The per-key reference is the annotated example itself (that is
            what KITTY-INI.md says it is), so this does not ask for a second
            copy of it - only that a knob is described in prose SOMEWHERE.
            0.85.1.3-beta shipped hellocacheseconds with neither.

  Both are measured against tools/kitty-ini-doc-baseline.txt, the keys that
  predate the checks. That file MAY ONLY SHRINK - a new key cannot be added to
  it, and deleting a line is how a key stops being an exception.

  4. FATAL  an ini_params[] key whose value nothing outside its own plumbing
            ever reads - a knob that turns nothing. WEAK on purpose: it sees
            references, not reachability, so a flag read only from dead code
            still passes (that is how `icon` survived). It catches the blatant
            cases and must not be trusted further than that.

  7. FATAL  a key of the last release that the example no longer has.
            docs/kitty-ini-keys-baseline.txt holds every [section] key of
            that release's example. A key removed or renamed leaves an
            existing kitty.ini with a line nothing reads, without a word. A
            key removed on purpose is listed in RETIRED_KEYS with its reason
            (the CHANGELOG names it too). A self-test plants a removal and a
            clean twin before the tree is checked.
              --write-baseline <release> [--example <kitty.ini.example>]
            writes the file; release.ps1 -NextBaseline runs it on the
            release tag's example.

  8. FATAL  a commented `;key=value` of the example that is not the built-in
            default. The header of the generated kitty.ini states "The values
            shown are the built-in defaults". `;shrinkbitmap=no` stood there
            while kitty/kitty_image.c starts ShrinkBitmapEnable at 1.
            Static analysis, no build. The default of a kset_keys[] row
            (kitty/kitty_config_shared.c) is, in this order:
              - the initializer of its `var`,
              - else the initializer of the variable its `get` returns
                (`return X ;`, one `return f() ;` hop followed),
              - else its `dflt`.
            A key outside kset_keys[] with an ini_params[] row
            (kitty/kitty_params.c) uses the initializer of the row's variable
            or of the variable its setter assigns (`X = arg ;` or
            `X = arg ? 1 : 0 ;`). A file-scope variable without an
            initializer starts at 0. The shown value then goes through what
            load_ini_params() does with it (yes/no/other, atoi, the floor). A
            keyword the row ignores leaves the default and passes, also where
            the setter is not resolved. Spellings: yes/no case-blind for a
            switch, a choice's stored word case-blind (stricmp), a number by
            value, KSET_SECS in seconds against the ms default. A var below
            the row's floor (-1 = unset) counts as the floor, as kset_get_int
            shows it.
            [Shortcuts] actions: the sc_actions[] row of kitty_shortcuts.c,
            its `dflt` as modifiers + key. The shown value goes through a
            mirror of DefineShortcuts, read from its own strstr chain: any
            modifier order, an empty value = no key (InitShortcuts keeps the
            default only for a value DefineShortcuts rejects). A rejected
            value fails: the example shows the default in a spelling the
            reader takes. InitShortcuts and DefineShortcuts are checked for
            the form the mirror relies on.
            Every other key: its read sites, the calls of the readers in
            SITE_READERS that carry its KI_* macro and section. Each site
            resolves in a known shape, or the key is NOT CHECKED. All sites
            must agree on the default.
              [Agent] helpers: kageant_bool_get / kageant_policy_get_def
                (the def argument), kageant_policy_get (the def its body
                hands on), kageant_int_setting (def, lo, hi). Words from the
                helper's own stricmp lines.
              [Agent] hand-written readers (kitty_inifile_read): words from
                `!stricmp(buf, "w")) x = V`, atoi or a parse function. The
                default is every literal fallback (`: D` before `)` or `;`,
                a closing `return D ;`), all equal. A reader without one
                hands its result to its one caller, whose fallbacks count.
              ReadParameterN / ReadParameterDup: `&& !stricmp(buf, "W")`, a
                buffer starting "" then `stricmp(buf, "W") != 0`,
                `if (!Read) return N|NULL`, atoi into a variable (local or
                global initializer, `v > 0 ? v : D`), a setter per word, a
                parse function per word, a text copied into a char array
                (its initializer), `if (!x[0]) x = dupstr(D)`.
            A shown empty value passes where every read site reads an empty
            value as unset (EMPTY_IS_UNSET, its code checked at run time).
            NOT resolved, listed as NOT CHECKED with the reason and a count
            (-v lists the keys): text keys with a non-empty value, file and
            folder keys of the store, sites in no known shape, readers whose
            defaults differ, numbered keys built at run time. A `dflt` row
            trusts the table: a reader elsewhere with its own fallback is not
            compared. A reader outside SITE_READERS is not seen. A self-test
            plants a wrong switch, number and choice, a correct value in
            another spelling and `shrinkbitmap=no`, a wrong and a correct
            [Shortcuts] key and a wrong and a correct [Agent] word and number
            before the tree is checked ([Agent]: a hand-written word reader,
            a helper switch, a helper number).
            A key whose KI_* macro also stands outside its read sites and
            outside the known non-reading uses (writers, the test door, name
            comparisons, the store move's lists, the settings panel's kset
            plumbing) has a reader the check does not see: NOT CHECKED.

It intentionally focuses on string-literal keys in the global sections used by
kitty.ini, not on per-session registry/portable settings.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXAMPLE = ROOT / "docs" / "examples" / "kitty.ini.example"
GUIDE = ROOT / "docs" / "KITTY-INI.md"
FEATURES = ROOT / "FEATURES.md"
DOC_BASELINE = ROOT / "tools" / "kitty-ini-doc-baseline.txt"
KEYS_BASELINE = ROOT / "docs" / "kitty-ini-keys-baseline.txt"
# Keys removed on purpose (check 7): (section, key) -> the release and reason.
RETIRED_KEYS: dict[tuple[str, str], str] = {
    # kageant reads only the ...2 names (kitty/kitty_inikeys.h). The example
    # listed the old names, which nothing has read since the column format
    # changed. A kitty.ini that holds them loses nothing.
    ("Agent", "keylistcolumns"): "replaced by keylistcolumns2",
    ("Agent", "agentlogcolumns"): "replaced by agentlogcolumns2",
}
TEMPLATE = ROOT / "kitty" / "kitty_ini.h"
# Every section kitty.ini has. It used to be four of these, which meant the
# [Print], [Launcher] and [FontFallback] keys - 14 of them - were documented
# but never checked either way.
SECTIONS = {"KiTTY", "ConfigBox", "Shortcuts", "Agent",
            "Print", "Launcher", "FontFallback"}
ALLOW_UNDOCUMENTED = {
    # Internal state / sensitive legacy values that should not be advertised as knobs.
    ("KiTTY", "KiTTYPath"),
    ("KiTTY", "KiCount"),
    ("KiTTY", "KiLastUp"),
    ("KiTTY", "KiLic"),
    ("KiTTY", "KiPP"),
    ("KiTTY", "password"),
    # The launcher's own breadcrumb (was the workplace proxy armed at exit);
    # written and read by the code alone, not a knob.
    ("KiTTY", "WorkplaceWasArmed"),
    # Read only to migrate it to [Agent] loadkeysonstartup; not a knob.
    ("Agent", "loadonstartup"),
    # Read only to turn it into blockipcadd + blockipcremove once
    # (kageant_lockdown_retire), not a knob.
    ("Agent", "lockdownmode"),
}
# Keys whose variable is referenced only from its own plumbing but which are
# not dead - none known; entries here need a reason.
ALLOW_DEAD_KNOBS: set[str] = set()

ALLOW_TEMPLATE_UNREAD = {
    # Real keys the literal scan cannot see, because the name is built at
    # runtime or read through a helper the scan does not know:
    #   kageant_policy_get(KI_AGENT_BLOCKIPCADD, ...)    kitty/kitty_kageant_settings.c
    #   snprintf(key, ..., "startupkey%d", i)            kitty/kitty_pageant.c
    #   kageant_setting_str_get(KI_AGENT_KEYLISTGEOMETRY, ...)  windows/pageant.c
    #   kageant_setting_str_dup(KI_AGENT_KEYLISTCOLUMNS2, ...)  windows/pageant.c
    ("Agent", "blockipcadd"),
    ("Agent", "blockipcremove"),
    ("Agent", "allowipclock"),
    ("Agent", "readknownhosts"),
    #   kageant_policy_get_def(KI_AGENT_BLOCKFORWARDEDCHANGES, ...)  kitty/kitty_kageant_settings.c
    ("Agent", "blockforwardedchanges"),
    ("Agent", "allowwmcopydata"),
    ("Agent", "leavepageantwindow"),
    ("Agent", "keylistgeometry"),
    ("Agent", "keylistcolumns2"),
    #   kageant_setting_str_dup(KI_AGENT_FORWARDLISTCOLUMNS, ...)  windows/pageant.c
    ("Agent", "forwardlistcolumns"),
    ("Agent", "agentloggeometry"),
    ("Agent", "agentlogcolumns2"),
    ("Agent", "startupkey1"),
    #   snprintf(key, ..., "%s%d", KI_AGENT_FORWARDTARGET, i)  kitty/kitty_pageant.c
    ("Agent", "forwardtarget1"),
    #   kageant_int_setting("agentlogmaxkb", ...)  kitty/kitty_pageant.c
    #   kageant_setting_str_get("agentlogpath", ...)      - " -
    ("Agent", "agentlogpath"),
    ("Agent", "agentlogmaxkb"),
    ("Agent", "agentlogkeep"),
    ("Agent", "agentlogexpiredays"),
    #   kageant_setting_str_get(KI_AGENT_AGENTLOGSINK, ...)  kitty/kitty_kageant_audit.c
    ("Agent", "agentlogsink"),
    #   kageant_setting_str_dup(KI_AGENT_EXTRAPIPE / KI_AGENT_SSHAUTHSOCKVALUE, ...)
    #   kitty/kitty_kageant_settings.c
    ("Agent", "extrapipe"),
    ("Agent", "sshauthsockvalue"),
    #   kitty_store_ending_applied(KI_FILEEXTENSIONAPPLIED, ...)  kitty/kitty_store.c
    ("KiTTY", "fileextensionapplied"),
    #   kitty_wev_switch_on(KI_CLIEVENTLOG / KI_KITTYGENEVENTLOG)
    #   kitty/kitty_console_store.c, windows/puttygen.c, cmdgen.c
    #   (kitty/kitty_winevent_cfg.c reads them for the satellite programs)
    ("KiTTY", "clieventlog"),
    ("KiTTY", "kittygeneventlog"),
}


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="ignore")


def ini_options(lines: list[str]) -> set[tuple[str, str]]:
    """Section/key pairs from plain ini lines; commented-out keys count."""
    opts: set[tuple[str, str]] = set()
    section = None
    for line in lines:
        m = re.match(r"\s*\[([^\]]+)\]", line)
        if m:
            section = m.group(1)
            continue
        # `key=` or `;key=` hard against the left margin. Indented text after a
        # ';' is prose - "Default 0 = off", "auto (default) = ...", the
        # namedproxy value list - and must not be mistaken for a key.
        m = re.match(r";?([A-Za-z0-9_.-]+)\s*=", line)
        if m and section in SECTIONS:
            opts.add((section, m.group(1)))
    return opts


def documented_options() -> set[tuple[str, str]]:
    return ini_options(read_text(EXAMPLE).splitlines())


def template_options() -> set[tuple[str, str]]:
    """The compiled-in template is one big C string literal: every line is an
    ini line wrapped as  <text>\\n\\  , with the first line carrying the
    declaration. Strip the wrapping and it parses as ordinary ini."""
    lines = []
    for line in read_text(TEMPLATE).splitlines():
        line = re.sub(r"\\n\\\s*$", "", line)
        line = line.replace('char default_init_file_content[] = "', "")
        lines.append(line)
    return ini_options(lines)


INIKEYS = ROOT / "kitty" / "kitty_inikeys.h"


def inikey_macros() -> dict[str, str]:
    """kitty/kitty_inikeys.h: KI_NAME "key" - a key spelled once, as a macro.

    New code names a key through these rather than as a string literal, so
    the scan below expands the macros back into the literal the call would
    have carried; every pattern then matches as before.
    """
    if not INIKEYS.exists():
        return {}
    return dict(re.findall(r'#define\s+(KI_\w+)\s+"([^"]+)"', read_text(INIKEYS)))


def expand_inikeys(text: str, macros: dict[str, str]) -> str:
    """Put the literal back where a source names a section or key through
    its KI_* macro (KI_SECTION_PRINT and KI_PRINT_HEIGHT alike)."""
    if not macros:
        return text
    return re.sub(r"\bKI_\w+\b",
                  lambda m: '"%s"' % macros[m.group(0)] if m.group(0) in macros else m.group(0),
                  text)


def source_options() -> set[tuple[str, str]]:
    opts: set[tuple[str, str]] = set()
    files = list((ROOT / "kitty").glob("*.c")) + list((ROOT / "windows").glob("*.c"))
    macros = inikey_macros()
    for path in files:
        text = expand_inikeys(read_text(path), macros)
        # ReadParameterN is the size-checked variant of the same call,
        # ReadParameterDup the one that returns the whole value.
        for key in re.findall(r'ReadParameter(?:N|Dup)?\s*\(\s*INIT_SECTION\s*,\s*"([^"]+)"', text):
            opts.add(("KiTTY", key))
        # The KiTTY++ Settings table (kitty_config.c): a row per key the
        # settings tree reads from and writes to the store.
        #   { INIT_SECTION, "key", KSET_KIND, ...
        for key in re.findall(r'\{\s*INIT_SECTION\s*,\s*"([^"]+)"\s*,\s*KSET_', text):
            opts.add(("KiTTY", key))
        for m in re.finditer(r'readINI\s*\([^;\n]*?"([^"]+)"\s*,\s*"([^"]+)"', text):
            section, key = m.groups()
            if section in SECTIONS:
                opts.add((section, key))
        # ReadParameterN("Launcher", "key", ...) - a named section rather than
        # the INIT_SECTION macro. [Launcher] is read this way throughout.
        for m in re.finditer(r'ReadParameter(?:N|Dup)?\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"', text):
            section, key = m.groups()
            if section in SECTIONS:
                opts.add((section, key))
        # kitty_read_ini_dup(file, section, key) is readINI returning the
        # whole value. kitty_store.c wraps it as kstore_ini_dup(ini, key)
        # for [KiTTY].
        for m in re.finditer(r'kitty_read_ini_dup\s*\([^;\n]*?"([^"]+)"\s*,\s*"([^"]+)"', text):
            section, key = m.groups()
            if section in SECTIONS:
                opts.add((section, key))
        for m in re.finditer(r'kitty_read_ini_dup\s*\([^;\n]*?\bINIT_SECTION\s*,\s*"([^"]+)"', text):
            opts.add(("KiTTY", m.group(1)))
        for m in re.finditer(r'kstore_ini_dup\s*\(\s*\w+\s*,\s*"([^"]+)"', text):
            opts.add(("KiTTY", m.group(1)))
        # kitty_xfer.c's tool search reads a stored [KiTTY] path or folder
        # through kx_try_stored(key, name, try) - ReadParameterDup inside.
        for m in re.finditer(r'kx_try_stored\s*\(\s*"([^"]+)"', text):
            opts.add(("KiTTY", m.group(1)))
        # kitty_config.c mirrors INIT_SECTION without including kitty.h.
        for m in re.finditer(r'readINI\s*\([^;\n]*?KITTY_INI_SECTION\s*,\s*"([^"]+)"', text):
            opts.add(("KiTTY", m.group(1)))
        # The [Shortcuts] action table (kitty_shortcuts.c): one SC_ACT row per
        # action, read in a loop, so the key is not beside a readINI call.
        #   SC_ACT( field, "key", default, name ),
        for m in re.finditer(r'SC_ACT\s*\(\s*\w+\s*,\s*"([^"]+)"', text):
            opts.add(("Shortcuts", m.group(1)))
        # satellite binaries read the ini through kitty_inifile.
        for m in re.finditer(r'kitty_inifile_(?:read|write)\s*\(\s*"([^"]+)"\s*,\s*"([^"]+)"', text):
            section, key = m.groups()
            if section in SECTIONS:
                opts.add((section, key))
        # kageant's [Agent] settings go through its own helpers, which take
        # the key first and the section implicitly (kitty_kageant_settings.c).
        # Not the string pair: it carries window state (column widths) as
        # well, which the templates leave out on purpose.
        for m in re.finditer(
            r'kageant_(?:bool_get|int_setting|policy_get|policy_set|setting_write)'
            r'\s*\(\s*"([^"]+)"', text
        ):
            opts.add(("Agent", m.group(1)))
        # readINI with the INIT_SECTION macro (kitty.h) also targets [KiTTY].
        for m in re.finditer(r'readINI\s*\([^;\n]*?\bINIT_SECTION\s*,\s*"([^"]+)"', text):
            opts.add(("KiTTY", m.group(1)))
        # Most plain keyword/number keys no longer have a literal ReadParameter
        # call site: they are rows in kitty.c's declarative ini_params[] table,
        # applied in one pass by load_ini_params(). Without this the whole table
        # was invisible to the check.
        #   INIP_KW (sec, use_readini, "key", yes, no, other, &var, setter)
        #   INIP_NUM(sec, use_readini, "key", intmin,          &var, setter)
        for m in re.finditer(
            r'INIP_(?:KW|NUM)\s*\(\s*(INIT_SECTION|"[^"]+")\s*,\s*\d+\s*,\s*"([^"]+)"', text
        ):
            section, key = m.groups()
            section = "KiTTY" if section == "INIT_SECTION" else section.strip('"')
            if section in SECTIONS:
                opts.add((section, key))
    return opts


def unread_knobs() -> list[tuple[str, str]]:
    """ini_params[] rows whose value nothing consults.

    A flag is usually read through its accessor - GetCtrlTabFlag() rather than
    CtrlTabFlag - so both the variable AND its getter have to be unreferenced
    outside their own plumbing before the key is called dead. Returns
    (key, variable).
    """
    kitty_c = expand_inikeys(read_text(ROOT / "kitty" / "kitty.c"), inikey_macros())
    rows = re.findall(
        r'INIP_(?:KW|NUM)\s*\(\s*(?:INIT_SECTION|"[^"]+")\s*,\s*\d+\s*,\s*'
        r'"([^"]+)"[^)]*?,\s*(&\w+|NULL)\s*,\s*(\w+)\s*\)', kitty_c)

    # terminal/ too: the terminal core consults a [KiTTY] key through its
    # getter (framepace, terminal.c) - a knob read there is not dead.
    sources = (list((ROOT / "kitty").glob("*.c")) + list((ROOT / "windows").glob("*.c"))
               + list((ROOT / "terminal").glob("*.c")))
    texts = {p: read_text(p) for p in sources}
    all_text = "\n".join(texts.values())

    def getters_for(var: str) -> set[str]:
        """Functions whose body is just `return var`."""
        return set(re.findall(
            r"\b(\w+)\s*\([^)]*\)\s*\{\s*return\s+" + re.escape(var) + r"\s*;",
            all_text))

    def consulted(name: str, is_func: bool) -> bool:
        pat = re.compile(r"\b" + re.escape(name) + (r"\s*\(" if is_func else r"\b"))
        for text in texts.values():
            for line in text.split("\n"):
                if not pat.search(line):
                    continue
                st = line.strip()
                if (st.startswith("//") or st.startswith("*") or
                        st.startswith("/*") or st.startswith("extern ")):
                    continue
                if "INIP_KW(" in st or "INIP_NUM(" in st:
                    continue
                if re.match(r"(static\s+)?(int|BOOL|bool)\s+" + re.escape(name)
                            + r"\s*(=|;)", st):
                    continue
                # the accessor pair itself, and a bare prototype
                if re.search(r"\breturn\s+\w+\s*;", st) and "{" in st:
                    continue
                if re.match(r"void\s+\w+\s*\([^)]*\)\s*\{[^}]*=", st):
                    continue
                if re.match(r"(int|void|bool|BOOL)\s+" + re.escape(name)
                            + r"\s*\([^)]*\)\s*;", st):
                    continue
                return True
        return False

    dead = []
    for key, var, setter in rows:
        name = var[1:] if var.startswith("&") else None
        if not name:
            m = re.search(r"void\s+" + re.escape(setter) +
                          r"\s*\([^)]*\)\s*\{[^}]*?(\w+)\s*=", all_text)
            if not m:
                continue
            name = m.group(1)
        if consulted(name, False):
            continue
        if any(consulted(g, True) for g in getters_for(name)):
            continue
        dead.append((key, name))
    return dead


def doc_baseline() -> dict[str, set[tuple[str, str]]]:
    """The keys each documentation check is allowed to skip, by check name."""
    out: dict[str, set[tuple[str, str]]] = {"row": set(), "text": set()}
    if not DOC_BASELINE.exists():
        return out
    for line in read_text(DOC_BASELINE).splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if len(parts) == 3 and parts[0] in out:
            out[parts[0]].add((parts[1], parts[2]))
    return out


def section_rows() -> dict[str, str]:
    """The 'Sections at a glance' table: section -> the text of its row."""
    rows: dict[str, str] = {}
    for line in read_text(GUIDE).splitlines():
        m = re.match(r"\|\s*`\[([A-Za-z]+)\]`\s*\|(.*)\|", line)
        if m:
            rows[m.group(1)] = m.group(2).lower()
    return rows


def prose_text() -> str:
    """Everything a reader could learn a setting's meaning from, in prose."""
    return (read_text(GUIDE) + "\n" + read_text(FEATURES)).lower()


def read_keys_baseline(path: Path = KEYS_BASELINE):
    """Check 7: (release, {(section, key)}), or (None, set()) when missing."""
    if not path.exists():
        return None, set()
    rel, keys = None, set()
    for ln in read_text(path).replace("\r\n", "\n").split("\n"):
        if not ln.strip() or ln.startswith("#"):
            continue
        p = ln.split()
        if p[0] == "release" and len(p) == 2:
            rel = p[1]
        elif len(p) == 2:
            keys.add((p[0], p[1]))
        else:
            raise SystemExit(f"check-kitty-ini-example: {path}: cannot read the line {ln!r}")
    return rel, keys


def keys_gone(base, documented, retired) -> list[tuple[str, str]]:
    """Check 7: the release's keys the example no longer has (case-blind)."""
    have = {(s, k.lower()) for s, k in documented}
    gone = {(s, k.lower()) for s, k in retired}
    return sorted((s, k) for s, k in base[1]
                  if (s, k.lower()) not in have and (s, k.lower()) not in gone)


def keys_self_test() -> list[str]:
    base = ("1", {("KiTTY", "alpha"), ("Agent", "beta")})
    failed = []
    if not keys_gone(base, {("KiTTY", "alpha")}, {}):
        failed.append("a removed key")
    if keys_gone(base, {("KiTTY", "Alpha"), ("Agent", "beta"), ("Agent", "new")}, {}):
        failed.append("the clean twin (case, an added key)")
    if keys_gone(base, {("KiTTY", "alpha")}, {("Agent", "beta"): "test"}):
        failed.append("a retired key")
    return failed


def write_keys_baseline(release: str, example: Path) -> int:
    keys = ini_options(read_text(example).splitlines())
    text = [f"# The kitty.ini keys of release {release}, one [section] key per line, from",
            "# docs/examples/kitty.ini.example of the release tag. Check 7 of",
            "# tools/check-kitty-ini-example.py fails when the example loses one of them.",
            "# Written by --write-baseline. release.ps1 -NextBaseline refreshes it.",
            f"release {release}"] + [f"{s} {k}" for s, k in sorted(keys)]
    KEYS_BASELINE.write_bytes(("\n".join(text) + "\n").encode("ascii"))
    print(f"{KEYS_BASELINE.relative_to(ROOT)}: release {release}, {len(keys)} keys")
    return 0


# ---- check 8: the values shown are the built-in defaults ---------------------

KSET_FILE = ROOT / "kitty" / "kitty_config_shared.c"
PARAMS_FILE = ROOT / "kitty" / "kitty_params.c"
# kset_keys[] fields in declaration order (struct kset_key). A row may stop
# early. C fills the rest with zero.
KSET_FIELDS = ("section", "key", "kind", "file_only", "get", "set", "var",
               "min", "max", "dflt", "get_str", "set_str", "choices", "nchoices")
INIP_IGNORE = "IGN"


def strip_c_comments(text: str) -> str:
    """Comments blanked out, line ends kept: offsets still map to lines."""
    def blank(m: re.Match) -> str:
        return re.sub(r"[^\n]", " ", m.group(0))
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                  lambda m: m.group(0) if m.group(0)[0] in "\"'" else blank(m),
                  text, flags=re.S)


def line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def split_top(s: str) -> list[str]:
    """Split at commas outside (), {}."""
    out, depth, cur = [], 0, []
    for ch in s:
        if ch in "({":
            depth += 1
        elif ch in ")}":
            depth -= 1
        if ch == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    if "".join(cur).strip():
        out.append("".join(cur).strip())
    return out


class CSource:
    """The kitty/ and windows/ C sources plus the headers the constants
    come from, read once."""

    def __init__(self) -> None:
        self.files = sorted(list((ROOT / "kitty").glob("*.c")) +
                            list((ROOT / "windows").glob("*.c")))
        self.text = {p: strip_c_comments(read_text(p)) for p in self.files}
        self.macros = inikey_macros()
        self.symbols = self._symbols()

    def _symbols(self) -> dict[str, int]:
        """#define NAME <int> and enum members of kitty/, windows/, putty.h."""
        syms: dict[str, int] = {}
        heads = (list((ROOT / "kitty").glob("*.h")) + list((ROOT / "windows").glob("*.h"))
                 + [ROOT / "putty.h"])
        for p in heads:
            if not p.exists():
                continue
            t = strip_c_comments(read_text(p))
            for name, val in re.findall(r"#define\s+(\w+)\s+\(?\s*(-?\d+)\s*\)?\s*$", t, re.M):
                syms.setdefault(name, int(val))
            for body in re.findall(r"\benum\b[^{;]*\{([^}]*)\}", t):
                n = 0
                for item in split_top(body):
                    m = re.match(r"(\w+)\s*(?:=\s*(.+))?$", item.strip(), re.S)
                    if not m:
                        break
                    if m.group(2) is not None:
                        v = self._eval(m.group(2), syms)
                        if v is None:
                            break
                        n = v
                    syms.setdefault(m.group(1), n)
                    n += 1
        return syms

    @staticmethod
    def _eval(expr: str, syms: dict[str, int]) -> int | None:
        e = re.sub(r"\s+", "", expr).strip("()")
        neg = e.startswith("-")
        e = e.lstrip("-")
        if re.fullmatch(r"\d+", e):
            v = int(e)
        elif e in ("true", "TRUE"):
            v = 1
        elif e in ("false", "FALSE"):
            v = 0
        elif e in syms:
            v = syms[e]
        else:
            return None
        return -v if neg else v

    def eval(self, expr: str) -> int | None:
        return self._eval(expr, self.symbols)

    def _declarations(self):
        """name -> [(expr, 'file:line')] of every `[static] int NAME = EXPR ;`
        and of every file-scope `[static] int NAME ;` (static storage: C
        starts it at 0), read once."""
        if "_decl" not in self.__dict__:
            init, zero = {}, {}
            typ = r"(?:static\s+)?(?:volatile\s+)?(?:int|BOOL|bool|unsigned(?:\s+int)?)\s+"
            ipat = re.compile(r"^[ \t]*" + typ + r"(\w+)\s*=\s*([^;,{]+?)\s*;", re.M)
            zpat = re.compile(r"^" + typ + r"(\w+)\s*;", re.M)
            for p, t in self.text.items():
                rel = p.relative_to(ROOT).as_posix()
                for m in ipat.finditer(t):
                    init.setdefault(m.group(1), []).append((m.group(2), f"{rel}:{line_of(t, m.start())}"))
                for m in zpat.finditer(t):
                    zero.setdefault(m.group(1), []).append(
                        ("0", f"{rel}:{line_of(t, m.start())}, static storage without an initializer"))
            self.__dict__["_decl"] = (init, zero)
        return self.__dict__["_decl"]

    def initializer(self, var: str):
        """(expr, 'file:line') of `[static] int VAR = EXPR ;`, or a reason."""
        init, zero = self._declarations()
        hits = list(init.get(var, [])) or list(zero.get(var, []))
        if not hits:
            return None, f"no initializer of {var}"
        if len({re.sub(r'\s+', '', h[0]) for h in hits}) > 1:
            return None, f"{var} has {len(hits)} differing initializers"
        return hits[0], None

    def getter_target(self, func: str, depth: int = 0) -> str | None:
        """The variable a getter returns when its body is `return X ;`, one
        call deep `return f() ;` followed too."""
        pat = re.compile(r"\b(?:int|bool|BOOL)\s+" + re.escape(func) +
                         r"\s*\(\s*(?:void)?\s*\)\s*\{\s*return\s+(\w+)\s*(\(\s*\))?\s*;\s*\}")
        for t in self.text.values():
            m = pat.search(t)
            if m:
                if m.group(2):
                    return self.getter_target(m.group(1), depth + 1) if depth < 2 else None
                return m.group(1)
        return None

    def setter_target(self, func: str) -> str | None:
        """The variable a setter stores into when its body is `X = arg ;` or
        `X = arg ? 1 : 0 ;` (see setter_normalizes)."""
        pat = re.compile(r"\bvoid\s+" + re.escape(func) +
                         r"\s*\(\s*(?:const\s+)?int\s+(\w+)\s*\)\s*\{\s*(\w+)\s*=\s*\1\s*"
                         r"(?:\?\s*1\s*:\s*0\s*)?;\s*\}")
        for t in self.text.values():
            m = pat.search(t)
            if m:
                return m.group(2)
        return None

    def setter_normalizes(self, func: str) -> bool:
        """The setter stores `arg ? 1 : 0`, not arg."""
        pat = re.compile(r"\bvoid\s+" + re.escape(func) + r"\s*\(\s*(?:const\s+)?int\s+(\w+)\s*\)"
                         r"\s*\{\s*\w+\s*=\s*\1\s*\?\s*1\s*:\s*0\s*;\s*\}")
        return any(pat.search(t) for t in self.text.values())

    def functions(self, p: Path) -> list[tuple[str, int, int, int]]:
        """(name, head start, body start, body end) of every function of a file."""
        cache = self.__dict__.setdefault("_funcs", {})
        if p not in cache:
            # braces counted with string and character literals blanked
            t = re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                       lambda m: m.group(0)[0] + " " * (len(m.group(0)) - 2) + m.group(0)[0],
                       self.text[p])
            out = []
            for m in re.finditer(r"^[A-Za-z_][\w \t\*]*?\b(\w+)\s*\([^;{}()]*(?:\([^;{}()]*\)[^;{}()]*)*\)\s*\{",
                                 t, re.M):
                if m.group(1) in ("if", "while", "for", "switch", "return", "sizeof"):
                    continue
                depth, end = 0, None
                for i in range(m.end() - 1, len(t)):
                    if t[i] == "{":
                        depth += 1
                    elif t[i] == "}":
                        depth -= 1
                        if depth == 0:
                            end = i
                            break
                if end is not None:
                    out.append((m.group(1), m.start(), m.end(), end))
            cache[p] = out
        return cache[p]

    def enclosing(self, p: Path, pos: int):
        """(name, body start, body end) of the function holding pos, or None."""
        for name, head, body, end in self.functions(p):
            if body <= pos <= end:
                return name, body, end
        return None

    def function_body(self, name: str):
        """(path, body start, body end) of the one definition of a function."""
        hits = [(p, b, e) for p in self.files for n, _, b, e in self.functions(p) if n == name]
        return hits[0] if len(hits) == 1 else None

    def string_macro(self, name: str) -> str | None:
        """#define NAME "text" of kitty/ and windows/, headers and sources. A
        name defined twice with different texts counts as not found."""
        if "_strmac" not in self.__dict__:
            d: dict[str, set[str]] = {}
            texts = [read_text(p) for p in list((ROOT / "kitty").glob("*.h")) +
                     list((ROOT / "windows").glob("*.h"))] + list(self.text.values())
            for t in texts:
                for n, v in re.findall(r'#define\s+(\w+)\s+"((?:[^"\\]|\\.)*)"\s*$', t, re.M):
                    d.setdefault(n, set()).add(v)
            self.__dict__["_strmac"] = {n: v.pop() for n, v in d.items() if len(v) == 1}
        return self.__dict__["_strmac"].get(name)

    def section_name(self, tok: str) -> str:
        tok = tok.strip()
        if tok == "INIT_SECTION":
            return self.macros.get("KI_SECTION_KITTY", "KiTTY")
        return self.macros.get(tok, tok.strip('"'))


def kset_choice_tables(src: CSource) -> dict[str, list[tuple[str, str]]]:
    """kset_choice arrays: name -> [(stored, value expr)]."""
    t = src.text[KSET_FILE]
    out = {}
    for m in re.finditer(r"struct\s+kset_choice\s+(\w+)\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;", t, re.S):
        rows = re.findall(r'\{\s*[^,{}]+,\s*"([^"]*)"\s*,\s*([^}]+?)\s*\}', m.group(2) + "}")
        out[m.group(1)] = rows
    return out


def kset_rows(src: CSource) -> list[dict]:
    t = src.text[KSET_FILE]
    m = re.search(r"struct\s+kset_key\s+kset_keys\s*\[\s*\]\s*=\s*\{", t)
    if not m:
        raise SystemExit(f"check-kitty-ini-example: no kset_keys[] in {KSET_FILE}")
    rows, depth, start = [], 0, None
    for i in range(m.end(), len(t)):
        ch = t[i]
        if ch == "{":
            depth += 1
            if depth == 1:
                start = i
        elif ch == "}":
            if depth == 0:
                break
            depth -= 1
            if depth == 0:
                f = split_top(t[start + 1:i])
                f += ["0"] * (len(KSET_FIELDS) - len(f))
                row = dict(zip(KSET_FIELDS, f))
                row["section"] = src.section_name(row["section"])
                row["key"] = src.macros.get(row["key"], row["key"].strip('"'))
                row["line"] = line_of(t, start)
                rows.append(row)
    return rows


def inip_rows(src: CSource) -> list[dict]:
    t = src.text[PARAMS_FILE]
    a = re.search(r"\bIniParam\s+ini_params\s*\[\s*\]\s*=\s*\{", t)
    if not a:
        raise SystemExit(f"check-kitty-ini-example: no ini_params[] in {PARAMS_FILE}")
    end = re.compile(r"\}\s*;").search(t, a.end()).start()
    rows = []
    for m in re.finditer(r"\bINIP_(KW|NUM)\s*\(([^()]*)\)", t[:end]):
        if m.start() < a.end():
            continue
        f = split_top(m.group(2))
        sec, key = src.section_name(f[0]), src.macros.get(f[2], f[2].strip('"'))
        if m.group(1) == "KW":
            row = dict(kind="KW", yes=f[3], no=f[4], other=f[5], var=f[6], setter=f[7])
        else:
            row = dict(kind="NUM", min=f[3], var=f[4], setter=f[5])
        row.update(section=sec, key=key, line=line_of(t, m.start()))
        rows.append(row)
    return rows


def is_null(tok: str) -> bool:
    return tok.strip() in ("NULL", "0", "")


def resolve_kset(row: dict, src: CSource, choices: dict) -> dict:
    """{'value': ini spelling, 'source': kind + file:line, 'how': var/getter/dflt}
    or {'reason': why not}."""
    kind = row["kind"]
    if kind in ("KSET_TEXT", "KSET_MULTITEXT", "KSET_FILE"):
        return {"reason": "text value: no literal default resolved"}
    here = f"{KSET_FILE.relative_to(ROOT).as_posix()}:{row['line']}"
    expr = None
    if not is_null(row["var"]):
        var = row["var"].lstrip("&").strip()
        hit, why = src.initializer(var)
        if not hit:
            return {"reason": f"var: {why}"}
        expr, where, how = hit[0], f"{var} = {hit[0]} ({hit[1]})", "var"
    elif not is_null(row["get"]):
        var = src.getter_target(row["get"])
        if var:
            hit, why = src.initializer(var)
            if not hit:
                return {"reason": f"getter {row['get']}: {why}"}
            expr, where, how = hit[0], f"{row['get']} -> {var} = {hit[0]} ({hit[1]})", "getter"
        else:
            expr, where, how = row["dflt"], f"dflt {row['dflt']}, getter {row['get']} not a plain variable ({here})", "dflt"
    else:
        expr, where, how = row["dflt"], f"dflt {row['dflt']} ({here})", "dflt"
    v = src.eval(expr)
    if kind == "KSET_CHOICE":
        tab = choices.get(row["choices"].strip())
        if tab is None:
            return {"reason": f"choice table {row['choices']} not found"}
        for stored, cval in tab:
            cv = src.eval(cval)
            if (v is not None and cv == v) or re.sub(r"\s+", "", cval) == re.sub(r"\s+", "", expr):
                return {"value": stored, "source": where, "how": how}
        return {"reason": f"default {expr} is none of {row['choices']}"}
    if v is None:
        return {"reason": f"default {expr} not a resolvable number"}
    if kind in ("KSET_INT", "KSET_SECS"):
        # kset_get_int: a var below the floor (-1 = unset) shows as the floor
        mn = src.eval(row["min"])
        if how == "var" and mn is not None and v < mn:
            where += f", below the floor {mn}, shown as {mn}"
            v = mn
    if kind == "KSET_BOOL":
        return {"value": "yes" if v else "no", "source": where, "how": how, "num": v}
    if kind == "KSET_INT":
        return {"value": str(v), "source": where, "how": how, "num": v}
    if kind == "KSET_SECS":
        # stored as seconds (kitty_kset_handler: "%g" of ms / 1000), held in ms
        return {"value": "%g" % (v / 1000.0), "source": where, "how": how, "ms": v}
    return {"reason": f"kind {kind} not compared"}


def kset_matches(res: dict, kind: str, shown: str) -> bool:
    s = shown.strip()
    if kind == "KSET_BOOL":
        # kset_get_int and load_ini_params: yes/no, case-blind. Any other
        # word is not a boolean spelling.
        return s.lower() == res["value"]
    if kind == "KSET_INT":
        return re.fullmatch(r"-?\d+", s) is not None and int(s) == res["num"]
    if kind == "KSET_SECS":
        try:
            return int(float(s) * 1000.0 + 0.5) == res["ms"]
        except ValueError:
            return False
    # KSET_CHOICE: the stored word, matched with stricmp
    return s.lower() == res["value"].lower()


def resolve_inip(row: dict, src: CSource) -> dict:
    """An ini_params[] row: the target variable's initializer."""
    here = f"{PARAMS_FILE.relative_to(ROOT).as_posix()}:{row['line']}"
    if not is_null(row["var"]):
        var = row["var"].lstrip("&").strip()
    else:
        var = src.setter_target(row["setter"])
        if not var:
            return {"reason": "ini_params setter is not one plain assignment",
                    "detail": row["setter"]}
    hit, why = src.initializer(var)
    if not hit:
        return {"reason": f"ini_params: {why}"}
    v = src.eval(hit[0])
    if v is None:
        return {"reason": f"ini_params: {var} = {hit[0]} not a number"}
    norm = is_null(row["var"]) and src.setter_normalizes(row["setter"])
    return {"num": v, "how": "ini_params", "norm": norm,
            "source": f"ini_params {here} -> {var} = {hit[0]} ({hit[1]})"}


def inip_matches(res: dict, row: dict, shown: str, src: CSource) -> bool:
    """What load_ini_params() makes of the shown value equals the default.
    A keyword the row ignores (IGN) leaves the default: that matches."""
    s = shown.strip()
    if row["kind"] == "NUM":
        m = re.match(r"\s*[-+]?\d+", s)       # atoi
        v = int(m.group(0)) if m else 0
        mn = None if row["min"] == INIP_IGNORE else src.eval(row["min"])
        if mn is not None and v < mn:
            v = mn
        return v == res["num"]
    tok = row["yes"] if s.lower() == "yes" else row["no"] if s.lower() == "no" else row["other"]
    if tok.strip() == INIP_IGNORE:
        return True
    v = src.eval(tok)
    if res.get("norm") and v is not None:
        v = 1 if v else 0             # the setter stores `arg ? 1 : 0`
    return v == res["num"]


def inip_ignored(row: dict, shown: str) -> bool:
    """The KW row ignores the shown word: load_ini_params() leaves the
    default, whatever it is."""
    if row["kind"] != "KW":
        return False
    s = shown.strip().lower()
    tok = row["yes"] if s == "yes" else row["no"] if s == "no" else row["other"]
    return tok.strip() == INIP_IGNORE


def inip_word(res: dict, row: dict, src: CSource) -> str:
    """The default of an ini_params[] row as the ini spells it."""
    if row["kind"] == "NUM":
        return str(res["num"])
    for word in ("yes", "no"):
        tok = row[word].strip()
        if tok != INIP_IGNORE and src.eval(tok) == res["num"]:
            return word
    if row["other"].strip() != INIP_IGNORE and src.eval(row["other"]) == res["num"]:
        return "a word other than yes or no"
    return f"{res['num']} (no keyword stores it)"


# ---- check 8, keys outside kset_keys[] and ini_params[] ----------------------

SC_FILE = ROOT / "kitty" / "kitty_shortcuts.c"
SC_MODS = ("CONTROLKEY", "ALTKEY", "ALTGRKEY", "SHIFTKEY", "WINKEY")
# Readers that return the same for an empty value as for no value, with the
# code that makes it so (checked at run time: a reader whose code no longer
# matches drops out). A shown `;key=` that only these read is the key unset:
# the default, whatever the caller makes of it.
EMPTY_IS_UNSET = {
    "ReadParameterN": ("kitty/kitty_params.c",
                       r"\bint\s+set\s*=\s*v\s*\[\s*0\s*\]\s*!=\s*'\\0'"),
    "ReadParameterDup": ("kitty/kitty_params.c",
                         r'char\s*\*\s*ReadParameterDup\s*\([^)]*\)\s*\{[^}]*'
                         r'return\s+v\s*\?\s*v\s*:\s*dupstr\s*\(\s*""\s*\)'),
    "kitty_settings_ini_dup": ("kitty/kitty_globalsettings.c",
                               r"\bif\s*\(\s*m\s*&&\s*!\s*m\s*\[\s*0\s*\]\s*\)"),
    "kageant_ini_read_dup": ("kitty/kitty_kageant_settings.c",
                             r"return\s+kitty_settings_ini_dup\s*\(\s*KI_SECTION_AGENT"),
    "kageant_setting_str_dup": ("kitty/kitty_kageant_settings.c",
                                r"\*\s*ini\s*=\s*kageant_ini_read_dup\s*\(\s*inikey\s*\)"),
    "ShortcutsIniDup": ("kitty/kitty_shortcuts.c",
                        r"char\s*\*\s*ShortcutsIniDup\s*\([^)]*\)\s*\{[^}]*"
                        r'return\s+v\s*\?\s*v\s*:\s*dupstr\s*\(\s*""\s*\)'),
}
# The readers a read site is found through. Position of the section argument
# (None: the section is implied by the reader).
SITE_READERS = {
    "ReadParameterN": 0, "ReadParameterDup": 0, "readINI": 1, "kitty_read_ini_dup": 1,
    "kitty_inifile_read": 0, "kitty_inifile_read_dup": 0, "kitty_settings_ini_dup": 0,
    "kitty_console_global_read": None, "ShortcutsIniDup": None,
    "kageant_ini_read_dup": None, "kageant_setting_str_dup": None,
    "kageant_bool_get": None, "kageant_policy_get": None, "kageant_policy_get_def": None,
    "kageant_policy_read": None, "kageant_int_setting": None,
}
IMPLIED_SECTION = {"kitty_console_global_read": "KiTTY", "ShortcutsIniDup": "Shortcuts"}


def empty_is_unset(src: CSource) -> set[str]:
    out = set()
    for name, (rel, pat) in EMPTY_IS_UNSET.items():
        p = ROOT / rel
        if p in src.text and re.search(pat, src.text[p], re.S):
            out.add(name)
    return out


def call_args(t: str, open_paren: int):
    """(top-level arguments, index after the closing paren) of a call."""
    depth = 0
    for i in range(open_paren, len(t)):
        if t[i] == "(":
            depth += 1
        elif t[i] == ")":
            depth -= 1
            if depth == 0:
                return split_top(t[open_paren + 1:i]), i + 1
    return None, open_paren


def key_tokens(src: CSource, key: str) -> set[str]:
    """The KI_* macros spelling the key exactly (case-blind, as Windows reads
    ini keys)."""
    return {m for m, v in src.macros.items() if v.lower() == key.lower()}


def reader_calls(src: CSource) -> dict[str, list[dict]]:
    """Every SITE_READERS call of the sources, read once: key (lower case,
    the KI_* macro expanded) -> calls with their section."""
    if "_calls" not in src.__dict__:
        idx: dict[str, list[dict]] = {}
        pat = re.compile(r"\b(" + "|".join(SITE_READERS) + r")\s*\(")
        for p, t in src.text.items():
            for m in pat.finditer(t):
                reader = m.group(1)
                args, end = call_args(t, m.end() - 1)
                sec_at = SITE_READERS[reader]
                kat = 0 if sec_at is None else sec_at + 1
                if not args or len(args) <= kat:
                    continue
                a = args[kat].strip()
                key = src.macros.get(a) or (a.strip('"') if a.startswith('"') else None)
                if not key:
                    continue
                if sec_at is None:
                    sec = "Agent" if reader.startswith("kageant_") else IMPLIED_SECTION[reader]
                else:
                    sec = src.section_name(args[sec_at])
                idx.setdefault(key.lower(), []).append(
                    dict(reader=reader, args=args, path=p, pos=m.start(), end=end, section=sec,
                         where=f"{p.relative_to(ROOT).as_posix()}:{line_of(t, m.start())}"))
        src.__dict__["_calls"] = idx
    return src.__dict__["_calls"]


def read_sites(src: CSource, section: str, key: str) -> list[dict]:
    """Every call of a SITE_READERS reader that reads this section and key."""
    return [s for s in reader_calls(src).get(key.lower(), []) if s["section"] == section]


# Calls that carry a key's macro without reading a value with a default:
# writers, deleters, the test builds' settings door, key-name comparisons.
NON_READING = {
    "WriteParameter", "WriteParameterNoReport", "writeINI", "delINI", "kitty_inifile_write",
    "kitty_settings_file_write", "kitty_settings_file_del", "RegDeleteValue",
    "kageant_setting_write", "kageant_setting_str_set", "kageant_policy_set",
    "KTS_PARAM", "KTS_GET", "KTS_CONSOLE",
    "strcmp", "stricmp", "_stricmp", "strcasecmp",
}
# The [KiTTY] settings panel's plumbing of a kset_keys[] row: it reads through
# kset_read_dup (kitty_config_shared.c), ReadParameterDup for a row that is not
# file_only.
KSET_PLUMBING = {"KSET", "kset_find", "KSET_FILESEL", "KSET_TEXTBOX"}


def call_around(t: str, pos: int) -> str | None:
    """The innermost call whose argument list holds pos, None outside one."""
    depth = 0
    for i in range(pos - 1, max(-1, pos - 600), -1):
        ch = t[i]
        if ch == ")":
            depth += 1
        elif ch == "(":
            if depth == 0:
                m = re.search(r"(\w+)\s*$", t[max(0, i - 60):i])
                return m.group(1) if m else None
            depth -= 1
        elif ch in ";{}" and depth == 0:
            return None
    return None


def unmodelled_uses(src: CSource, key: str, sites: list[dict], kset_row: dict | None = None) -> list[str]:
    """Uses of the key's macro that are no modelled read site and no known
    non-reading use: a reader whose default is not seen."""
    toks = key_tokens(src, key)
    spans = {(s["path"], s["pos"], s["end"]) for s in sites}
    sm = ROOT / "kitty" / "kitty_storemove.c"
    ksm = None
    if sm in src.text:
        m = re.search(r"\bksm_section_keys\s*\[\s*\]\s*=\s*\{", src.text[sm])
        e = re.compile(r"\}\s*;").search(src.text[sm], m.end()) if m else None
        ksm = (m.start(), e.end()) if m and e else None
    kset_span = None
    if kset_row is not None:
        t = src.text[KSET_FILE]
        m = re.search(r"struct\s+kset_key\s+kset_keys\s*\[\s*\]\s*=\s*\{", t)
        e = re.compile(r"\}\s*;").search(t, m.end()) if m else None
        kset_span = (m.start(), e.end()) if m and e else None
    if "_tokpos" not in src.__dict__:
        idx: dict[str, list] = {}
        for p, t in src.text.items():
            for m in re.finditer(r"\bKI_\w+\b", t):
                idx.setdefault(m.group(0), []).append((p, m.start()))
        src.__dict__["_tokpos"] = idx
    out = []
    for tok in toks:
        for p, pos in src.__dict__["_tokpos"].get(tok, []):
            t = src.text[p]
            if any(pp == p and a <= pos <= b for pp, a, b in spans):
                continue
            call = call_around(t, pos)
            if call in NON_READING:
                continue
            if kset_row is not None and kset_row["file_only"].strip() in ("false", "0") and (
                    call in KSET_PLUMBING or
                    (p == KSET_FILE and kset_span and kset_span[0] <= pos <= kset_span[1])):
                continue
            if p == sm:
                enc = src.enclosing(p, pos)
                if (enc and enc[0] == "ksm_layout_key") or (ksm and ksm[0] <= pos <= ksm[1]):
                    continue        # where a store lives, or a hive value's section
            out.append(f"{call or 'no call'} ({p.relative_to(ROOT).as_posix()}:{line_of(t, pos)})")
    return out


def other_uses(src: CSource, key: str) -> list[str]:
    """Calls that carry the key's macro but are no reader of SITE_READERS."""
    toks = key_tokens(src, key)
    out = []
    for p, t in src.text.items():
        for tok in toks:
            for m in re.finditer(r"\b(\w+)\s*\([^;()]*\b" + re.escape(tok) + r"\b", t):
                if m.group(1) not in SITE_READERS and m.group(1) not in out:
                    out.append(f"{m.group(1)} ({p.relative_to(ROOT).as_posix()}:{line_of(t, m.start())})")
    return out


# A site resolution: {"kind": "word" | "num" | "text" | "notword", "dflt": the
# default in the kind's terms, "spell": its ini spelling, "words": word -> value
# for "word", "where": file:line} or {"reason": why not}.

def word_value(res: dict, shown: str):
    """What the site makes of the shown value, in the terms of res["dflt"].
    None: the reader does not take the value (it fails)."""
    s = shown.strip()
    k = res["kind"]
    if k == "word":
        if s == "" and res.get("blank_unset"):
            return res["dflt"]        # no word matches: the reader keeps its fallback
        for w, v in res["words"].items():
            if w.lower() == s.lower():
                return v
        if res.get("digits") and re.fullmatch(r"\d+", s):
            return int(s)
        # a parse function's catch-all: any other word gives this value
        return res.get("other")
    if k == "num":
        if not re.fullmatch(r"-?\d+", s):
            return None
        v = int(s)
        if "lo" in res and not (res["lo"] <= v <= res["hi"]):
            return None
        return v
    if k == "notword":
        # the state the reader keeps unless the value is one of these words
        return "off" if s.lower() in {w.lower() for w in res["words"]} else "on"
    return s                          # text, compared as written


def spell_of(res: dict) -> str:
    k = res["kind"]
    if k == "word":
        ws = [w for w, v in res["words"].items() if v == res["dflt"]]
        if not ws and res.get("other") is not None and res["other"] == res["dflt"]:
            return "any word but " + "/".join(res["words"])
        if not ws and res.get("digits") and isinstance(res["dflt"], int):
            return str(res["dflt"])
        if not ws and res.get("blank_unset"):
            return f'"" (unset: {res["dflt"]}, no word stores it)'
        return ws[0] if ws else f"{res['dflt']} (no word stores it)"
    if k == "notword":
        return "any value but " + "/".join(res["words"])
    if k == "text":
        return f'"{res["dflt"]}"'
    return str(res["dflt"])


def words_in(body: str, var: str | None = None) -> dict[str, object]:
    """`!stricmp(buf, "w")) X = V ;` pairs of a reader body: word -> value.
    `||` lists of words share the value."""
    out: dict[str, object] = {}
    for cond, val in re.findall(r"if\s*\(((?:\s*\|\|\s*|\s*!\s*_?stricmp\s*\(\s*\w+\s*,\s*\"[^\"]*\"\s*\))+)\)"
                                r"\s*(?:\w+\s*=\s*|return\s+)([^;]+?)\s*;", body):
        for w in re.findall(r'stricmp\s*\(\s*\w+\s*,\s*"([^"]*)"\s*\)', cond):
            out.setdefault(w, val.strip())
    return out


def agent_policy_default(src: CSource):
    """kageant_policy_get(K, reg): the def its body hands to _def."""
    fb = src.function_body("kageant_policy_get")
    if not fb:
        return None, "kageant_policy_get not found once"
    p, b, e = fb
    m = re.search(r"return\s+kageant_policy_get_def\s*\(\s*\w+\s*,\s*\w+\s*,\s*([^)]+?)\s*\)\s*;",
                  src.text[p][b:e])
    if not m:
        return None, "kageant_policy_get is no `return kageant_policy_get_def(..., D)`"
    return m.group(1), f"{p.relative_to(ROOT).as_posix()}:{line_of(src.text[p], b + m.start())}"


def helper_words(src: CSource, func: str):
    """The yes/no words of a kageant boolean helper, from its body."""
    fb = src.function_body(func)
    if not fb:
        return None
    p, b, e = fb
    ws = {w: src.eval(v) for w, v in words_in(src.text[p][b:e]).items()}
    return ws if ws and None not in ws.values() else None


def fallbacks(body: str) -> list[str]:
    """The literal fallbacks of a reader body: `: D` before `)` or `;`, and a
    closing `return D ;`."""
    out = re.findall(r":\s*(-?\d+|[A-Z][A-Z0-9_]*)\s*\)*\s*;", body)
    out += re.findall(r":\s*(-?\d+|[A-Z][A-Z0-9_]*)\s*\)", body)
    m = re.search(r"return\s+(-?\d+|[A-Z][A-Z0-9_]*)\s*;\s*$", body)
    if m:
        out.append(m.group(1))
    return out


def parser_words(src: CSource, func: str):
    """A parse function `int f(const char *t)`: word -> value from its
    `if (!stricmp(t, "w") ...) return V ;` lines, the value of any other word
    (a closing `return V ;`), and whether plain digits are seconds (strtol with
    no unit = 1)."""
    fb = src.function_body(func)
    if not fb:
        return None
    p, b, e = fb
    body = src.text[p][b:e]
    ws = {w: src.eval(v) for w, v in words_in(body).items()}
    if None in ws.values():
        return None
    digits = bool(re.search(r"\bstrtol\s*\(", body) and
                  re.search(r"case\s*'\\0'\s*:[^;]*?unit\s*=\s*1\s*;", body))
    other = None
    if not digits:
        m = re.search(r"return\s+(-?\d+|[A-Z][A-Z0-9_]*)\s*;\s*$", body)
        other = src.eval(m.group(1)) if m else None
    return ws, other, digits


def resolve_agent_hand(site: dict, src: CSource) -> dict:
    """kitty_inifile_read(KI_SECTION_AGENT, K, buf, ...) in a hand-written
    reader: its words (or atoi, or a parse function) and its fallbacks. Every
    fallback must agree. A reader with none hands its result to one caller
    (`= f()`), whose fallbacks count."""
    t = src.text[site["path"]]
    enc = src.enclosing(site["path"], site["pos"])
    if not enc:
        return {"reason": "reader outside a function", "detail": site["where"]}
    name, b, e = enc
    body = t[b:e]
    res: dict = {"where": f"{name} ({site['where']})"}
    ws = words_in(body)
    pm = re.search(r"=\s*(\w+)\s*\(\s*buf\s*\)", body)
    if ws:
        vals = {w: src.eval(v) for w, v in ws.items()}
        if None in vals.values():
            return {"reason": "a word of the reader stores no number", "detail": res["where"]}
        # an empty value matches no word: the reader keeps its fallback
        res.update(kind="word", words=vals, blank_unset=True)
    elif pm and pm.group(1) == "atoi":
        res.update(kind="num")
    elif pm:
        pw = parser_words(src, pm.group(1))
        if not pw:
            return {"reason": f"parse function {pm.group(1)} not read", "detail": res["where"]}
        vals, other, digits = pw
        res.update(kind="word", words=vals, digits=digits, other=other)
        res["where"] += f", words of {pm.group(1)}"
    else:
        return {"reason": "reader takes neither words nor a number", "detail": res["where"]}
    fbs = fallbacks(body)
    if not fbs:
        callers = [(p, n, cb, ce) for p in src.files for n, _, cb, ce in src.functions(p)
                   if re.search(r"=\s*" + re.escape(name) + r"\s*\(\s*\)", src.text[p][cb:ce])]
        if len(callers) != 1:
            return {"reason": f"{name} has no fallback and not one caller", "detail": res["where"]}
        p, n, cb, ce = callers[0]
        fbs = fallbacks(src.text[p][cb:ce])
        res["where"] += f", fallback in {n} ({p.relative_to(ROOT).as_posix()}:{line_of(src.text[p], cb)})"
    vals = {src.eval(x) for x in fbs}
    if not fbs or None in vals or len(vals) != 1:
        return {"reason": "reader fallbacks unclear or differing",
                "detail": f"{res['where']}: {', '.join(sorted(set(fbs)))}"}
    res["dflt"] = vals.pop()
    res["where"] += f", fallback {'/'.join(sorted(set(fbs)))}"
    return res


def resolve_agent_helper(site: dict, src: CSource) -> dict:
    r, a = site["reader"], site["args"]
    where = f"{r}({', '.join(a)}) ({site['where']})"
    if r == "kageant_int_setting":
        if len(a) != 5:
            return {"reason": "kageant_int_setting without 5 arguments", "detail": site["where"]}
        d, lo, hi = (src.eval(x) for x in a[2:5])
        if None in (d, lo, hi):
            return {"reason": "kageant_int_setting default or range not a number",
                    "detail": where}
        return {"kind": "num", "dflt": d, "lo": lo, "hi": hi, "where": where}
    if r == "kageant_policy_get":
        d, at = agent_policy_default(src)
        if d is None:
            return {"reason": at, "detail": site["where"]}
        where += f", default {d} ({at})"
        helper = "kageant_policy_read"
    elif r in ("kageant_policy_get_def", "kageant_policy_read"):
        d = a[2] if len(a) > 2 else None
        helper = "kageant_policy_read"
    else:
        d = a[2] if len(a) > 2 else None
        helper = r
    v = src.eval(d) if d else None
    ws = helper_words(src, helper)
    if v is None or not ws:
        return {"reason": f"{r}: default or words of {helper} not read", "detail": where}
    return {"kind": "word", "words": ws, "dflt": v, "where": where, "blank_unset": True}


def after(t: str, pos: int, n: int = 400) -> str:
    return t[pos:pos + n]


def block_after(t: str, pos: int) -> str | None:
    """The `{ ... }` block opening right after pos (`) {`)."""
    m = re.match(r"\s*\)\s*\{", t[pos:])
    if not m:
        return None
    depth = 0
    for i in range(pos + m.end() - 1, len(t)):
        if t[i] == "{":
            depth += 1
        elif t[i] == "}":
            depth -= 1
            if depth == 0:
                return t[pos + m.end():i]
    return None


def local_init(body_before: str, var: str) -> str | None:
    """The last `int ... var = X` of a function body before a point."""
    hits = re.findall(r"\bint\s+(?:[^;]*?,\s*)?" + re.escape(var) + r"\s*=\s*(-?\w+)\s*[,;]", body_before)
    return hits[-1] if hits else None


def resolve_param_site(site: dict, src: CSource) -> dict:
    """A ReadParameterN / ReadParameterDup site of [KiTTY], [ConfigBox],
    [Launcher], [FontFallback] in one of the shapes below, or a reason."""
    t = src.text[site["path"]]
    a, pos, end = site["args"], site["pos"], site["end"]
    w = site["where"]
    enc = src.enclosing(site["path"], pos)
    before = t[enc[1]:pos] if enc else ""
    buf = a[2].strip() if len(a) > 2 else None
    nxt = after(t, end)
    if site["reader"] == "ReadParameterN" and buf:
        eb = re.escape(buf)
        # `Read(...) && !stricmp(buf, "W")`: on unless the value is W
        m = re.match(r"\s*&&\s*!\s*_?stricmp\s*\(\s*" + eb + r'\s*,\s*"([^"]*)"\s*\)', nxt)
        if m:
            return {"kind": "notword", "words": [m.group(1)], "dflt": "on",
                    "where": f"{w}: on unless {m.group(1)}"}
        # `char buf[N] = "" ; Read(...) ; ... stricmp(buf, "W") != 0`
        if re.search(r"\bchar\s+" + eb + r'\s*\[[^\]]*\]\s*=\s*""\s*;', before):
            m = re.match(r"\s*;[^;]*?_?stricmp\s*\(\s*" + eb + r'\s*,\s*"([^"]*)"\s*\)\s*!=\s*0', nxt)
            if m:
                return {"kind": "notword", "words": [m.group(1)], "dflt": "on",
                        "where": f"{w}: {buf} starts \"\", on unless {m.group(1)}"}
        # `if (!Read(...)) return N ; return !(!stricmp(buf, "a") || ...) ;`
        if re.search(r"if\s*\(\s*!\s*$", t[max(0, pos - 20):pos]):
            m = re.match(r"\s*\)\s*return\s+(\d+)\s*;\s*return\s*!\s*\(([^;]*)\)\s*;", nxt)
            if m and re.fullmatch(r"(?:\s*\|\|\s*|\s*!\s*_?stricmp\s*\(\s*" + eb + r'\s*,\s*"[^"]*"\s*\))+',
                                  m.group(2)):
                ws = re.findall(r'"([^"]*)"', m.group(2))
                return {"kind": "notword", "words": ws, "dflt": "on" if int(m.group(1)) else "off",
                        "where": f"{w}: unset returns {m.group(1)}, off for {'/'.join(ws)}"}
            # `if (!Read(...)) return NULL ;`: unset is no value
            if re.match(r"\s*\)\s*return\s+NULL\s*;", nxt):
                return {"kind": "text", "dflt": "", "where": f"{w}: unset returns NULL"}
            # `if (!Read(...)) return N ; ... return [(cast)] atoi(buf) ;`
            m = re.match(r"\s*\)\s*return\s+(\d+)\s*;", nxt)
            if m and enc and re.search(r"return\s+(?:\(\s*\w+(?:\s+\w+)?\s*\)\s*)?atoi\s*\(\s*" + eb + r"\s*\)\s*;",
                                       t[end:enc[2]]):
                return {"kind": "num", "dflt": int(m.group(1)), "where": f"{w}: unset returns {m.group(1)}"}
        # `if (Read(...) && atoi(buf) >= 0) var = [(cast)] atoi(buf) ;`
        m = re.match(r"\s*&&\s*atoi\s*\(\s*" + eb + r"\s*\)\s*>=\s*0\s*\)\s*(\w+)\s*=\s*"
                     r"(?:\(\s*\w+(?:\s+\w+)?\s*\)\s*)?atoi\s*\(\s*" + eb + r"\s*\)\s*;", nxt)
        if m:
            d = local_init(before, m.group(1))
            if d is None or src.eval(d) is None:
                return {"reason": f"atoi into {m.group(1)}: no local initializer", "detail": w}
            return {"kind": "num", "dflt": src.eval(d), "where": f"{w}: int {m.group(1)} = {d}"}
        # `if (Read(...)) var = atoi(buf) ;`
        m = re.match(r"\s*\)\s*(\w+)\s*=\s*atoi\s*\(\s*" + eb + r"\s*\)\s*;", nxt)
        if m:
            var = m.group(1)
            rest = nxt[m.end():]
            r = re.match(r"\s*return\s+" + var + r"\s*>\s*0\s*\?\s*" + var + r"\s*:\s*(\w+)\s*;", rest)
            if r:
                d, how = r.group(1), f"`return {var} > 0 ? {var} : {r.group(1)}`"
            else:
                d = local_init(before, var)
                how = f"int {var} = {d}"
                if d is None:
                    hit, why = src.initializer(var)
                    if not hit:
                        return {"reason": f"atoi into {var}: {why}", "detail": w}
                    d, how = hit[0], f"{var} = {hit[0]} ({hit[1]})"
            v = src.eval(d)
            if v is None:
                return {"reason": f"atoi into {var}: default {d} not a number", "detail": w}
            return {"kind": "num", "dflt": v, "where": f"{w}: {how}"}
        blk = block_after(t, end)
        if blk is not None:
            # `v = D ; if (Read(...)) { v = parse(buf) ; if (v < 0) v = D ; }`
            m = re.match(r"\s*(\w+)\s*=\s*(\w+)\s*\(\s*" + eb + r"\s*\)\s*;"
                         r"\s*if\s*\(\s*\1\s*<\s*0\s*\)\s*\1\s*=\s*(\w+)\s*;\s*$", blk)
            if m and m.group(2) != "atoi":
                var, parser, back = m.groups()
                pre = re.findall(r"\b" + var + r"\s*=\s*(\w+)\s*;", before)
                pw = parser_words(src, parser)
                if pre and pw and src.eval(pre[-1]) is not None and src.eval(pre[-1]) == src.eval(back):
                    return {"kind": "word", "words": pw[0], "dflt": src.eval(pre[-1]),
                            "where": f"{w}: {var} = {pre[-1]}, words of {parser}"}
            # `{ int s = atoi(buf) ; ... if (s > 0) VAR = ... }`
            m = re.search(r"\bint\s+(\w+)\s*=\s*atoi\s*\(\s*" + eb + r"\s*\)\s*;", blk)
            if m:
                g = re.search(r"if\s*\(\s*" + m.group(1) + r"\s*>\s*0\s*\)\s*(\w+)\s*=", blk)
                if g:
                    hit, why = src.initializer(g.group(1))
                    if not hit or src.eval(hit[0]) is None:
                        return {"reason": f"atoi into {g.group(1)}: {why or 'not a number'}", "detail": w}
                    return {"kind": "num", "dflt": src.eval(hit[0]),
                            "where": f"{w}: {g.group(1)} = {hit[0]} ({hit[1]})"}
            # `!stricmp(buf, "w")) Setter(N)`: the setter's variable
            pairs = re.findall(r"!\s*_?stricmp\s*\(\s*" + eb + r'\s*,\s*"([^"]*)"\s*\)\s*\)\s*\{?\s*(\w+)\s*\(\s*(-?\d+)\s*\)',
                               blk)
            if pairs and len({s for _, s, _ in pairs}) == 1:
                setter = pairs[0][1]
                var = src.setter_target(setter)
                if not var:
                    return {"reason": f"{setter} is not one plain assignment", "detail": w}
                hit, why = src.initializer(var)
                if not hit or src.eval(hit[0]) is None:
                    return {"reason": f"{setter} -> {var}: {why or 'not a number'}", "detail": w}
                norm = src.setter_normalizes(setter)
                ws = {wd: (1 if int(n) else 0) if norm else int(n) for wd, _, n in pairs}
                return {"kind": "word", "words": ws, "dflt": src.eval(hit[0]),
                        "where": f"{w}: {setter} -> {var} = {hit[0]} ({hit[1]})"}
            # `if (... !stricmp(buf, "w") ...) VAR = N ; else ... VAR = (d >= 1) ? d : N`
            m = re.match(r"\s*if\s*\(([^{;]*?)\)\s*(\w+)\s*=\s*(-?\d+)\s*;", blk)
            if m and "stricmp" in m.group(1):
                var = m.group(2)
                ws = {wd: int(m.group(3)) for wd in
                      re.findall(r'stricmp\s*\(\s*' + eb + r'\s*,\s*"([^"]*)"\s*\)', m.group(1))}
                hit, why = src.initializer(var)
                if not hit or src.eval(hit[0]) is None:
                    return {"reason": f"{var}: {why or 'not a number'}", "detail": w}
                digits = re.search(var + r"\s*=\s*\(\s*(\w+)\s*>=\s*1\s*\)\s*\?\s*\1\s*:", blk) is not None
                return {"kind": "word", "words": ws, "dflt": src.eval(hit[0]), "digits": digits,
                        "where": f"{w}: {var} = {hit[0]} ({hit[1]})"}
    if site["reader"] == "ReadParameterDup":
        m = re.search(r"\bchar\s*\*\s*(\w+)\s*=\s*$", t[max(0, pos - 60):pos])
        if m:
            x = re.escape(m.group(1))
            # `if (x[0]) { ... snprintf(VAR, ...` / strcpy: VAR's initializer
            g = re.match(r"\s*;\s*if\s*\(\s*" + x + r"\s*\[\s*0\s*\]\s*\)\s*\{[^}]*?\b(?:snprintf|strcpy|strncpy)\s*\(\s*(\w+)\s*,",
                         nxt)
            if g:
                var = g.group(1)
                for p, tt in src.text.items():
                    i = re.search(r"^(?:static\s+)?char\s+" + re.escape(var) +
                                  r'\s*\[[^\]]*\]\s*=\s*"([^"\\]*)"\s*;', tt, re.M)
                    if i:
                        return {"kind": "text", "dflt": i.group(1),
                                "where": f"{w}: {var} = \"{i.group(1)}\" "
                                         f"({p.relative_to(ROOT).as_posix()}:{line_of(tt, i.start())})"}
            # `if (!x[0]) { ... x = dupstr(DEFAULT) ;`
            g = re.match(r"\s*;\s*if\s*\(\s*!\s*" + x + r"\s*\[\s*0\s*\]\s*\)\s*\{[^}]*?\b" + x +
                         r'\s*=\s*dupstr\s*\(\s*(\w+|"[^"\\]*")\s*\)', nxt)
            if g:
                lit = g.group(1)
                txt = lit.strip('"') if lit.startswith('"') else src.string_macro(lit)
                if txt is not None and "\\" not in txt:
                    return {"kind": "text", "dflt": txt, "where": f"{w}: unset = {lit}"}
    if site["reader"] == "kitty_console_global_read" and len(a) > 1 and console_blank(src):
        # `kitty_console_global_read(K, v, ...) ; return !stricmp(v, "W") ;`
        # with v "" when the key is set nowhere: on unless W
        v = re.escape(a[1].strip())
        m = re.match(r"\s*;\s*return\s*!\s*_?stricmp\s*\(\s*" + v + r'\s*,\s*"([^"]*)"\s*\)\s*;', nxt)
        if m:
            return {"kind": "notword", "words": [m.group(1)], "dflt": "on",
                    "where": f"{w}: \"\" when unset, on unless {m.group(1)}"}
    return {"reason": f"{site['reader']} site in no known shape", "detail": w}


def console_blank(src: CSource) -> bool:
    """kitty_console_global_read answers "" for a key set nowhere: it hands
    the buffer to kitty_settings_read, which starts it with a NUL."""
    t = src.text.get(ROOT / "kitty" / "kitty_globalsettings.c", "")
    return bool(re.search(r"void\s+kitty_console_global_read\s*\([^)]*\)\s*\{[^}]*"
                          r"kitty_settings_read\s*\(\s*&\s*s\s*,\s*value\s*,\s*len\s*\)", t) and
                re.search(r"void\s+kitty_settings_read\s*\([^)]*\)\s*\{[^}]*?"
                          r"value\s*\[\s*0\s*\]\s*=\s*'\\0'\s*;", t))


# ---- check 8, defaults traced by hand ---------------------------------------
# Keys whose read sites no model above parses. Each entry is checked at run
# time against the code it was traced from:
#   uses: every use of the key's KI_* macro outside NON_READING, as
#         "call (file)": count. Another use drops the key out (NOT CHECKED).
#   pins: (file, regex) that must match: the code that gives the default.
#   caps: (file, regex with one group[, matches]): the default captured from
#         the code. Every capture must give the same value.
# Kinds:
#   empty: no default (none). Every listed reader reads an empty value as
#          none, so the example must show "".
#   not:   the default is "not one of the words": caps capture the words that
#          change the behaviour. An empty value is no such word.
#   int:   caps capture the number. An empty value is unset.
#   word:  caps capture the literal. An empty value is unset.
#   map:   caps capture the default's symbol, `words` (file, regex with two
#          groups) the word -> symbol table. An unknown word gives the
#          default. An empty value is unset.
#   skip:  no single default to compare with: NOT CHECKED, with the reason.
CP = "kitty/kitty_config_app.c"
HAND_TRACED = {
    ("ConfigBox", "animate"): dict(
        kind="not",
        uses={f"P ({CP})": 1, f"ReadParameterN ({CP})": 1, "ReadParameterN (windows/dialog.c)": 1},
        pins=[(CP, r"ctrl_checkbox\([^;]*kitty_cfgwin_flag_handler\s*,\s*P\(KI_CONFIGBOX_ANIMATE\)")],
        caps=[(CP, r'KI_CONFIGBOX_ANIMATE\s*,\s*v\s*,\s*sizeof\(v\)\)\s*;\s*'
                   r'dlg_checkbox_set\(\s*ctrl\s*,\s*dlg\s*,\s*!stricmp\(v\s*,\s*"(\w+)"\)'),
              ("windows/dialog.c", r'KI_CONFIGBOX_ANIMATE\s*,\s*v\s*,\s*sizeof\(v\)\)\s*;\s*'
                                   r'return\s+!stricmp\(v\s*,\s*"(\w+)"\)')]),
    ("ConfigBox", "confirmdelete"): dict(
        kind="not",
        uses={f"P ({CP})": 1, "ReadParameterN (kitty/kitty_config_session.c)": 1},
        pins=[(CP, r"KI_CONFIGBOX_CONFIRMDELETE\)\s*\)\s*\{\s*if\s*\(event\s*==\s*EVENT_REFRESH\)\s*"
                   r"dlg_checkbox_set\(ctrl\s*,\s*dlg\s*,\s*kitty_cfg_confirm_delete\(\)")],
        caps=[("kitty/kitty_config_session.c",
               r'KI_CONFIGBOX_CONFIRMDELETE\s*,\s*buf\s*,\s*sizeof\(buf\)\)\s*;\s*'
               r'return\s+stricmp\(buf\s*,\s*"(\w+)"\)\s*!=\s*0')]),
    ("KiTTY", "configdir"): dict(
        kind="empty",
        uses={"ReadParameterDup (kitty/kitty_params.c)": 1, "inifile_get_dup (kitty/kitty_inifile.c)": 1},
        pins=[("kitty/kitty_params.c", r"cfgdir\s*=\s*ReadParameterDup\(\s*INIT_SECTION\s*,\s*KI_CONFIGDIR\s*\)\s*;"
                                       r"\s*if\(\s*cfgdir\[0\]\s*\)"),
              ("kitty/kitty_inifile.c", r"cfg\s*&&\s*cfg\[0\]\s*\?\s*cfg\s*:\s*exedir")]),
    ("KiTTY", "hostkeyextensionapplied"): dict(
        kind="empty",
        uses={f"kitty_store_ending_applied ({CP})": 2, f"kitty_store_ending_mark ({CP})": 2,
              "kitty_store_ending_mark (kitty/kitty_store.c)": 1, "no call (kitty/kitty_storemove.c)": 1,
              "readINI (kitty/kitty_store.c)": 1},
        pins=[("kitty/kitty_store.c", r'char\s+was\[64\]\s*=\s*""[^;]*;(?:[^}]|\}[^}])*?'
                                      r"readINI\(\s*ini\s*,\s*INIT_SECTION\s*,\s*KI_HOSTKEYEXTENSIONAPPLIED\s*,\s*was\b"),
              ("kitty/kitty_store.c", r"void\s+kitty_store_ending_applied\s*\([^)]*\)\s*\{[^}]*"
                                      r"buf\[0\]\s*=\s*'\\0'\s*;[^}]*readINI\(")]),
    ("KiTTY", "puttyconfmigrated"): dict(
        kind="not",
        uses={"no call (kitty/kitty_storemove.c)": 1, "readINI (kitty/kitty_store.c)": 2},
        caps=[("kitty/kitty_store.c", r'KI_PUTTYCONFMIGRATED\s*,\s*mig\s*,\s*sizeof\(mig\)\s*\)\s*&&\s*'
                                      r'!stricmp\(\s*mig\s*,\s*"(\w+)"\s*\)'),
              ("kitty/kitty_store.c", r'KI_PUTTYCONFMIGRATED\s*,\s*v\s*,\s*sizeof\(v\)\s*\)\s*&&\s*'
                                      r'!stricmp\(\s*v\s*,\s*"(\w+)"\s*\)')]),
    ("KiTTY", "checkupdate"): dict(
        kind="not",
        uses={"ReadParameterN (kitty/kitty_win.c)": 1, "no call (kitty/kitty_update_state.c)": 2},
        pins=[("kitty/kitty_update_state.c", r"v\s*=\s*kitty_settings_read_dup\(&kus_checkupdate\)\s*;"
                                             r"\s*int\s+on\s*;\s*if\s*\(!v\)\s*return\s+1\s*;"),
              ("kitty/kitty_win.c", r"if\s*\(!ReadParameterN\(INIT_SECTION\s*,\s*KI_CHECKUPDATE\s*,[^;]*\)\)"
                                    r"\s*return\s+1\s*;")],
        caps=[("kitty/kitty_update_state.c", r"on\s*=\s*!\(" + r"\s*\|\|\s*".join(
                   [r'!stricmp\(v\s*,\s*"(\w+)"\)'] * 4) + r"\)\s*;"),
              ("kitty/kitty_win.c", r"return\s*!\(" + r"\s*\|\|\s*".join(
                   [r'!_stricmp\(buf\s*,\s*"(\w+)"\)'] * 4) + r"\)\s*;")]),
    ("KiTTY", "theme"): dict(
        kind="map",
        uses={"ReadParameterN (kitty/kitty_win.c)": 1, "kageant_set_note (windows/pageant.c)": 1,
              "no call (kitty/kitty_theme_pref.c)": 1, "no call (windows/pageant.c)": 1},
        caps=[("kitty/kitty_win.c", r"v\s*=\s*(KITTY_THEME_\w+)\s*;\s*if\s*\(ReadParameterN\(INIT_SECTION\s*,\s*KI_THEME"),
              ("kitty/kitty_win.c", r"kitty_theme_pref_from_string\(buf\)\s*;\s*if\s*\(v\s*<\s*0\)\s*v\s*=\s*(KITTY_THEME_\w+)"),
              ("kitty/kitty_theme_pref.c", r"v\s*\?\s*kitty_theme_pref_from_string\(v\)\s*:\s*(KITTY_THEME_\w+)")],
        pins=[("kitty/kitty_theme_pref.c", r"KS_RULE_CHARGE_FIRST\s*,\s*theme_valid")],
        words=("kitty/kitty_theme.c", r'if\s*\(!stricmp\(s\s*,\s*"(\w+)"\)\)\s*return\s+(KITTY_THEME_\w+)\s*;')),
    ("KiTTY", "winscppath"): dict(
        kind="empty",
        uses={f"P ({CP})": 1, "ReadParameterDup (kitty/kitty_params.c)": 1,
              "kx_try_stored (kitty/kitty_xfer.c)": 1, f"no call ({CP})": 1},
        pins=[("kitty/kitty_params.c", r"winscp\s*=\s*ReadParameterDup\(\s*INIT_SECTION\s*,\s*KI_WINSCPPATH\s*\)\s*;"
                                       r"\s*if\(\s*winscp\[0\]\s*\)"),
              ("kitty/kitty_xfer.c", r"char\s*\*v\s*=\s*ReadParameterDup\(\s*INIT_SECTION\s*,\s*key\s*\)[^;]*;"
                                     r"\s*int\s+found\s*=\s*0\s*;\s*if\(\s*v\[0\]\s*\)"),
              (CP, r"stored\s*=\s*ReadParameterDup\(INIT_SECTION\s*,\s*\(char\s*\*\)key\)\s*;[^}]*"
                   r"if\s*\(!stored\[0\]\)")]),
    **{("KiTTY", k): dict(
        kind="empty",
        uses={f"P ({CP})": 1, "ReadParameterDup (kitty/kitty_zmodem.c)": 1},
        pins=[("kitty/kitty_zmodem.c", r"zmodem_expanded\(&" + k[:2] + r"\s*,\s*ReadParameterDup\(INIT_SECTION\s*,\s*"
                                       + m + r"\)\)"),
              ("kitty/kitty_zmodem.c", r"static\s+const\s+char\s*\*zmodem_expanded\([^)]*\)\s*\{\s*sfree\(\*slot\)\s*;"
                                       r"\s*if\s*\(stored\[0\]\)"),
              (CP, r"stored\s*=\s*ReadParameterDup\(INIT_SECTION\s*,\s*\(char\s*\*\)key\)\s*;[^}]*"
                   r"if\s*\(!stored\[0\]\)")])
       for k, m in (("rzcommand", "KI_RZCOMMAND"), ("szcommand", "KI_SZCOMMAND"))},
    ("KiTTY", "workplaceminutes"): dict(
        kind="int",
        uses={f"ReadParameterN ({CP})": 1, "ReadParameterN (kitty/kitty_launcher.c)": 1},
        pins=[("kitty/kitty_launcher.c", r"if\(\s*!ReadParameterN\(\s*INIT_SECTION\s*,\s*KI_WORKPLACEMINUTES[^;]*\)\s*\)"
                                         r"\s*return\s+LAUNCHER_WORKPLACE_DEFAULT_MINUTES\s*;")],
        caps=[(CP, r"unsigned\s+int\s+m\s*=\s*(\d+)\s*;\s*size_t\s+i\s*,\s*sel\s*=\s*0\s*;"
                   r"\s*if\s*\(ReadParameterN\(INIT_SECTION\s*,\s*KI_WORKPLACEMINUTES"),
              ("kitty/kitty_launcher.c", r"#define\s+LAUNCHER_WORKPLACE_DEFAULT_MINUTES\s+(\d+)u")]),
    ("KiTTY", "savbackupcount"): dict(
        kind="int",
        # kitty_onetime.c: conf=no, the count unset: "0" written once
        uses={"ReadParameterN (kitty/kitty_onetime.c)": 1, "ReadParameterN (kitty/kitty_regbackup.c)": 2},
        # kitty_config_app.c: the Storage & Backup field holds the key as a
        # literal, kitty_kset_backupcount reads it
        pins=[("kitty/kitty_onetime.c", r"if\(\s*!kitty_inifile_noconf\(\)\s*\|\|\s*GetReadOnlyFlag\(\)\s*\)\s*return\s*;"
                                        r"\s*if\(\s*ReadParameterN\(\s*INIT_SECTION\s*,\s*KI_SAVBACKUPCOUNT"),
              (CP, r'"portablebackupcount"\s*:\s*"savbackupcount"\s*;'),
              (CP, r"kitty_kset_backupcount_handler\s*,\s*P\(\(char\s*\*\)key\)"),
              (CP, r"kitty_kset_backupcount\(key\)")],
        caps=[("kitty/kitty_regbackup.c", r"int\s+keep\s*=\s*(\d+)\s*;\s*char\s+kb\s*\[", 2),
              ("kitty/kitty_config_shared.c", r"int\s+kitty_kset_backupcount\s*\(const\s+char\s*\*key\)\s*\{[^}]*"
                                              r"return\s+atoi\(buf\)\s*;\s*return\s+(\d+)\s*;")]),
    ("FontFallback", "log"): dict(
        kind="map",
        uses={"ReadParameterN (kitty/kitty.c)": 1, "ReadParameterN (kitty/kitty_params.c)": 1},
        pins=[("kitty/kitty.c", r"KI_FONTFALLBACK_LOG\s*,\s*fbLog\s*,\s*sizeof\(fbLog\)\s*\)\s*;[^;]*;"
                                r"\s*winfb_config_set\([^;]*fbLog\s*,"),
              ("kitty/kitty_params.c", r"KI_FONTFALLBACK_LOG\s*,\s*fbLog\s*,\s*sizeof\(fbLog\)\s*\)\s*;[^;]*;"
                                       r"\s*winfb_config_set\([^;]*fbLog\s*,")],
        caps=[("kitty/winfont_fallback.c", r"int\s+level\s*=\s*(WINFB_LOG_\w+)\s*;\s*if\s*\(log_level\s*&&\s*log_level\[0\]\)")],
        words=("kitty/winfont_fallback.c", r'!stricmp\(log_level\s*,\s*"(\w+)"\)\)\s*level\s*=\s*(WINFB_LOG_\w+)\s*;')),
    ("Launcher", "classname"): dict(
        kind="word",
        uses={"ReadParameterDup (kitty/kitty_bridge.c)": 1, "ReadParameterDup (kitty/kitty_launcher.c)": 1},
        pins=[("kitty/kitty_bridge.c", r"if\s*\(buf\[0\]\)\s*cls\s*=\s*buf\s*;"),
              ("kitty/kitty_launcher.c", r"if\(\s*cn\[0\]\s*\)\s*className\s*=\s*cn\s*;")],
        # the literal holds while KiClassName is unset (the class is KiTTY's own)
        caps=[("kitty/kitty_bridge.c", r'const\s+char\s*\*cls\s*=\s*"(\w+)"\s*;'),
              ("kitty/kitty_launcher.c", r'else\s+className\s*=\s*dupstr\(\s*"(\w+)"\s*\)\s*;')]),
    # no single default to compare with
    ("KiTTY", "savemode"): dict(
        kind="skip", reason="default by build and layout",
        caps=[("kitty/kitty_common.c", r"#ifdef\s+MOD_PORTABLE\s+int\s+IniFileFlag\s*=\s*(SAVEMODE_\w+)"),
              ("kitty/kitty_common.c", r"#else\s+int\s+IniFileFlag\s*=\s*(SAVEMODE_\w+)")],
        detail="kitty_portable.exe {0}, kitty.exe {1} (kitty/kitty_common.c). Kageant and the console "
               "tools: the folder layout (kitty_inifile.c inifile_portable_layout)"),
    ("KiTTY", "fileextension"): dict(
        kind="skip", reason="an empty value differs from unset",
        caps=[("kitty/kitty_store.c", r'KI_FILEEXTENSION\s*,\s*is_new\s*\?\s*"([.\w]+)"\s*:\s*""\s*\)')],
        detail='unset: written once, {0} for a new store, "" for an existing one. '
               '"": none (kitty/kitty_store.c kstore_store_endings)'),
    ("KiTTY", "hostkeyextension"): dict(
        kind="skip", reason="an empty value differs from unset",
        caps=[("kitty/kitty_store.c", r'kstore_dir_has_no_file\(\s*hk\s*\)\s*\?\s*"([.\w]+)"\s*:\s*""')],
        detail='unset: written once, {0} for a new store with an empty host-key folder, "" otherwise. '
               '"": none (kitty/kitty_store.c kstore_store_endings)'),
    ("KiTTY", "sessionsuffix"): dict(
        kind="skip", reason="an empty value differs from unset",
        caps=[("kitty/kitty_migrate.c", r'(putty_conf_value)\(pc\s*,\s*KI_SESSIONSUFFIX\)')],
        detail="kitty/kitty_migrate.c: an empty one stops the {0} fallback. "
               "kitty/kitty_store.c: removed at the next start"),
    ("KiTTY", "keysuffix"): dict(
        kind="skip", reason="an empty value differs from unset",
        caps=[("kitty/kitty_store.c", r"readINI\(\s*ini\s*,\s*INIT_SECTION\s*,\s*KI_KEYSUFFIX\s*,\s*(keysuf_buf)")],
        detail="kitty/kitty_store.c: an empty one present stops the putty.conf keysuffix fallback "
               "while kitty.ini cannot be written, else removed at the next start"),
    ("KiTTY", "showforeignsessions"): dict(
        kind="word",
        uses={"ReadParameterN (kitty/kitty_storage.c)": 1, "kitty_inifile_read (kitty/kitty_showforeign_ini.c)": 1},
        # "auto" takes the branch of an unset key: the literal is the default
        caps=[("kitty/kitty_storage.c", r'&&\s*ini\[0\]\)\)\s*&&\s*_stricmp\(ini\s*,\s*"(\w+)"\)\)\s*\{')]),
    ("Agent", "agentlogsink"): dict(
        kind="skip", reason="default by machine",
        caps=[("kitty/kitty_kageant_audit.c",
               r"return\s+kageant_audit_eventlog_exists\(\)\s*\?\s*(KITTY_AUDIT_SINK_\w+\s*\|\s*KITTY_AUDIT_SINK_\w+)\s*:"
               r"\s*(KITTY_AUDIT_SINK_\w+)\s*;")],
        detail="the KiTTY++_Agent event log present: {0}, else {1} (kitty/kitty_kageant_audit.c)"),
    # the example shows a sample value, its text states the default
    ("KiTTY", "kiclassname"): dict(
        kind="skip", reason="a sample value, not the default",
        caps=[("kitty/kitty_startup.c", r"if\(\s*\(strlen\(buffer\)>0\)\s*&&\s*(\(strlen\(buffer\)<128\))")],
        detail="default: unset, the class and hive of KiTTY++ (kitty/kitty_startup.c)"),
    ("Shortcuts", "list"): dict(
        kind="skip", reason="a sample value, not the default",
        caps=[("kitty/kitty_shortcuts.c", r"list\s*=\s*(ShortcutsIniDup)\(\s*KI_SC_LIST\s*\)")],
        detail='default: "", no typed texts ({0}, kitty/kitty_shortcuts.c)'),
    ("FontFallback", "override"): dict(
        kind="skip", reason="a sample value, not the default",
        caps=[("kitty/kitty.c", r"winfb_config_set\([^;]*(fbOvr\s*\?\s*fbOvr\s*:\s*\"\")")],
        detail='default: "", no override (kitty/kitty.c, kitty/kitty_params.c)'),
    ("Agent", "extrapipe"): dict(
        kind="skip", reason="a sample value, not the default",
        caps=[("kitty/kitty_kageant_settings.c", r"return\s+(kageant_setting_str_dup)\(KI_AGENT_EXTRAPIPE")],
        detail='default: "", no extra pipe ({0}, kitty/kitty_kageant_settings.c)'),
    ("Agent", "forwardtarget1"): dict(
        kind="skip", reason="a sample value, not the default",
        detail="numbered key, its name built at run time. Default: none"),
    ("Agent", "startupkey1"): dict(
        kind="skip", reason="a sample value, not the default",
        detail="numbered key written by kageant, its name built at run time. Default: none"),
}


def hand_find(src: CSource, spec: dict):
    """(captures, None) of a HAND_TRACED entry: the groups of every capture
    in order, each with its file:line. (None, reason) when a pin or a
    capture no longer matches the code."""
    for rel, pat in spec.get("pins", []):
        t = src.text.get(ROOT / rel)
        if t is None or not re.search(pat, t, re.S):
            return None, f"{rel}: the traced code changed"
    vals = []
    for c in spec.get("caps", []):
        rel, pat, want = c[0], c[1], (c[2] if len(c) > 2 else None)
        t = src.text.get(ROOT / rel)
        ms = list(re.finditer(pat, t, re.S)) if t is not None else []
        if not ms or (want is not None and len(ms) != want):
            return None, f"{rel}: the traced code changed"
        for m in ms:
            vals.append((tuple(re.sub(r"\s+", " ", g) for g in m.groups()),
                         f"{rel}:{line_of(t, m.start())}"))
    return vals, None


def resolve_hand(section: str, key: str, spec: dict, src: CSource) -> dict:
    """A HAND_TRACED key: its default from the code, or the reason it is not
    compared."""
    if "uses" in spec:
        got: dict[str, int] = {}
        for u in unmodelled_uses(src, key, []):
            u = re.sub(r":\d+\)$", ")", u)
            got[u] = got.get(u, 0) + 1
        if got != spec["uses"]:
            diff = sorted(u for u in set(got) | set(spec["uses"])
                          if got.get(u, 0) != spec["uses"].get(u, 0))
            return {"reason": "traced by hand, the uses changed", "detail": ", ".join(diff[:2])}
    vals, why = hand_find(src, spec)
    if vals is None:
        rel, what = why.split(": ", 1)
        return {"reason": "traced by hand, " + what, "detail": rel}
    kind = spec["kind"]
    if kind == "skip":
        flat = [g for groups, _ in vals for g in groups]
        return {"reason": spec["reason"], "detail": spec["detail"].format(*flat)}
    where = "; ".join(w for _, w in vals) or "; ".join(
        f"{rel}:{line_of(src.text[ROOT / rel], re.search(pat, src.text[ROOT / rel], re.S).start())}"
        for rel, pat in spec.get("pins", []))
    if kind == "not":
        sets = {frozenset(g.lower() for g in groups) for groups, _ in vals}
    elif kind == "empty":
        sets = {""}
    else:
        sets = {groups[0] for groups, _ in vals}
    if len(sets) != 1:
        return {"reason": "read sites with differing defaults",
                "detail": "; ".join(f"{'/'.join(g)} at {w}" for g, w in vals)}
    dflt = next(iter(sets))
    if kind == "not":
        value = "not " + "/".join(sorted(dflt))
    elif kind == "empty":
        value = '""'
    else:
        dflt = int(dflt) if kind == "int" else dflt
        value = str(dflt)
    r = {"hand": kind, "dflt": dflt, "value": value, "source": where, "how": "hand-traced"}
    if kind == "map":
        rel, pat = spec["words"]
        words = {w.lower(): sym for w, sym in re.findall(pat, src.text.get(ROOT / rel, ""))}
        if not words:
            return {"reason": "traced by hand, the traced code changed", "detail": rel}
        mine = [w for w, sym in words.items() if sym == dflt]
        r.update(words=words, value=mine[0] if mine else "a word but " + "/".join(sorted(words)))
    return r


def hand_matches(r: dict, shown: str) -> bool:
    v = shown.strip()
    kind = r["hand"]
    if kind == "empty":
        return v == ""
    if kind == "not":
        return v.lower() not in r["dflt"]
    if v == "":
        return True                     # unset: the default
    if kind == "int":
        return re.fullmatch(r"-?\d+", v) is not None and int(v) == r["dflt"]
    if kind == "word":
        return v.lower() == r["dflt"].lower()
    return r["words"].get(v.lower(), r["dflt"]) == r["dflt"]


def resolve_sites(section: str, key: str, src: CSource, eiu: set[str]) -> dict:
    """A key outside both tables: every read site resolved, the defaults
    agree. `empty_ok`: every site reads an empty value as unset."""
    spec = HAND_TRACED.get((section, key.lower()))
    if spec is not None:
        return resolve_hand(section, key, spec, src)
    sites = read_sites(src, section, key)
    if not sites:
        toks = key_tokens(src, key)
        near = sorted(v for v in src.macros.values()
                      if v.lower() != key.lower() and v.lower().startswith(key.lower())
                      and re.fullmatch(r"\d+", v[len(key):]))
        if near:
            return {"reason": "no reader of this key", "detail": "the source reads " + ", ".join(near)}
        if not toks and re.search(r"\d$", key):
            return {"reason": "numbered key, its name built at run time: no default"}
        uses = other_uses(src, key)
        return {"reason": "no read site through a known reader",
                "detail": ", ".join(uses[:2]) if uses else ""}
    empty_ok = all(s["reader"] in eiu for s in sites)
    hidden = unmodelled_uses(src, key, sites)
    if hidden:
        return {"reason": "a use outside the modelled readers",
                "detail": ", ".join(hidden[:2]) + (f" (+{len(hidden) - 2})" if len(hidden) > 2 else "")}
    res = []
    for s in sites:
        r = s["reader"]
        if r in ("kitty_inifile_read",) and section == "Agent":
            res.append(resolve_agent_hand(s, src))
        elif r.startswith("kageant_") and r not in ("kageant_setting_str_dup", "kageant_ini_read_dup"):
            res.append(resolve_agent_helper(s, src))
        elif r in ("ReadParameterN", "ReadParameterDup", "kitty_console_global_read"):
            res.append(resolve_param_site(s, src))
        else:
            res.append({"reason": f"{r} site: the caller's default not traced",
                        "detail": s["where"]})
    bad = [r for r in res if "reason" in r]
    if bad:
        out = dict(bad[0])
        if len(sites) > 1:
            out["detail"] = (out.get("detail", "") + f", {len(sites)} read sites").lstrip(", ")
        out["empty_ok"] = empty_ok
        return out
    if len({(r["kind"], str(r["dflt"])) for r in res}) != 1:
        return {"reason": "read sites with differing defaults", "empty_ok": empty_ok,
                "detail": "; ".join(f"{spell_of(r)} at {r['where']}" for r in res)}
    first = res[0]
    return {"sites": res, "value": spell_of(first), "empty_ok": empty_ok,
            "source": "; ".join(r["where"] for r in res),
            "how": "agent reader" if section == "Agent" else "reader"}


def sites_match(r: dict, shown: str) -> bool:
    for res in r["sites"]:
        v = word_value(res, shown)
        if v is None or v != res["dflt"]:
            return False
    return True


def sc_parser(src: CSource):
    """DefineShortcuts and InitShortcuts of kitty_shortcuts.c, as data:
    ({"{ALT}": "ALTKEY", ...}, [("{F12}", "VK_F12"), ...]) or a reason. The
    shape the mirror below relies on is checked here."""
    t = src.text.get(SC_FILE)
    if t is None:
        return "kitty/kitty_shortcuts.c missing"
    fb = [(b, e) for n, _, b, e in src.functions(SC_FILE) if n == "DefineShortcuts"]
    if len(fb) != 1:
        return "DefineShortcuts not found once"
    body = t[fb[0][0]:fb[0][1]]
    mods = dict(re.findall(r'strstr\s*\(\s*pst\s*,\s*"(\{\w+\})"\s*\)\s*==\s*pst\s*\)\s*\{\s*key\s*\+=\s*(\w+)', body))
    names = re.findall(r'strstr\s*\(\s*pst\s*,\s*"(\{\w+\})"\s*\)\s*==\s*pst\s*\)\s*\{\s*key\s*=\s*key\s*\+\s*(\w+)', body)
    need = (r"if\s*\(\s*strlen\s*\(\s*buf\s*\)\s*==\s*0\s*\)\s*return\s+0\s*;",
            r"else\s+if\s*\(\s*pst\s*\[\s*0\s*\]\s*==\s*'\{'\s*\)\s*\{\s*key\s*=\s*0\s*;\s*\}",
            r"else\s*\{\s*key\s*=\s*key\s*\+\s*toupper\s*\(\s*pst\s*\[\s*0\s*\]\s*\)\s*;\s*\}",
            r"if\s*\(\s*key\s*==\s*0\s*\)\s*\{\s*key\s*=\s*-1\s*;\s*\}")
    if not mods or not names or not all(re.search(n, body) for n in need):
        return "DefineShortcuts not in the form the mirror reads"
    if set(mods.values()) - set(SC_MODS):
        return "DefineShortcuts has a modifier the mirror does not know"
    if not re.search(r"if\s*\(\s*!\s*readINI\s*\([^;]*?sc_actions\s*\[\s*i\s*\]\s*\.\s*key[^;]*?\)\s*\|\|"
                     r"\s*\(\s*\(\s*\*\s*slot\s*=\s*DefineShortcuts\s*\(\s*buffer\s*\)\s*\)\s*<\s*0\s*\)\s*\)"
                     r"\s*\*\s*slot\s*=\s*sc_actions\s*\[\s*i\s*\]\s*\.\s*dflt\s*;", t):
        return "InitShortcuts does not read `readINI || DefineShortcuts < 0 -> dflt`"
    return mods, names


def sc_parse(text: str, mods: dict, names: list):
    """DefineShortcuts mirrored on symbols: "none" (0, no key), "reject" (-1:
    InitShortcuts keeps the default) or (modifiers, key)."""
    if text == "":
        return "none"
    pst, got = text, []
    while True:
        hit = next((tok for tok in mods if pst.startswith(tok)), None)
        if hit is None:
            break
        got.append(mods[hit])
        pst = pst[len(hit):]
    base = next((vk for tok, vk in names if pst.startswith(tok)), None)
    if base is None:
        if pst.startswith("{"):
            return "reject"
        base = f"'{pst[0].upper()}'" if pst else None
    if not got and base is None:
        return "reject"
    return tuple(sorted(got)), base


def sc_dflt(expr: str):
    e = re.sub(r"\s+", "", expr)
    if e == "0":
        return "none"
    parts = e.split("+")
    got = sorted(p for p in parts if p in SC_MODS)
    rest = [p for p in parts if p not in SC_MODS]
    if len(rest) != 1 or not re.fullmatch(r"VK_\w+|'.'", rest[0]):
        return None
    base = rest[0] if rest[0].startswith("VK_") else rest[0].upper()
    return tuple(got), base


def sc_spell(v, mods: dict, names: list, reverse: bool = False) -> str:
    """The ini spelling of a parsed shortcut ({CONTROL}{SHIFT}{F2})."""
    if v == "none":
        return ""
    inv = {}
    for tok, sym in mods.items():
        inv.setdefault(sym, tok)
    ms = [inv[m] for m in SC_MODS if m in v[0]]
    if reverse:
        ms.reverse()
    if v[1] is None:
        b = ""
    elif v[1].startswith("'"):
        b = v[1][1]
    else:
        b = next((tok for tok, vk in names if vk == v[1]), None)
        if b is None:
            return None
    return "".join(ms) + b


def sc_rows(src: CSource) -> list[dict]:
    """sc_actions[] rows: key, dflt, line, the #ifdef around it."""
    t = src.text.get(SC_FILE, "")
    m = re.search(r"\bsc_actions\s*\[\s*\]\s*=\s*\{", t)
    if not m:
        return []
    close = re.compile(r"\}\s*;").search(t, m.end())
    end = close.start() if close else len(t)
    rows, cond = [], None
    for line_m in re.finditer(r"[^\n]*", t[m.end():end]):
        ln = line_m.group(0)
        c = re.match(r"\s*#\s*ifdef\s+(\w+)", ln)
        if c:
            cond = c.group(1)
        elif re.match(r"\s*#\s*endif", ln):
            cond = None
        r = re.match(r"\s*SC_ACT\s*\((.*)\)\s*,?\s*$", ln)
        if r:
            f = split_top(r.group(1))
            rows.append(dict(key=src.macros.get(f[1], f[1].strip('"')), dflt=f[2], cond=cond,
                             line=line_of(t, m.end() + line_m.start())))
    return rows


def example_values(lines: list[str]) -> list[tuple[str, str, str, int]]:
    """(section, key, value, line) of every `;key=value` against the margin."""
    out, section = [], None
    for n, line in enumerate(lines, 1):
        m = re.match(r"\s*\[([^\]]+)\]", line)
        if m:
            section = m.group(1)
            continue
        m = re.match(r";([A-Za-z0-9_.-]+)\s*=(.*)$", line)
        if m and section in SECTIONS:
            out.append((section, m.group(1), m.group(2).strip(), n))
    return out


def default_table(src: CSource, lines: list[str] | None = None):
    """(section, key.lower()) -> resolver entry: kset rows first, then
    ini_params[], the [Shortcuts] actions, then the read sites of every other
    key the example lines show."""
    choices = kset_choice_tables(src)
    eiu = empty_is_unset(src)
    table: dict[tuple[str, str], dict] = {}
    for row in kset_rows(src):
        r = resolve_kset(row, src, choices)
        r.update(row=row, table="kset")
        table[(row["section"], row["key"].lower())] = r
    for row in inip_rows(src):
        k = (row["section"], row["key"].lower())
        if k in table:
            continue
        r = resolve_inip(row, src)
        r.update(row=row, table="inip")
        table[k] = r
    sc = sc_parser(src)
    for row in sc_rows(src):
        k = ("Shortcuts", row["key"].lower())
        if k in table:
            continue
        here = f"{SC_FILE.relative_to(ROOT).as_posix()}:{row['line']}"
        if isinstance(sc, str):
            r = {"reason": sc}
        else:
            d = sc_dflt(row["dflt"])
            spell = sc_spell(d, *sc) if d is not None else None
            if d is None or spell is None:
                r = {"reason": "sc_actions default not a modifier+key sum", "detail": here}
            else:
                r = {"sc": d, "value": spell, "how": "shortcuts", "cond": row["cond"],
                     "source": f"sc_actions {row['dflt']} ({here})"}
        r.update(table="sc", parser=sc)
        table[k] = r
    for section, key, _, _ in example_values(lines or []):
        k = (section, key.lower())
        if k in table:
            continue
        r = resolve_sites(section, key, src, eiu)
        r.update(table="site")
        table[k] = r
    # a text key of kset_keys[] whose readers all read an empty value as unset
    for (section, key), r in table.items():
        if r["table"] == "kset" and "reason" in r:
            sites = read_sites(src, section, r["row"]["key"])
            r["empty_ok"] = (bool(sites) and all(s["reader"] in eiu for s in sites)
                             and not unmodelled_uses(src, r["row"]["key"], sites, r["row"]))
    return table


def sc_matches(r: dict, shown: str) -> bool:
    v = sc_parse(shown.strip(), *r["parser"])
    return v != "reject" and v == r["sc"]


def check_defaults(lines: list[str], table: dict, src: CSource, hows: dict | None = None):
    """Check 8: (mismatches, not_checked). Both lists of printable strings
    keyed for the self-test as (section, key, text). hows: counts of the
    compared values by resolver."""
    bad, skipped = [], []
    ex = EXAMPLE.relative_to(ROOT).as_posix()
    for section, key, shown, n in example_values(lines):
        r = table.get((section, key.lower()))
        if r is None:
            skipped.append((section, key, "not in kset_keys[] or ini_params[]", ""))
            continue
        how = r.get("how")
        if "reason" in r:
            if r.get("empty_ok") and shown == "":
                how = "empty = unset"            # every reader reads it as no value
            elif r["table"] == "inip" and inip_ignored(r["row"], shown):
                how = "ini_params ignored word"  # load_ini_params() keeps the default
            else:
                skipped.append((section, key, r["reason"], r.get("detail", "")))
                continue
            ok, want = True, ""
        elif r["table"] == "kset":
            ok = kset_matches(r, r["row"]["kind"], shown)
            want = r["value"]
        elif r["table"] == "inip":
            ok = inip_matches(r, r["row"], shown, src)
            want = inip_word(r, r["row"], src)
        elif r["table"] == "sc":
            ok = sc_matches(r, shown)
            want = r["value"] or '"" (no key)'
        elif "hand" in r:
            ok = hand_matches(r, shown)
            want = r["value"]
        elif shown == "" and r.get("empty_ok"):
            ok, want, how = True, "", "empty = unset"
        else:
            ok = sites_match(r, shown)
            want = r["value"]
        if hows is not None:
            hows[how] = hows.get(how, 0) + 1
        if not ok:
            bad.append((section, key, f"{section} {key}: example {shown or chr(34) * 2} ({ex}:{n}), "
                                      f"program {want} ({r['source']})"))
    return bad, skipped


def defaults_self_test(lines: list[str], table: dict, src: CSource) -> list[str]:
    """Plant a wrong bool, int and choice value in a copy of the example,
    each must be caught. Plant a correct one in another spelling, it must
    pass."""
    failed = []
    vals = example_values(lines)
    picks = {}
    for section, key, shown, n in vals:
        r = table.get((section, key.lower()))
        if not r or "value" not in r or r["table"] != "kset":
            continue
        kind = r["row"]["kind"]
        if kind in ("KSET_BOOL", "KSET_INT", "KSET_CHOICE") and kind not in picks:
            picks[kind] = (section, key, n, r)
    for kind in ("KSET_BOOL", "KSET_INT", "KSET_CHOICE"):
        if kind not in picks:
            failed.append(f"no {kind} key in the example to plant")
            continue
        section, key, n, r = picks[kind]
        if kind == "KSET_BOOL":
            wrong = "no" if r["value"] == "yes" else "yes"
        elif kind == "KSET_INT":
            wrong = str(r["num"] + 1)
        else:
            tab = kset_choice_tables(src)[r["row"]["choices"].strip()]
            wrong = next(s for s, _ in tab if s.lower() != r["value"].lower())
        for planted, expect_bad in ((wrong, True), (r["value"].upper(), False)):
            copy = list(lines)
            copy[n - 1] = f";{key}={planted}"
            bad, _ = check_defaults(copy, table, src)
            caught = any(b[0] == section and b[1] == key for b in bad)
            if caught != expect_bad:
                failed.append(f"[{section}] {key}={planted} "
                              + ("not caught" if expect_bad else "flagged although correct"))
    # The case that made the check: shrinkbitmap=no against a default of on.
    at = [n for s, k, _, n in vals if s == "KiTTY" and k.lower() == "shrinkbitmap"]
    if not at:
        failed.append("[KiTTY] shrinkbitmap not in the example")
    else:
        copy = list(lines)
        copy[at[0] - 1] = ";shrinkbitmap=no"
        if not any(b[1].lower() == "shrinkbitmap" for b in check_defaults(copy, table, src)[0]):
            failed.append("[KiTTY] shrinkbitmap=no not caught")

    def plant(section, key, n, planted, expect_bad):
        copy = list(lines)
        copy[n - 1] = f";{key}={planted}"
        caught = any(b[0] == section and b[1] == key for b in check_defaults(copy, table, src)[0])
        if caught != expect_bad:
            failed.append(f"[{section}] {key}={planted} "
                          + ("not caught" if expect_bad else "flagged although correct"))

    # [Shortcuts]: an action with two modifiers and no #ifdef around it.
    # Wrong: no key, one modifier more or less. Right: the modifiers in the
    # other order.
    sc = [(s, k, n, table[(s, k.lower())]) for s, k, _, n in vals
          if s == "Shortcuts" and table.get((s, k.lower()), {}).get("sc") not in (None, "none")
          and not table[(s, k.lower())].get("cond")]
    sc.sort(key=lambda x: -len(x[3]["sc"][0]))
    if not sc:
        failed.append("no [Shortcuts] action with a default key in the example to plant")
    else:
        section, key, n, r = sc[0]
        mods, names = r["parser"]
        d = r["sc"]
        other = (tuple(m for m in d[0] if m != "WINKEY") if "WINKEY" in d[0]
                 else tuple(sorted(d[0] + ("WINKEY",))))
        plant(section, key, n, "", True)
        plant(section, key, n, sc_spell((other, d[1]), mods, names), True)
        plant(section, key, n, sc_spell(d, mods, names, reverse=True), False)
    # [Agent]: a hand-written word reader, a helper switch, a helper number.
    ag = {}
    for s, k, _, n in vals:
        r = table.get((s, k.lower()), {})
        if s == "Agent" and "sites" in r:
            res = r["sites"][0]
            helper = re.match(r"kageant_(?:bool_get|policy_get|policy_get_def|policy_read|int_setting)\(",
                              res["where"]) is not None
            if res["kind"] == "word" and len(set(res["words"].values())) > 1:
                ag.setdefault("helper word" if helper else "word", (s, k, n, r))
            elif res["kind"] == "num" and helper:
                ag.setdefault("helper num", (s, k, n, r))
    for kind in ("word", "helper word", "helper num"):
        if kind not in ag:
            failed.append(f"no [Agent] {kind} key in the example to plant")
            continue
        section, key, n, r = ag[kind]
        res = r["sites"][0]
        if kind != "helper num":
            wrong = next(w for w, v in res["words"].items() if v != res["dflt"])
            right = next(w for w, v in res["words"].items() if v == res["dflt"]).upper()
        else:
            wrong = str(res["dflt"] + 1)
            right = str(res["dflt"])
        plant(section, key, n, wrong, True)
        plant(section, key, n, right, False)
    # HAND_TRACED: a wrong and a right value per kind. A pin that no longer
    # matches drops the key out instead of passing it.
    hd = {}
    for s_, k, _, n in vals:
        r = table.get((s_, k.lower()), {})
        if "hand" in r:
            hd.setdefault(r["hand"], (s_, k, n, r))
    for kind in ("not", "int", "map", "word", "empty"):
        if kind not in hd:
            failed.append(f"no hand-traced {kind} key in the example to plant")
            continue
        section, key, n, r = hd[kind]
        if kind == "not":
            wrong, right = sorted(r["dflt"])[0], "SOMETHING"
        elif kind == "int":
            wrong, right = str(r["dflt"] + 1), "0" + str(r["dflt"])
        elif kind == "map":
            wrong = next(w for w, sym in r["words"].items() if sym != r["dflt"])
            right = next((w for w, sym in r["words"].items() if sym == r["dflt"]), "nosuchword").upper()
        elif kind == "word":
            wrong, right = r["dflt"] + "X", r["dflt"].upper()
        else:
            wrong, right = "x", ""
        plant(section, key, n, wrong, True)
        plant(section, key, n, right, False)
        spec = HAND_TRACED[(section, key.lower())]
        broken = dict(spec, pins=list(spec.get("pins", [])) + [(spec.get("caps", spec.get("pins"))[0][0], r"(?!)")])
        if "reason" not in resolve_hand(section, key, broken, src):
            failed.append(f"[{section}] {key}: a changed pin not dropped out")
        if "uses" in spec and "reason" not in resolve_hand(section, key, dict(spec, uses={}), src):
            failed.append(f"[{section}] {key}: a changed use not dropped out")
    return failed


def main(verbose: bool = False) -> int:

    for path in (EXAMPLE, TEMPLATE):
        if not path.exists():
            print(f"missing {path}", file=sys.stderr)
            return 2

    documented = documented_options()
    template = template_options()
    source = source_options()
    failed = False

    # 1. the example file must mention every option the source reads.
    missing = sorted(source - documented - ALLOW_UNDOCUMENTED)
    if missing:
        failed = True
        print(f"{EXAMPLE.relative_to(ROOT)} is missing documented options:", file=sys.stderr)
        for section, key in missing:
            print(f"  [{section}] {key}", file=sys.stderr)

    # 2. the compiled-in template must not write a key nothing reads. A key
    #    here that the source never asks for is dead on arrival: whatever the
    #    user sets under it is silently ignored.
    unread = sorted(template - source - ALLOW_TEMPLATE_UNREAD)
    if unread:
        failed = True
        print(f"{TEMPLATE.relative_to(ROOT)} writes keys that no source reads "
              f"(misspelt, or the feature is gone):", file=sys.stderr)
        for section, key in unread:
            print(f"  [{section}] {key}", file=sys.stderr)

    # 3. the compiled-in template must mention every option the source reads.
    #    It is generated from the sample, so a failure here means the sample
    #    gained a key and nobody re-ran tools/gen-kitty-ini-template.py.
    behind = sorted(source - template - ALLOW_UNDOCUMENTED)
    if behind:
        failed = True
        print(f"{TEMPLATE.relative_to(ROOT)} never mentions "
              f"{len(behind)} option(s) the source reads "
              f"(re-run tools/gen-kitty-ini-template.py):", file=sys.stderr)
        for section, key in behind:
            print(f"  [{section}] {key}", file=sys.stderr)

    # 4. a key that turns nothing. See the caveat at the top of this file.
    dead = unread_knobs()
    dead = [d for d in dead if (SECTIONS and d[0] not in ALLOW_DEAD_KNOBS)]
    if dead:
        failed = True
        print("ini keys whose value nothing reads (a knob that turns nothing):",
              file=sys.stderr)
        for key, var in dead:
            print(f"  {key}  ->  {var}", file=sys.stderr)

    # 5 + 6. documentation of the KEYS THEMSELVES. Only new keys are judged:
    # everything already undocumented when the checks were added is listed in
    # tools/kitty-ini-doc-baseline.txt, which may only shrink.
    baseline = doc_baseline()
    rows = section_rows()
    prose = prose_text()

    row_missing = sorted(
        (s, k) for (s, k) in documented
        if s in rows and k.lower() not in rows[s] and (s, k) not in baseline["row"])
    if row_missing:
        failed = True
        print(f"{GUIDE.relative_to(ROOT)}: the 'Sections at a glance' row for "
              f"these sections does not name {len(row_missing)} new key(s):",
              file=sys.stderr)
        for section, key in row_missing:
            print(f"  [{section}] {key}", file=sys.stderr)
        print("  -> name it in that row, or (only for a key that predates this "
              "check) add it to tools/kitty-ini-doc-baseline.txt", file=sys.stderr)

    text_missing = sorted(
        (s, k) for (s, k) in documented
        if k.lower() not in prose and (s, k) not in baseline["text"])
    if text_missing:
        failed = True
        print(f"{len(text_missing)} new key(s) appear in NEITHER "
              f"{GUIDE.relative_to(ROOT)} NOR {FEATURES.relative_to(ROOT)} - a "
              f"knob nobody describes in prose:", file=sys.stderr)
        for section, key in text_missing:
            print(f"  [{section}] {key}", file=sys.stderr)
        print("  -> describe it where it belongs (the guide for how the file "
              "works, FEATURES.md for what the feature does)", file=sys.stderr)

    # 7. every key of the last release is still a key of the example.
    st = keys_self_test()
    if st:
        failed = True
        print("check 7's self-test failed for: " + ", ".join(st), file=sys.stderr)
    base = read_keys_baseline()
    if base[0] is None:
        failed = True
        print(f"{KEYS_BASELINE.relative_to(ROOT)} is missing or names no release "
              "(python3 tools/check-kitty-ini-example.py --write-baseline <release>)",
              file=sys.stderr)
    else:
        gone = keys_gone(base, documented, RETIRED_KEYS)
        if gone:
            failed = True
            print(f"{EXAMPLE.relative_to(ROOT)} no longer has {len(gone)} key(s) of "
                  f"release {base[0]} - an existing kitty.ini setting them is ignored "
                  "without a word:", file=sys.stderr)
            for section, key in gone:
                print(f"  [{section}] {key}", file=sys.stderr)
            print("  -> keep the key, or list it in RETIRED_KEYS with its reason "
                  "(and name it in the CHANGELOG)", file=sys.stderr)

    # 8. every commented `;key=value` shows the built-in default.
    src = CSource()
    ex_lines = read_text(EXAMPLE).splitlines()
    table = default_table(src, ex_lines)
    st = defaults_self_test(ex_lines, table, src)
    if st:
        failed = True
        print("check 8's self-test failed for:", file=sys.stderr)
        for s in st:
            print(f"  {s}", file=sys.stderr)
    hows: dict[str, int] = {}
    wrong, skipped = check_defaults(ex_lines, table, src, hows)
    checked = len(example_values(ex_lines)) - len(skipped)
    if wrong:
        failed = True
        print(f"{EXAMPLE.relative_to(ROOT)} shows {len(wrong)} value(s) that are not "
              "the built-in default:", file=sys.stderr)
        for _, _, text in wrong:
            print(f"  {text}", file=sys.stderr)
        print("  -> show the default in the example, or change the default in "
              "the source", file=sys.stderr)
    print(f"check 8: self-test {'FAILED' if st else 'ok'}. {checked} value(s) "
          "compared, by "
          + ", ".join(f"{k} {v}" for k, v in sorted(hows.items())) + ".")
    by: dict[str, list[str]] = {}
    for section, key, why, detail in skipped:
        by.setdefault(why, []).append(f"[{section}] {key}" + (f" ({detail})" if detail else ""))
    print(f"check 8: NOT CHECKED {len(skipped)} value(s)"
          + ("" if verbose else ", -v lists the keys") + ":")
    for why, keys in sorted(by.items(), key=lambda x: (-len(x[1]), x[0])):
        print(f"  {len(keys):4d}  {why}" + (f": {' '.join(keys)}" if verbose else ""))

    if failed:
        return 1


    print(f"OK: {EXAMPLE.relative_to(ROOT)} documents {len(documented)} options; "
          f"{TEMPLATE.relative_to(ROOT)} writes {len(template)}; "
          f"source scan found {len(source)} literal global ini reads.")
    return 0


if __name__ == "__main__":
    a = sys.argv[1:]
    if "--write-baseline" in a:
        i = a.index("--write-baseline")
        if i + 1 >= len(a):
            raise SystemExit("check-kitty-ini-example: --write-baseline <release> "
                             "[--example <kitty.ini.example>]")
        ex = Path(a[a.index("--example") + 1]) if "--example" in a else EXAMPLE
        raise SystemExit(write_keys_baseline(a[i + 1], ex))
    raise SystemExit(main(verbose="-v" in sys.argv or "--verbose" in sys.argv))
