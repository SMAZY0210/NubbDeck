// Touch diagnostic screen: live raw readings from the XPT2046, a dot where the
// calibrated touch lands, and the same numbers on the serial monitor.
#pragma once

void touchTestShow();
void touchTestUpdate();   // call from loop(); rate-limits itself
