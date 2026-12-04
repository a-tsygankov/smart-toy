// Host test of Kitty's keyword matching: cc -I firmware/main firmware/main/reply.c tools/host/test_reply.c
#include <stdio.h>
#include <string.h>
#include "reply.h"

int main(void)
{
    static const struct { const char *heard, *want; } t[] = {
        {"what's your mean", "Meow!"},        // live take 0053: "what's your name"
        {"how i", "I am purring"},            // live take 0054: "how are you"
        {"i am how you doing", "I am purring"},  // live take 0055: "how are you doing"
        {"what is your name", "Meow!"},
        {"who are you", "Meow!"},
        {"how are you", "I am purring"},
        {"tell me a joke", "Why did"},
        {"hello", "Hello!"},
        {"hi kitty", "Hello!"},
        {"thanks", "You are"},
        {"can we play", "Yes!"},
        {"what is the weather like to day", ""},
        {"how many apples are there on the big tree", ""},
        {"the quick brown fox jumps over the lazy dog", ""},
        {"this is high", ""},
    };
    int fail = 0;
    for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        const char *r = reply_kitty(t[i].heard);
        const int ok = t[i].want[0] ? !strncmp(r, t[i].want, strlen(t[i].want)) : !r[0];
        if (!ok) fail++;
        printf("%s  %-45s -> %s\n", ok ? "ok  " : "FAIL", t[i].heard, r[0] ? r : "(no canned line)");
    }
    char out[200];
    reply_compose("", out, sizeof(out));
    printf("empty -> %s\n%d failed\n", out, fail);
    return fail != 0;
}
