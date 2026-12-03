#pragma once

#include <windows.h>

// Posted to the main window. lParam is a BleMsg* the window proc deletes
constexpr UINT WM_BLE = WM_APP + 1;

enum BleUiKind {
    kBleUiIdle = 0,
    kBleUiScanning = 1,
    kBleUiConnecting = 2,
    kBleUiConnected = 3,
    kBleUiSending = 4,
    kBleUiSent = 5,
    kBleUiSendFailed = 6,
};

struct BleMsg {
    unsigned generation = 0;
    int kind = kBleUiIdle;
    wchar_t text[180] = {};
};

void BleConnectClicked(HWND hwnd);
void BleSendGcode(const char* text);
void BleCancelPlot();
bool BleOnMessage(int kind, unsigned generation);
void BleShutdown();
