
# ModPlugPlay.app

a module player for [GNUstep](https://github.com/gnustep/)

![Screenshot](https://raw.github.com/alexmyczko/ModPlugPlay.app/master/ModPlugPlay.png?raw=true "Screenshot")

Requirements:
    [libopenmpt](https://github.com/OpenMPT/openmpt) or [libmodplug](https://github.com/Konstanty/libmodplug) [libmpg123](https://www.mpg123.de/), [libvorbis](https://github.com/xiph/vorbis), [AdPlug](https://github.com/adplug/adplug), [WildMidi](https://github.com/Mindwerks/wildmidi) and [libao](https://github.com/xiph/libao) (try alsa or oss in /etc/libao.conf or ~/.libao), [libbinio](https://github.com/adplug/libbinio), [pkgconf](https://github.com/pkgconf/pkgconf)

Usage:
    Launch ModPlugPlay.app and drop music files or folders on its window or
    application icon, or pass them on the command line: ModPlugPlay [FILES]
    Use "Open..." in the Song menu to choose files or folders from a dialog.
    Dropped files are added to the playlist and the first one starts playing.

Supported file formats:
    mod s3m xm it mdl mtm okt psm med far dsm dmf amf 669
    mp3 ogg (Vorbis) wav (PCM 8/16/24/32-bit, float) qoa
    mid rmi xmi hmp hmi mus (via WildMidi, using the TiMidity patch set from
        /etc/timidity/timidity.cfg; set WILDMIDI_CFG to use another config.
        Falls back to AdPlug OPL synthesis if no config is found)
    OPL/AdLib: hsc rad a2m d00 cmf dro raw imf laa ksm dtm sng lds sci and
        everything else AdPlug supports

Some music files:
    [chiptune](http://www.chiptune.com/)
    [modarchive](https://modarchive.org/)
    [musiccontests](http://ftp.hornet.org/pub/demos/music/contests/)
    [keygenmusic](http://www.keygenmusic.net/)

Alex Myczko <alex@aiei.ch>
