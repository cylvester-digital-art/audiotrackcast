// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

// Checks the streaming code without a DAW, a phone or the internet (CI runs
// it on macOS and Windows). Prints one line per check; returns 0 if all pass.
int selfTest();
