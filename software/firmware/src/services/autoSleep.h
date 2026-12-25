#pragma once

// Sends rest_event when nobody has used the remote for a while
// (services/sleepWatch.h). Called in every pass of the buttons' task: the event
// ends in the sleep, which is safe only there.
void serviceAutoSleep();
