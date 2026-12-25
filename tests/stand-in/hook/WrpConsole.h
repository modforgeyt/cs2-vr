#pragma once
#include "../shared/AfxConsole.h"
struct MockCmd { MockCmd(const char * n, void(*f)(advancedfx::ICommandArgs*)); };
#define CON_COMMAND(name, d) static void name(advancedfx::ICommandArgs * args); static MockCmd name##_c(#name, name); static void name(advancedfx::ICommandArgs * args)
