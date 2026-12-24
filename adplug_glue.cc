// AdPlug (OPL2/OPL3 formats: hsc, d00, rad, a2m, imf, cmf, laa, sci, ...)
// wrapped in the C Decoder interface. Emulation uses Nuked OPL3 (CNemuopl).

#include <adplug/adplug.h>
#include <adplug/nemuopl.h>
#include <string.h>
#include <stdlib.h>
#include <string>

extern "C" {
#include "decoder.h"
}

namespace {

struct AdplugState {
    Copl *opl;
    CPlayer *player;
    long tick_samples_left;   // sample frames left in the current tick
    unsigned long played_ms, length_ms;
    bool ended;
};

void copy_str(char *dst, size_t size, const std::string &s)
{
    size_t n = s.size() < size - 1 ? s.size() : size - 1;
    memcpy(dst, s.data(), n);
    dst[n] = '\0';
    while (n > 0 && dst[n-1] == ' ') dst[--n] = '\0';
}

int ad_read(Decoder *d, void *buf, int bytes)
{
    AdplugState *a = static_cast<AdplugState *>(d->priv);
    short *out = static_cast<short *>(buf);
    long want = bytes / (2 * d->channels), got = 0;

    while (got < want) {
        if (a->tick_samples_left <= 0) {
            // Stop at song end; looping songs stop once their first loop is done.
            if (a->ended || (a->length_ms && a->played_ms >= a->length_ms))
                break;
            a->ended = !a->player->update();
            float refresh = a->player->getrefresh();
            if (refresh <= 0) refresh = 70.0f;
            a->tick_samples_left = (long)(d->rate / refresh);
            if (a->tick_samples_left < 1) a->tick_samples_left = 1;
            a->played_ms += (unsigned long)(1000.0f / refresh);
            continue;
        }
        long n = want - got;
        if (n > a->tick_samples_left) n = a->tick_samples_left;
        a->opl->update(out + got * d->channels, (int)n);
        a->tick_samples_left -= n;
        got += n;
    }
    return (int)(got * 2 * d->channels);
}

void ad_seek(Decoder *d, long ms)
{
    AdplugState *a = static_cast<AdplugState *>(d->priv);
    if (ms < 0) ms = 0;
    a->player->seek((unsigned long)ms);   // rewinds, then replays ticks silently
    a->played_ms = (unsigned long)ms;
    a->tick_samples_left = 0;
    a->ended = false;
}

void ad_close(Decoder *d)
{
    AdplugState *a = static_cast<AdplugState *>(d->priv);
    delete a->player;
    delete a->opl;
    delete a;
    free(d);
}

} // namespace

extern "C" Decoder *adplug_open(const char *path, int rate)
{
    Copl *opl = new CNemuopl(rate);
    CPlayer *player = CAdPlug::factory(path, opl);
    if (!player) {
        delete opl;
        return NULL;
    }

    Decoder *d = static_cast<Decoder *>(calloc(1, sizeof(Decoder)));
    if (!d) { delete player; delete opl; return NULL; }

    AdplugState *a = new AdplugState();
    a->opl = opl;
    a->player = player;
    a->length_ms = player->songlength();   // simulates the song, then rewinds
    player->rewind();

    d->kind = "adplug";
    d->priv = a;
    d->rate = rate;
    d->channels = 2;                       // Nuked OPL3 renders stereo
    d->length_ms = (long)a->length_ms;

    std::string title = player->gettitle(), author = player->getauthor();
    if (!title.empty() && !author.empty())
        title += " - " + author;
    copy_str(d->title, sizeof(d->title), title);

    d->read = ad_read;
    d->seek = ad_seek;
    d->close = ad_close;
    return d;
}
