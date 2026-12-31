#pragma once

// The firmware is built in one of two modes, chosen by the PlatformIO environment:
//   full       everything, games included (lilygo-epd47-s3, t5s3-pro and their release environments)
//   read only  no games; everything used for reading and for getting books stays
//              (environments that end in -read-only, which define READ_ONLY_BUILD)
//
// A new game goes in GamesActivity, with its include and goTo function inside READER_GAMES in ActivityManager. The home
// menu has one entry for all games, in HomeActivity::buildMenu(). The linker then leaves out the games' own code and
// data, because nothing refers to them.
#ifdef READ_ONLY_BUILD
#define READER_GAMES 0
#else
#define READER_GAMES 1
#endif
