#ifndef SF64_EU_TRAINING_HUD_H
#define SF64_EU_TRAINING_HUD_H

/* The EU HUD table D_800D30F0 is ordered English, French, German. */
static inline u8* Training_EuQuitTexture(unsigned int language, u8* en, u8* fr, u8* de) {
    switch (language) {
        case 1: return fr;
        case 2: return de;
        default: return en;
    }
}

#endif
