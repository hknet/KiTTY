/*
 * kitty_keypolicy_ppk.h - the PPK values of a save (ppk_save_parameters,
 * ssh.h) as the key file policies see them (kitty_kp_params). Include
 * after ssh.h.
 */
#ifndef KITTY_KEYPOLICY_PPK_H
#define KITTY_KEYPOLICY_PPK_H

#include <string.h>
#include "kitty_keypolicy.h"

static inline void kitty_kp_from_ppk(kitty_kp_params *k,
                                     const ppk_save_parameters *p)
{
    memset(k, 0, sizeof(*k));
    k->version = p->fmt_version;
    k->argon2 = p->argon2_flavour == Argon2d ? KP_ARGON2D :
        p->argon2_flavour == Argon2i ? KP_ARGON2I : KP_ARGON2ID;
    k->mem_kib = p->argon2_mem;
    k->passes_auto = p->argon2_passes_auto;
    if (p->argon2_passes_auto)
        k->ms = p->argon2_milliseconds;
    else
        k->passes = p->argon2_passes;
    k->parallelism = p->argon2_parallelism;
}

static inline void kitty_kp_to_ppk(ppk_save_parameters *p,
                                   const kitty_kp_params *k)
{
    p->fmt_version = k->version;
    p->argon2_flavour = k->argon2 == KP_ARGON2D ? Argon2d :
        k->argon2 == KP_ARGON2I ? Argon2i : Argon2id;
    p->argon2_mem = k->mem_kib;
    p->argon2_passes_auto = k->passes_auto;
    if (k->passes_auto)
        p->argon2_milliseconds = k->ms;
    else
        p->argon2_passes = k->passes;
    p->argon2_parallelism = k->parallelism;
}

#endif
