// Relay station name check. The relay account stores the station call that belongs
// to the account key. Ask the relay for it at boot and after a key change, so the
// station name on the stick matches the key without a Connect first.
#pragma once

void relayid_start();
