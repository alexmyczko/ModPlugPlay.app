/* Format-independent audio decoding for ModPlugPlay.
   Modules via libmodplug/libopenmpt-modplug, MP3 via libmpg123,
   Ogg Vorbis via libvorbisfile, WAV built in, QOA via qoa.h,
   OPL formats via AdPlug (adplug_glue.cc), MIDI via WildMidi using the
   TiMidity patch config (like OpenCubicPlayer). */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <modplug.h>
#include <mpg123.h>
#include <vorbis/vorbisfile.h>
#include <wildmidi_lib.h>
#include <unistd.h>

#define QOA_IMPLEMENTATION
#define QOA_NO_STDIO
#include "qoa.h"

#include "decoder.h"

static int host_is_big_endian(void)
{
    const unsigned short one = 1;
    return *(const unsigned char *)&one == 0;
}

static void set_title(Decoder *d, const char *s, size_t maxlen)
{
    size_t n = 0;
    if (!s) return;
    while (n < maxlen && n < sizeof(d->title) - 1 && s[n]) n++;
    memcpy(d->title, s, n);
    d->title[n] = '\0';
    /* trim trailing spaces (ID3v1 pads with them) */
    while (n > 0 && d->title[n-1] == ' ') d->title[--n] = '\0';
}

static Decoder *decoder_new(const char *kind)
{
    Decoder *d = calloc(1, sizeof(*d));
    if (d) d->kind = kind;
    return d;
}

/* ---------------------------------------------------------------- modules */

static int mod_read(Decoder *d, void *buf, int bytes)
{
    return ModPlug_Read(d->priv, buf, bytes);
}

static void mod_seek(Decoder *d, long ms)
{
    ModPlug_Seek(d->priv, ms < 0 ? 0 : (int)ms);
}

static void mod_close(Decoder *d)
{
    ModPlug_Unload(d->priv);
    free(d);
}

static Decoder *mod_open(const void *data, size_t len)
{
    ModPlug_Settings s;
    ModPlugFile *mf;
    Decoder *d;

    ModPlug_GetSettings(&s);
    mf = ModPlug_Load(data, (int)len);
    if (!mf) return NULL;
    if (!(d = decoder_new("module"))) { ModPlug_Unload(mf); return NULL; }

    d->priv = mf;
    d->rate = s.mFrequency;
    d->channels = s.mChannels;
    d->length_ms = ModPlug_GetLength(mf);
    set_title(d, ModPlug_GetName(mf), sizeof(d->title));
    d->read = mod_read;
    d->seek = mod_seek;
    d->close = mod_close;
    return d;
}

/* -------------------------------------------------------------------- mp3 */

static int mp3_read(Decoder *d, void *buf, int bytes)
{
    int total = 0;
    while (total < bytes) {
        size_t done = 0;
        int r = mpg123_read(d->priv, (unsigned char *)buf + total,
                            bytes - total, &done);
        total += (int)done;
        if (r == MPG123_NEW_FORMAT) continue;
        if (r != MPG123_OK || done == 0) break;
    }
    return total;
}

static void mp3_seek(Decoder *d, long ms)
{
    if (ms < 0) ms = 0;
    mpg123_seek(d->priv, (off_t)((double)ms * d->rate / 1000.0), SEEK_SET);
}

static void mp3_close(Decoder *d)
{
    mpg123_close(d->priv);
    mpg123_delete(d->priv);
    free(d);
}

static Decoder *mp3_open(const char *path)
{
    static int initialised;
    const long *rates;
    size_t nrates, i;
    long rate;
    int channels, enc;
    off_t samples;
    mpg123_id3v1 *v1 = NULL;
    mpg123_id3v2 *v2 = NULL;
    mpg123_handle *mh;
    Decoder *d;

    if (!initialised) { mpg123_init(); initialised = 1; }
    if (!(mh = mpg123_new(NULL, NULL))) return NULL;

    /* Force signed 16-bit output at whatever rate/channels the file has. */
    mpg123_format_none(mh);
    mpg123_rates(&rates, &nrates);
    for (i = 0; i < nrates; i++)
        mpg123_format(mh, rates[i], MPG123_MONO | MPG123_STEREO,
                      MPG123_ENC_SIGNED_16);

    if (mpg123_open(mh, path) != MPG123_OK ||
        mpg123_getformat(mh, &rate, &channels, &enc) != MPG123_OK) {
        mpg123_delete(mh);
        return NULL;
    }
    mpg123_scan(mh);   /* accurate length for VBR files */

    if (!(d = decoder_new("mp3"))) { mpg123_close(mh); mpg123_delete(mh); return NULL; }
    d->priv = mh;
    d->rate = (int)rate;
    d->channels = channels;
    samples = mpg123_length(mh);
    d->length_ms = samples > 0 ? (long)((double)samples * 1000.0 / rate) : 0;

    if (mpg123_id3(mh, &v1, &v2) == MPG123_OK) {
        if (v2 && v2->title && v2->title->fill)
            set_title(d, v2->title->p, v2->title->fill);
        else if (v1)
            set_title(d, v1->title, sizeof(v1->title));
    }

    d->read = mp3_read;
    d->seek = mp3_seek;
    d->close = mp3_close;
    return d;
}

/* ------------------------------------------------------------- ogg vorbis */

static int ogg_read(Decoder *d, void *buf, int bytes)
{
    int total = 0, section;
    int big = host_is_big_endian();
    while (total < bytes) {
        long r = ov_read(d->priv, (char *)buf + total, bytes - total,
                         big, 2, 1, &section);
        if (r == OV_HOLE) continue;
        if (r <= 0) break;
        total += (int)r;
    }
    return total;
}

static void ogg_seek(Decoder *d, long ms)
{
    ov_time_seek(d->priv, ms < 0 ? 0.0 : ms / 1000.0);
}

static void ogg_close(Decoder *d)
{
    ov_clear(d->priv);
    free(d->priv);
    free(d);
}

static Decoder *ogg_open(const char *path)
{
    OggVorbis_File *vf = malloc(sizeof(*vf));
    vorbis_info *vi;
    vorbis_comment *vc;
    double secs;
    Decoder *d;

    if (!vf) return NULL;
    if (ov_fopen(path, vf) != 0) { free(vf); return NULL; }
    if (!(vi = ov_info(vf, -1)) || !(d = decoder_new("ogg"))) {
        ov_clear(vf); free(vf); return NULL;
    }

    d->priv = vf;
    d->rate = (int)vi->rate;
    d->channels = vi->channels;
    secs = ov_time_total(vf, -1);
    d->length_ms = secs > 0 ? (long)(secs * 1000.0) : 0;
    if ((vc = ov_comment(vf, -1)) != NULL)
        set_title(d, vorbis_comment_query(vc, "TITLE", 0), sizeof(d->title));

    d->read = ogg_read;
    d->seek = ogg_seek;
    d->close = ogg_close;
    return d;
}

/* -------------------------------------------------------------------- wav */

typedef struct {
    unsigned char *data;      /* copy of the data chunk */
    size_t frames, pos;       /* in sample frames */
    int bits, is_float, block_align;
} WavState;

static unsigned rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned long rd32(const unsigned char *p)
{
    return p[0] | (p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static short wav_sample(const WavState *w, const unsigned char *p)
{
    if (w->is_float) {
        union { unsigned long u; float f; } v;
        float f;
        v.u = rd32(p);
        f = v.f;
        if (f > 1.0f) f = 1.0f;
        if (f < -1.0f) f = -1.0f;
        return (short)(f * 32767.0f);
    }
    switch (w->bits) {
    case 8:  return (short)((p[0] - 128) << 8);
    case 16: return (short)rd16(p);
    case 24: return (short)rd16(p + 1);
    default: return (short)rd16(p + 2);   /* 32-bit int */
    }
}

static int wav_read(Decoder *d, void *buf, int bytes)
{
    WavState *w = d->priv;
    short *out = buf;
    int bps = w->bits / 8;
    size_t frames = bytes / (2 * d->channels);
    size_t f;
    int c;

    if (frames > w->frames - w->pos) frames = w->frames - w->pos;
    for (f = 0; f < frames; f++) {
        const unsigned char *p = w->data + (w->pos + f) * w->block_align;
        for (c = 0; c < d->channels; c++)
            *out++ = wav_sample(w, p + c * bps);
    }
    w->pos += frames;
    return (int)(frames * 2 * d->channels);
}

static void wav_seek(Decoder *d, long ms)
{
    WavState *w = d->priv;
    size_t pos = ms <= 0 ? 0 : (size_t)((double)ms * d->rate / 1000.0);
    w->pos = pos > w->frames ? w->frames : pos;
}

static void wav_close(Decoder *d)
{
    WavState *w = d->priv;
    free(w->data);
    free(w);
    free(d);
}

static Decoder *wav_open(const unsigned char *data, size_t len)
{
    const unsigned char *fmt = NULL, *body = NULL;
    unsigned long fmt_size = 0;
    size_t pos = 12, body_len = 0;
    unsigned format, channels, bits, align;
    unsigned long rate;
    WavState *w;
    Decoder *d;

    while (pos + 8 <= len) {
        unsigned long size = rd32(data + pos + 4);
        const unsigned char *chunk = data + pos + 8;
        size_t avail = len - pos - 8;
        if (!memcmp(data + pos, "fmt ", 4) && size >= 16 && avail >= size) {
            fmt = chunk;
            fmt_size = size;
        } else if (!memcmp(data + pos, "data", 4)) {
            body = chunk;
            body_len = size < avail ? size : avail;  /* tolerate truncation */
        }
        if (size > avail) break;
        pos += 8 + size + (size & 1);
    }
    if (!fmt || !body) return NULL;

    format = rd16(fmt);
    channels = rd16(fmt + 2);
    rate = rd32(fmt + 4);
    align = rd16(fmt + 12);
    bits = rd16(fmt + 14);
    if (format == 0xFFFE && fmt_size >= 26)   /* WAVE_FORMAT_EXTENSIBLE */
        format = rd16(fmt + 24);

    if (channels == 0 || rate == 0 || align < channels * (bits / 8)) return NULL;
    if (!((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) ||
          (format == 3 && bits == 32)))
        return NULL;   /* unsupported encoding (ADPCM, A-law, ...) */

    if (!(w = calloc(1, sizeof(*w)))) return NULL;
    w->frames = body_len / align;
    w->bits = bits;
    w->is_float = (format == 3);
    w->block_align = align;
    if (!(w->data = malloc(w->frames * align + 1)) || !(d = decoder_new("wav"))) {
        free(w->data); free(w); return NULL;
    }
    memcpy(w->data, body, w->frames * align);

    d->priv = w;
    d->rate = (int)rate;
    d->channels = channels;
    d->length_ms = (long)((double)w->frames * 1000.0 / rate);
    d->read = wav_read;
    d->seek = wav_seek;
    d->close = wav_close;
    return d;
}

/* -------------------------------------------------------------------- qoa */

typedef struct {
    unsigned char *data;
    size_t len, pos;            /* byte offset of next frame */
    qoa_desc desc;
    short *frame;               /* decoded samples of current frame */
    unsigned int frame_len, frame_pos;   /* in sample frames */
} QoaState;

static int qoa_dec_read(Decoder *d, void *buf, int bytes)
{
    QoaState *q = d->priv;
    short *out = buf;
    int want = bytes / (2 * d->channels), got = 0;

    while (got < want) {
        unsigned int n;
        if (q->frame_pos >= q->frame_len) {
            unsigned int used;
            if (q->pos >= q->len) break;
            used = qoa_decode_frame(q->data + q->pos, (unsigned int)(q->len - q->pos),
                                    &q->desc, q->frame, &q->frame_len);
            if (!used) { q->pos = q->len; break; }
            q->pos += used;
            q->frame_pos = 0;
            continue;
        }
        n = q->frame_len - q->frame_pos;
        if (n > (unsigned int)(want - got)) n = want - got;
        memcpy(out + got * d->channels, q->frame + q->frame_pos * d->channels,
               n * d->channels * sizeof(short));
        q->frame_pos += n;
        got += n;
    }
    return got * 2 * d->channels;
}

static void qoa_dec_seek(Decoder *d, long ms)
{
    /* Every frame carries its own LMS state, so frames decode independently. */
    QoaState *q = d->priv;
    unsigned long sample = ms <= 0 ? 0 : (unsigned long)((double)ms * d->rate / 1000.0);
    unsigned long frame;

    if (sample >= q->desc.samples) { q->pos = q->len; q->frame_len = q->frame_pos = 0; return; }
    frame = sample / QOA_FRAME_LEN;
    q->pos = 8 + frame * QOA_FRAME_SIZE(q->desc.channels, QOA_SLICES_PER_FRAME);
    q->frame_len = q->frame_pos = 0;
    if (q->pos < q->len &&
        qoa_decode_frame(q->data + q->pos, (unsigned int)(q->len - q->pos),
                         &q->desc, q->frame, &q->frame_len)) {
        q->pos += QOA_FRAME_SIZE(q->desc.channels, QOA_SLICES_PER_FRAME);
        q->frame_pos = sample - frame * QOA_FRAME_LEN;
        if (q->frame_pos > q->frame_len) q->frame_pos = q->frame_len;
    }
}

static void qoa_dec_close(Decoder *d)
{
    QoaState *q = d->priv;
    free(q->frame);
    free(q->data);
    free(q);
    free(d);
}

static Decoder *qoa_open(const unsigned char *data, size_t len)
{
    QoaState *q = calloc(1, sizeof(*q));
    Decoder *d;

    if (!q) return NULL;
    if (len > 0x7fffffff || !qoa_decode_header(data, (int)len, &q->desc)) { free(q); return NULL; }
    q->len = len;
    q->pos = 8;
    q->data = malloc(len);
    q->frame = malloc(QOA_FRAME_LEN * q->desc.channels * sizeof(short));
    if (!q->data || !q->frame || !(d = decoder_new("qoa"))) {
        free(q->data); free(q->frame); free(q); return NULL;
    }
    memcpy(q->data, data, len);

    d->priv = q;
    d->rate = (int)q->desc.samplerate;
    d->channels = (int)q->desc.channels;
    d->length_ms = (long)((double)q->desc.samples * 1000.0 / q->desc.samplerate);
    d->read = qoa_dec_read;
    d->seek = qoa_dec_seek;
    d->close = qoa_dec_close;
    return d;
}

/* ------------------------------------------------------------------- midi */

#define MIDI_RATE 44100

static int midi_read(Decoder *d, void *buf, int bytes)
{
    int r = WildMidi_GetOutput(d->priv, buf, (uint32_t)(bytes & ~3));
    return r > 0 ? r : 0;
}

static void midi_seek(Decoder *d, long ms)
{
    unsigned long pos = ms <= 0 ? 0 : (unsigned long)((double)ms * MIDI_RATE / 1000.0);
    WildMidi_FastSeek(d->priv, &pos);
}

static void midi_close(Decoder *d)
{
    WildMidi_Close(d->priv);
    free(d);
}

/* Initialise WildMidi once, with the same patch set TiMidity uses.
   $WILDMIDI_CFG overrides the config file. */
static int midi_init(void)
{
    static int state;   /* 0 = untried, 1 = ok, -1 = failed */
    static const char *configs[] = {
        "/etc/timidity/timidity.cfg", "/etc/timidity.cfg",
        "/etc/wildmidi/wildmidi.cfg", "/usr/share/timidity/timidity.cfg", NULL
    };
    const char *env = getenv("WILDMIDI_CFG");
    int i;

    if (state)
        return state > 0;
    state = -1;
    if (env && *env) {
        if (WildMidi_Init(env, MIDI_RATE, WM_MO_ENHANCED_RESAMPLING) == 0)
            state = 1;
    } else {
        for (i = 0; configs[i]; i++)
            if (access(configs[i], R_OK) == 0 &&
                WildMidi_Init(configs[i], MIDI_RATE, WM_MO_ENHANCED_RESAMPLING) == 0) {
                state = 1;
                break;
            }
    }
    if (state < 0)
        fprintf(stderr, "WildMidi: no usable TiMidity config, MIDI falls back to AdPlug (OPL)\n");
    return state > 0;
}

static Decoder *midi_open(const char *path)
{
    struct _WM_Info *info;
    midi *m;
    Decoder *d;

    if (!midi_init() || !(m = WildMidi_Open(path)))
        return NULL;
    if (!(d = decoder_new("midi"))) { WildMidi_Close(m); return NULL; }

    d->priv = m;
    d->rate = MIDI_RATE;
    d->channels = 2;
    if ((info = WildMidi_GetInfo(m)) != NULL) {
        d->length_ms = (long)((double)info->approx_total_samples * 1000.0 / MIDI_RATE);
        if (info->copyright)
            set_title(d, info->copyright, sizeof(d->title));
    }
    d->read = midi_read;
    d->seek = midi_seek;
    d->close = midi_close;
    return d;
}

/* --------------------------------------------------------------- dispatch */

Decoder *adplug_open(const char *path, int rate);   /* adplug_glue.cc */

static int has_ext(const char *path, const char *ext)
{
    const char *dot = strrchr(path, '.');
    return dot && !strcasecmp(dot + 1, ext);
}

Decoder *decoder_open(const char *path, const void *data, size_t len)
{
    const unsigned char *b = data;
    Decoder *d;

    if (len >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4))
        return wav_open(b, len);
    if (len >= 4 && !memcmp(b, "OggS", 4))
        return ogg_open(path);
    if (len >= 4 && !memcmp(b, "qoaf", 4))
        return qoa_open(b, len);
    if ((len >= 3 && !memcmp(b, "ID3", 3)) ||
        has_ext(path, "mp3") || has_ext(path, "mp2") || has_ext(path, "mpga"))
        return mp3_open(path);
    if ((len >= 4 && (!memcmp(b, "MThd", 4) || !memcmp(b, "MUS\x1a", 4))) ||
        (len >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "RMID", 4)) ||
        (len >= 12 && !memcmp(b, "FORM", 4) && !memcmp(b + 8, "XDIR", 4)) ||
        (len >= 8 && (!memcmp(b, "HMIMIDIP", 8) || !memcmp(b, "HMI-MIDI", 8)))) {
        if ((d = midi_open(path)) != NULL)
            return d;
        return adplug_open(path, 44100);   /* OPL rendering as fallback */
    }
    if ((d = mod_open(data, len)) != NULL)
        return d;
    /* AdPlug last: some of its formats are only recognised by extension. */
    return adplug_open(path, 44100);
}
