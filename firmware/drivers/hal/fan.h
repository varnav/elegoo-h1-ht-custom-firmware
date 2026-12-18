#pragma once

namespace h1::hal::fan {

// TIMER0 PWM at 25 kHz with the board's 8 MHz clock. Starts at 0%.
void initialize();
void setDutyPercent(unsigned percent);
// Push-pull limits the fan's speed input to 3.3 V, below the level its own pull-up reaches. Open
// drain releases the input during the high part of each period, so 100% equals the undriven
// start-up state: the fan's full speed. Low stays low, so 0% still stops the fan.
void setFullRange(bool enabled);
// Reports whether at least one FG edge was captured, then clears the flag.
bool takePulse();

}  // namespace h1::hal::fan
