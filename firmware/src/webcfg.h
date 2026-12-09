// Station setup web page on the stick: http://<stick ip>/
// Station name, how the radio is reached (RemoteStick relay or K4 direct), the Mumble server
// for radio audio, and the CW macros. Secrets are never sent back to the browser.
#pragma once

void webcfg_start(); // starts the HTTP server on port 80 (call once, after the network stack is up)
