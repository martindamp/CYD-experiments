// The clock's own web page on the local network: kit colours, club name and logo.
#pragma once
#include "kit.h"
extern Kit kit;
void kitLoad();                      // kit from NVS, logo from LittleFS
void kitSave();                      // only writes when something changed (spares flash)
const uint8_t* logoData();           // nullptr = no logo uploaded
void logoUnload();                   // frees 32 KB, e.g. while an update needs the memory
void logoLoad();
void webLoop(bool online, void (*changed)());
