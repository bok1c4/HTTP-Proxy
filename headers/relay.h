#ifndef RELAY_H
#define RELAY_H

// Copies bytes in both directions between two connected sockets until
// both directions have ended. When one side stops sending (EOF), the
// other side's write half is shut down, so it sees EOF too, and the
// opposite direction keeps flowing. Returns when both directions are done
// or on an error. Closes neither socket: the caller owns them.
void relay(int clientSide, int serverSide);

#endif
