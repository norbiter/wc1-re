/* Fork-only: wc1-ship3d, the command-line front end of ship3dgen.c.
 *
 *     wc1-ship3d [--gamedat DIR] [--out DIR] [NAME ...]
 *
 * Builds the point-cloud models the SDL port's --ship3d and --rock3d draw.
 * See tools/ship3d/README.md. */
#include "ship3dgen.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#endif

static int HasPalette(const char *dir)
{
    char path[4096];
    FILE *f;

    snprintf(path, sizeof(path), "%s/GAME.PAL", dir);
    f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

static int MakeDirectory(const char *dir)
{
#ifdef _WIN32
    int result = _mkdir(dir);
#else
    int result = mkdir(dir, 0777);
#endif
    return result == 0 || errno == EEXIST ? 0 : -1;
}

static void Usage(FILE *f)
{
    int i;

    fprintf(f,
            "usage: wc1-ship3d [--gamedat DIR] [--out DIR] [NAME ...]\n"
            "\n"
            "Builds the 3D ship and asteroid models for --ship3d and --rock3d from\n"
            "the game's sprites: a .ply point cloud and a .light file per model.\n"
            "\n"
            "  --gamedat DIR  the game's GAMEDAT folder (default: GAMEDAT, else\n"
            "                 data/full/GAMEDAT)\n"
            "  --out DIR      where the models go (default: ship3d)\n"
            "  NAME           build only these; default all of:\n"
            "               ");
    for (i = 0; kShip3dModels[i]; i++)
        fprintf(f, " %s%s", kShip3dModels[i], (i + 1) % 6 == 0 ? "\n               " : "");
    fprintf(f, "\n");
}

int main(int argc, char **argv)
{
    const char *gamedat = NULL, *out = "ship3d";
    const char *names[64];
    int count = 0, failures = 0, i;
    time_t started = time(NULL);

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--gamedat") == 0 && i + 1 < argc) {
            gamedat = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            Usage(stdout);
            return 0;
        } else if (argv[i][0] == '-') {
            Usage(stderr);
            return 2;
        } else {
            int j, known = 0;
            char upper[32];

            for (j = 0; argv[i][j] && j < 31; j++)
                upper[j] = (char)(argv[i][j] >= 'a' && argv[i][j] <= 'z'
                                      ? argv[i][j] - 'a' + 'A' : argv[i][j]);
            upper[j] = 0;
            for (j = 0; kShip3dModels[j]; j++)
                if (strcmp(upper, kShip3dModels[j]) == 0) {
                    known = 1;
                    if (count < 64)
                        names[count++] = kShip3dModels[j];
                }
            if (!known) {
                fprintf(stderr, "wc1-ship3d: no model is built from %s\n\n", argv[i]);
                Usage(stderr);
                return 2;
            }
        }
    }
    if (!gamedat)
        gamedat = HasPalette("GAMEDAT") ? "GAMEDAT" : "data/full/GAMEDAT";
    if (!HasPalette(gamedat)) {
        fprintf(stderr, "wc1-ship3d: no GAME.PAL in %s; point --gamedat at the game's "
                        "GAMEDAT folder\n", gamedat);
        return 1;
    }
    if (MakeDirectory(out) != 0) {
        fprintf(stderr, "wc1-ship3d: cannot create %s\n", out);
        return 1;
    }
    if (count == 0)
        for (; kShip3dModels[count]; count++)
            names[count] = kShip3dModels[count];
    for (i = 0; i < count; i++) {
        fflush(stdout);
        if (Ship3dBuildModel(gamedat, out, names[i], stdout) != 0)
            failures++;
    }
    printf("%d of %d models built in %s (%.0f s)\n", count - failures, count, out,
           difftime(time(NULL), started));
    return failures ? 1 : 0;
}
