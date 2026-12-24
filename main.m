#include <stdio.h>

#include <AppKit/NSApplication.h>
#include <Foundation/Foundation.h>

#include "global.h"

NSMutableArray *songs = nil;
int cursong = 0;
ModPlug_Settings settings;

void usage(void) {
  printf("Copyright (C) 2003, 2004, 2017 Alex Myczko and Thomas Steinacher\n");
  printf("Version %s compiled on %s at %s.\n", VERSION, __DATE__, __TIME__);
  printf("\n");
  printf("Usage: ModPlugPlay [FILES]\n");
  printf("Files can also be dropped on the window or the application icon.\n");
  printf("\n");
}

// int main(int argc, const char *argv[]) {
int main(int argc, const char **argv) {
  if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
    usage();
    exit(0);
  }

  /* Files on the command line, dropped on the application icon or opened
     from the file manager are delivered by GNUstep to the Controller's
     application:openFiles: once the app has launched. */
  songs = [[NSMutableArray alloc] init];

  ModPlug_GetSettings(&settings);
  settings.mResamplingMode = MODPLUG_RESAMPLE_FIR;
  settings.mChannels = 2;
  settings.mBits = 16;
  settings.mFrequency = 44100;
  ModPlug_SetSettings(&settings);

  return NSApplicationMain (argc, argv);
}
