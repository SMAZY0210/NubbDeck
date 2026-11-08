// Where the internal RAM goes: free memory noted at points during start-up and at events
// (Wi-Fi up, Bluetooth connected...), printed with serial 'H'.
#pragma once
#include <stdint.h>

void memMark(const char *label);
void memMarksPrint();
