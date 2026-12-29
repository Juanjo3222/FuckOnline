// SD card logic. Plain C so it can be tested on a PC with a fake SD folder.
#pragma once
#include <stdbool.h>
#include "manifest.h"

#define SVC_UNKNOWN 8   // hosts file sending Nintendo names somewhere we do not know
#define SVC_PRELUDE (SVC_NEXTENDO | SVC_PANDO)   // Pando's launcher is a fork of Prelude
#define SVC_ALL (SVC_PRELUDE | SVC_OPENPAK | SVC_UNKNOWN)

#define MAX_ACTIONS 512
#define PATH_LEN 320

typedef enum { ACT_MOVE, ACT_HOSTS, ACT_HEKATE, ACT_COPY } ActionKind;
typedef struct { ActionKind kind; char path[PATH_LEN]; } Action;
typedef struct { Action list[MAX_ACTIONS]; int count; int services; bool package_kept; } Plan;
typedef struct { int done, failed; } FoResult;

// Services found on the card. Nextendo and Pando install the same files, so without a hosts
// file that names one of them both bits are set.
int fo_detect(const char *root);
// What removing `services` would change. Touches nothing.
void fo_plan(const char *root, int services, Plan *plan);
// Moves everything in the plan into a new backup. Returns its number, or -1.
int fo_apply(const char *root, const Plan *plan, FoResult *res);
// Copies the settings files into a new backup without changing anything.
int fo_backup(const char *root, FoResult *res);
// Undoes the newest backup that removed something. Returns its number, or -1.
int fo_restore_last(const char *root, FoResult *res);
