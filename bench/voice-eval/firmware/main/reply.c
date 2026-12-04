// Kitty's canned replies, matched on keywords rather than exact phrases: the recognizer often drops or swaps a short
// word ("how are you" -> "how i", "what's your name" -> "what's your mean"), so a reply fires on the words that survive.
#include "reply.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define MAX_WORDS 32

typedef struct {
    char w[MAX_WORDS][16];
    int n;
} words_t;

static void split(const char *s, words_t *t)
{
    t->n = 0;
    int k = 0;
    for (;; s++) {
        const char c = (char)tolower((unsigned char)*s);
        if (isalnum((unsigned char)c) || c == '\'') {
            if (k < 15) t->w[t->n][k++] = c;
        } else if (k) {
            t->w[t->n][k] = 0;
            k = 0;
            if (++t->n == MAX_WORDS) return;
        }
        if (!*s) return;
    }
}

static bool any(const words_t *t, const char *const *list)  // any word of the utterance in the NULL-terminated list
{
    for (int i = 0; i < t->n; i++)
        for (const char *const *l = list; *l; l++)
            if (!strcmp(t->w[i], *l)) return true;
    return false;
}

static bool prefix(const words_t *t, const char *p)
{
    for (int i = 0; i < t->n; i++)
        if (!strncmp(t->w[i], p, strlen(p))) return true;
    return false;
}

#define ANY(...) any(&t, (const char *const[]){__VA_ARGS__, NULL})

const char *reply_kitty(const char *heard)
{
    words_t t;
    split(heard, &t);
    if (ANY("name", "names") || (ANY("your", "you're", "what's") && ANY("mean")) || (ANY("who") && ANY("you")))
        return "Meow! My name is Kitty, and I am your cat. ";
    if ((ANY("how") && ANY("you", "doing", "feel", "feeling")) || (t.n && t.n <= 3 && !strcmp(t.w[0], "how")))
        return "I am purring, thank you! ";
    if (ANY("joke", "jokes", "funny")) return "Why did the cat sit on the computer? To keep an eye on the mouse! ";
    if (ANY("hello", "hi", "hey", "hiya")) return "Hello! Meow! ";
    if (prefix(&t, "thank")) return "You are welcome. Purr. ";
    if (ANY("play", "game")) return "Yes! Let us chase the string! ";
    return "";
}

void reply_compose(const char *heard, char *out, int cap)
{
    if (!heard[0]) {
        snprintf(out, cap, "Sorry, I did not catch that.");
        return;
    }
    snprintf(out, cap, "%sI heard: %s.", reply_kitty(heard), heard);
}
