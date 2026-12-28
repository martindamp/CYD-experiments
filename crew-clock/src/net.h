#pragma once
#include <stddef.h>
void netSetup(const char* fwName, const char* version, void (*statusFn)(const char*));
void netLoop();
bool netOnline();
bool netHasWifi();                                    // credentials saved
void netInfo(char* out, size_t len);                  // IP address or "No Wi-Fi"
void netCheckAndUpdate(const char* runningVersion);   // blocking; reboots if it installs
