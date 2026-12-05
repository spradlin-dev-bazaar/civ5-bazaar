#pragma once

// The status words. Mod authors' copies of the in-game checker compare them, so none may change by accident;
// tests/ingame checks them against the checker's list.
#define CIV_REPORT_LOADED "Loaded"
#define CIV_REPORT_NOT_LOADED "Not loaded"
#define CIV_REPORT_TURNED_OFF "Turned off after a crash"
#define CIV_REPORT_SKIPPED "Skipped"

// The checker does not compare these.
#define CIV_REPORT_WARNING "Warning"
#define CIV_REPORT_NOT_IN_SAVES "This plugin's mod is not marked as affecting saved games, so Bazaar does not load it: it would be missing from games loaded from a save. Ask the plugin's author to fix this."
