// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <stdbool.h>

/** launch_request_connect() - True once after the LiveArea's "Connect to my console" was touched
 * (template.xml's target, psla:connect), whether it started VitaPlay or VitaPlay was already
 * open. Asks the system once a second at most. UI thread. */
bool launch_request_connect(void);

/** launch_request_discard() - Forget a touch that came during a stream: back on Home, nothing must
 * connect by itself. */
void launch_request_discard(void);
