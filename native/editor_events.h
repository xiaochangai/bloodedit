/* Snapshot and selection events have already drained. Rendering is coalesced
   separately so a timer in a nested message loop can never reserve a command. */
#include "bloodedit_bridge.h"

static int next_action(BloodEditHostEvent *command, int *pending_render, BloodEditHostEvent *out) {
    if (command->kind != BE_EV_NONE) {
        *out = *command;
        command->kind = BE_EV_NONE;
    } else if (*pending_render) {
        *pending_render = 0;
        *out = (BloodEditHostEvent){BE_EV_RENDER, 0, 0, 0};
    } else return 0;
    return 1;
}
