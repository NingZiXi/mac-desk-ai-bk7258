// See speech.h.
// The server announces every sentence when its sound starts, but not how long it takes. 200 recorded
// sentences: about 0.5 s + 0.11 s per letter. s_pace corrects that for the voice in use.
#include <string.h>
#include "speech.h"

#define TEXT_MAX        768
#define BASE_MS         500
#define LETTER_MS       112
#define LEAD_MS         120             // silence before the first letter
#define TAIL_MS         220             // and after the last one

static char s_text[TEXT_MAX];
static int s_last;                      // where the last sentence starts
static int s_before, s_letters;         // letters before it and in it
static float s_ms;                      // expected length of the last sentence
static float s_pace = 1;
static uint32_t s_t0;
static bool s_talking;

static int _count(const char *s, float *weight)
{
    int n = 0;

    *weight = 0;
    for (; *s; s++) {
        if ((*s & 0xC0) != 0x80) {
            n++;
            bool latin = (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z');
            *weight += *s == ' ' ? 0 : latin ? .4f : 1;
        }
    }
    return n;
}

void speech_clear(void)
{
    s_text[0] = 0;
    s_last = s_before = s_letters = 0;
    s_talking = false;
}

void speech_stop(uint32_t now)
{
    if (s_talking && s_letters >= 4) {
        float r = (now - s_t0) / s_ms;
        if (r > .5f && r < 2) {         // else it was interrupted, or the network stalled
            s_pace += .25f * s_pace * (r - 1);
            s_pace = s_pace < .6f ? .6f : s_pace > 1.7f ? 1.7f : s_pace;
        }
    }
    s_talking = false;
}

void speech_add(const char *sentence, bool first, uint32_t now)
{
    speech_stop(now);
    if (first) {
        speech_clear();
    }
    size_t have = strlen(s_text), n = strlen(sentence);
    if (have + n + 2 > TEXT_MAX) {      // forget what was said long ago
        speech_clear();
        have = 0;
    }
    if (n > TEXT_MAX - 2) {
        n = TEXT_MAX - 2;
        while (n && (sentence[n] & 0xC0) == 0x80) {
            n--;
        }
    }
    s_before += s_letters;
    if (have && !(s_text[have - 1] & 0x80) && s_text[have - 1] != ' ' && !(sentence[0] & 0x80)) {
        s_text[have++] = ' ';           // between two Latin sentences
        s_before++;
    }
    s_last = (int)have;
    memcpy(s_text + have, sentence, n);
    s_text[have + n] = 0;
    float w;
    s_letters = _count(s_text + have, &w);
    s_ms = (BASE_MS + LETTER_MS * w) * s_pace;
    s_t0 = now;
    s_talking = true;
}

bool speech_going(void)
{
    return s_talking;
}

const char *speech_text(void)
{
    return s_text;
}

const char *speech_sentence(void)
{
    return s_text + s_last;
}

int speech_shown(uint32_t now)
{
    float lead = LEAD_MS * s_pace, len = s_ms - lead - TAIL_MS * s_pace;
    float part = s_letters ? ((now - s_t0) - lead) / len : 0;

    part = part < 0 ? 0 : part > 1 ? 1 : part;
    return s_before + (int)(part * s_letters + .5f);
}
