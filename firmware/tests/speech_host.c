// stdin: "a <ms> <first> <sentence>", "s <ms>", "q <ms>" (prints the letters shown); see speech_check.py
#include <stdio.h>
#include <string.h>
#include "speech.h"
int main(void)
{
    static char l[4096];
    while (fgets(l, sizeof(l), stdin)) {
        unsigned t; int first, k = 0;
        l[strcspn(l, "\n")] = 0;
        if (sscanf(l, "a %u %d %n", &t, &first, &k) == 2) speech_add(l + k, first, t);
        else if (sscanf(l, "s %u", &t) == 1) speech_stop(t);
        else if (sscanf(l, "q %u", &t) == 1) printf("%d %s\n", speech_shown(t), speech_text());
    }
    return 0;
}
