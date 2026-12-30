// The real UI: four pages, the clock, and the Knob 4 highlighter flow.
#pragma once
#include <stdint.h>

void appBegin();
void appUpdate();   // call from loop()
void appLoopTime(uint32_t busyUs, uint32_t totalUs);   // main.cpp: how long one loop pass worked, and took
void appPrintLoad();   // memory and loop load over serial (test command 'M')
