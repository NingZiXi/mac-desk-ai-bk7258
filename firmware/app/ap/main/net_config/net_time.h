#pragma once

// Keeps the clock right: asks a time server (NTP) now and then every hour. Call it when the network is up; more
// calls only ask again.
void net_time_sync(void);
