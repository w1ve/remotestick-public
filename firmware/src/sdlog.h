// Optional ADIF copy on the stick's MicroSD card. No card, no copy; nothing else changes.
#pragma once

// Append one ADIF record to /sdcard/rs-ft8.adi. Mounts the card on first use.
void sdlog_append(const char *record);
