/* WHAT MOVES in Enter the Matrix, for frames drawn between updates (interp.c, decomp/frame.c):
   after each update the fields that place what the render pass draws are copied; interp.c blends
   them before the render pass and puts the latest back after it.
   Game units: the camera sits at thousands of units (the lobby camera at about 7400, 1450, 5140)
   [verified: a memory dump at update 4500]; a move of over 300 units in an update, or a matrix
   element changing by over 0.5 (a turn of about 30 degrees), is a cut, drawn unblended. */
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "interp.h"

/* the views [0x97f230] (next at +0x4f0), each copied to 0x97f234 for the render pass; what it
   reads of the camera [verified: the world rewrite, runtime/decomp/world.h and drawlist.c] */
#define VIEW_LIST        0x97f230u
#define VIEW_NEXT        0x4f0u
#define VIEW_VIEWPROJ    0xd4u      /* 4x4: view x projection */
#define VIEW_PLANES      0x114u     /* the frustum's 6 planes (normal, distance) */
#define VIEW_MATRIX      0x240u     /* 4x4: the view matrix */
#define VIEW_POSITION    0x2d4u     /* vec3: the camera's position */

static int updated = 1;                          /* an update ran since the last render pass */
void interp_game_update(void)
{
    updated = 1;
    interp_jump = 300.0f;
    interp_turn = 0.5f;
    interp_step_begin();
    for (uint32_t v = R32(VIEW_LIST); v; v = R32(v + VIEW_NEXT)) {
        interp_track_group(v + VIEW_VIEWPROJ, IK_MAT44N, v);
        interp_track_group(v + VIEW_MATRIX, IK_MAT44R, v);
        interp_track_group(v + VIEW_POSITION, IK_VEC3, v);
        for (uint32_t k = 0; k < 6; k++)
            interp_track_group(v + VIEW_PLANES + 16 * k, IK_VEC4, v);
    }
    interp_step_end();
}

/* CHARACTERS: posed at draw time (skin.c 0x6d0f2d, pose.c), and that code also writes game state
   (root motion, kept bone positions, held props), so it runs as the original does, from the true
   state, on every drawn frame (the same state poses the same: running it again on a frame without
   updates changes nothing [verified: tests/rate.sh, memory at update 4500 the same at 60 and 120]).
   What is blended is its output, the skinning matrices handed to the vertex shader: each
   character's last two poses (as of consecutive updates, by the state counter) by the frame's
   blend: the skeleton's own bones and, posed in detail, the extra ranges after them (fingers: skin.c's
   CHAR_RANGE_MASK). A root bone moving over interp_jump, or other bones posed (level of detail), draws
   the latest. Held props likewise (their world matrices, from the same pose).
   The pose code runs only on the first frame after an update (0x6f2732 prepares an actor once: its
   flag 0x20 stays set until the next update [verified: ETM_LOG_SKIN, 2026-12-23: one pose an update
   at 165 frames a second, in a cut scene and the lobby]); on the frames after it interp_skins_again
   writes the blend for that frame into the same matrices. (Until then those frames drew the latest
   pose: characters moved at the update rate while the camera glided.) */
#define STATE_COUNTER    0x97ec4cu  /* updates since the level began */
typedef struct { uint32_t ch, n, ranges, buf; uint32_t stamp; int have_prev; unsigned long frame; float *prev, *cur; } Skin;
#define MAXSKIN 64
static Skin skins[MAXSKIN];

/* a 4x4 computed at draw time from the true state (so the same on every frame between two
   updates): blended with its value as of the previous update, put back after drawing */
typedef struct { uint32_t addr, stamp; int have_prev; unsigned long frame; float prev[16], cur[16]; } Drawn;
#define MAXDRAWN 512
static Drawn drawn[MAXDRAWN];
static float blend_now(void) { return (float)(frame_blend < 0 ? 0 : frame_blend > 1 ? 1 : frame_blend); }
static void write_mats(uint32_t addr, const float *prev, const float *cur, uint32_t mats)
{
    if (!interp_keep(addr, 64u * mats))
        return;                                     /* (the true ones back after drawing) */
    float *out = (float *)gptr(addr), u = blend_now();
    for (uint32_t k = 0; k < 16u * mats; k++)
        out[k] = prev[k] + (cur[k] - prev[k]) * u;
}
static int mats_jumped(const float *prev, const float *cur)
{
    float dx = cur[12] - prev[12], dy = cur[13] - prev[13], dz = cur[14] - prev[14];
    return dx * dx + dy * dy + dz * dz > interp_jump * interp_jump;
}
static void blend_drawn_mat(uint32_t addr)
{
    uint32_t stamp = R32(STATE_COUNTER);
    Drawn *d = NULL, *old = &drawn[0];
    for (int i = 0; i < MAXDRAWN && !d; i++) {
        if (drawn[i].addr == addr)
            d = &drawn[i];
        else if (drawn[i].stamp < old->stamp)
            old = &drawn[i];
    }
    if (!d) {
        d = old;
        d->addr = addr;
        d->stamp = 0;
    }
    if (stamp != d->stamp) {
        memcpy(d->prev, d->cur, sizeof d->prev);
        d->have_prev = d->stamp && stamp == d->stamp + 1;
        memcpy(d->cur, gptr(addr), sizeof d->cur);
        d->stamp = stamp;
    }
    d->frame = 0;
    if (!d->have_prev || mats_jumped(d->prev, d->cur))
        return;
    d->frame = frame_count;                         /* (blended on this frame) */
    write_mats(addr, d->prev, d->cur, 1);
}

/* held props: placed at their bones by the character hook's notice 1 during the pose (charhook.c:
   each prop of the actor's list +0x380, next +0xd0, with an anchor +0x3bc; its world matrix +0x40) */
#define CHAR_ACTOR       0x164u
#define ACTOR_ATTACHED   0x1a4u
#define ACTOR_PROPS      0x380u
#define PROP_WORLD       0x40u
#define PROP_NEXT        0xd0u
#define PROP_ANCHOR      0x3bcu
#define ACTOR_SKEL       0x188u     /* its skeleton instance, or 0 */
#define ACTOR_BONES      0x18cu     /* its bone matrices */

static void log_skin(const Skin *s, const char *how)
{
    static int on = -1;                             /* ETM_LOG_SKIN (tests/smooth.sh): a bone in the middle, */
    if (on < 0)                                     /* before, after and as drawn */
        on = getenv("ETM_LOG_SKIN") != NULL;
    if (!on)
        return;
    uint32_t m = 16 * (s->n / 2) + 12;
    const float *out = (const float *)gptr(s->buf);
    LOG(LOG_ALWAYS, "skin %lu %s %08x update %u blend %.4f: %.4f %.4f %.4f to %.4f %.4f %.4f drawn %.4f %.4f %.4f", frame_count, how,
        s->ch, s->stamp, blend_now(), s->prev[m], s->prev[m + 1], s->prev[m + 2], s->cur[m], s->cur[m + 1], s->cur[m + 2],
        out[m], out[m + 1], out[m + 2]);
}

/* before the render pass, after interp_apply: on a frame with no update since the last one, what that
   one blended blended again, by this frame's place */
void interp_skins_again(void)
{
    uint32_t stamp = R32(STATE_COUNTER);
    int same = !updated && interp_active() && stamp;
    updated = 0;
    if (!same)
        return;
    for (int i = 0; i < MAXSKIN; i++) {
        Skin *s = &skins[i];
        if (!s->ch || s->stamp != stamp || !s->frame || s->frame + 1 != frame_count)
            continue;
        s->frame = frame_count;
        write_mats(s->buf, s->prev, s->cur, s->n);
        log_skin(s, "again");
    }
    for (int i = 0; i < MAXDRAWN; i++) {
        Drawn *d = &drawn[i];
        if (!d->addr || d->stamp != stamp || !d->frame || d->frame + 1 != frame_count)
            continue;
        d->frame = frame_count;
        write_mats(d->addr, d->prev, d->cur, 1);
        /* (a prop without bones of its own is drawn by its first bone matrix, a copy of this one made when
           it is prepared, 0x6f240f: once an update as well) */
        uint32_t prop = d->addr - PROP_WORLD;
        if (!R32(prop + ACTOR_SKEL) && R32(prop + ACTOR_BONES))
            write_mats(R32(prop + ACTOR_BONES), d->prev, d->cur, 1);
    }
}

void interp_skin(uint32_t ch, uint32_t buf, uint32_t nbones, uint32_t ranges)
{
    if (!interp_active() || !nbones || nbones > 256)
        return;
    uint32_t stamp = R32(STATE_COUNTER);
    Skin *s = NULL, *old = &skins[0];
    for (int i = 0; i < MAXSKIN && !s; i++) {
        if (skins[i].ch == ch)
            s = &skins[i];
        else if (skins[i].stamp < old->stamp)
            old = &skins[i];
    }
    if (!s) {
        s = old;
        s->ch = ch;
        s->n = 0;
    }
    if (s->n != nbones || s->ranges != ranges) {
        free(s->prev);
        free(s->cur);
        s->prev = malloc(64u * nbones);
        s->cur = malloc(64u * nbones);
        s->n = nbones;
        s->ranges = ranges;
        s->stamp = 0;
        s->have_prev = 0;
    }
    if (stamp != s->stamp) {
        float *t = s->prev;
        s->prev = s->cur;
        s->cur = t;
        s->have_prev = s->stamp && stamp == s->stamp + 1;
        memcpy(s->cur, gptr(buf), 64u * nbones);
        s->stamp = stamp;
    }
    s->buf = buf;
    s->frame = 0;
    if (!s->have_prev || mats_jumped(s->prev, s->cur))
        return;
    s->frame = frame_count;                         /* (blended on this frame) */
    write_mats(buf, s->prev, s->cur, nbones);
    log_skin(s, "posed");
    uint32_t actor = R32(ch + CHAR_ACTOR);
    if (actor && !R32(actor + ACTOR_ATTACHED))
        for (uint32_t prop = R32(actor + ACTOR_PROPS); prop; prop = R32(prop + PROP_NEXT))
            if (R32(prop + PROP_ANCHOR))
                blend_drawn_mat(prop + PROP_WORLD);
}
