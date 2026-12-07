/* Fork-only: --point-cloud builds the --ship3d and --rock3d models at
 * start-up.
 *
 * Each model is built from one sprite file in GAMEDAT (SHIP.Vnn,
 * SHIPTYPE.Vnn, OBJECTS.VGA for the rocks) by the wc1-ship3d generator
 * (tools/ship3d), linked into the game.  A model is rebuilt when one of its
 * .ply or .light files is missing or not newer than its sprite file.  The
 * rebuild runs on worker threads while the game starts; the first model the
 * game loads waits for them.
 *
 * Each worker writes into <ship3d>/.building and moves a model's files into
 * place only once the model is complete, so a game closed mid-build leaves
 * no half-written model that looks up to date. */
#include "wc1.h"

#include "../../../tools/ship3d/ship3dgen.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define POINT_CLOUD_PATH 1024
#define POINT_CLOUD_MAX_MODELS 32
#define POINT_CLOUD_MAX_WORKERS 4
#define POINT_CLOUD_WORKER_MEMORY_MB 160

static char g_szPointCloudGamedat[POINT_CLOUD_PATH];
static char g_szPointCloudOutput[POINT_CLOUD_PATH];
static char g_szPointCloudBuilding[POINT_CLOUD_PATH];
static const char *g_apszPointCloudQueue[POINT_CLOUD_MAX_MODELS];
static int g_nPointCloudQueued;
static SDL_atomic_t g_nPointCloudNext;
static SDL_atomic_t g_nPointCloudFailures;
static SDL_atomic_t g_nPointCloudFinished;
static SDL_Thread *g_apPointCloudWorkers[POINT_CLOUD_MAX_WORKERS];
static int g_nPointCloudWorkers;
static Uint32 g_uPointCloudStarted;

static int MakePointCloudDirectory(const char *directory)
{
#ifdef _WIN32
    int result = _mkdir(directory);
#else
    int result = mkdir(directory, 0777);
#endif
    return result == 0 || errno == EEXIST;
}

static int IsPointCloudDirectory(const char *path)
{
    struct stat info;

    return stat(path, &info) == 0 && (info.st_mode & S_IFMT) == S_IFDIR;
}

/* The game later changes into GAMEDAT, so the workers get absolute paths. */
static int GetPointCloudAbsolutePath(const char *path, char *absolute)
{
#ifdef _WIN32
    return _fullpath(absolute, path, POINT_CLOUD_PATH) != NULL;
#else
    char resolved[PATH_MAX];

    if (realpath(path, resolved) == NULL)
        return 0;
    return SDL_strlcpy(absolute, resolved, POINT_CLOUD_PATH) < POINT_CLOUD_PATH;
#endif
}

/* The files a model is written to: "SHIP.V04" makes SHIP_V04.ply and
 * SHIP_V04.light, "OBJECTS.VGA" the two rocks ROCK_16 and ROCK_17. */
static int GetPointCloudOutputs(const char *model, char bases[2][32])
{
    size_t index;

    if (strcmp(model, "OBJECTS.VGA") == 0) {
        SDL_strlcpy(bases[0], "ROCK_16", sizeof(bases[0]));
        SDL_strlcpy(bases[1], "ROCK_17", sizeof(bases[1]));
        return 2;
    }
    SDL_strlcpy(bases[0], model, sizeof(bases[0]));
    for (index = 0; bases[0][index] != '\0'; index++) {
        if (bases[0][index] == '.')
            bases[0][index] = '_';
    }
    return 1;
}

static int IsPointCloudFresh(const char *model, time_t spriteTime)
{
    static const char *const extensions[] = {".ply", ".light"};
    char bases[2][32];
    char path[POINT_CLOUD_PATH + 64];
    struct stat info;
    int count;
    int base;
    size_t extension;

    count = GetPointCloudOutputs(model, bases);
    for (base = 0; base < count; base++) {
        for (extension = 0; extension < SDL_arraysize(extensions); extension++) {
            SDL_snprintf(path, sizeof(path), "%s/%s%s", g_szPointCloudOutput,
                         bases[base], extensions[extension]);
            if (stat(path, &info) != 0 || info.st_mtime <= spriteTime)
                return 0;
        }
    }
    return 1;
}

static int MovePointCloudFile(const char *from, const char *to)
{
#ifdef _WIN32
    /* rename() does not replace an existing file on Windows. */
    remove(to);
#endif
    return rename(from, to) == 0;
}

static int InstallPointCloud(const char *model)
{
    static const char *const extensions[] = {".ply", ".light"};
    char bases[2][32];
    char from[POINT_CLOUD_PATH + 64];
    char to[POINT_CLOUD_PATH + 64];
    int count;
    int base;
    size_t extension;

    count = GetPointCloudOutputs(model, bases);
    for (base = 0; base < count; base++) {
        for (extension = 0; extension < SDL_arraysize(extensions); extension++) {
            SDL_snprintf(from, sizeof(from), "%s/%s%s", g_szPointCloudBuilding,
                         bases[base], extensions[extension]);
            SDL_snprintf(to, sizeof(to), "%s/%s%s", g_szPointCloudOutput,
                         bases[base], extensions[extension]);
            if (!MovePointCloudFile(from, to)) {
                fprintf(stderr, "point-cloud: cannot move %s to %s\n", from, to);
                return 0;
            }
        }
    }
    return 1;
}

static void ReportPointCloudBuild(void)
{
    int failures;

    failures = SDL_AtomicGet(&g_nPointCloudFailures);
    if (failures != 0)
        fprintf(stderr, "point-cloud: %d of %d models failed; those objects "
                        "keep their sprites\n", failures, g_nPointCloudQueued);
    fprintf(stderr, "point-cloud: built %d model%s in %.1f s\n",
            g_nPointCloudQueued - failures,
            g_nPointCloudQueued - failures == 1 ? "" : "s",
            (SDL_GetTicks() - g_uPointCloudStarted) / 1000.0);
}

static int SDLCALL RunPointCloudWorker(void *unused)
{
    int next;

    (void)unused;
    for (;;) {
        next = SDL_AtomicAdd(&g_nPointCloudNext, 1);
        if (next >= g_nPointCloudQueued)
            return 0;
        if (Ship3dBuildModel(g_szPointCloudGamedat, g_szPointCloudBuilding,
                             g_apszPointCloudQueue[next], stderr) != 0 ||
            !InstallPointCloud(g_apszPointCloudQueue[next]))
            SDL_AtomicAdd(&g_nPointCloudFailures, 1);
        if (SDL_AtomicAdd(&g_nPointCloudFinished, 1) + 1 == g_nPointCloudQueued) {
            ReportPointCloudBuild();
            /* Empty unless a model's files could not be moved. */
#ifdef _WIN32
            _rmdir(g_szPointCloudBuilding);
#else
            rmdir(g_szPointCloudBuilding);
#endif
#ifdef __EMSCRIPTEN__
            /* The page keeps ship3d in IndexedDB; store the new models so
             * the next visit finds them up to date. */
            MAIN_THREAD_ASYNC_EM_ASM({
                if (Module.savePersistentFiles)
                    Module.savePersistentFiles();
            });
#endif
        }
    }
}

/* Each worker holds about 130 MB while it carves a model, and the game
 * keeps a core of its own. */
static int GetPointCloudWorkerCount(void)
{
    int workers;
    int memoryWorkers;

    workers = SDL_GetCPUCount() - 1;
    memoryWorkers = SDL_GetSystemRAM() / 4 / POINT_CLOUD_WORKER_MEMORY_MB;
    if (memoryWorkers > 0 && workers > memoryWorkers)
        workers = memoryWorkers;
    if (workers > POINT_CLOUD_MAX_WORKERS)
        workers = POINT_CLOUD_MAX_WORKERS;
    if (workers > g_nPointCloudQueued)
        workers = g_nPointCloudQueued;
    return workers < 1 ? 1 : workers;
}

/* Checks the models in directory against GAMEDAT's sprites and starts
 * rebuilding those that are missing or older.  Returns SDL_POINT_CLOUD_SHIPS
 * and SDL_POINT_CLOUD_ROCKS for the kinds of model that are up to date or
 * being built, or 0 when there is no game data to build from. */
int SdlPointCloudPrepare(const char *directory)
{
    char sprite[POINT_CLOUD_PATH];
    char gamedat[POINT_CLOUD_PATH];
    struct stat info;
    int available;
    int model;
    int worker;

    if (g_nPointCloudWorkers > 0)
        return 0;
    if (!SdlResolvePath("GAMEDAT", gamedat, sizeof(gamedat)) ||
        !GetPointCloudAbsolutePath(gamedat, g_szPointCloudGamedat) ||
        !SdlResolvePath("GAMEDAT/GAME.PAL", sprite, sizeof(sprite)))
        return 0;
    if (!MakePointCloudDirectory(directory) ||
        !GetPointCloudAbsolutePath(directory, g_szPointCloudOutput)) {
        fprintf(stderr, "point-cloud: cannot create %s\n", directory);
        return 0;
    }

    available = 0;
    g_nPointCloudQueued = 0;
    for (model = 0; kShip3dModels[model] != NULL; model++) {
        SDL_snprintf(gamedat, sizeof(gamedat), "GAMEDAT/%s", kShip3dModels[model]);
        if (!SdlResolvePath(gamedat, sprite, sizeof(sprite)) ||
            stat(sprite, &info) != 0)
            continue;
        available |= strcmp(kShip3dModels[model], "OBJECTS.VGA") == 0
                         ? SDL_POINT_CLOUD_ROCKS : SDL_POINT_CLOUD_SHIPS;
        if (!IsPointCloudFresh(kShip3dModels[model], info.st_mtime) &&
            g_nPointCloudQueued < POINT_CLOUD_MAX_MODELS)
            g_apszPointCloudQueue[g_nPointCloudQueued++] = kShip3dModels[model];
    }
    if (g_nPointCloudQueued == 0)
        return available;

    SDL_snprintf(g_szPointCloudBuilding, sizeof(g_szPointCloudBuilding),
                 "%s/.building", g_szPointCloudOutput);
    if (!MakePointCloudDirectory(g_szPointCloudBuilding)) {
        fprintf(stderr, "point-cloud: cannot create %s\n", g_szPointCloudBuilding);
        return 0;
    }
    SDL_AtomicSet(&g_nPointCloudNext, 0);
    SDL_AtomicSet(&g_nPointCloudFailures, 0);
    SDL_AtomicSet(&g_nPointCloudFinished, 0);
    g_uPointCloudStarted = SDL_GetTicks();
    fprintf(stderr, "point-cloud: building %d 3D model%s in %s in the "
                    "background\n", g_nPointCloudQueued,
            g_nPointCloudQueued == 1 ? "" : "s", g_szPointCloudOutput);
    for (worker = GetPointCloudWorkerCount(); g_nPointCloudWorkers < worker;) {
        g_apPointCloudWorkers[g_nPointCloudWorkers] =
            SDL_CreateThread(RunPointCloudWorker, "point-cloud", NULL);
        if (g_apPointCloudWorkers[g_nPointCloudWorkers] == NULL)
            break;
        g_nPointCloudWorkers++;
    }
    if (g_nPointCloudWorkers == 0) {
        /* No threads: build now rather than not at all. */
        fprintf(stderr, "point-cloud: no worker thread (%s); building now\n",
                SDL_GetError());
        RunPointCloudWorker(NULL);
        g_nPointCloudQueued = 0;
    }
    return available;
}

/* Waits for a build that SdlPointCloudPrepare started, if any is running.
 * Called before a model is first read. */
void SdlPointCloudWait(void)
{
    int worker;

    if (g_nPointCloudQueued == 0)
        return;
    if (SDL_AtomicGet(&g_nPointCloudFinished) < g_nPointCloudQueued)
        fprintf(stderr, "point-cloud: waiting for the 3D models to finish\n");
#ifdef __EMSCRIPTEN__
    /* Joining would block the browser's main thread, which also carries the
     * workers' file access: wait in steps that yield to the page instead. */
    while (SDL_AtomicGet(&g_nPointCloudFinished) < g_nPointCloudQueued) {
        MAIN_THREAD_EM_ASM({
            if (Module.setStatus)
                Module.setStatus('Building 3D ships: ' + $0 + ' of ' + $1);
        }, SDL_AtomicGet(&g_nPointCloudFinished), g_nPointCloudQueued);
        SDL_Delay(100);
    }
    MAIN_THREAD_EM_ASM({
        if (Module.setStatus)
            Module.setStatus('');
    });
#endif
    for (worker = 0; worker < g_nPointCloudWorkers; worker++)
        SDL_WaitThread(g_apPointCloudWorkers[worker], NULL);
    g_nPointCloudWorkers = 0;
    g_nPointCloudQueued = 0;
}
