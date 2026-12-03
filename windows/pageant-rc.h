/*
 * Constant definitions for the Pageant resource file.
 */

#define IDI_MAINICON 200
#define IDI_TRAYICON 201

#define IDD_KEYLIST 211
#define IDD_LOAD_PASSPHRASE 210
#define IDD_ONDEMAND_PASSPHRASE 212
#define IDD_ABOUT 213
#define IDD_LICENCE 214
#define IDD_KEYDETAILS 215     /* KiTTY: key details (copyable fields) */
#define IDD_KEYSETTINGS 216    /* KiTTY: the [Agent] settings dialog */
#define IDD_AUDITVIEW 217      /* KiTTY: the audit-log viewer */
#define IDD_AUDITDETAIL 218    /* KiTTY: one audit record, field per line */
#define IDD_HELLOPROTECT 219   /* KiTTY: protect a key with Windows Hello */
#define IDD_KEYRULES 220       /* KiTTY: the destination rule editor */
#define IDD_FWDPIPE 221        /* KiTTY: Forwarding > Add pipe... */

/* KiTTY: the audit-log viewer's controls */
#define IDC_AUDIT_FILTER 400
#define IDC_AUDIT_ENABLE 401
#define IDC_AUDIT_REFRESH 402
#define IDC_AUDIT_LIST 403
#define IDC_AUDIT_PATH 404
#define IDC_AUDIT_DETAIL 405   /* the selected row's FULL raw line */
#define IDC_AUDIT_REQFILTER 406  /* slice to one client app */
#define IDC_AUDIT_FILTER_LBL 407
#define IDC_AUDIT_APP_LBL 408
#define IDC_AUDIT_EVENTVIEWER 409  /* Event Viewer on the agent's events */
#define IDC_AUDITDETAIL_TEXT 410
#define IDC_AUDIT_VERIFY 411       /* the chain checked (kitty_auditverify) */
#define IDC_AUDIT_VERIFYLINE 412   /* its verdict */

/* KiTTY: the settings dialog */
#define IDC_SET_OPENSSH 300
#define IDC_SET_STARTUP 301
#define IDC_SET_NOTIFY 302
#define IDC_SET_RETRY 303
#define IDC_SET_UNLOAD 304
#define IDC_SET_QUIET 305
#define IDC_SET_TTL 306
#define IDC_SET_NOTICESECS 307   /* notice display seconds */
/* 308 was IDC_SET_LOCKDOWN (lockdownmode, retired 0.85.1.22) */
#define IDC_SET_BLOCKADD 309      /* IPC: refuse adds */
#define IDC_SET_BLOCKREMOVE 310   /* IPC: refuse removes */
#define IDC_SET_LOADKEYS 311      /* re-add remembered keys at startup */
#define IDC_SET_HELLO 312         /* confirmations require Windows Hello */
/* KiTTY: the agent-log group */
#define IDC_SET_AGENTLOG 313      /* write the agent log */
#define IDC_SET_AGENTLOGPATH 314  /* path override, blank = default */
#define IDC_SET_AGENTLOGKB 315    /* rotate at (KB) */
#define IDC_SET_AGENTLOGKEEP 316  /* rotated generations */
#define IDC_SET_AGENTLOGDAYS 317  /* expunge after (days) */
#define IDC_SET_HELLOTTL 318      /* Hello KEK cache seconds */
#define IDC_SET_TABS 319          /* the settings dialog's tab strip */
#define IDC_SET_THEME 320         /* colour theme: system / light / dark */
/*
 * Every static on this dialog needs an ID of its own now. The pages share one
 * flat template and are shown and hidden a page at a time, and a control can
 * only be hidden if it can be named - the shared IDC_STATIC (-1) cannot.
 */
#define IDC_SET_L_NOTICE 330
#define IDC_SET_L_NOTICEHINT 331
#define IDC_SET_L_THEME 332
#define IDC_SET_L_THEMEHINT 333
#define IDC_SET_L_TTL 334
#define IDC_SET_L_TTLHINT 335
#define IDC_SET_L_HELLOTTL 336
#define IDC_SET_L_HELLOTTLHINT 337
#define IDC_SET_AUTOENCMODE 345   /* re-encrypt after idle: Off / Default / Enforced */
#define IDC_SET_AUTOENC 346       /* ... and the time */
#define IDC_SET_L_AUTOENC 347
#define IDC_SET_L_AUTOENCHINT 348
#define IDC_SET_ALLOWIPCLOCK 349  /* ssh-add -x / -X allowed */
#define IDC_SET_WINLOCK 350       /* Action when Windows is locked */
#define IDC_SET_L_WINLOCK 351
#define IDC_SET_L_RETRY 338
#define IDC_SET_L_LOGPATH 339
#define IDC_SET_L_LOGKB 340
#define IDC_SET_L_LOGKEEP 341
#define IDC_SET_L_LOGDAYS 342
#define IDC_SET_L_LOGNOTE 343
#define IDC_SET_L_LOGDEFAULT 344  /* the resolved path a blank File box means */
#define IDC_SET_AGENTLOGSINK 352  /* Destination: file / Event Log / both */
#define IDC_SET_L_LOGSINK 353
#define IDC_SET_L_LOGSINKHINT 354
#define IDC_SET_EVENTVIEWER 355   /* Event Viewer on the agent's events */
#define IDC_SET_KNOWNHOSTS 356    /* OpenSSH's known_hosts read (opt-in) */
#define IDC_SET_BLOCKFWD 357      /* key changes refused over a forwarded agent */
#define IDC_SET_ALLOWWMCD 360     /* requests by window messages (WM_COPYDATA) */
#define IDC_SET_L_LOGCHAINHINT 361  /* the anchors go to the Windows Event Log */
#define IDC_SET_ARRIVAL 362       /* [Agent] messageonkeyarrival */
#define IDC_SET_OPENSSHPIPE 363   /* serve \\.\pipe\openssh-ssh-agent too */
#define IDC_SET_OSSHSERVICE 364   /* the Windows OpenSSH agent service box */
#define IDC_SET_L_EXTRAPIPE 365   /* "Additional named pipe" */
#define IDC_SET_EXTRAPIPE 366     /* [Agent] extrapipe */
#define IDC_SET_SSHAUTHSOCK 367   /* [Agent] setsshauthsock */
/* KiTTY: the Clients page */
#define IDC_SET_L_PIPECLIENTS 368    /* "Pipe clients:" */
#define IDC_SET_PIPECLIENTS 369      /* the mode, as text */
#define IDC_SET_PIPECLIENTS_CHG 370  /* Change... (UAC shield) */
#define IDC_SET_L_PIPEPOLICY 371     /* "Set by the administrator's policy." */
#define IDC_SET_L_REFUSED 372        /* "Refused since kageant started:" */
#define IDC_SET_REFUSED 373          /* the refused programs */
#define IDC_SET_TRUSTCLIENT 374      /* Trust... (UAC shield) */
#define IDC_SET_L_CLIENTSNOTE 375    /* where the list is */
#define IDC_SET_LEAVEWINDOW 376   /* [Agent] leavepageantwindow */
/* KiTTY: the Forwarding page */
#define IDC_SET_L_FWDLIST 377        /* "Forward to other agents" */
#define IDC_SET_FWDLIST 378          /* the targets: Target, Held by, Signer */
#define IDC_SET_FWDADDPIPE 379       /* Add pipe... */
#define IDC_SET_FWDADDWIN 380        /* Add window */
#define IDC_SET_FWDREMOVE 381        /* Remove */
#define IDC_SET_FWDUP 382            /* Up */
#define IDC_SET_FWDDOWN 383          /* Down */
#define IDC_SET_FWDTRUST 384         /* Trust... (UAC shield) */
#define IDC_SET_L_FWDHOLDERS 385     /* "Targets:" */
#define IDC_SET_FWDTRUSTED 386       /* (o) Trusted agents only */
#define IDC_SET_FWDANY 387           /* ( ) Any program holding the pipe or window */
#define IDC_SET_FWDSHIELD 388        /* the UAC shield beside the radios */
#define IDC_SET_L_FWDLISTWAIT 389    /* "Key list wait per target:" */
#define IDC_SET_FWDLISTWAIT 390
#define IDC_SET_L_FWDLISTHINT 391    /* "s (1-30)" */
#define IDC_SET_L_FWDSIGNWAIT 392    /* "Sign wait:" */
#define IDC_SET_FWDSIGNWAIT 393
#define IDC_SET_L_FWDSIGNHINT 394    /* "s (5-300)" */
#define IDC_SET_L_FWDNOTE 395        /* Clients / Forwarding, or why greyed */
#define IDC_FWDPIPE_NAME 396         /* the Add pipe box's edit field */
#define IDC_FWDPIPE_HINT 397         /* the Add pipe box's line under it */
#define IDC_SET_TAPANEL 398          /* Clients: opens Trusted Agents */

/* KiTTY: the key-details dialog */
#define IDC_KEYDETAIL_KEY 100
#define IDC_KEYDETAIL_STATE 101
#define IDC_KEYDETAIL_FPS 102
#define IDC_KEYDETAIL_COMMENT 103
#define IDC_KEYDETAIL_PATHS 104
#define IDC_KEYDETAIL_LOADNOW 105
#define IDC_KEYDETAIL_DEFER 106
#define IDC_KEYDETAIL_LIFETIME 107
#define IDC_KEYDETAIL_LIFETIME_LBL 108
#define IDC_KEYDETAIL_CONFIRM 109
#define IDC_KEYDETAIL_ACCEPT 110    /* adopt a changed key file (mismatch rows) */
#define IDC_KEYDETAIL_LOCATE 111    /* re-point an absent/unparseable entry */
#define IDC_KEYDETAIL_CONFIRM_LBL 112  /* label of the confirm-mode droplist */
#define IDC_KEYDETAIL_PROTECT 113   /* protect with Windows Hello (a COPY) */
#define IDC_KEYDETAIL_FORGET 114    /* forget one source path of this key */
#define IDC_KEYDETAIL_AUTOENC 115   /* re-encrypt after idle: this key's own value */
#define IDC_KEYDETAIL_AUTOENC_LBL 116
#define IDC_KEYDETAIL_AUTOENC_NOTE 117 /* agent default / enforced line */
#define IDC_KEYDETAIL_DEST_LBL 118  /* the key's destination rules */
#define IDC_KEYDETAIL_DEST 119
#define IDC_KEYDETAIL_RESTRICT 120  /* opens the rule editor */
#define IDC_KEYDETAIL_CERTS_LBL 121 /* the key's certificates */
#define IDC_KEYDETAIL_CERTS 122

/* KiTTY: the destination rule editor */
#define IDC_KR_TREE_LBL 500
#define IDC_KR_TREE 501
#define IDC_KR_ADD 502
#define IDC_KR_REMOVE 503
#define IDC_KR_HEAD 504
#define IDC_KR_HOST_LBL 505
#define IDC_KR_HOST 506
#define IDC_KR_USER_LBL 507
#define IDC_KR_USER 508
#define IDC_KR_VIA_LBL 509
#define IDC_KR_VIA 510
#define IDC_KR_FORWARD 511
#define IDC_KR_LOOKUP 512
#define IDC_KR_KEYS_LBL 513
#define IDC_KR_KEYS 514
#define IDC_KR_STATUS 515
#define IDC_KR_MATCH_LBL 516
#define IDC_KR_MATCH 517
#define IDC_KR_MATCH_WARN 518
#define IDC_KR_CA_LBL 519         /* a CA destination: its CA */
#define IDC_KR_CA 520
#define IDC_KR_ADD_HOST 521       /* "Add destination"'s two kinds: menu */
#define IDC_KR_ADD_CA 522         /* commands, also taken as messages */
#define IDC_KR_CA_IGNORE_PORT 523 /* a CA destination: KAR_HOP_IGNORE_PORT */

/* KiTTY: the Hello-protect dialog */
#define IDC_HP_SRC 100
#define IDC_HP_DEST 101
#define IDC_HP_BROWSE 102
#define IDC_HP_OPENFOLDER 103
#define IDC_HP_SRCPASS_LBL 104
#define IDC_HP_SRCPASS 105
#define IDC_HP_USESRCPASS 106
#define IDC_HP_RECPASS_LBL 107
#define IDC_HP_RECPASS 108
#define IDC_HP_RECPASS2_LBL 109
#define IDC_HP_RECPASS2 110
#define IDC_HP_REPLACE 111
#define IDC_HP_WARN 112
#define IDC_HP_SIDEBOUND 114   /* printout = code bound to the sidecar */
#define IDC_HP_HELLOONLY 113

/* KiTTY: the printed-secret dialog */

#define IDC_PASSPHRASE_STATIC1 100
#define IDC_PASSPHRASE_FINGERPRINT 101
#define IDC_PASSPHRASE_STATIC2 102
#define IDC_PASSPHRASE_STATIC3 103
#define IDC_PASSPHRASE_EDITBOX 104

#define IDC_KEYLIST_LISTBOX 100
#define IDC_KEYLIST_ADDKEY 101
#define IDC_KEYLIST_ADDKEY_ENC 110
#define IDC_KEYLIST_REENCRYPT 106
#define IDC_KEYLIST_REMOVE 102
#define IDC_KEYLIST_HELP 103
#define IDC_KEYLIST_FPTYPE_STATIC 104
#define IDC_KEYLIST_FPTYPE 105
#define IDC_KEYLIST_MOVEUP 111
#define IDC_KEYLIST_MOVEDOWN 112
#define IDC_KEYLIST_INISTATUS 113
#define IDC_KEYLIST_CONFIRM_LABEL 114
#define IDC_KEYLIST_CONFIRM_YES 115
#define IDC_KEYLIST_CONFIRM_AUTO 116
#define IDC_KEYLIST_CONFIRM_NO 117
#define IDC_KEYLIST_SHOWUNAVAIL 118
#define IDC_KEYLIST_NEWKEY 119      /* launch kittygen */
#define IDC_KEYLIST_SETTINGS 120    /* the [Agent] settings dialog */
#define IDC_KEYLIST_STOPAGENT 121   /* quit kageant */
#define IDC_KEYLIST_ABOUT 122       /* open the About box */
#define IDC_KEYLIST_RESUMECONFIRM 123  /* lift confirm-suppress; shown only when blocked */
#define IDC_KEYLIST_RETRY 124       /* retry the keys whose file was missing */
#define IDC_KEYLIST_AUDITLOG 125    /* open the audit-log viewer */

#define IDC_ABOUT_LICENCE 101
#define IDC_ABOUT_WEBSITE 102
#define IDC_ABOUT_TEXTBOX 1000

#define IDC_LICENCE_TEXTBOX 1000
