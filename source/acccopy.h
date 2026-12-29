// Our own copy of the account links. Plain file work, tested on a PC with a fake save.
#pragma once
#include <stdbool.h>
#include <stddef.h>

// Copies registry.dat, avators, baas and nas from `save` into a new numbered folder under
// `root`, compares every file, and only then marks it complete. Returns the number or -1.
int fo_acc_backup(const char *save, const char *root, const char *stamp);
// Date label of copy `n`; false if it is not there or not complete.
bool fo_acc_label(const char *root, int n, char *label, size_t size);
// Newest complete copy, or 0. `label` gets the date written in it.
int fo_acc_latest(const char *root, char *label, size_t size);
// Writes the links of copy `n` back into `save`. Never deletes, never touches profiles, and
// skips links of profiles that no longer exist. The caller commits only if this is true.
bool fo_acc_restore(const char *root, int n, const char *save, int *written);
