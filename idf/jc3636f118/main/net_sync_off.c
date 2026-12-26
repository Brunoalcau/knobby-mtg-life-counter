#include "net_sync.h"

/* Table Sync is off in this port on purpose. The S3 implementation sends
 * player names in unauthenticated broadcasts (R-04 in docs/audit), so it is
 * not carried over until the packets are authenticated. */

void net_sync_send_state(void) {}
void net_sync_send_names(void) {}
void net_sync_send_reply(void) {}
int net_sync_start_game(void) { return 0; }
int net_sync_join_game(void) { return 0; }
void net_sync_leave_game(void) {}
int net_sync_status(void) { return NET_SYNC_OFF; }
int net_sync_code(void) { return -1; }
