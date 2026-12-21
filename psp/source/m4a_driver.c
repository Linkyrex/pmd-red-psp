/* The sound driver's assembly half (m4a_1.s) in C: sequencer and mixer.
 * Same results as the original, sample for sample (tools/test_sound.sh).
 * Compiled like game code, for its structures. */
#include "global.h"
#define SoundMainBTM SoundMainBTM_undeclared /* declared without its argument there */
#include "gba/m4a_internal.h"
#undef SoundMainBTM

extern const u8 gClockTable[];
extern void *const gMPlayJumpTableTemplate[];
u32 MidiKeyToFreq(struct WaveData *wav, u8 key, u8 fineAdjust);

typedef struct MusicPlayerInfo Player;
typedef struct MusicPlayerTrack Track;
typedef struct SoundChannel Chan;

u32 umul3232H32(u32 a, u32 b) { return (u32)(((u64)a * b) >> 32); }

/* ---- Mixer ------------------------------------------------------------- */

static void Reverb(s8 *buf, const s8 *next, int n, int reverb)
{
    int i;
    for (i = 0; i < n; i++) {
        int v = (buf[i] + buf[i + PCM_DMA_BUF_SIZE] + next[i] + next[i + PCM_DMA_BUF_SIZE]) * reverb >> 9;
        if (v & 0x80)
            v++;
        buf[i] = buf[i + PCM_DMA_BUF_SIZE] = (s8)v;
    }
}

/* Envelope; FALSE: the channel is silent now */
static bool8 Envelope(Chan *c, struct WaveData *wav)
{
    u32 flags = c->statusFlags, env;
    if (!(flags & SOUND_CHANNEL_SF_ON))
        return FALSE;
    if (flags & SOUND_CHANNEL_SF_START) {
        if (flags & SOUND_CHANNEL_SF_STOP)
            goto off;
        flags = SOUND_CHANNEL_SF_ENV_ATTACK;
        c->currentPointer = wav->data;
        c->count = wav->size;
        c->fw = 0;
        env = 0;
        if (wav->status & 0xC000)
            flags |= SOUND_CHANNEL_SF_LOOP;
        goto attack;
    }
    env = c->envelopeVolume;
    if (flags & SOUND_CHANNEL_SF_IEC) {
        u32 left = c->echoLength;
        c->echoLength = left - 1;
        if (left <= 1)
            goto off;
    }
    else if (flags & SOUND_CHANNEL_SF_STOP) {
        env = env * c->release >> 8;
        if (env <= c->echoVolume)
            goto echo;
    }
    else if ((flags & SOUND_CHANNEL_SF_ENV) == SOUND_CHANNEL_SF_ENV_DECAY) {
        env = env * c->decay >> 8;
        if (env <= c->sustain) {
            env = c->sustain;
            if (env == 0)
                goto echo;
            flags--;
        }
    }
    else if ((flags & SOUND_CHANNEL_SF_ENV) == SOUND_CHANNEL_SF_ENV_ATTACK) {
    attack:
        env += c->attack;
        if (env >= 0xFF) {
            env = 0xFF;
            flags--;
        }
    }
    goto done;
echo:
    env = c->echoVolume;
    if (env == 0)
        goto off;
    flags |= SOUND_CHANNEL_SF_IEC;
done:
    c->statusFlags = flags;
    c->envelopeVolume = env;
    return TRUE;
off:
    c->statusFlags = 0;
    return FALSE;
}

static void MixChannel(const struct SoundInfo *info, Chan *c, s8 *out, int n)
{
    const struct WaveData *wav = c->wav;
    const s8 *loopStart = NULL, *p = c->currentPointer;
    const int env = (info->masterVolume + 1) * c->envelopeVolume >> 4;
    const int right = c->envelopeVolumeRight = c->rightVolume * env >> 8;
    const int left = c->envelopeVolumeLeft = c->leftVolume * env >> 8;
    s32 count = c->count, loopLen = 0;
    s8 *const end = out + n;

    if (c->statusFlags & SOUND_CHANNEL_SF_LOOP) {
        loopStart = wav->data + wav->loopStart;
        loopLen = wav->size - wav->loopStart;
    }
    if (c->type & TONEDATA_TYPE_FIX) {
        for (; out < end; out++) {
            const int s = *p++;
            out[0] += right * s >> 8;
            out[PCM_DMA_BUF_SIZE] += left * s >> 8;
            if (--count == 0) {
                if (loopLen == 0) {
                    c->statusFlags = 0;
                    return;
                }
                count = loopLen;
                p = loopStart;
            }
        }
    }
    else {
        const u32 step = info->divFreq * c->frequency;
        u32 fw = c->fw;
        int s0 = *p++, diff = *p - s0;
        for (; out < end; out++) {
            const int s = s0 + ((s32)(fw * diff) >> 23);
            u32 skip;
            out[0] += right * s >> 8;
            out[PCM_DMA_BUF_SIZE] += left * s >> 8;
            fw += step;
            skip = fw >> 23;
            if (skip == 0)
                continue;
            fw &= 0x7FFFFF;
            count -= skip;
            if (count <= 0) {
                s32 over;
                if (loopLen == 0) {
                    c->statusFlags = 0;
                    return;
                }
                p = loopStart;
                over = -count;
                while ((count += loopLen) <= 0)
                    over -= loopLen;
                p += over;
                s0 = *p;
            }
            else if (skip == 1)
                s0 += diff;
            else {
                p += skip - 1;
                s0 = *p;
            }
            diff = *++p - s0;
        }
        p--;
        c->fw = fw;
    }
    c->count = count;
    c->currentPointer = (s8 *)p;
}

void SoundMain(void)
{
    struct SoundInfo *info = SOUND_INFO_PTR;
    s8 *buf;
    int n, counter, i;

    if (info->ident != ID_NUMBER)
        return;
    info->ident++;
    if (info->MPlayMainHead != NULL)
        info->MPlayMainHead(info->musicPlayerHead);
    info->CgbSound();

    n = info->pcmSamplesPerVBlank;
    counter = info->pcmDmaCounter;
    buf = info->pcmBuffer;
    if (counter > 1)
        buf += n * (info->pcmDmaPeriod - (counter - 1));
    if (info->reverb != 0)
        Reverb(buf, counter == 2 ? info->pcmBuffer : buf + n, n, info->reverb);
    else {
        memset(buf, 0, n);
        memset(buf + PCM_DMA_BUF_SIZE, 0, n);
    }
    for (i = 0; i < info->maxChans; i++) {
        Chan *c = &info->chans[i];
        if (Envelope(c, c->wav))
            MixChannel(info, c, buf, n);
    }
    info->ident = ID_NUMBER;
}

void SoundMainBTM(void *p) { memset(p, 0, 64); } /* entry 35 of the jump table: Clear64byte */
char SoundMainRAM[0x400]; /* m4aSoundInit copies the original mixer from here; unused */

void m4aSoundVSync(void)
{
    struct SoundInfo *info = SOUND_INFO_PTR;
    if (info->ident - ID_NUMBER > 1)
        return;
    if ((s8)(info->pcmDmaCounter - 1) > 0)
        info->pcmDmaCounter--;
    else
        info->pcmDmaCounter = info->pcmDmaPeriod;
}

/* ---- Sequencer --------------------------------------------------------- */

void RealClearChain(void *x)
{
    Chan *c = x, *next, *prev;
    if (c->track == NULL)
        return;
    next = c->nextChannelPointer;
    prev = c->prevChannelPointer;
    if (prev != NULL)
        prev->nextChannelPointer = next;
    else
        c->track->chan = next;
    if (next != NULL)
        next->prevChannelPointer = prev;
    c->track = NULL;
}

void MPlayJumpTableCopy(MPlayFunc *table)
{
    int i;
    for (i = 0; i < 0x24; i++)
        table[i] = (MPlayFunc)gMPlayJumpTableTemplate[i];
}

static void ClearMod(Track *t)
{
    t->modM = 0;
    t->lfoSpeedC = 0;
    t->flags |= t->modT == 0 ? MPT_FLG_PITCHG : MPT_FLG_VOLCHG;
}

static u32 Arg(Track *t) { return *t->cmdPtr++; }

void ply_fine(Player *m, Track *t)
{
    Chan *c;
    for (c = t->chan; c != NULL; c = c->nextChannelPointer) {
        if (c->statusFlags & SOUND_CHANNEL_SF_ON)
            c->statusFlags |= SOUND_CHANNEL_SF_STOP;
        RealClearChain(c);
    }
    t->flags = 0;
}

/* Jump targets are stored relative to themselves (upstream's port_song.py) */
void ply_goto(Player *m, Track *t)
{
    const u8 *p = t->cmdPtr;
    t->cmdPtr += (s32)(p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24);
}

void ply_patt(Player *m, Track *t)
{
    if (t->patternLevel >= 3) {
        ply_fine(m, t);
        return;
    }
    t->patternStack[t->patternLevel++] = t->cmdPtr + 4;
    ply_goto(m, t);
}

void ply_pend(Player *m, Track *t)
{
    if (t->patternLevel != 0)
        t->cmdPtr = t->patternStack[--t->patternLevel];
}

void ply_rept(Player *m, Track *t)
{
    u32 n;
    if (*t->cmdPtr == 0) {
        t->cmdPtr++;
        ply_goto(m, t);
        return;
    }
    n = t->repN + 1;
    t->repN = n;
    if (n < Arg(t))
        ply_goto(m, t);
    else {
        t->repN = 0;
        t->cmdPtr += 4;
    }
}

void ply_prio(Player *m, Track *t) { t->priority = Arg(t); }

void ply_tempo(Player *m, Track *t)
{
    u32 tempo = Arg(t) * 2;
    m->tempoD = tempo;
    m->tempoI = tempo * m->tempoU >> 8;
}

void ply_keysh(Player *m, Track *t) { t->keyShift = Arg(t); t->flags |= MPT_FLG_PITCHG; }

void ply_voice(Player *m, Track *t) { t->tone = m->tone[Arg(t)]; }

void ply_vol(Player *m, Track *t) { t->vol = Arg(t); t->flags |= MPT_FLG_VOLCHG; }
void ply_pan(Player *m, Track *t) { t->pan = Arg(t) - C_V; t->flags |= MPT_FLG_VOLCHG; }
void ply_bend(Player *m, Track *t) { t->bend = Arg(t) - C_V; t->flags |= MPT_FLG_PITCHG; }
void ply_bendr(Player *m, Track *t) { t->bendRange = Arg(t); t->flags |= MPT_FLG_PITCHG; }
void ply_lfodl(Player *m, Track *t) { t->lfoDelay = Arg(t); }
void ply_tune(Player *m, Track *t) { t->tune = Arg(t) - C_V; t->flags |= MPT_FLG_PITCHG; }

void ply_modt(Player *m, Track *t)
{
    u32 v = Arg(t);
    if (t->modT != v) {
        t->modT = v;
        t->flags |= MPT_FLG_VOLCHG | MPT_FLG_PITCHG;
    }
}

void ply_lfos(Player *m, Track *t)
{
    t->lfoSpeed = Arg(t);
    if (t->lfoSpeed == 0)
        ClearMod(t);
}

void ply_mod(Player *m, Track *t)
{
    t->mod = Arg(t);
    if (t->mod == 0)
        ClearMod(t);
}

void ply_port(Player *m, Track *t)
{
    u32 reg = Arg(t);
    gPortRegs[0x60 + reg] = Arg(t);
}

void ply_endtie(Player *m, Track *t)
{
    Chan *c;
    u32 key = *t->cmdPtr;
    if (key < 0x80) {
        t->key = key;
        t->cmdPtr++;
    }
    else
        key = t->key;
    for (c = t->chan; c != NULL; c = c->nextChannelPointer) {
        if ((c->statusFlags & (SOUND_CHANNEL_SF_START | SOUND_CHANNEL_SF_ENV))
            && !(c->statusFlags & SOUND_CHANNEL_SF_STOP) && c->midiKey == key) {
            c->statusFlags |= SOUND_CHANNEL_SF_STOP;
            return;
        }
    }
}

void TrackStop(Player *m, Track *t)
{
    Chan *c;
    if (!(t->flags & MPT_FLG_EXIST))
        return;
    for (c = t->chan; c != NULL; c = c->nextChannelPointer) {
        if (c->statusFlags != 0) {
            if (c->type & TONEDATA_TYPE_CGB)
                SOUND_INFO_PTR->CgbOscOff(c->type & TONEDATA_TYPE_CGB);
            c->statusFlags = 0;
        }
        c->track = NULL;
    }
    t->chan = NULL;
}

static void SetChannelVolume(Chan *c, const Track *t)
{
    const int pan = (s8)c->rhythmPan;
    u32 r = (u32)((0x80 + pan) * c->velocity * t->volMR) >> 14;
    u32 l = (u32)((0x7F - pan) * c->velocity * t->volML) >> 14;
    c->rightVolume = r > 0xFF ? 0xFF : r;
    c->leftVolume = l > 0xFF ? 0xFF : l;
}

static int ChannelKey(const Chan *c, const Track *t)
{
    const int key = c->key + (s8)t->keyM;
    return key < 0 ? 0 : key;
}

/* A channel for a new note: a free one, else one that is fading out, else the
 * least important; ties go to the later track. NULL: all are more important. */
static Chan *FindChannel(struct SoundInfo *info, u32 prio, Track *track)
{
    Chan *best = NULL, *c = info->chans;
    bool8 fading = FALSE;
    int i = info->maxChans;
    do {
        if (!(c->statusFlags & SOUND_CHANNEL_SF_ON))
            return c;
        if ((c->statusFlags & SOUND_CHANNEL_SF_STOP) && !fading) {
            fading = TRUE;
            prio = c->priority;
            track = c->track;
            best = c;
        }
        else if ((c->statusFlags & SOUND_CHANNEL_SF_STOP) || !fading) {
            if (c->priority < prio) {
                prio = c->priority;
                track = c->track;
                best = c;
            }
            else if (c->priority == prio && c->track >= track) {
                track = c->track;
                best = c;
            }
        }
        c++;
    } while (--i > 0);
    return best;
}

void ply_note(u32 cmd, Player *m, Track *t)
{
    struct SoundInfo *info = SOUND_INFO_PTR;
    const struct ToneData *tone = &t->tone;
    u32 key, prio, cgb;
    int rhythmPan = 0;
    Chan *c;

    t->gateTime = gClockTable[cmd];
    if (t->cmdPtr[0] < 0x80) {
        t->key = Arg(t);
        if (t->cmdPtr[0] < 0x80) {
            t->velocity = Arg(t);
            if (t->cmdPtr[0] < 0x80)
                t->gateTime += Arg(t);
        }
    }

    key = t->key;
    if (tone->type & (TONEDATA_TYPE_RHY | TONEDATA_TYPE_SPL)) {
        const u32 type = tone->type;
        u32 n = key;
        if (type & TONEDATA_TYPE_SPL)
            n = (*(const u8 **)&tone->attack)[key]; /* the key split table */
        tone = (const struct ToneData *)tone->wav + n;
        if (tone->type & (TONEDATA_TYPE_RHY | TONEDATA_TYPE_SPL))
            return;
        if (type & TONEDATA_TYPE_RHY) {
            if (tone->pan_sweep & 0x80)
                rhythmPan = (tone->pan_sweep - TONEDATA_P_S_PAN) * 2;
            key = tone->key;
        }
    }

    prio = t->priority + m->priority;
    if (prio > 0xFF)
        prio = 0xFF;
    cgb = tone->type & TONEDATA_TYPE_CGB;
    if (cgb) {
        if (info->cgbChans == NULL)
            return;
        c = (Chan *)&info->cgbChans[cgb - 1];
        if ((c->statusFlags & SOUND_CHANNEL_SF_ON) && !(c->statusFlags & SOUND_CHANNEL_SF_STOP)
            && (c->priority > prio || (c->priority == prio && c->track < t)))
            return;
    }
    else {
        c = FindChannel(info, prio, t);
        if (c == NULL)
            return;
    }

    ClearChain(c);
    c->prevChannelPointer = NULL;
    c->nextChannelPointer = t->chan;
    if (t->chan != NULL)
        t->chan->prevChannelPointer = c;
    t->chan = c;
    c->track = t;
    t->lfoDelayC = t->lfoDelay;
    if (t->lfoDelay != 0)
        ClearMod(t);
    TrkVolPitSet(m, t);
    c->gateTime = t->gateTime;
    c->midiKey = t->key;
    c->velocity = t->velocity;
    c->priority = prio;
    c->key = key;
    c->rhythmPan = rhythmPan;
    c->type = tone->type;
    c->wav = tone->wav;
    c->attack = tone->attack;
    c->decay = tone->decay;
    c->sustain = tone->sustain;
    c->release = tone->release;
    c->echoVolume = t->pseudoEchoVolume;
    c->echoLength = t->pseudoEchoLength;
    SetChannelVolume(c, t);
    if (cgb) {
        struct CgbChannel *g = (struct CgbChannel *)c;
        const u32 sweep = tone->pan_sweep;
        g->length = tone->length;
        g->sweep = (sweep & 0x80) || !(sweep & 0x70) ? 8 : sweep;
        g->frequency = info->MidiKeyToCgbFreq(cgb, ChannelKey(c, t), t->pitM);
    }
    else
        c->frequency = MidiKeyToFreq(c->wav, ChannelKey(c, t), t->pitM);
    c->statusFlags = SOUND_CHANNEL_SF_START;
    t->flags &= 0xF0;
}

static void TrackTick(struct SoundInfo *info, Player *m, Track *t)
{
    Chan *c;
    int lfo;

    for (c = t->chan; c != NULL; c = c->nextChannelPointer) {
        if (!(c->statusFlags & SOUND_CHANNEL_SF_ON))
            ClearChain(c);
        else if (c->gateTime != 0 && --c->gateTime == 0)
            c->statusFlags |= SOUND_CHANNEL_SF_STOP;
    }
    if (t->flags & MPT_FLG_START) {
        Clear64byte(t);
        t->flags = MPT_FLG_EXIST;
        t->bendRange = 2;
        t->volX = 64;
        t->lfoSpeed = 22;
        t->tone.type = 1;
    }
    while (t->wait == 0) {
        u32 cmd = *t->cmdPtr;
        if (cmd < 0x80)
            cmd = t->runningStatus;
        else {
            t->cmdPtr++;
            if (cmd >= 0xBD)
                t->runningStatus = cmd;
        }
        if (cmd >= 0xCF)
            info->plynote(cmd - 0xCF, m, t);
        else if (cmd > 0xB0) {
            m->cmd = cmd - 0xB1;
            ((void (*)(Player *, Track *))info->MPlayJumpTable[cmd - 0xB1])(m, t);
            if (t->flags == 0)
                return;
        }
        else
            t->wait = gClockTable[cmd - 0x80];
    }
    t->wait--;
    if (t->lfoSpeed == 0 || t->mod == 0)
        return;
    if (t->lfoDelayC != 0) {
        t->lfoDelayC--;
        return;
    }
    lfo = t->lfoSpeedC + t->lfoSpeed; /* not cut to 8 bits below, as in the original */
    t->lfoSpeedC = lfo;
    lfo = (s8)(lfo - 0x40) < 0 ? (s8)lfo : 0x80 - lfo;
    lfo = t->mod * lfo >> 6;
    if ((u8)(t->modM ^ lfo) != 0) {
        t->modM = lfo;
        t->flags |= t->modT == 0 ? MPT_FLG_PITCHG : MPT_FLG_VOLCHG;
    }
}

static void TrackUpdateChannels(struct SoundInfo *info, Player *m, Track *t)
{
    Chan *c;
    TrkVolPitSet(m, t);
    for (c = t->chan; c != NULL; c = c->nextChannelPointer) {
        const u32 cgb = c->type & TONEDATA_TYPE_CGB;
        if (!(c->statusFlags & SOUND_CHANNEL_SF_ON)) {
            ClearChain(c);
            continue;
        }
        if (t->flags & MPT_FLG_VOLCHG) {
            SetChannelVolume(c, t);
            if (cgb)
                ((struct CgbChannel *)c)->modify |= CGB_CHANNEL_MO_VOL;
        }
        if (t->flags & MPT_FLG_PITCHG) {
            if (cgb) {
                c->frequency = info->MidiKeyToCgbFreq(cgb, ChannelKey(c, t), t->pitM);
                ((struct CgbChannel *)c)->modify |= CGB_CHANNEL_MO_PIT;
            }
            else
                c->frequency = MidiKeyToFreq(c->wav, ChannelKey(c, t), t->pitM);
        }
    }
    t->flags &= 0xF0;
}

void MPlayMain(Player *m)
{
    struct SoundInfo *info;
    int i;

    if (m->ident != ID_NUMBER)
        return;
    m->ident++;
    if (m->MPlayMainNext != NULL)
        m->MPlayMainNext(m->musicPlayerNext);
    if ((s32)m->status < 0)
        goto done;
    info = SOUND_INFO_PTR;
    FadeOutBody(m);
    if ((s32)m->status < 0)
        goto done;
    m->tempoC += m->tempoI;
    while (m->tempoC >= 150) {
        u32 playing = 0;
        for (i = 0; i < m->trackCount; i++) {
            if (m->tracks[i].flags & MPT_FLG_EXIST) {
                playing |= 1u << i;
                TrackTick(info, m, &m->tracks[i]);
            }
        }
        m->clock++;
        if (playing == 0) {
            m->status = MUSICPLAYER_STATUS_PAUSE;
            goto done;
        }
        m->status = playing;
        m->tempoC -= 150;
    }
    for (i = 0; i < m->trackCount; i++) {
        Track *t = &m->tracks[i];
        if ((t->flags & MPT_FLG_EXIST) && (t->flags & (MPT_FLG_VOLCHG | MPT_FLG_PITCHG)))
            TrackUpdateChannels(info, m, t);
    }
done:
    m->ident = ID_NUMBER;
}
