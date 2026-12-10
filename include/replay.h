#ifndef BF_REPLAY_H
#define BF_REPLAY_H

#include "platform.h"

typedef struct Replay Replay;

/* Replay translates scripted device actions into the
 * ordinary SDL event queue. */
Replay *replay_open (const char *path);
void replay_close (Replay *replay);
bool replay_poll (Replay *replay,
                  unsigned frame,
                  SDL_Window *window,
                  char sample[64]);
bool replay_finished (const Replay *replay);

#endif
