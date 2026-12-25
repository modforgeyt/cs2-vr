#pragma once
#include <windows.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <cwchar>
extern "C++" UINT MockSendInput(UINT n, LPINPUT in, int size);
extern "C++" HWND MockForeground();
extern "C++" BOOL MockCursorInfo(PCURSORINFO p);
#define SendInput MockSendInput
#define GetForegroundWindow MockForeground
#define GetCursorInfo MockCursorInfo
