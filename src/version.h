/* Ritmotron by DarthPoti - version (la compilacion puede fijarla con -D)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifndef RITMOTRON_VERSION
#define RITMOTRON_VERSION "1.0.0-beta.3"
#endif
#define RITMOTRON_REPO "DarthPoti/Obs-Ritmotron-DarthPoti"
/* para los conectores de chat (copiados de TotalChatron, del mismo autor) */
#define RC_VERSION RITMOTRON_VERSION
#define RC_WIDEN2(x) L##x
#define RC_WIDEN(x) RC_WIDEN2(x)
#define RC_USER_AGENT "Ritmotron/" RC_VERSION " (OBS plugin by DarthPoti)"
#define RC_USER_AGENT_W L"Ritmotron/" RC_WIDEN(RC_VERSION) L" (OBS plugin by DarthPoti)"
/* Algunas webs (YouTube, Kick) solo responden bien a un navegador */
#define RC_BROWSER_UA "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
