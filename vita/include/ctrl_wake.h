/**
 * @file ctrl_wake.h
 * @brief Wakes the input thread when the system has just read the buttons (VitaPlay 0.1.32)
 *
 * The Vita reads its buttons once per screen refresh, and the input thread looks at that reading
 * every 2 ms: a press waits 1 ms on average for the next look. With "Faster display" a small thread
 * waits in the system for the next reading and wakes the input thread at once. The input thread
 * keeps its own rhythm for the motion sensors: it is only woken earlier. "Paced controls" (0.1.37)
 * uses it too, to look seldom without missing a press. All calls from the input thread.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** ctrl_wake_use() - Start or stop the small thread to match @on; cheap when nothing changes. If it
 * cannot start, the input thread goes on as without it. */
void ctrl_wake_use(bool on);

/** ctrl_wake_on() - The small thread runs. */
bool ctrl_wake_on(void);

/** ctrl_wake_sleep() - Sleep @us, less if the buttons are read meanwhile. True: they were. */
bool ctrl_wake_sleep(uint32_t us);
