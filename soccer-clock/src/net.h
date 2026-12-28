#pragma once
#include <stddef.h>
#include "wifipage.h"
void netSetup(const char* fwName, const char* version, void (*statusFn)(const char*));
void netLoop();
bool netOnline();
bool netHasWifi();                                    // credentials saved
// The Wi-Fi page. The saved network is only replaced once the new one works.
void netWifiOpen(WifiPage& page);
void netWifiLoop(WifiPage& page);                     // call often while the page is open
void netWifiDo(WifiPage& page, WifiPage::Ask ask);    // SCAN or JOIN
void netWifiClose();                                  // back to the saved network
void netInfo(char* out, size_t len);                  // IP address or "No Wi-Fi"
void netCheckAndUpdate(const char* runningVersion);   // blocking; reboots if it installs
