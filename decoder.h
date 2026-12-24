#ifndef __DECODER_H
#define __DECODER_H

#include <stddef.h>

/* A format-independent audio source producing interleaved signed 16-bit
   native-endian PCM. */
typedef struct Decoder Decoder;

struct Decoder {
    const char *kind;        /* "module", "mp3", "ogg", "wav", "qoa" */
    int rate;                /* sample rate in Hz */
    int channels;            /* number of interleaved channels */
    long length_ms;          /* total length, 0 if unknown */
    char title[256];         /* UTF-8 (or raw module name), may be empty */

    /* Fill buf with up to `bytes` bytes; returns bytes written, 0 at end. */
    int  (*read)(Decoder *d, void *buf, int bytes);
    void (*seek)(Decoder *d, long ms);
    void (*close)(Decoder *d);
    void *priv;
};

/* Open the file at `path`, whose full contents are `data`/`len`.
   Returns NULL if no decoder recognises it. */
Decoder *decoder_open(const char *path, const void *data, size_t len);

static inline void decoder_close(Decoder *d) { if (d) d->close(d); }

#endif
