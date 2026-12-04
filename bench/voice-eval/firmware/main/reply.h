#pragma once
#include <stdbool.h>

// Kitty's canned line for what the recognizer heard (keyword match), or "" if none applies.
const char *reply_kitty(const char *heard);
// Full spoken reply: the canned line, then "I heard: <text>." ("Sorry, I did not catch that." if nothing was heard).
void reply_compose(const char *heard, char *out, int cap);
