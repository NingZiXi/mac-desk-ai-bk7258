#pragma once
#include <stdbool.h>
#include <stdint.h>

// The answer as it is spoken: collects its sentences and tells how many letters have been said by now.
// Plain C; compare with recorded answers on a PC: out/ui/test/speech_check.py

void speech_clear(void);
void speech_add(const char *sentence, bool first, uint32_t now_ms);     // when its sound starts; first: of an answer
void speech_stop(uint32_t now_ms);      // the answer is over
bool speech_going(void);                // between the first speech_add() and speech_stop()
const char *speech_text(void);          // all sentences so far
const char *speech_sentence(void);      // the last one
int speech_shown(uint32_t now_ms);      // letters of speech_text() to show
