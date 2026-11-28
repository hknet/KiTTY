/*
 * kitty_trustedagents.h - the trusted agents list: foreign programs our
 * clients accept as the SSH agent without the "not verified" warning
 * (role "agent"), and programs kageant serves on its pipes under "Pipe
 * clients: KiTTY++ programs and trusted programs only" (role "client").
 * Shared by kitty.exe, klink/kscp/ksftp and kageant.
 *
 * Where it lives: the subkey TrustedAgents of the policy keys and of the
 * machine key (kitty_settings_trusted_each). Only an administrator writes
 * there; the user's own store is never read for it, because any process of
 * the user can write that and would add itself.
 *
 * One entry is one REG_SZ value, four fields split by '|' (a certificate's
 * CN may hold a comma):
 *
 *     roles|signer|issuer|program
 *
 *   roles    "agent" (our clients accept it as the agent) and/or "client"
 *            (kageant serves it on its pipes), split by ','
 *   signer   the CN of the Authenticode signer
 *   issuer   the CN of the CA that issued the signing certificate
 *   program  "original:<name>" - OriginalFilename of the version resource,
 *            which the signature covers: a renamed copy of another program
 *            of the same signer does not match;
 *            "file:<name>" - the file name on disk, for a signed program
 *            without a version resource (a renamed file matches);
 *            "sha256:<hex>" - the file's SHA-256, for an unsigned program
 *            (signer and issuer empty; an update needs a new entry);
 *            empty - every program of that signer and issuer.
 *
 * A signer entry matches only a valid chain (KG_SIG_OTHER). Where Windows
 * cannot judge the signature (Windows XP and SHA-256 signatures) only
 * sha256 entries match.
 */
#ifndef KITTY_TRUSTEDAGENTS_H
#define KITTY_TRUSTEDAGENTS_H

#include <stddef.h>

#define KITTY_TRUST_ROLE_AGENT  "agent"
#define KITTY_TRUST_ROLE_CLIENT "client"

/* What identifies one program file. */
struct kitty_program_id {
    int reading;            /* KG_SIG_* (kitty_renameguard.h) */
    char signer[256];       /* valid chain only, else "" */
    char issuer[256];
    char original[260];     /* OriginalFilename, "" when none */
    char file[260];         /* the file name on disk */
    char sha256[65];        /* lower-case hex, "" until computed */
};

/* Fill `id` for the file at `path`. The SHA-256 is computed only when
 * want_hash is set (or later by kitty_trust_match, on demand). 1 done, 0 the
 * file could not be read. */
int kitty_program_identify(const char *path, int want_hash,
                           struct kitty_program_id *id);

/* The entry "Trust this agent" stores for `id`, role "agent" (sfree it):
 * signer, issuer and OriginalFilename, else the file name; an unsigned
 * program by its SHA-256. NULL for a file that cannot be trusted: a modified
 * signature, or no signature and no hash. */
char *kitty_trust_entry_for(struct kitty_program_id *id, const char *path,
                            const char *role);

/* Is the program trusted for `role`? 1 yes: *entry gets the matching entry
 * (sfree it) and *src its KS_SOURCE_* (both may be NULL). path is needed
 * for a sha256 entry. */
int kitty_trust_match(struct kitty_program_id *id, const char *path,
                      const char *role, char **entry, int *src);

/* One entry split into its fields (pointers into `buf`, a copy the caller
 * owns). 1 well-formed, 0 not. */
struct kitty_trust_fields {
    char *roles, *signer, *issuer, *kind, *name;
};
int kitty_trust_entry_split(char *buf, struct kitty_trust_fields *f);
/* Does the roles field hold `role`? */
int kitty_trust_has_role(const char *roles, const char *role);

/* Is the file ours? Authenticode with the publisher's name pinned
 * (kitty_signature_reading), else the release's integrity stamp
 * (kitty_selfcheck_file), which also runs where Windows cannot judge our
 * signature (Windows XP). 1 ours, 0 not. */
int kitty_program_is_ours(const char *path);

/* A question of an elevated command (-trustagent, -trustclient,
 * -pipeclients), No the default: 1 Yes. Test builds:
 * KITTY_TEST_TRUSTAGENT_ANSWER=yes or no answers it - UAC and this box
 * cannot be clicked by the harness. */
int kitty_trust_ask(const char *text, const char *caption);

/* The elevated "Trust..." for `role`: this process reads the program
 * itself (kitty_trust_entry_for), shows the entry it stores and stores it
 * on Yes - a caller cannot hand it an entry. The exit code of the command:
 * 0 stored, 1 failed, 2 declined, 3 the program cannot be trusted. */
int kitty_trust_confirm_store(const char *program, const char *role);

#endif /* KITTY_TRUSTEDAGENTS_H */
