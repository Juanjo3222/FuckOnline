// Opens the console's account save. It has to stop the account service to do it, so the
// console must be restarted right after either of these, whatever they return.
#pragma once
#include <stdbool.h>
#include <switch.h>

// Returns the number of the new copy, or -1 with the system error in *rc.
int fo_accsave_backup(const char *root, const char *stamp, Result *rc);
// Copies the current state first, then writes copy `n` back and commits.
bool fo_accsave_restore(const char *root, int n, const char *stamp, int *written, Result *rc);
