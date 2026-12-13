#ifndef PDW_WORKSPACE_H
#define PDW_WORKSPACE_H

#include <windows.h>
#include <string>
#include <vector>

struct PdwLiveSignalSnapshot;

bool WorkspaceCreate(HWND parent);
bool WorkspaceCommand(HWND parent, UINT command);
bool WorkspaceKey(const MSG& message);
void WorkspaceResize(HWND parent, int width, int top, int bottom);
void WorkspaceObserve(const PdwLiveSignalSnapshot& signal);
bool WorkspaceCovered();
void WorkspaceShowWarnings(bool show);
int WorkspaceHeaderHeight(HWND parent);
std::vector<std::string> WorkspaceSnapshot(bool filtered);
void WorkspaceFind(HWND parent, bool filtered, bool reading);

#endif
