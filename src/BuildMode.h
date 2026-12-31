#pragma once

// The firmware is built in one of two modes, chosen by the PlatformIO environment:
//   full       everything, games included (lilygo-epd47-s3, t5s3-pro and their release environments)
//   read only  no games; everything used for reading and for getting books stays
//              (environments that end in -read-only, which define READ_ONLY_BUILD)
//
// A new game needs READER_GAMES in three places: its include and goTo function in ActivityManager, and its entry in
// HomeActivity::buildMenu(). The linker then leaves out the game's own code and data, because nothing refers to them.
#ifdef READ_ONLY_BUILD
#define READER_GAMES 0
#else
#define READER_GAMES 1
#endif
