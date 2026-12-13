/*
 * test_progstatus - regression tests for program status reports from the
 * host (OSC 7501) and the shell's prompt marks (OSC 133): the platform-free
 * half in kitty/kitty_progstatus.c.
 *
 * Locks in: the feature-detection query; state is required and an unknown
 * one rejects the report; malformed pairs are skipped and unknown keys
 * ignored; the last repeat wins; every limit discards the report whole; ids
 * are validated; text is base64 UTF-8 without control characters; a report
 * replaces its record; clear removes the record and its subtree; app is
 * inherited; the store cap drops the oldest; the window's summary; a prompt
 * drops working and blocked; OSC 133 A, B, C and D; the one-line notice
 * on a switch (blocked, failed, finished; not working, not a percentage,
 * not while the panel shows, never at 0 seconds) and its text.
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>
#include <string.h>

#include "../kitty/kitty_progstatus.h"

static int failures = 0;

#define CHECK(cond, what) do { \
    if (!(cond)) { printf("FAIL [%s] line %d\n", what, __LINE__); failures++; } \
} while (0)

static int parse(const char *s, PsRecord *r)
{
    return ps_parse(s, strlen(s), r);
}

static void test_parse(void)
{
    PsRecord r;
    char big[5000];

    CHECK(parse("?", &r) == PS_QUERY, "query");
    CHECK(parse(" ? ", &r) == PS_QUERY, "query, spaces");
    CHECK(parse("", &r) == PS_REJECT, "empty");
    CHECK(parse("app=x", &r) == PS_REJECT, "no state");
    CHECK(parse("state=sleeping", &r) == PS_REJECT, "unknown state");

    CHECK(parse("state=working:progress=40", &r) == PS_REPORT &&
          r.state == PS_WORKING && r.progress == 40 && r.id[0] == 0,
          "working 40, root");
    CHECK(parse(" state = working : progress = 7 ", &r) == PS_REPORT &&
          r.progress == 7, "spaces stripped");
    CHECK(parse("state=working:progress=101", &r) == PS_REPORT &&
          r.progress == -1, "progress over 100 ignored");
    CHECK(parse("state=done:progress=50", &r) == PS_REPORT &&
          r.progress == -1, "progress only with working/blocked");
    CHECK(parse("state=blocked:kind=permission", &r) == PS_REPORT &&
          r.kind == PS_KIND_PERMISSION, "blocked permission");
    CHECK(parse("state=working:kind=auth", &r) == PS_REPORT &&
          r.kind == PS_KIND_NONE, "kind only with blocked");
    CHECK(parse("state=idle:state=error", &r) == PS_REPORT &&
          r.state == PS_ERROR, "last repeat wins");
    CHECK(parse("garbage:state=done:=x:Key=v:app=a;b:zz=1", &r) == PS_REPORT &&
          r.state == PS_DONE && r.app[0] == 0, "malformed pairs skipped");
    CHECK(parse("state=done:app=terraform", &r) == PS_REPORT &&
          !strcmp(r.app, "terraform"), "app");
    CHECK(parse("state=done:app=a,b", &r) == PS_REPORT && r.app[0] == 0,
          "app outside its set ignored");

    /* ids */
    CHECK(parse("state=done:id=deploy/eu-west.1", &r) == PS_REPORT &&
          !strcmp(r.id, "deploy/eu-west.1"), "id path");
    CHECK(parse("state=done:id=a//b", &r) == PS_REJECT, "empty segment");
    CHECK(parse("state=done:id=a/", &r) == PS_REJECT, "trailing slash");
    CHECK(parse("state=done:id=a,b", &r) == PS_REJECT, "id character");
    CHECK(parse("state=done:id=1/2/3/4/5/6/7/8", &r) == PS_REPORT, "8 levels");
    CHECK(parse("state=done:id=1/2/3/4/5/6/7/8/9", &r) == PS_REJECT, "9 levels");
    CHECK(parse("state=done:id=abcdefghijklmnopqrstuvwxyz0123456", &r) == PS_REJECT,
          "segment of 33");

    /* text: "Apply 3?" and a newline inside */
    CHECK(parse("state=blocked:msg=QXBwbHkgMz8=", &r) == PS_REPORT &&
          !strcmp(r.msg, "Apply 3?"), "msg base64");
    CHECK(parse("state=blocked:msg=QXBwbHkgMz8", &r) == PS_REPORT &&
          !strcmp(r.msg, "Apply 3?"), "msg without padding");
    CHECK(parse("state=blocked:msg=YQpi", &r) == PS_REPORT && r.msg[0] == 0,
          "control character refused");
    CHECK(parse("state=blocked:msg=wpE=", &r) == PS_REPORT && r.msg[0] == 0,
          "C1 refused");
    CHECK(parse("state=blocked:title=w6TDtsO8", &r) == PS_REPORT &&
          !strcmp(r.title, "\xc3\xa4\xc3\xb6\xc3\xbc"), "UTF-8 title");
    CHECK(parse("state=blocked:title=/w==", &r) == PS_REPORT && r.title[0] == 0,
          "invalid UTF-8 refused");

    /* limits discard the whole report */
    CHECK(parse("state=done:abcdefghijklmnopq=1", &r) == PS_REJECT, "key of 17");
    CHECK(parse("state=done:app=abcdefghijklmnopqrstuvwxyz0123456", &r) == PS_REJECT,
          "app of 33");
    memset(big, 'A', sizeof(big));
    memcpy(big, "state=done:title=", 17);
    big[17 + 260] = '\0';
    CHECK(parse(big, &r) == PS_REJECT, "title over 256 encoded");
    memset(big, 'A', sizeof(big));
    memcpy(big, "state=done:msg=", 15);
    big[15 + 2736] = '\0';
    CHECK(parse(big, &r) == PS_REJECT, "msg over 2732 encoded");
    memset(big, 'x', sizeof(big));
    memcpy(big, "state=done:", 11);
    big[4090] = '\0';
    CHECK(parse(big, &r) == PS_REJECT, "sequence over 4096");
}

static void report(PsStore *st, const char *s, int *prev)
{
    PsRecord r;
    int p;
    if (ps_parse(s, strlen(s), &r) == PS_REPORT)
        ps_apply(st, &r, prev ? prev : &p);
    else
        printf("FAIL [report did not parse: %s]\n", s), failures++;
}

static void test_store(void)
{
    PsStore st;
    PsView v;
    int prev, i;

    memset(&st, 0, sizeof(st));
    ps_view(&st, &v);
    CHECK(v.state == PS_IDLE && v.progress == -1, "empty = idle");

    report(&st, "state=working:app=deploy:progress=10", &prev);
    CHECK(prev == -1, "new record");
    report(&st, "state=working:id=eu:progress=60", &prev);
    report(&st, "state=working:id=eu/db", &prev);
    CHECK(st.n == 3, "three records");
    CHECK(!strcmp(ps_app_of(&st, &st.e[2]->r), "deploy"), "app inherited");
    ps_view(&st, &v);
    CHECK(v.state == PS_WORKING && v.progress == 60, "latest percentage");

    report(&st, "state=working", &prev);
    CHECK(prev == PS_WORKING && st.e[0]->r.app[0] == 0 &&
          st.e[0]->r.progress == -1, "a report replaces its record");

    report(&st, "state=blocked:id=eu/db:kind=question", &prev);
    ps_view(&st, &v);
    CHECK(v.state == PS_BLOCKED && v.kind == PS_KIND_QUESTION, "blocked wins");

    report(&st, "state=error:id=us", &prev);
    ps_view(&st, &v);
    CHECK(v.state == PS_BLOCKED, "blocked outranks error");

    report(&st, "state=clear:id=eu", &prev);
    CHECK(st.n == 2, "clear takes the subtree");
    ps_view(&st, &v);
    CHECK(v.state == PS_ERROR, "then error");

    ps_mark_seen(&st);
    ps_view(&st, &v);
    CHECK(v.state == PS_WORKING, "a seen error no longer counts");

    report(&st, "state=done:id=us", &prev);
    CHECK(prev == PS_ERROR, "prev state");
    ps_view(&st, &v);
    CHECK(v.state == PS_WORKING, "working outranks done");

    ps_drop_running(&st);
    CHECK(st.n == 1 && st.e[0]->r.state == PS_DONE, "a prompt drops working");
    ps_view(&st, &v);
    CHECK(v.state == PS_DONE, "unseen done");

    report(&st, "state=clear", &prev);
    CHECK(st.n == 0, "clear at the root takes everything");

    for (i = 0; i < PS_RECORDS_MAX + 5; i++) {
        char s[64];
        sprintf(s, "state=idle:id=r%d", i);
        report(&st, s, &prev);
    }
    CHECK(st.n == PS_RECORDS_MAX, "the store is capped");
    {
        PsRecord r;
        int found0 = 0, foundlast = 0, k;
        (void)r;
        for (k = 0; k < st.n; k++) {
            if (!strcmp(st.e[k]->r.id, "r0")) found0 = 1;
            if (!strcmp(st.e[k]->r.id, "r68")) foundlast = 1;
        }
        CHECK(!found0 && foundlast, "the oldest goes");
    }
    ps_free(&st);
    CHECK(st.n == 0, "freed");
}

static void test_osc133(void)
{
    int code;
    CHECK(ps_osc133("A", 1, &code) == PS133_PROMPT, "A");
    CHECK(ps_osc133("A;cl=m;aid=7", 12, &code) == PS133_PROMPT, "A with options");
    CHECK(ps_osc133("B", 1, &code) == PS133_INPUT, "B");
    CHECK(ps_osc133("B;", 2, &code) == PS133_INPUT, "B; (fish)");
    CHECK(ps_osc133("Bx", 2, &code) == PS133_OTHER, "not B");
    CHECK(ps_osc133("C", 1, &code) == PS133_OUTPUT, "C");
    CHECK(ps_osc133("C;", 2, &code) == PS133_OUTPUT, "C; (fish)");
    CHECK(ps_osc133("D;0", 3, &code) == PS133_END && code == 0, "D;0");
    CHECK(ps_osc133("D;127", 5, &code) == PS133_END && code == 127, "D;127");
    CHECK(ps_osc133("D", 1, &code) == PS133_END && code == -1, "D alone");
    CHECK(ps_osc133("Ax", 2, &code) == PS133_OTHER, "not A");
    CHECK(ps_osc133("", 0, &code) == PS133_OTHER, "empty");
}

static void test_title_marker(void)
{
    PsView v;
    char t[PS_TITLE_MARKER_MAX];
    v.kind = PS_KIND_NONE;
    v.state = PS_IDLE; v.progress = -1;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, ""), "idle: no marker");
    v.state = PS_WORKING; v.progress = 45;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, " (45%)"), "working with a percentage");
    v.progress = 100;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, " (100%)"), "working at 100%");
    v.progress = -1;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, " (working)"), "working without one");
    v.state = PS_BLOCKED; v.progress = 30; v.kind = PS_KIND_AUTH;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, " (blocked)"), "blocked, whatever its percentage");
    v.state = PS_ERROR; v.progress = -1; v.kind = PS_KIND_NONE;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, " (failed)"), "failed");
    v.state = PS_DONE;
    ps_title_marker(&v, t);
    CHECK(!strcmp(t, " (done)"), "done");
}

static void test_rows(void)
{
    PsStore st;
    PsRow rows[PS_RECORDS_MAX];
    int prev, n;

    memset(&st, 0, sizeof(st));
    report(&st, "state=working:id=build:app=make:progress=45", &prev);
    CHECK(!ps_overlay_due(&st), "one job: no overlay");
    report(&st, "state=working:id=build/test:app=ctest", &prev);
    CHECK(ps_overlay_due(&st), "two jobs: the overlay");
    report(&st, "state=done:id=lint", &prev);
    report(&st, "state=idle:id=zzz", &prev);
    report(&st, "state=blocked:id=deploy/push:kind=question", &prev);
    report(&st, "state=working:id=build-x", &prev);
    n = ps_rows(&st, rows);
    CHECK(n == 5, "idle is not a row");
    if (n == 5) {
        CHECK(!strcmp(rows[0].e->r.id, "deploy/push"), "the blocked group first");
        CHECK(rows[0].depth == 1 && !strcmp(rows[0].parent, "deploy") &&
              !strcmp(rows[0].name, "push"), "depth, parent and name");
        CHECK(!strcmp(rows[1].e->r.id, "build") &&
              !strcmp(rows[2].e->r.id, "build/test"), "a child right below its parent");
        CHECK(rows[1].depth == 0 && !rows[1].parent[0], "the top has no parent");
        CHECK(!strcmp(rows[3].e->r.id, "build-x"), "then the next group of that rank");
        CHECK(!strcmp(rows[4].e->r.id, "lint"), "done last");
    }
    report(&st, "state=working:id=lint:title=TGludA==", &prev);
    n = ps_rows(&st, rows);
    {
        int i, found = 0;
        for (i = 0; i < n; i++)
            if (!strcmp(rows[i].e->r.id, "lint") && !strcmp(rows[i].name, "Lint"))
                found = 1;
        CHECK(found, "the title is the row's name");
    }

    /* Nothing left to look at: every record done and seen. */
    ps_free(&st);
    report(&st, "state=done:id=a", &prev);
    report(&st, "state=error:id=b", &prev);
    CHECK(ps_overlay_due(&st), "two unseen results: the overlay");
    ps_mark_seen(&st);
    CHECK(!ps_overlay_due(&st), "seen: no overlay");
    ps_free(&st);
}

/* One report and what the in-window notice makes of it. panel: the status
 * panel shows after it (as kitty_hostnotify.c asks the window). */
static int notice(PsStore *st, const char *s, int panel, int secs,
                  char *buf, size_t size)
{
    PsRecord r;
    PsEntry *e;
    int prev = -1;
    if (ps_parse(s, strlen(s), &r) != PS_REPORT) {
        printf("FAIL [report did not parse: %s]\n", s);
        failures++;
        return -1;
    }
    e = ps_apply(st, &r, &prev);
    if (!e)
        return PS_IDLE;
    return ps_switch_notice(st, &e->r, prev, panel, secs, buf, size);
}

static void test_notice(void)
{
    PsStore st;
    char buf[256];

    memset(&st, 0, sizeof(st));
    CHECK(notice(&st, "state=working:id=build:app=make", 0, 2, buf, sizeof buf) ==
          PS_IDLE && !buf[0], "notice: working, none");
    CHECK(notice(&st, "state=working:id=build:app=make:progress=40", 0, 2, buf,
                 sizeof buf) == PS_IDLE, "notice: a percentage, none");
    CHECK(notice(&st, "state=blocked:id=build:app=make", 0, 2, buf, sizeof buf) ==
          PS_BLOCKED && !strcmp(buf, "make: Waiting for input"), "notice: blocked");
    CHECK(notice(&st, "state=blocked:id=build:app=make:kind=permission", 0, 2, buf,
                 sizeof buf) == PS_IDLE, "notice: still blocked, none");
    CHECK(notice(&st, "state=error:id=build:app=make", 0, 2, buf, sizeof buf) == PS_ERROR &&
          !strcmp(buf, "make: Failed"), "notice: failed");
    CHECK(notice(&st, "state=done:id=build:app=make", 0, 2, buf, sizeof buf) == PS_DONE &&
          !strcmp(buf, "make: Finished"), "notice: finished");
    CHECK(notice(&st, "state=blocked:id=build:kind=auth", 0, 0, buf, sizeof buf) ==
          PS_IDLE && !buf[0], "notice: 0 seconds = never");
    CHECK(notice(&st, "state=done:id=build", 1, 2, buf, sizeof buf) == PS_IDLE &&
          !buf[0], "notice: the panel shows, none");
    CHECK(notice(&st, "state=blocked:id=build:kind=question:title=RGVwbG95", 0, 2,
                 buf, sizeof buf) == PS_BLOCKED &&
          !strcmp(buf, "Deploy: Waiting for an answer"), "notice: the title is the name");
    CHECK(notice(&st, "state=done:id=bare", 0, 2, buf, sizeof buf) == PS_DONE &&
          !strcmp(buf, "Finished"), "notice: no title, no app: the state alone");
    CHECK(notice(&st, "state=idle:id=bare", 0, 2, buf, sizeof buf) == PS_IDLE,
          "notice: idle, none");
    CHECK(!strcmp(ps_state_phrase(PS_BLOCKED, PS_KIND_PERMISSION), "Waiting for permission") &&
          !strcmp(ps_state_phrase(PS_BLOCKED, PS_KIND_AUTH), "Waiting for login") &&
          !strcmp(ps_state_phrase(PS_IDLE, 0), ""), "notice: the phrases");
    ps_free(&st);
}

/* OSC 9;4: error and paused show, with the percentage only when sent;
 * 0, 1, 3 and a repeat do not; nor while a 7501 line shows, nor at 0 s. */
static void test_progress_notice(void)
{
    char buf[64];
    CHECK(ps_progress_notice(1, 2, 40, 0, 2, buf, sizeof buf) == PS_ERROR &&
          !strcmp(buf, "OSC 9;4 progress: error at 40%"), "9;4: error at a percentage");
    CHECK(ps_progress_notice(0, 2, -1, 0, 2, buf, sizeof buf) == PS_ERROR &&
          !strcmp(buf, "OSC 9;4 progress: error"), "9;4: error, none sent");
    CHECK(ps_progress_notice(1, 4, 55, 0, 2, buf, sizeof buf) == PS_BLOCKED &&
          !strcmp(buf, "OSC 9;4 progress: paused at 55%"), "9;4: paused at a percentage");
    CHECK(ps_progress_notice(2, 4, -1, 0, 2, buf, sizeof buf) == PS_BLOCKED &&
          !strcmp(buf, "OSC 9;4 progress: paused"), "9;4: paused, none sent");
    CHECK(ps_progress_notice(1, 2, 0, 0, 2, buf, sizeof buf) == PS_ERROR &&
          !strcmp(buf, "OSC 9;4 progress: error at 0%"), "9;4: 0% is a percentage");
    CHECK(ps_progress_notice(2, 0, -1, 0, 2, buf, sizeof buf) == PS_IDLE && !buf[0],
          "9;4: 0, none");
    CHECK(ps_progress_notice(0, 1, 30, 0, 2, buf, sizeof buf) == PS_IDLE, "9;4: 1, none");
    CHECK(ps_progress_notice(0, 3, -1, 0, 2, buf, sizeof buf) == PS_IDLE, "9;4: 3, none");
    CHECK(ps_progress_notice(2, 2, 40, 0, 2, buf, sizeof buf) == PS_IDLE && !buf[0],
          "9;4: error repeated, none");
    CHECK(ps_progress_notice(4, 4, -1, 0, 2, buf, sizeof buf) == PS_IDLE,
          "9;4: paused repeated, none");
    CHECK(ps_progress_notice(1, 2, 40, 1, 2, buf, sizeof buf) == PS_IDLE && !buf[0],
          "9;4: a 7501 line shows, none");
    CHECK(ps_progress_notice(1, 2, 40, 0, 0, buf, sizeof buf) == PS_IDLE && !buf[0],
          "9;4: osc7501notice=0, none");
}

/* kitty.ini is read only for a due notice: the due checks alone agree
 * with the notices, for every state and every state before. */
static void test_notice_due(void)
{
    PsStore st;
    PsRecord r;
    char buf[256];
    int prev, state, due = 0;

    memset(&st, 0, sizeof(st));
    memset(&r, 0, sizeof(r));
    for (prev = -1; prev <= PS_BLOCKED; prev++)
        for (state = PS_IDLE; state <= PS_BLOCKED; state++) {
            r.state = state;
            CHECK(ps_switch_notice_due(&r, prev) ==
                  (ps_switch_notice(&st, &r, prev, 0, 2, buf, sizeof buf) !=
                   PS_IDLE), "7501: due check agrees with the notice");
            due += ps_switch_notice_due(&r, prev);
        }
    CHECK(due == 3 * 5, "7501: due for 3 states, from 5 others each");
    r.state = PS_WORKING;
    CHECK(!ps_switch_notice_due(&r, PS_WORKING), "7501: repeat, not due");
    due = 0;
    for (prev = 0; prev <= 4; prev++)
        for (state = 0; state <= 4; state++) {
            CHECK(ps_progress_notice_due(prev, state) ==
                  (ps_progress_notice(prev, state, 40, 0, 2, buf,
                                      sizeof buf) != PS_IDLE),
                  "9;4: due check agrees with the notice");
            due += ps_progress_notice_due(prev, state);
        }
    CHECK(due == 2 * 4, "9;4: due for 2 states, from 4 others each");
}

int main(void)
{
    test_parse();
    test_notice();
    test_progress_notice();
    test_notice_due();
    test_store();
    test_osc133();
    test_title_marker();
    test_rows();
    if (failures)
        printf("%d failure(s)\n", failures);
    else
        printf("test_progstatus: all passed\n");
    return failures != 0;
}
