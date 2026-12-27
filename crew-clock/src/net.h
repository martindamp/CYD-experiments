#pragma once
void netSetup(const char* fwName, const char* version, void (*statusFn)(const char*));
void netLoop();
bool netOnline();
bool netHasWifi();                                    // credentials saved
void netCheckAndUpdate(const char* runningVersion);   // blocking; reboots if it installs
