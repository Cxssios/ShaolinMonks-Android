#pragma once
#include "core/input.h"
namespace netplay {
input::Pad Apply(int port, input::Pad local);
int LocalPort();
bool Active();
void Frame();
}
