#ifndef RELAY_H
#define RELAY_H

#include "onion.h"

// Copies bytes in both directions between two connected sockets until
// both directions have ended. When one side stops sending (EOF), the
// other side's write half is shut down, so it sees EOF too, and the
// opposite direction keeps flowing. Returns when both directions are done
// or on an error. Closes neither socket: the caller owns them.
//
// `layers` says what this hop adds or removes on the way (see onion.h).
// With the default Layers, bytes pass through unchanged. A frame that
// fails to open (wrong key or changed bytes) or is too large ends the
// relay.
void relay(int clientSide, int serverSide,
           const onion::Layers &layers = onion::Layers{});

#endif
