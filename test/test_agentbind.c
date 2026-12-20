/*
 * test_agentbind - regression tests for kitty/kitty_agentbind.c: the
 * session-bind@openssh.com message byte for byte (a login and a forwarded
 * connection, the sizing call, a buffer too small), the agent's answer
 * (SUCCESS binds, FAILURE, EXTENSION_FAILURE, a short or inconsistent
 * answer and none do not), and the skipping of that answer in front of a
 * forwarded agent stream (in one piece, byte by byte, with the stream's
 * own data behind it, a bad length, two answers in a row). kageant's own
 * extensions (docs/PROTOCOL-AGENT-KAPPER.md): session-bind-host-v00 and
 * withheld-keys-v00 byte for byte, the count read from the answer only
 * when it is SUCCESS + one uint32, and the line shown for it;
 * withheld-keys-v01 byte for byte, kageant's answer byte for byte, the
 * answer read only at its exact length (a path over 4096 bytes refused,
 * control characters of the path as '?'), FAILURE read as no answer (the
 * fallback to v00), the known_hosts line;
 * key-state-v00 byte for byte (one key, every key), the flags of the key
 * read from a well-formed EXTENSION_RESPONSE only, FAILURE read as an
 * agent without it (the fallback to list-extended).
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../kitty/kitty_agentbind.h"
#include "../kitty/kitty_text.h"   /* KT_AGENT_MSG_KH_DAMAGED_FMT */

static int failures = 0;

static void expect(const char *what, bool got, bool want)
{
    if (got != want) {
        printf("FAIL [%s]: got %d, want %d\n", what, (int)got, (int)want);
        failures++;
    }
}

static void expect_size(const char *what, size_t got, size_t want)
{
    if (got != want) {
        printf("FAIL [%s]: got %u, want %u\n", what, (unsigned)got,
               (unsigned)want);
        failures++;
    }
}

static void expect_bytes(const char *what, const unsigned char *got,
                         const unsigned char *want, size_t len)
{
    if (memcmp(got, want, len)) {
        printf("FAIL [%s]: bytes differ\n", what);
        failures++;
    }
}

int main(void)
{
    static const unsigned char hk[] = { 0x00, 0x00, 0x00, 0x0b, 's', 's', 'h',
                                        '-', 'e', 'd', '2', '5', '5', '1', '9' };
    static const unsigned char sid[] = { 0x11, 0x22, 0x33 };
    static const unsigned char sig[] = { 0xa1, 0xb2 };
    /* 27, "session-bind@openssh.com", hk, sid, sig, bool */
    static const unsigned char want_login[] = {
        27,
        0, 0, 0, 24, 's', 'e', 's', 's', 'i', 'o', 'n', '-', 'b', 'i', 'n',
        'd', '@', 'o', 'p', 'e', 'n', 's', 's', 'h', '.', 'c', 'o', 'm',
        0, 0, 0, 15, 0x00, 0x00, 0x00, 0x0b, 's', 's', 'h', '-', 'e', 'd',
        '2', '5', '5', '1', '9',
        0, 0, 0, 3, 0x11, 0x22, 0x33,
        0, 0, 0, 2, 0xa1, 0xb2,
        0 };
    unsigned char buf[128];
    size_t n;

    /* the message */
    n = kitty_agentbind_encode(NULL, 0, hk, sizeof(hk), sid, sizeof(sid),
                               sig, sizeof(sig), false);
    expect_size("sizing call: the body's length", n, sizeof(want_login));
    memset(buf, 0xee, sizeof(buf));
    n = kitty_agentbind_encode(buf, 10, hk, sizeof(hk), sid, sizeof(sid),
                               sig, sizeof(sig), false);
    expect_size("buffer too small: the length needed", n, sizeof(want_login));
    expect("buffer too small: nothing written", buf[0] == 0xee, true);
    n = kitty_agentbind_encode(buf, sizeof(buf), hk, sizeof(hk), sid,
                               sizeof(sid), sig, sizeof(sig), false);
    expect_size("a login: its length", n, sizeof(want_login));
    expect_bytes("a login: byte for byte", buf, want_login,
                 sizeof(want_login));
    n = kitty_agentbind_encode(buf, sizeof(buf), hk, sizeof(hk), sid,
                               sizeof(sid), sig, sizeof(sig), true);
    expect_bytes("forwarding: the same up to the bool", buf, want_login,
                 sizeof(want_login) - 1);
    expect("forwarding: is_forwarding 1", buf[n - 1] == 1, true);
    n = kitty_agentbind_encode(buf, sizeof(buf), hk, sizeof(hk), sid, 0,
                               sig, 0, false);
    expect_size("empty strings are written as empty strings", n,
                sizeof(want_login) - sizeof(sid) - sizeof(sig));

    /* the answer */
    {
        static const unsigned char ok[] = { 0, 0, 0, 1, 6 };
        static const unsigned char fail[] = { 0, 0, 0, 1, 5 };
        static const unsigned char extfail[] = { 0, 0, 0, 1, 28 };
        static const unsigned char longer[] = { 0, 0, 0, 2, 6, 0 };
        static const unsigned char wronglen[] = { 0, 0, 0, 5, 6 };
        expect("SUCCESS binds", kitty_agentbind_reply_bound(ok, 5), true);
        expect("FAILURE (5) does not",
               kitty_agentbind_reply_bound(fail, 5), false);
        expect("EXTENSION_FAILURE (28) does not",
               kitty_agentbind_reply_bound(extfail, 5), false);
        expect("its type is read",
               kitty_agentbind_reply_type(extfail, 5) == 28, true);
        expect("a SUCCESS with a body still binds",
               kitty_agentbind_reply_bound(longer, 6), true);
        expect("a length field that does not fit: no",
               kitty_agentbind_reply_bound(wronglen, 5), false);
        expect("a length field that does not fit: no type",
               kitty_agentbind_reply_type(wronglen, 5) == -1, true);
        expect("a short answer: no", kitty_agentbind_reply_bound(ok, 4),
               false);
        expect("no answer: no", kitty_agentbind_reply_bound(NULL, 0), false);
        expect("no answer: no type",
               kitty_agentbind_reply_type(NULL, 0) == -1, true);
    }

    /* skipping the answer in front of a forwarded stream */
    {
        static const unsigned char stream[] = { 0, 0, 0, 1, 6,
                                                0, 0, 0, 1, 12 };
        struct kitty_agentbind_skip st;
        size_t used, i, total;

        memset(&st, 0, sizeof(st));
        used = kitty_agentbind_skip(&st, stream, sizeof(stream));
        expect_size("one piece: the answer's 5 bytes are taken", used, 5);
        expect("one piece: done", st.done, true);
        expect_size("done: nothing more is taken",
                    kitty_agentbind_skip(&st, stream, sizeof(stream)), 0);

        memset(&st, 0, sizeof(st));
        total = 0;
        for (i = 0; i < 5; i++) {
            used = kitty_agentbind_skip(&st, stream + i, 1);
            total += used;
            expect("byte by byte: done only at the last byte", st.done,
                   i == 4);
        }
        expect_size("byte by byte: 5 bytes taken", total, 5);

        memset(&st, 0, sizeof(st));
        used = kitty_agentbind_skip(&st, stream, 3);
        expect_size("a split length field: 3 taken", used, 3);
        used = kitty_agentbind_skip(&st, stream + 3, sizeof(stream) - 3);
        expect_size("the rest of the answer: 2 taken", used, 2);
        expect("a split length field: done", st.done, true);

        {
            static const unsigned char longans[] = { 0, 0, 0, 4, 29, 'x',
                                                     'y', 'z' };
            memset(&st, 0, sizeof(st));
            used = kitty_agentbind_skip(&st, longans, 6);
            expect_size("a longer answer, first part: all taken", used, 6);
            expect("a longer answer, first part: not done", st.done, false);
            used = kitty_agentbind_skip(&st, longans + 6, 2);
            expect_size("a longer answer, last part: 2 taken", used, 2);
            expect("a longer answer: done", st.done, true);
        }
        {
            static const unsigned char zero[] = { 0, 0, 0, 0, 6 };
            static const unsigned char huge[] = { 0, 0x10, 0, 0, 6 };
            memset(&st, 0, sizeof(st));
            used = kitty_agentbind_skip(&st, zero, sizeof(zero));
            expect("a zero length is bad", st.bad, true);
            expect_size("a zero length: the length field taken", used, 4);
            memset(&st, 0, sizeof(st));
            (void)kitty_agentbind_skip(&st, huge, sizeof(huge));
            expect("a length above the agent maximum is bad", st.bad, true);
            expect_size("bad: nothing more is taken",
                        kitty_agentbind_skip(&st, huge, sizeof(huge)), 0);
        }
    }

    /* two answers in a row (the bind's and session-bind-host-v00's) */
    {
        static const unsigned char two[] = { 0, 0, 0, 1, 6, 0, 0, 0, 1, 28,
                                             0, 0, 0, 1, 12 };
        struct kitty_agentbind_skip st;
        size_t used, i, total;

        memset(&st, 0, sizeof(st));
        st.more = 1;
        used = kitty_agentbind_skip(&st, two, sizeof(two));
        expect_size("two answers: their 10 bytes are taken", used, 10);
        expect("two answers: done", st.done, true);

        memset(&st, 0, sizeof(st));
        st.more = 1;
        total = 0;
        for (i = 0; i < 10; i++) {
            total += kitty_agentbind_skip(&st, two + i, 1);
            expect("two answers byte by byte: done only at the last byte",
                   st.done, i == 9);
        }
        expect_size("two answers byte by byte: 10 bytes taken", total, 10);
    }

    /* session-bind-host-v00@kapper.net */
    {
        /* 27, "session-bind-host-v00@kapper.net", "web01", uint32 2222 */
        static const unsigned char want_host[] = {
            27,
            0, 0, 0, 32, 's', 'e', 's', 's', 'i', 'o', 'n', '-', 'b', 'i',
            'n', 'd', '-', 'h', 'o', 's', 't', '-', 'v', '0', '0', '@', 'k',
            'a', 'p', 'p', 'e', 'r', '.', 'n', 'e', 't',
            0, 0, 0, 5, 'w', 'e', 'b', '0', '1',
            0, 0, 0x08, 0xae };
        n = kitty_agentbind_host_encode(NULL, 0, "web01", 5, 2222);
        expect_size("host: sizing call", n, sizeof(want_host));
        memset(buf, 0xee, sizeof(buf));
        n = kitty_agentbind_host_encode(buf, 8, "web01", 5, 2222);
        expect("host: buffer too small, nothing written", buf[0] == 0xee,
               true);
        n = kitty_agentbind_host_encode(buf, sizeof(buf), "web01", 5, 2222);
        expect_size("host: its length", n, sizeof(want_host));
        expect_bytes("host: byte for byte", buf, want_host, sizeof(want_host));
    }

    /* withheld-keys-v00@kapper.net */
    {
        static const unsigned char want_wk[] = {
            27,
            0, 0, 0, 28, 'w', 'i', 't', 'h', 'h', 'e', 'l', 'd', '-', 'k',
            'e', 'y', 's', '-', 'v', '0', '0', '@', 'k', 'a', 'p', 'p', 'e',
            'r', '.', 'n', 'e', 't' };
        static const unsigned char ok3[] = { 0, 0, 0, 5, 6, 0, 0, 0, 3 };
        static const unsigned char ok0[] = { 0, 0, 0, 5, 6, 0, 0, 0, 0 };
        static const unsigned char nocount[] = { 0, 0, 0, 1, 6 };
        static const unsigned char longer[] = { 0, 0, 0, 6, 6, 0, 0, 0, 3, 0 };
        static const unsigned char fail[] = { 0, 0, 0, 1, 5 };
        static const unsigned char extfail[] = { 0, 0, 0, 1, 28 };
        static const unsigned char wrongtype[] = { 0, 0, 0, 5, 12, 0, 0, 0, 3 };
        uint32_t c = 77;
        char line[128];

        n = kitty_agentbind_withheld_encode(NULL, 0);
        expect_size("withheld: sizing call", n, sizeof(want_wk));
        n = kitty_agentbind_withheld_encode(buf, sizeof(buf));
        expect_size("withheld: its length", n, sizeof(want_wk));
        expect_bytes("withheld: byte for byte", buf, want_wk, sizeof(want_wk));

        expect("withheld: SUCCESS + 3 is read",
               kitty_agentbind_withheld_reply(ok3, sizeof(ok3), &c) && c == 3,
               true);
        expect("withheld: SUCCESS + 0 is read",
               kitty_agentbind_withheld_reply(ok0, sizeof(ok0), &c) && c == 0,
               true);
        c = 77;
        expect("withheld: SUCCESS without a count is no answer",
               kitty_agentbind_withheld_reply(nocount, sizeof(nocount), &c),
               false);
        expect("withheld: SUCCESS with bytes after the count is no answer",
               kitty_agentbind_withheld_reply(longer, sizeof(longer), &c),
               false);
        expect("withheld: FAILURE (an agent without it) is no answer",
               kitty_agentbind_withheld_reply(fail, sizeof(fail), &c), false);
        expect("withheld: EXTENSION_FAILURE is no answer",
               kitty_agentbind_withheld_reply(extfail, sizeof(extfail), &c),
               false);
        expect("withheld: another type is no answer",
               kitty_agentbind_withheld_reply(wrongtype, sizeof(wrongtype),
                                              &c), false);
        expect("withheld: no reply is no answer",
               kitty_agentbind_withheld_reply(NULL, 0, &c), false);
        expect("withheld: the count is untouched without an answer", c == 77,
               true);

        kitty_agentbind_withheld_text(line, sizeof(line), 1);
        expect("withheld: the line for one key",
               !strcmp(line, "kageant: 1 key restricted to other servers "
                       "was not offered."), true);
        kitty_agentbind_withheld_text(line, sizeof(line), 3);
        expect("withheld: the line for three keys",
               !strcmp(line, "kageant: 3 keys restricted to other servers "
                       "were not offered."), true);
    }

    /* KiTTY: withheld-keys-v01@kapper.net */
    {
        static const unsigned char want_wk1[] = {
            27,
            0, 0, 0, 28, 'w', 'i', 't', 'h', 'h', 'e', 'l', 'd', '-', 'k',
            'e', 'y', 's', '-', 'v', '0', '1', '@', 'k', 'a', 'p', 'p', 'e',
            'r', '.', 'n', 'e', 't' };
        /* SUCCESS, count 2, flags 1, line 7, path "C:\kh" */
        static const unsigned char ans[] = {
            0, 0, 0, 19, 6, 0, 0, 0, 2, 1, 0, 0, 0, 7,
            0, 0, 0, 5, 'C', ':', '\\', 'k', 'h' };
        /* SUCCESS, count 0, flags 0, line 0, empty path */
        static const unsigned char clean[] = {
            0, 0, 0, 14, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        /* a path with ESC and BEL */
        static const unsigned char ctl[] = {
            0, 0, 0, 17, 6, 0, 0, 0, 1, 1, 0, 0, 0, 1,
            0, 0, 0, 3, 'a', 0x1b, 0x07 };
        static const unsigned char v00ans[] = { 0, 0, 0, 5, 6, 0, 0, 0, 3 };
        static const unsigned char fail[] = { 0, 0, 0, 1, 5 };
        unsigned char *big = malloc(18 + 4097);
        uint32_t c = 77, ln = 77;
        unsigned fl = 77;
        const char *pp = NULL;
        size_t pl = 0;
        char path[64], line[160];

        n = kitty_agentbind_withheld1_encode(NULL, 0);
        expect_size("withheld v01: sizing call", n, sizeof(want_wk1));
        n = kitty_agentbind_withheld1_encode(buf, sizeof(buf));
        expect_bytes("withheld v01: byte for byte", buf, want_wk1,
                     sizeof(want_wk1));

        n = kitty_agentbind_withheld1_answer(NULL, 0, 2, 1, 7, "C:\\kh", 5);
        expect_size("withheld v01 answer: sizing call", n, sizeof(ans));
        n = kitty_agentbind_withheld1_answer(buf, sizeof(buf), 2, 1, 7,
                                             "C:\\kh", 5);
        expect_bytes("withheld v01 answer: byte for byte", buf, ans,
                     sizeof(ans));

        expect("withheld v01: the answer is read",
               kitty_agentbind_withheld1_reply(ans, sizeof(ans), &c, &fl, &ln,
                                               &pp, &pl) &&
               c == 2 && fl == 1 && ln == 7 && pl == 5 &&
               !memcmp(pp, "C:\\kh", 5), true);
        expect("withheld v01: a clean answer is read",
               kitty_agentbind_withheld1_reply(clean, sizeof(clean), &c, &fl,
                                               &ln, &pp, &pl) &&
               c == 0 && fl == 0 && ln == 0 && pl == 0, true);
        expect("withheld v01: the path of a control character answer",
               kitty_agentbind_withheld1_reply(ctl, sizeof(ctl), &c, &fl, &ln,
                                               &pp, &pl) && pl == 3, true);
        snprintf(path, sizeof(path), "%.*s", (int)pl, pp);
        kitty_agentbind_path_clean(path);
        expect("withheld v01: control characters of the path as '?'",
               !strcmp(path, "a??"), true);
        expect("withheld v01: one byte short is no answer",
               kitty_agentbind_withheld1_reply(ans, sizeof(ans) - 1, &c, &fl,
                                               &ln, &pp, &pl), false);
        expect("withheld v01: a v00 answer is no answer",
               kitty_agentbind_withheld1_reply(v00ans, sizeof(v00ans), &c,
                                               &fl, &ln, &pp, &pl), false);
        expect("withheld v01: FAILURE (a kageant without v01) is no answer",
               kitty_agentbind_withheld1_reply(fail, sizeof(fail), &c, &fl,
                                               &ln, &pp, &pl), false);
        if (big) {
            memset(big, 'p', 18 + 4097);
            big[0] = 0; big[1] = 0; big[2] = 0x10; big[3] = 0x0f; /* 4111 */
            big[4] = 6;
            big[14] = 0; big[15] = 0; big[16] = 0x10; big[17] = 0x01;
            expect("withheld v01: a path over 4096 bytes is no answer",
                   kitty_agentbind_withheld1_reply(big, 18 + 4097, &c, &fl,
                                                   &ln, &pp, &pl), false);
            big[17] = 0x00;                     /* 4096 */
            big[3] = 0x0e;
            expect("withheld v01: a path of 4096 bytes is read",
                   kitty_agentbind_withheld1_reply(big, 18 + 4096, &c, &fl,
                                                   &ln, &pp, &pl) &&
                   pl == 4096, true);
            free(big);
        }

        snprintf(line, sizeof(line), KT_AGENT_MSG_KH_DAMAGED_FMT, 3UL,
                 "C:\\kh");
        expect("withheld v01: the known_hosts line",
               !strcmp(line, "kageant: known_hosts not used: NUL byte in "
                       "line 3 (C:\\kh)"), true);
    }

    /* key-state-v00@kapper.net */
    {
        static const unsigned char kb[] = { 0xaa, 0xbb, 0xcc };
        static const unsigned char kb2[] = { 0x11, 0x22 };
        static const unsigned char want_one[] = {
            27,
            0, 0, 0, 24, 'k', 'e', 'y', '-', 's', 't', 'a', 't', 'e', '-',
            'v', '0', '0', '@', 'k', 'a', 'p', 'p', 'e', 'r', '.', 'n', 'e',
            't',
            0, 0, 0, 3, 0xaa, 0xbb, 0xcc };
        /* 29, the name, count 2: kb2 flags 0, kb flags 3 */
#define KS_HEAD(len, cnt) 0, 0, 0, (len), 29, \
            0, 0, 0, 24, 'k', 'e', 'y', '-', 's', 't', 'a', 't', 'e', '-', \
            'v', '0', '0', '@', 'k', 'a', 'p', 'p', 'e', 'r', '.', 'n', 'e', \
            't', 0, 0, 0, (cnt)
        static const unsigned char two[] = {
            KS_HEAD(1 + 28 + 4 + 10 + 11, 2),
            0, 0, 0, 2, 0x11, 0x22, 0, 0, 0, 0,
            0, 0, 0, 3, 0xaa, 0xbb, 0xcc, 0, 0, 0, 3 };
        static const unsigned char none[] = { KS_HEAD(1 + 28 + 4, 0) };
        static const unsigned char cut[] = {
            KS_HEAD(1 + 28 + 4 + 9, 1),
            0, 0, 0, 3, 0xaa, 0xbb, 0xcc, 0, 0 };
        static const unsigned char extra[] = {
            KS_HEAD(1 + 28 + 4 + 11 + 1, 1),
            0, 0, 0, 3, 0xaa, 0xbb, 0xcc, 0, 0, 0, 2, 0 };
        static const unsigned char morecount[] = {
            KS_HEAD(1 + 28 + 4 + 11, 2),
            0, 0, 0, 3, 0xaa, 0xbb, 0xcc, 0, 0, 0, 2 };
        static const unsigned char othername[] = {
            0, 0, 0, 1 + 28 + 4, 29,
            0, 0, 0, 24, 'w', 'i', 't', 'h', 'h', 'e', 'l', 'd', '-', 'k',
            'e', 'y', 's', '-', 'v', '0', '0', '@', 'k', 'a', 'p', 'p', 'e',
            'r', 0, 0, 0, 0 };
#undef KS_HEAD
        static const unsigned char fail[] = { 0, 0, 0, 1, 5 };
        static const unsigned char extfail[] = { 0, 0, 0, 1, 28 };
        static const unsigned char success[] = { 0, 0, 0, 5, 6, 0, 0, 0, 0 };
        uint32_t fl = 77;

        n = kitty_agentbind_keystate_encode(NULL, 0, kb, sizeof(kb));
        expect_size("key-state: sizing call", n, sizeof(want_one));
        n = kitty_agentbind_keystate_encode(buf, sizeof(buf), kb, sizeof(kb));
        expect_size("key-state: its length", n, sizeof(want_one));
        expect_bytes("key-state: one key byte for byte", buf, want_one,
                     sizeof(want_one));
        n = kitty_agentbind_keystate_encode(buf, sizeof(buf), NULL, 0);
        expect_size("key-state: every key - the name alone", n,
                    sizeof(want_one) - 7);
        expect_bytes("key-state: every key byte for byte", buf, want_one,
                     sizeof(want_one) - 7);

        expect("key-state: the second entry's flags are read",
               kitty_agentbind_keystate_reply(two, sizeof(two), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_FOUND && fl == 3, true);
        expect("key-state: the first entry's flags are read",
               kitty_agentbind_keystate_reply(two, sizeof(two), kb2,
                                              sizeof(kb2), &fl) ==
               KITTY_KEYSTATE_FOUND && fl == 0, true);
        fl = 77;
        expect("key-state: no entry for the key - absent",
               kitty_agentbind_keystate_reply(none, sizeof(none), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_ABSENT, true);
        expect("key-state: a cut entry is no answer",
               kitty_agentbind_keystate_reply(cut, sizeof(cut), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_BAD, true);
        expect("key-state: a byte after the entries is no answer",
               kitty_agentbind_keystate_reply(extra, sizeof(extra), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_BAD, true);
        expect("key-state: a count above the entries is no answer",
               kitty_agentbind_keystate_reply(morecount, sizeof(morecount),
                                              kb, sizeof(kb), &fl) ==
               KITTY_KEYSTATE_BAD, true);
        expect("key-state: another extension's name is no answer",
               kitty_agentbind_keystate_reply(othername, sizeof(othername),
                                              kb, sizeof(kb), &fl) ==
               KITTY_KEYSTATE_BAD, true);
        expect("key-state: the flags are untouched without an entry",
               fl == 77, true);
        expect("key-state: FAILURE - an agent without it (fall back)",
               kitty_agentbind_keystate_reply(fail, sizeof(fail), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_UNKNOWN, true);
        expect("key-state: EXTENSION_FAILURE is no answer, no fallback",
               kitty_agentbind_keystate_reply(extfail, sizeof(extfail), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_BAD, true);
        expect("key-state: SUCCESS (PuTTY's reply shape) is no answer",
               kitty_agentbind_keystate_reply(success, sizeof(success), kb,
                                              sizeof(kb), &fl) ==
               KITTY_KEYSTATE_BAD, true);
        expect("key-state: no reply is no answer",
               kitty_agentbind_keystate_reply(NULL, 0, kb, sizeof(kb),
                                              &fl) ==
               KITTY_KEYSTATE_BAD, true);
    }

    if (failures) {
        printf("test_agentbind: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_agentbind: all passed\n");
    return 0;
}
