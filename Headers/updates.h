#pragma once

#include <windows.h>

namespace pdw { namespace updates {

bool Applying();
void Initialize();
void Schedule();
void RefreshDialog(HWND window);
void SetDaily(HWND window);
void CheckNow();
bool Staged();
bool Ready();
bool Approve(bool saved);
void Stop();

} }
