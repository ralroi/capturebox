// File version: 5
// =============================================================
//  CaptureBox — version.h
//  The firmware version reported to the Pi (shown on the Boxes page).
//  Bump it together with CHANGELOG.md whenever the box firmware changes.
//  (Overrides any FIRMWARE_VER left in an older config.h.)
// =============================================================
#pragma once
#ifdef FIRMWARE_VER
#undef FIRMWARE_VER
#endif
#define FIRMWARE_VER "1.0.5"
