// Fetches the club news in a background task, so the animation never waits for the network.
#pragma once
#include <Arduino.h>
#include "feed.h"
extern Club club;
void clubLoad(bool nameIsDefault, const char* name);
void clubSave();
void feedLoop(bool ready);                     // ready = online and the time is known
void feedRestart();                            // another club: forget the old news, fetch now
bool feedBusy();
const Ticker& feedBoard();                     // for drawing (font codes)
const Ticker& feedText();                      // the same in UTF-8
// Get a URL (https, root certificates checked). Characters go to `sink`, or bytes to `raw`.
bool fetchUrl(const String& url, Sink* sink, Print* raw = nullptr, size_t limit = 200000);
