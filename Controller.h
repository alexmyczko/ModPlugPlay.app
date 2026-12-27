/* All Rights reserved */

#include <AppKit/AppKit.h>
#include "global.h"

@interface Controller : NSObject
{
    int isplaying, ispause, islooping;
    unsigned char audio_buffer[BUF_SIZE];
    int audio_fd;
    Decoder *dec;
    id fileLabel,loopSong,songPosition,progressBar,playPause;
    id window;
    int mlen,modlen;
    NSTimer *timer;
    struct timeval tv,tvstart,tvpause,tvunpause,tvptotal;
    id outputDriver,outputFreq,outputBits,outputChannels;
  
    ao_device *device;
    ao_sample_format aoformat;
    int default_driver;
}
- (void) stop: (id)sender;
- (void) pause: (id)sender;
- (void) forward: (id)sender;
- (void) backward: (id)sender;
- (void) play: (id)sender;
- (void) nextSong: (id)sender;
- (void) prevSong: (id)sender;
- (void) loopUnloop: (id)sender;
- (void) settings: (id)sender;
- (void) open: (id)sender;
- (BOOL) openSong: (NSString *)songname;
- (BOOL) startSongStep: (int)step;
- (void) openFiles: (NSArray *)paths;
- (void) setupTransportButtons;
- (void) updatePlayPause;
- (void) updateLoopButton;
@end
