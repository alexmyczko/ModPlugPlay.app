/* All Rights reserved */

#include <AppKit/AppKit.h>
#include <AppKit/NSButton.h>
#include "global.h"
#include "Controller.h"

void checksongnumber(void)
{
    if ([songs count] == 0) {
	cursong = 0;
	return;
    }

    if (cursong < 0)
	cursong = [songs count]-1;

    if (cursong >= [songs count])
	cursong = 0;
	/* cursong = [songs count]-1; */

    NSLog(@"%d/%d\n",1+cursong,[songs count]);
}

int get_byteorder(void)
/* 0 LE little endian (intel)
   1 BE big endian (sparc, powerpc, motorola)
   2 unknown
*/
{
    int ival;
#define sz sizeof(ival)
    char s[sz];
    char t[sz];
    int i, lit, big;

    for (i=0; i<sz; i++) s[i] = i;
    ival = *(int *)s;
    big = lit = 0;
    for (i=0; i<sz; i++) {
        char c = ival&0xff;
        ival >>= 8;
        if (s[i] == c) lit++;
        if (s[sz-i-1] == c) big++;
        t[i] = c;
    }
    if (lit == sz && big == 0) {
        return 0;
    } else if (big == sz && lit == 0) {
        return 1;
    } else {
        return 2;
    }
}

/* Load a button icon from the app's Resources/ModPlugPlay.gorm directory.
   [NSImage imageNamed:] does not resolve paths nested inside Resources, so
   look up the file explicitly instead of letting buttons lose their images. */
static NSImage *buttonImage(NSString *name)
{
    NSBundle *bundle = [NSBundle mainBundle];
    NSString *path = [bundle pathForResource:name
                                     ofType:@"png"
                                inDirectory:@"ModPlugPlay.gorm"];
    NSImage *image = nil;

    if (path != nil)
      image = [[[NSImage alloc] initWithContentsOfFile:path] autorelease];
    if (image == nil)
      image = [NSImage imageNamed:name];

    /* These PNGs carry bogus pHYs resolutions (720 or 7185 dpi), which makes
       GNUstep scale them down to 3.2pt or 0.48pt. Use the pixel size so every
       button icon renders at its intended size. */
    if (image != nil) {
        NSSize size = NSMakeSize(0.0, 0.0);
        NSEnumerator *e = [[image representations] objectEnumerator];
        NSImageRep *rep;

        while ((rep = [e nextObject]) != nil) {
            if ([rep pixelsWide] > size.width)
              size.width = [rep pixelsWide];
            if ([rep pixelsHigh] > size.height)
              size.height = [rep pixelsHigh];
        }
        if (size.width > 0.0 && size.height > 0.0)
          [image setSize:size];
    }
    return image;
}


@implementation Controller

- (BOOL) openSong: (NSString *)songname
{
  NSData *content = [NSData dataWithContentsOfFile:songname];
  NSString *title;

  if (!content)
    return NO;

  decoder_close(dec);
  dec = decoder_open([songname fileSystemRepresentation], [content bytes], [content length]);
  if (!dec)
    return NO;

  /* reopen the output device if this file has a different format */
  if (device == NULL || aoformat.rate != dec->rate || aoformat.channels != dec->channels) {
    if (device != NULL)
      ao_close(device);
    aoformat.rate = dec->rate;
    aoformat.channels = dec->channels;
    device = ao_open_live(default_driver, &aoformat, NULL);
    if (device == NULL) {
      NSLog(@"Could not open audio device for %d Hz, %d channels", dec->rate, dec->channels);
      decoder_close(dec);
      dec = NULL;
      return NO;
    }
  }

  modlen = dec->length_ms / 1000;
  if (modlen < 1)
    modlen = 1;

  title = [NSString stringWithUTF8String:dec->title];
  if (title == nil)  /* not UTF-8, e.g. module names */
    title = [NSString stringWithCString:dec->title encoding:NSISOLatin1StringEncoding];
  if ([title length] == 0)
    title = [songname lastPathComponent];

  [window setTitle:[songname lastPathComponent]];
  [fileLabel setStringValue:title];
  return YES;
}


- (BOOL) startSongStep: (int)step
{
  /* Open the song `step` away from the current one (0 = current), skipping
     unplayable files, and start playing it. Gives up after one full pass. */
  int n = [songs count], tries;

  if (isplaying)
    [timer invalidate];
  isplaying = ispause = 0;
  gettimeofday(&tvstart,NULL);

  for (tries = 0; tries < n; tries++) {
    cursong += (tries == 0 || step != 0) ? step : 1;
    checksongnumber();
    if ([self openSong:[songs objectAtIndex:cursong]])
      break;
  }
  if (tries == n) {
    [self stop:nil];
    [fileLabel setStringValue:(n ? @"No playable files" : @"Drop music files here")];
    return NO;
  }

  mlen = dec->read(dec, audio_buffer, BUF_SIZE);
  ao_play(device, (char *)audio_buffer, mlen);

  isplaying = 1;
  ispause = 0;
  [self updatePlayPause];

  timer = [NSTimer scheduledTimerWithTimeInterval:0.0 target:self \
      selector:@selector(continuePlay) userInfo:nil repeats:YES ];
  return YES;
}

- (void) nextSong: (id)sender
{
  [self startSongStep:1];
}

- (void) prevSong: (id)sender
{
  [self startSongStep:-1];
}

/* Give every transport button an icon-only image and clear the placeholder
   titles left in the GORM, so buttons never show "Button"/"prev" text. */
- (void) setupTransportButtons
{
    NSEnumerator *e = [[[window contentView] subviews] objectEnumerator];
    NSView *view;

    while ((view = [e nextObject]) != nil) {
        NSButton *button;
        NSString *action, *name = nil;

        if (![view isKindOfClass:[NSButton class]])
          continue;
        button = (NSButton *)view;
        action = NSStringFromSelector([button action]);

        if ([action isEqualToString:@"prevSong:"])
          name = @"gnustep-prev";
        else if ([action isEqualToString:@"backward:"])
          name = @"gnustep-fastrewind";
        else if ([action isEqualToString:@"play:"])
          name = @"gnustep-play";
        else if ([action isEqualToString:@"forward:"])
          name = @"gnustep-fastforward";
        else if ([action isEqualToString:@"nextSong:"])
          name = @"gnustep-next";
        else if ([action isEqualToString:@"stop:"])
          name = @"gnustep-stop";
        else if ([action isEqualToString:@"loopUnloop:"])
          continue; /* handled by updateLoopButton */

        if (name != nil) {
            [button setTitle:@""];
            [button setAlternateTitle:@""];
            [button setImagePosition:NSImageOnly];
            [button setImage:buttonImage(name)];
        }
    }
}

- (void) updatePlayPause
{
    BOOL playing = (isplaying && !ispause);
    NSEnumerator *e = [[[NSApp mainMenu] itemArray] objectEnumerator];
    NSMenuItem *item;

    [playPause setImage:buttonImage(playing ? @"gnustep-pause" : @"gnustep-play")];
    while ((item = [e nextObject]) != nil) {
        NSEnumerator *se = [[[item submenu] itemArray] objectEnumerator];
        NSMenuItem *sub;
        while ((sub = [se nextObject]) != nil) {
            if ([sub action] == @selector(play:))
              [sub setTitle:(playing ? @"Pause" : @"Play")];
        }
    }
}

- (void) updateLoopButton
{
    [loopSong setTitle:@""];
    [loopSong setAlternateTitle:@""];
    [loopSong setImagePosition:NSImageOnly];
    [loopSong setImage:buttonImage(islooping ? @"gnustep-loop" : @"gnustep-loop-not")];
    [loopSong setToolTip:(islooping ? @"Repeat current song: on"
                                    : @"Repeat current song: off")];

    /* Keep the Loop menu item in sync with the button. */
    NSEnumerator *e = [[[NSApp mainMenu] itemArray] objectEnumerator];
    NSMenuItem *item;
    while ((item = [e nextObject]) != nil) {
        NSEnumerator *se = [[[item submenu] itemArray] objectEnumerator];
        NSMenuItem *sub;
        while ((sub = [se nextObject]) != nil) {
            if ([sub action] == @selector(loopUnloop:))
              [sub setState:(islooping ? NSOnState : NSOffState)];
        }
    }
}

- (void) awakeFromNib
{
    ao_info *default_info;
    dec=NULL;

    gettimeofday(&tvstart,NULL);
    if ([songs count] > 0) {
        [window setTitle:[[songs objectAtIndex:0] lastPathComponent]];
    } else {
        [window setTitle:@"ModPlugPlay"];
        [fileLabel setStringValue:@"Drop music files here"];
    }
    [progressBar setDoubleValue:0.0];

    islooping = 0;
    [self setupTransportButtons];
    [self updatePlayPause];
    [self updateLoopButton];

    /* accept files dropped on the window and on the application icon */
    [NSApp setDelegate:self];
    [window setDelegate:self];
    [window registerForDraggedTypes:[NSArray arrayWithObject:NSFilenamesPboardType]];
    [songPosition setStringValue:@""];
    /* [fileLabel setStringValue:[NSString stringWithCString:ModPlug_GetName(modfile)]];*/

    /* 
    integrate this into defaults db
    
    outputDriver=@"oss";
    outputFreq=44100;
    outputBits=16
    outputChannels=2; */

    ao_initialize();
    default_driver=ao_default_driver_id();
    
    aoformat.bits=16;
    aoformat.channels=2;
    aoformat.rate=44100;
    if (get_byteorder()==1) {
	aoformat.byte_format = AO_FMT_BIG;
    } else {
	aoformat.byte_format = AO_FMT_LITTLE;
    }
    device = ao_open_live(default_driver, &aoformat, NULL /* no options */);
    default_info=ao_driver_info(ao_default_driver_id());

    if (device == NULL) {
	NSRunCriticalAlertPanel(@"Error opening device", \
    	[NSString stringWithFormat:@"Could not open %s device.", default_info->short_name], \
	@"OK", nil, nil);
							
	exit(1);
    } else {
        printf("Using %s for playback\n",default_info->short_name);
    }
}

- (void) applicationDidFinishLaunching: (NSNotification *)notification
{
    /* Add "Open..." to the Song menu once the main menu is installed. */
    NSEnumerator *e = [[[NSApp mainMenu] itemArray] objectEnumerator];
    NSMenuItem *item;

    [self updatePlayPause];
    [self updateLoopButton];
    while ((item = [e nextObject]) != nil) {
        if ([[item title] isEqualToString:@"Song"] && [item submenu] != nil) {
            NSMenu *menu = [item submenu];
            NSMenuItem *open = [[NSMenuItem alloc] initWithTitle:@"Open..."
                                                          action:@selector(open:)
                                                   keyEquivalent:@"o"];
            [open setTarget:self];
            [menu insertItem:open atIndex:0];
            [menu insertItem:[NSMenuItem separatorItem] atIndex:1];
            [open release];
            break;
        }
    }
}

- (void) stop: (id)sender
{
    if (isplaying && !ispause) printf(""); /* close(audio_fd);*/
    if (isplaying) [timer invalidate];

    isplaying = ispause = 0;

    /* cursong = 0; */
    /* [fileLabel setStringValue:[[songs objectAtIndex:0] lastPathComponent]]; */
    gettimeofday(&tvstart,NULL);
    [progressBar setDoubleValue:0.0];
    [songPosition setStringValue:@""];
    [self updatePlayPause];
}

- (void) pause: (id)sender
{
    /* are we playing a song? */
    if (!(isplaying && !ispause))
	return;

    ispause = 1;
    /*close(audio_fd);*/

    [self updatePlayPause];
}

- (void) forward: (id)sender
{
    if (isplaying) {
	if ((tv.tv_sec-tvstart.tv_sec+10) < modlen ) {
	    dec->seek(dec,((tv.tv_sec-tvstart.tv_sec)*1000+10000) );
    	    tvstart.tv_sec-=10;
	} else if (islooping) {
	    [self startSongStep:0];
	} else {
	    [self nextSong:nil];
	}
    }
}

- (void) backward: (id)sender
{
    if (isplaying) {
	dec->seek(dec,((tv.tv_sec-tvstart.tv_sec)*1000-10000) );
	if ((tv.tv_sec-tvstart.tv_sec-10) > 0 ) {
	    tvstart.tv_sec+=10;
	} else {
    	    gettimeofday(&tvstart,NULL);
        }
    }
}

- (void) continuePlay
{
  int len;
  gettimeofday(&tv,NULL);
  NSString *sopos=[NSString stringWithFormat:@"%0.0f/%0d\"", (float)(tv.tv_sec-tvstart.tv_sec), modlen];
  /* NSString *sopos=[NSString stringWithFormat:@"%0.1f/%0.0f\"", ((tv.tv_sec-tvstart.tv_sec)+(tv.tv_usec/100000-tvstart.tv_usec/100000)/10.0), (ModPlug_GetLength(modfile)/1000.0)]; */

  if (ispause == 0)
  {
    mlen = dec->read(dec, audio_buffer, BUF_SIZE);
    ao_play(device, (char *)audio_buffer, mlen);
/*    if ((len = write(audio_fd, audio_buffer, mlen)) == -1) {
      perror("audio write");
      exit(1);
    }*/
    if (mlen == 0) {
      if (islooping)
        [self startSongStep:0];
      else
        [self nextSong:nil];
    }
  }
  
  [songPosition setStringValue:sopos];
  [progressBar setDoubleValue:(435.0 / modlen * ((tv.tv_sec-tvstart.tv_sec)+(tv.tv_usec/10000-tvstart.tv_usec/10000)/100.0))];
  usleep(1);
  
  return;
}

- (void) loopUnloop: (id)sender
{
    islooping = !islooping;
    [self updateLoopButton];
}

- (void) play: (id)sender
{
  /* toggle pause / resume while a song is loaded */
  if (isplaying) {
    ispause = !ispause;
    [self updatePlayPause];
    return;
  }

  [self startSongStep:0];
}

- (void) settings: (id)sender
{
    /* [self stop:nil]; */
    
    /*
    [NSBundle loadNibNamed:@"Settings" owner:self];
    [window makeKeyAndOrderFront: self];
    */
}

/* ---- opening files: menu, command line, application icon, window drops ---- */

- (void) open: (id)sender
{
  NSOpenPanel *panel = [NSOpenPanel openPanel];

  [panel setTitle:@"Open Music Files"];
  [panel setCanChooseFiles:YES];
  [panel setCanChooseDirectories:YES];
  [panel setAllowsMultipleSelection:YES];
  if ([panel runModal] == NSOKButton)
    [self openFiles:[panel filenames]];
}

static void addPath(NSString *path, NSMutableArray *out)
{
  NSFileManager *fm = [NSFileManager defaultManager];
  BOOL isdir = NO;

  if (![fm fileExistsAtPath:path isDirectory:&isdir])
    return;
  if (isdir) {
    NSArray *entries = [[fm directoryContentsAtPath:path]
                         sortedArrayUsingSelector:@selector(caseInsensitiveCompare:)];
    NSEnumerator *e = [entries objectEnumerator];
    NSString *name;
    while ((name = [e nextObject]) != nil)
      if (![name hasPrefix:@"."])
        addPath([path stringByAppendingPathComponent:name], out);
  } else {
    [out addObject:path];
  }
}

/* Append files (folders are expanded) to the playlist and play the first. */
- (void) openFiles: (NSArray *)paths
{
  NSMutableArray *added = [NSMutableArray array];
  NSEnumerator *e = [paths objectEnumerator];
  NSString *path;

  while ((path = [e nextObject]) != nil)
    addPath([path stringByStandardizingPath], added);
  if ([added count] == 0)
    return;

  cursong = [songs count];
  [songs addObjectsFromArray:added];
  [self startSongStep:0];
}

- (BOOL) application: (NSApplication *)app openFile: (NSString *)filename
{
  [self openFiles:[NSArray arrayWithObject:filename]];
  return YES;
}

- (void) application: (NSApplication *)app openFiles: (NSArray *)filenames
{
  [self openFiles:filenames];
}

- (NSDragOperation) draggingEntered: (id <NSDraggingInfo>)sender
{
  if ([[[sender draggingPasteboard] types] containsObject:NSFilenamesPboardType])
    return NSDragOperationCopy;
  return NSDragOperationNone;
}

- (NSDragOperation) draggingUpdated: (id <NSDraggingInfo>)sender
{
  return [self draggingEntered:sender];
}

- (BOOL) prepareForDragOperation: (id <NSDraggingInfo>)sender
{
  return YES;
}

- (BOOL) performDragOperation: (id <NSDraggingInfo>)sender
{
  id files = [[sender draggingPasteboard] propertyListForType:NSFilenamesPboardType];
  if (![files isKindOfClass:[NSArray class]])
    return NO;
  [self openFiles:files];
  return YES;
}

@end
