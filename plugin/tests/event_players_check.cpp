#include "maps/event_players.h"

int main() {
	event_players::Session start {77, 1, 10};
	start.Join(2);
	start.Join(2);
	start.Join(3);
	if (start.peers[1] != 3) return 1;
	auto now = start;
	if (!start.Same(now, 0) || !start.Same(now, 1) || start.Same(now, 2)) return 2;
	now.Leave(2);
	if (start.Same(now, 0)) return 3;
	now.Join(4);
	if (now.peers[0] != 4 || start.Same(now, 0) || !start.Same(now, 1)) return 4;
	now.Leave(3);
	now.Join(3);
	if (start.Same(now, 1)) return 5;  // the same peer on a new connection
	now = start;
	++now.generation;
	if (start.Same(now, 0)) return 6;
	if (event_players::Session {}.Same({}, 0)) return 7;
	return 0;
}
