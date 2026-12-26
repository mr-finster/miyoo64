/* In-between pictures. The game steps 20 times a second (the N64's speed) and drew one picture a step, so a walk or the
 * title's scroll went in jumps of 50 ms. The panel shows three refreshes in that time: here the step's picture is drawn up to
 * three times, everything that moved a third, two thirds and then all of its way from where it was a step ago. The game's
 * own state is not touched: only the places in the scene's list (sceneGraph.c), which are put back for the last picture.
 *
 * Every entry of that list belongs to something that lasts: a sprite (globalSprites) or the map (its camera's place), whose
 * place in this step and the one before are kept here. What was not there a step ago, or went further than LIMIT, stands at
 * its new place at once; when the map itself did (a new area), everything does. The message texts are as they are.
 * How many pictures there is time for: hh_smooth_pictures (hh/src/hh_gfx.c); HM64_SMOOTH=0: one, as before. */
#include "common.h"
#include "system/graphic.h"
#include "system/globalSprites.h"
#include "system/map.h"
#include "system/mapController.h"
#include "system/sceneGraph.h"
#include "system/sprite.h"
#include "hh_port.h"

#define LIMIT 32.0f       /* units a step: a run is about 8, a teleport more than the screen's 320 */
#define TURN 46.0f        /* degrees a step */
#define KEYS (HH_SMOOTH_SPRITE + MAX_SPRITES)

typedef struct { Vec3f at; u32 step; } Place;
static Place sNow[KEYS], sWas[KEYS];
static Vec3f sTurn[2], sTurnWas[2]; /* the world's angles, the map's */
static u32 sStep = 1, sTurnStep;
static u16 sBitmapKey[MAX_BITMAPS], sNodeKey[MAX_SCENE_NODES]; /* key + 1; 0: none */
/* the list as the game made it, while pictures are drawn from it */
static struct { Vec3f at, turn; u16 flags; } sKeep[MAX_SCENE_NODES];
static Vec3f sWorld;
static u8 sSnap;

extern u16 sceneNodeCounter;
extern SceneNode sceneNodes[MAX_SCENE_NODES];

void hh_smooth_step(void) { /* a step begins */
    int i;
    for (i = 0; i < KEYS; i++) sWas[i] = sNow[i];
    for (i = 0; i < MAX_BITMAPS; i++) sBitmapKey[i] = 0;
    for (i = 0; i < MAX_SCENE_NODES; i++) sNodeKey[i] = 0;
    sStep++;
}
static void place(int key, const Vec3f *at) {
    if (key < 0 || key >= KEYS) return;
    sNow[key].at = *at;
    sNow[key].step = sStep;
}
void hh_smooth_bitmap(u16 bitmap, int key, const Vec3f *at) {
    if (bitmap >= MAX_BITMAPS) return;
    place(key, at);
    sBitmapKey[bitmap] = (u16) (key + 1);
}
void hh_smooth_bitmap_node(u16 node, int bitmap) {
    if (node < MAX_SCENE_NODES && bitmap >= 0 && bitmap < MAX_BITMAPS) sNodeKey[node] = sBitmapKey[bitmap];
}
void hh_smooth_node(u16 node, int key, const Vec3f *at) {
    if (node >= MAX_SCENE_NODES) return;
    place(key, at);
    sNodeKey[node] = (u16) (key + 1);
}

/* where a map's camera is: its offset starts again at every tile the player crosses, so with the tiles */
const Vec3f *hh_smooth_map(int map) {
    static Vec3f at;
    const MainMap *m = &mainMap[map];
    at.x = m->mapCameraView.viewOffset.x - (f32) (m->mapCameraView.cameraTileX * m->mapGrid.tileSizeX);
    at.y = m->mapCameraView.viewOffset.y;
    at.z = m->mapCameraView.viewOffset.z - (f32) (m->mapCameraView.cameraTileZ * m->mapGrid.tileSizeZ);
    return &at;
}

static f32 mag(f32 v) { return v < 0.0f ? -v : v; }
static int way(int key, Vec3f *d) { /* what it moved in this step; 0: nothing, or it did not go there, it was put there */
    const Place *n = &sNow[key], *w = &sWas[key];
    d->x = d->y = d->z = 0.0f;
    if (n->step != sStep || w->step != sStep - 1) return 0;
    d->x = n->at.x - w->at.x; d->y = n->at.y - w->at.y; d->z = n->at.z - w->at.z;
    if (!(mag(d->x) <= LIMIT && mag(d->y) <= LIMIT && mag(d->z) <= LIMIT)) { d->x = d->y = d->z = 0.0f; return -1; }
    return d->x != 0.0f || d->y != 0.0f || d->z != 0.0f;
}
static f32 turned(f32 now, f32 was) { /* the short way round; 0 when it is not a turn but a new view */
    f32 d = now - was;
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return mag(d) <= TURN ? d : 0.0f;
}
static int turn_of(int i, Vec3f *d) {
    d->x = turned(sTurn[i].x, sTurnWas[i].x);
    d->y = turned(sTurn[i].y, sTurnWas[i].y);
    d->z = turned(sTurn[i].z, sTurnWas[i].z);
    return d->x != 0.0f || d->y != 0.0f || d->z != 0.0f;
}

/* before the step's pictures: how many */
int hh_smooth_begin(void) {
    int i, moves = 0, n = sceneNodeCounter < MAX_SCENE_NODES ? sceneNodeCounter : MAX_SCENE_NODES;
    Vec3f d;
    sWorld = currentWorldRotationAngles;
    sTurnWas[0] = sTurn[0]; sTurnWas[1] = sTurn[1];
    sTurn[0] = sWorld;
    sTurn[1] = mainMap[0].mapGlobals.rotation;
    if (sTurnStep != sStep - 1) { sTurnWas[0] = sTurn[0]; sTurnWas[1] = sTurn[1]; }
    sTurnStep = sStep;
    for (i = 0; i < n; i++) {
        sKeep[i].at = sceneNodes[i].positions;
        sKeep[i].turn = sceneNodes[i].rotation;
        sKeep[i].flags = sceneNodes[i].flags;
        if (!moves && (sceneNodes[i].flags & SCENE_NODE_ACTIVE) && sNodeKey[i] && way(sNodeKey[i] - 1, &d) > 0) moves = 1;
    }
    sSnap = way(HH_SMOOTH_MAP, &d) < 0;
    if (!sSnap && (turn_of(0, &d) || turn_of(1, &d))) moves = 1;
    return moves && !sSnap ? hh_smooth_pictures() : 1;
}
/* the i-th of n: i == n is the game's own */
void hh_smooth_place(int i, int n) {
    const f32 back = 1.0f - (f32) i / (f32) (n == 2 ? (i == 1 ? 3 : 2) : n); /* two: at a third, up for one refresh, then all */
    const int count = sceneNodeCounter < MAX_SCENE_NODES ? sceneNodeCounter : MAX_SCENE_NODES;
    Vec3f d, map;
    int k;
    hh_smooth_picture(i, n);
    if (n == 1) return;
    currentWorldRotationAngles = sWorld;
    if (i < n && turn_of(0, &d)) {
        currentWorldRotationAngles.x -= d.x * back;
        currentWorldRotationAngles.y -= d.y * back;
        currentWorldRotationAngles.z -= d.z * back;
    }
    turn_of(1, &map);
    for (k = 0; k < count; k++) {
        sceneNodes[k].positions = sKeep[k].at;
        sceneNodes[k].rotation = sKeep[k].turn;
        sceneNodes[k].flags = sKeep[k].flags; /* (renderSceneGraph takes them) */
        if (i == n || !sNodeKey[k]) continue;
        if (way(sNodeKey[k] - 1, &d) > 0) {
            sceneNodes[k].positions.x -= d.x * back;
            sceneNodes[k].positions.y -= d.y * back;
            sceneNodes[k].positions.z -= d.z * back;
        }
        if (sNodeKey[k] - 1 == HH_SMOOTH_MAP && (sKeep[k].flags & SCENE_NODE_UPDATE_ROTATION) && !(sKeep[k].flags & SCENE_NODE_Z_OFFSET)) {
            sceneNodes[k].rotation.x -= map.x * back;
            sceneNodes[k].rotation.y -= map.y * back;
            sceneNodes[k].rotation.z -= map.z * back;
        }
    }
}
