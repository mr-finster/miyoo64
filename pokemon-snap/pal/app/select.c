/* One entry point. The cartridge, including its revision, selects the executable. */
#include "../profiles.h"
#include "../../../kit-i18n/miyoo_utf8.h"
#include <SDL.h>
#include <errno.h>

extern void miyoo_glyph_extended(unsigned, uint8_t [11]);
static char files[PROFILE_COUNT][PATH_MAX];
static int invalid = -1;
static const char *damage[] = {
    "ROM defekt oder falsche Version", "ROM invalide ou mauvaise version",
    "ROM danneggiata o versione errata", "ROM dañada o versión incorrecta"
};
static const char *start[] = {
    "A Start   B Zurück", "A Jouer   B Retour",
    "A Gioca   B Indietro", "A Jugar   B Volver"
};

static int scan(const char *file, void *ctx)
{
    int i = snap_probe(file, &invalid);
    if (i >= 0 && !*files[i] && strlen(file) < PATH_MAX) strcpy(files[i], file);
    return 0; /* keep looking for other languages */
}

static void label(SDL_Surface *s, int y, const char *str, int active)
{
    int k = 2, x = (s->w - miyoo_utf8_width(str, k)) / 2;
    const char *r = getenv("SNAP_ROTATE");
    int rot = !r || *r != '0';
    Uint32 color = active ? SDL_MapRGB(s->format, 255, 207, 54) : SDL_MapRGB(s->format, 228, 238, 255);
    while (*str) {
        uint8_t rows[11];
        miyoo_glyph_extended(miyoo_utf8_next(&str), rows);
        for (int j = 0; j < 11; j++) for (int b = 0; b < 8; b++) {
            if (!(rows[j] & (1 << b))) continue;
            int u = x + b*k, v = y + j*k;
            SDL_Rect box = {rot ? s->w-u-k : u, rot ? s->h-v-k : v, k, k};
            SDL_FillRect(s, &box, color);
        }
        x += 8*k;
    }
}

static int choose(int *list, int count, int pos)
{
    if (SDL_Init(SDL_INIT_VIDEO) < 0) return -1;
    SDL_Surface *s = SDL_SetVideoMode(640, 480, 16, SDL_HWSURFACE | SDL_DOUBLEBUF);
    if (!s) { SDL_Quit(); return -1; }
    SDL_ShowCursor(SDL_DISABLE);
    int result = -1;
    for (;;) {
        SDL_FillRect(s, NULL, SDL_MapRGB(s->format, 18, 30, 54));
        label(s, 54, "Pokémon Snap PAL", 1);
        if (!count) {
            label(s, 180, invalid < 0 ? "NPFD / NPFF / NPFI / NPFS ?" : damage[invalid], 0);
            label(s, 230, "Roms/N64   .z64 .v64 .n64", 0);
            label(s, 390, "B  Onion", 1);
        } else {
            for (int i = 0; i < count; ++i)
                label(s, 142 + i*50, profiles[list[i]].language, pos == i);
            label(s, 390, start[list[pos]], 0);
        }
        SDL_Flip(s);
        SDL_Event e;
        if (!SDL_WaitEvent(&e) || e.type == SDL_QUIT) break;
        if (e.type != SDL_KEYDOWN) continue;
        SDLKey key = e.key.keysym.sym;
        if (!count || key == SDLK_ESCAPE || key == SDLK_LCTRL) break;
        if (key == SDLK_UP) pos = (pos + count - 1) % count;
        if (key == SDLK_DOWN) pos = (pos + 1) % count;
        if (key == SDLK_SPACE || key == SDLK_RETURN) { result = list[pos]; break; }
    }
    SDL_Quit();
    return result;
}

int main(int argc, char **argv)
{
    MrfSearch search = {.app_dir = ".", .root_env = "SNAP_CARD_ROOT", .try_rom = scan};
    mrf_find(&search);
    char last[5] = {0}, data[PATH_MAX], exe[16];
    FILE *f = fopen("data/last", "r");
    if (f) { if (fread(last, 1, 4, f) != 4) last[0] = 0; fclose(f); }
    int list[PROFILE_COUNT], n = 0, pos = 0;
    for (int i = 0; i < PROFILE_COUNT; i++) if (*files[i]) {
        if (!strcmp(last, profiles[i].id)) pos = n;
        list[n++] = i;
        printf("%s %s\n", profiles[i].id, profiles[i].language);
    }
    if (invalid >= 0) fprintf(stderr, "%s %s\n", profiles[invalid].id, damage[invalid]);
    if (argc == 2 && !strcmp(argv[1], "--list")) {
        if (n) printf("default %s\n", profiles[list[pos]].id);
        return n ? 0 : 1;
    }
    int i = n == 1 ? list[0] : choose(list, n, pos);
    if (i < 0) return n ? 0 : 1;
    const char *id = profiles[i].id;
    snprintf(exe, sizeof exe, "./%s", id);
    if (!getcwd(data, sizeof data) || strlen(data)+11 >= sizeof data) return 1;
    strcat(data, "/data/");
    strcat(data, id);
    if (mkdir(data, 0755) && errno != EEXIST) { perror(data); return 1; }
    if (access(exe, X_OK) || setenv("SNAP_DATA", data, 1) || setenv("SNAP_ROM", files[i], 1)) {
        perror(exe); return 1;
    }
    f = fopen("data/last.tmp", "w");
    if (f) {
        int ok = fwrite(id, 1, 4, f) == 4;
        if (!fclose(f) && ok) rename("data/last.tmp", "data/last");
    }
    fflush(stdout);
    execl(exe, id, (char *)NULL);
    perror(exe);
    return 1;
}
