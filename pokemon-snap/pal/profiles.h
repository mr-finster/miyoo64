#ifndef SNAP_PROFILES_H
#define SNAP_PROFILES_H
#include "../hh/miyoo_romfind.h"

struct profile { const char *id, *language, *sha1; };
static const struct profile profiles[] = {
    {"NPFD", "Deutsch", "f1fe20e26c3803c0e4ea33711be5e0edf8e9c4be"},
    {"NPFF", "Français", "9ee1ed91ad6e00cc50e1a1513a256ccceb9a41df"},
    {"NPFI", "Italiano", "a4dae7f86e463fe5351b3e74a1d044a95f3cbf41"},
    {"NPFS", "Español", "24da787140662d1fb40d8e17199ce6412d72dedc"}
};
enum { PROFILE_COUNT = sizeof(profiles)/sizeof(profiles[0]) };

static int snap_probe(const char *file, int *invalid)
{
    uint64_t size;
    int order;
    unsigned char h[64];
    char hash[41];
    if (!mrf_header(file, h, &order, &size)) return -1;
    for (int i = 0; i < PROFILE_COUNT; i++) {
        if (memcmp(h+59, profiles[i].id, 4)) continue;
        if (size == 0x1000000 && h[63] == 0 &&
            mrf_sha1_file(file, order, hash, NULL, NULL) && !strcmp(hash, profiles[i].sha1))
            return i;
        if (invalid) *invalid = i;
        break;
    }
    return -1;
}
#endif
