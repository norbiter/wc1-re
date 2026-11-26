/* Fork-only: point-cloud models of the Wing Commander 1 ships and asteroids,
 * carved from the game's own sprites.  See tools/ship3d/README.md for the
 * method and the file formats.
 *
 * Ships (SHIP.Vxx, SHIPTYPE.Vxx): the engine draws a ship from 62 view
 * directions with 37 sprites (17 for the Star Post).  Every view is turned
 * into a perspective camera, a voxel grid is carved by the sprites'
 * silhouettes, and each surface point gets an RGB albedo fitted to the
 * palette colours the sprites show there.
 *
 * Rocks (OBJECTS.VGA groups 16 and 17): each group is one full turn of a
 * tumbling rock under a fixed camera and light.  The hull is carved from all
 * frames and a grey albedo is fitted under a directional light.
 *
 * Sums, filters and comparisons follow the order the numpy/scipy prototype
 * used, so both give the same models.  Build without FMA contraction
 * (-ffp-contract=off). */
#include "ship3dgen.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const char *const kShip3dModels[] = {
    "SHIP.V04", "SHIP.V05", "SHIP.V06", "SHIP.V07", "SHIP.V08", "SHIP.V15",
    "SHIP.V16", "SHIP.V17", "SHIP.V18", "SHIP.V19", "SHIP.V20", "SHIP.V21",
    "SHIPTYPE.V00", "SHIPTYPE.V01", "SHIPTYPE.V02", "SHIPTYPE.V03",
    "SHIPTYPE.V09", "SHIPTYPE.V10", "SHIPTYPE.V11", "SHIPTYPE.V12",
    "SHIPTYPE.V13", "SHIPTYPE.V14", "OBJECTS.VGA", NULL
};

#define SHADE_STEPS 64

/* ---- small helpers --------------------------------------------------- */

typedef struct {
    FILE *log;
    int failed;
} Context;

static void *Alloc(size_t size)
{
    void *p = calloc(1, size ? size : 1);

    if (!p) {
        fprintf(stderr, "ship3d: out of memory (%lu bytes)\n",
                (unsigned long)size);
        exit(1);
    }
    return p;
}

static double Dot3(const double *a, const double *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void Cross3(const double *a, const double *b, double *out)
{
    double c0 = a[1] * b[2] - a[2] * b[1];
    double c1 = a[2] * b[0] - a[0] * b[2];
    double c2 = a[0] * b[1] - a[1] * b[0];

    out[0] = c0;
    out[1] = c1;
    out[2] = c2;
}

/* numpy's pairwise summation (the order np.sum and np.mean add in) */
static double PairwiseSum(const double *a, size_t n)
{
    if (n < 8) {
        double res = 0.0;
        size_t i;

        for (i = 0; i < n; i++)
            res += a[i];
        return res;
    }
    if (n <= 128) {
        double r[8];
        double res;
        size_t i, j;

        for (j = 0; j < 8; j++)
            r[j] = a[j];
        for (i = 8; i < n - (n % 8); i += 8)
            for (j = 0; j < 8; j++)
                r[j] += a[i + j];
        res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
        for (; i < n; i++)
            res += a[i];
        return res;
    } else {
        size_t n2 = n / 2;

        n2 -= n2 % 8;
        return PairwiseSum(a, n2) + PairwiseSum(a + n2, n - n2);
    }
}

static int CompareDoubles(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;

    return (x > y) - (x < y);
}

/* ---- game files -------------------------------------------------------- */

static uint8_t *ReadGameFile(Context *cx, const char *gamedat, const char *name,
                             size_t *size)
{
    char variant[64], path[4096];
    int attempt;

    for (attempt = 0; attempt < 3; attempt++) {
        FILE *f;
        uint8_t *data;
        long length;
        size_t i;

        for (i = 0; name[i] && i + 1 < sizeof(variant); i++) {
            char c = name[i];
            if (attempt == 1 && c >= 'a' && c <= 'z')
                c = (char)(c - 'a' + 'A');
            if (attempt == 2 && c >= 'A' && c <= 'Z')
                c = (char)(c - 'A' + 'a');
            variant[i] = c;
        }
        variant[i] = 0;
        snprintf(path, sizeof(path), "%s/%s", gamedat, variant);
        f = fopen(path, "rb");
        if (!f)
            continue;
        fseek(f, 0, SEEK_END);
        length = ftell(f);
        fseek(f, 0, SEEK_SET);
        data = Alloc((size_t)length + 1);
        if (length < 0 || fread(data, 1, (size_t)length, f) != (size_t)length) {
            fclose(f);
            free(data);
            break;
        }
        fclose(f);
        *size = (size_t)length;
        return data;
    }
    fprintf(cx->log, "ship3d: cannot read %s in %s\n", name, gamedat);
    cx->failed = 1;
    return NULL;
}

static uint32_t U32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static int S16(const uint8_t *p)
{
    return (int16_t)(p[0] | p[1] << 8);
}

/* GAME.PAL: an ILBM-style CMAP chunk of 256 RGB triples */
static int ReadPalette(Context *cx, const char *gamedat, int pal[256][3])
{
    size_t size, at;
    uint8_t *data = ReadGameFile(cx, gamedat, "GAME.PAL", &size);
    int i, c, top = 0;

    if (!data)
        return -1;
    for (at = 0; at + 8 + 768 <= size; at++)
        if (memcmp(data + at, "CMAP", 4) == 0)
            break;
    if (at + 8 + 768 > size) {
        fprintf(cx->log, "ship3d: GAME.PAL has no palette\n");
        free(data);
        return -1;
    }
    for (i = 0; i < 256; i++)
        for (c = 0; c < 3; c++) {
            pal[i][c] = data[at + 8 + i * 3 + c];
            if (pal[i][c] > top)
                top = pal[i][c];
        }
    if (top < 64)                             /* 6-bit VGA values */
        for (i = 0; i < 256; i++)
            for (c = 0; c < 3; c++)
                pal[i][c] = pal[i][c] * 4 + pal[i][c] / 16;
    free(data);
    return 0;
}

/* ---- sprites ------------------------------------------------------------- */

typedef struct {
    size_t start, end;        /* "u32 length, u32 8" prefix at start (absent in the
                                 compact layouts), extents at start + 8, strips
                                 follow; end exclusive */
    size_t bound;             /* reads stop here: the file, or the sprite in the
                                 compact layouts */
} SpriteSpan;

typedef struct {
    int size;                 /* raster is size x size, sprite origin at the centre */
    uint8_t *img;             /* palette index, 255 = background */
    uint8_t *mask;
    int ext[4];               /* right, left, up, down extents */
} Raster;

/* Decode one sprite: four extent shorts, then strips (u16 n, s16 x, s16 y;
 * n >> 1 pixels, run-length coded when n is odd) up to a zero n. */
static void DecodeSprite(const uint8_t *d, size_t len, SpriteSpan span,
                         int size, Raster *out)
{
    size_t p = span.start + 16, end;
    uint8_t *line = Alloc(32768);
    int k;

    if (span.bound < len)
        len = span.bound;
    end = span.end < len ? span.end : len;
    out->size = size;
    out->img = Alloc((size_t)size * size);
    out->mask = Alloc((size_t)size * size);
    memset(out->img, 255, (size_t)size * size);
    for (k = 0; k < 4; k++)
        out->ext[k] = span.start + 8 + 2 * k + 2 <= len ? S16(d + span.start + 8 + 2 * k) : 0;
    while (p + 6 <= end) {
        int n = d[p] | d[p + 1] << 8, x = S16(d + p + 2), y = S16(d + p + 4);
        int count, have = 0, yy;

        p += 6;
        if (n == 0)
            break;
        count = n >> 1;
        if (n & 1) {
            while (have < count) {
                int b, c, i;

                if (p >= len)
                    break;
                b = d[p++];
                c = b >> 1;
                if (b & 1) {
                    uint8_t v = p < len ? d[p] : 0;
                    for (i = 0; i < c; i++, have++)
                        if (have < count)
                            line[have] = v;
                    p++;
                } else {
                    for (i = 0; i < c && p + i < len; i++, have++)
                        if (have < count)
                            line[have] = d[p + i];
                    p += c;
                }
            }
            if (have > count)
                have = count;
        } else {
            for (have = 0; have < count && p + have < len; have++)
                line[have] = d[p + have];
            p += count;
        }
        yy = size / 2 + y;
        for (k = 0; k < have; k++) {
            int xx = size / 2 + x + k;
            if (xx >= 0 && xx < size && yy >= 0 && yy < size) {
                out->img[yy * size + xx] = line[k];
                out->mask[yy * size + xx] = 1;
            }
        }
    }
    free(line);
}

/* Sub-resource of sprites without the "u32 length, u32 8" prefix: dword
 * length, then dword offsets relative to the sub-resource. */
static int GroupSpans(const uint8_t *d, size_t len, size_t base,
                      SpriteSpan *spans, int max)
{
    uint32_t total, first;
    int n, i;

    if (base + 8 > len)
        return 0;
    total = U32(d + base);
    first = U32(d + base + 4);
    n = (int)(first / 4) - 1;
    if (n > max)
        n = max;
    for (i = 0; i < n; i++) {
        uint32_t rel = U32(d + base + 4 + 4 * i);
        uint32_t next = i + 1 < n ? U32(d + base + 8 + 4 * i) : total;
        /* the decoder skips an 8-byte prefix the compact layout lacks */
        spans[i].start = base + rel - 8;
        spans[i].end = base + next;
        spans[i].bound = spans[i].end;
    }
    return n;
}

static int LoadShipSprites(Context *cx, const char *gamedat, const char *name,
                           Raster *sprites, int max)
{
    SpriteSpan spans[64];
    size_t len;
    uint8_t *d = ReadGameFile(cx, gamedat, name, &len);
    int n = 0, i;

    if (!d)
        return 0;
    if (strncmp(name, "SHIPTYPE.", 9) == 0) {
        if (len >= 8)
            n = GroupSpans(d, len, U32(d + 4) & 0xffffff, spans, 64);
    } else {
        size_t at;
        for (at = 4; at + 4 <= len && n < 64; at += 4) {
            uint32_t v = U32(d + at);
            if (v >> 24 != 2 || (v & 0xffffff) >= len)
                break;
            spans[n++].start = v & 0xffffff;
        }
        for (i = 0; i < n; i++) {
            spans[i].end = i + 1 < n ? spans[i + 1].start : len;
            spans[i].bound = len;
        }
    }
    if (n > max)
        n = max;
    for (i = 0; i < n; i++)
        DecodeSprite(d, len, spans[i], 200, &sprites[i]);
    free(d);
    return n;
}

static void FreeRasters(Raster *r, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        free(r[i].img);
        free(r[i].mask);
    }
}

/* ---- 3D grids ------------------------------------------------------------ */

/* binary closing with the 6-neighbour cross, outside the grid = 0, OR the
 * input (scipy binary_closing(m) | m) */
static void CloseCross(uint8_t *m, int N)
{
    size_t total = (size_t)N * N * N, idx;
    uint8_t *dil = Alloc(total);
    int i, j, k;

    for (i = 0; i < N; i++)
        for (j = 0; j < N; j++)
            for (k = 0; k < N; k++) {
                idx = ((size_t)i * N + j) * N + k;
                dil[idx] = m[idx] ||
                           (i > 0 && m[idx - (size_t)N * N]) ||
                           (i < N - 1 && m[idx + (size_t)N * N]) ||
                           (j > 0 && m[idx - N]) || (j < N - 1 && m[idx + N]) ||
                           (k > 0 && m[idx - 1]) || (k < N - 1 && m[idx + 1]);
            }
    for (i = 0; i < N; i++)
        for (j = 0; j < N; j++)
            for (k = 0; k < N; k++) {
                idx = ((size_t)i * N + j) * N + k;
                if (m[idx])
                    continue;
                m[idx] = i > 0 && i < N - 1 && j > 0 && j < N - 1 && k > 0 &&
                         k < N - 1 && dil[idx] &&
                         dil[idx - (size_t)N * N] && dil[idx + (size_t)N * N] &&
                         dil[idx - N] && dil[idx + N] && dil[idx - 1] &&
                         dil[idx + 1];
            }
    free(dil);
}

/* surface = occupied voxels with an empty (or outside) 6-neighbour */
static int IsSurface(const uint8_t *occ, int N, int i, int j, int k)
{
    size_t idx = ((size_t)i * N + j) * N + k;

    if (!occ[idx])
        return 0;
    return i == 0 || i == N - 1 || j == 0 || j == N - 1 || k == 0 ||
           k == N - 1 || !occ[idx - (size_t)N * N] ||
           !occ[idx + (size_t)N * N] || !occ[idx - N] || !occ[idx + N] ||
           !occ[idx - 1] || !occ[idx + 1];
}

/* Connected components (6- or 26-neighbour) of m; label[] gets 1.. in scan
 * order of each component's first voxel.  Returns the count; sizes[] (1-based)
 * is allocated for the caller. */
static int LabelComponents(const uint8_t *m, int N, int full, int32_t *label,
                           size_t **sizes_out)
{
    size_t total = (size_t)N * N * N, idx, cap = 1024;
    size_t *stack = Alloc(total * sizeof(size_t));
    size_t *sizes = Alloc(cap * sizeof(size_t));
    int count = 0;

    memset(label, 0, total * sizeof(int32_t));
    for (idx = 0; idx < total; idx++) {
        size_t top = 0;

        if (!m[idx] || label[idx])
            continue;
        count++;
        if ((size_t)count >= cap) {
            cap *= 2;
            sizes = realloc(sizes, cap * sizeof(size_t));
            if (!sizes)
                exit(1);
        }
        sizes[count] = 0;
        label[idx] = count;
        stack[top++] = idx;
        while (top) {
            size_t at = stack[--top];
            int i = (int)(at / ((size_t)N * N)), j = (int)(at / N % N),
                k = (int)(at % N);
            int di, dj, dk;

            sizes[count]++;
            for (di = -1; di <= 1; di++)
                for (dj = -1; dj <= 1; dj++)
                    for (dk = -1; dk <= 1; dk++) {
                        int a = i + di, b = j + dj, c = k + dk;
                        size_t nb;

                        if (!full && abs(di) + abs(dj) + abs(dk) != 1)
                            continue;
                        if (a < 0 || a >= N || b < 0 || b >= N || c < 0 || c >= N)
                            continue;
                        nb = ((size_t)a * N + b) * N + c;
                        if (m[nb] && !label[nb]) {
                            label[nb] = count;
                            stack[top++] = nb;
                        }
                    }
        }
    }
    free(stack);
    *sizes_out = sizes;
    return count;
}

/* whether any voxel of m lies within squared distance r2 of (i, j, k) */
static int Near(const uint8_t *m, int N, int i, int j, int k, int r2)
{
    int reach = (int)sqrt((double)r2), di, dj, dk;

    for (di = -reach; di <= reach; di++)
        for (dj = -reach; dj <= reach; dj++)
            for (dk = -reach; dk <= reach; dk++) {
                int a = i + di, b = j + dj, c = k + dk;
                if (di * di + dj * dj + dk * dk > r2)
                    continue;
                if (a < 0 || a >= N || b < 0 || b >= N || c < 0 || c >= N)
                    continue;
                if (m[((size_t)a * N + b) * N + c])
                    return 1;
            }
    return 0;
}

/* scipy gaussian_filter (truncate 4, mode 'reflect') along one axis */
static void GaussianAxis(const double *in, double *out, int N, int axis,
                         const double *w, int radius)
{
    size_t stride = axis == 0 ? (size_t)N * N : axis == 1 ? (size_t)N : 1;
    double *line = Alloc(sizeof(double) * (N + 2 * radius));
    int a, b, t, d;

    for (a = 0; a < N; a++)
        for (b = 0; b < N; b++) {
            size_t base;

            if (axis == 0)
                base = (size_t)a * N + b;
            else if (axis == 1)
                base = (size_t)a * N * N + b;
            else
                base = ((size_t)a * N + b) * N;
            for (t = -radius; t < N + radius; t++) {
                int s = t;
                if (s < 0)
                    s = -s - 1;
                if (s >= N)
                    s = 2 * N - s - 1;
                line[t + radius] = in[base + (size_t)s * stride];
            }
            for (t = 0; t < N; t++) {
                const double *x = line + t + radius;
                double acc = x[0] * w[0];
                for (d = radius; d >= 1; d--)
                    acc += (x[-d] + x[d]) * w[d];
                out[base + (size_t)t * stride] = acc;
            }
        }
    free(line);
}

static double *Gaussian(const uint8_t *occ, int N, double sigma)
{
    size_t total = (size_t)N * N * N, idx;
    int radius = (int)(4.0 * sigma + 0.5), x;
    double phi[64], w[33], sum;
    double *a = Alloc(total * sizeof(double)), *b = Alloc(total * sizeof(double));

    for (x = -radius; x <= radius; x++)
        phi[x + radius] = exp(-0.5 / (sigma * sigma) * (double)(x * x));
    sum = PairwiseSum(phi, (size_t)(2 * radius + 1));
    for (x = 0; x <= radius; x++)
        w[x] = phi[x + radius] / sum;
    for (idx = 0; idx < total; idx++)
        a[idx] = occ[idx] ? 1.0 : 0.0;
    GaussianAxis(a, b, N, 0, w, radius);
    GaussianAxis(b, a, N, 1, w, radius);
    GaussianAxis(a, b, N, 2, w, radius);
    free(a);
    return b;
}

typedef struct {
    int count;
    double *pts;              /* count x 3 */
    double *nrm;              /* count x 3, unit outward */
} Cloud;

/* surface points of occ in scan order, normals from the gradient of the
 * smoothed occupancy (np.gradient: central inside, one-sided at the edges) */
static void SurfaceCloud(const uint8_t *occ, int N, double sigma, Cloud *cloud)
{
    double *g = Gaussian(occ, N, sigma);
    int i, j, k, n = 0;
    size_t NN = (size_t)N * N;

    for (i = 0; i < N; i++)
        for (j = 0; j < N; j++)
            for (k = 0; k < N; k++)
                n += IsSurface(occ, N, i, j, k);
    cloud->count = n;
    cloud->pts = Alloc(sizeof(double) * 3 * (n ? n : 1));
    cloud->nrm = Alloc(sizeof(double) * 3 * (n ? n : 1));
    n = 0;
    for (i = 0; i < N; i++)
        for (j = 0; j < N; j++)
            for (k = 0; k < N; k++) {
                size_t idx = (size_t)i * NN + (size_t)j * N + k;
                int c[3] = {i, j, k};
                size_t step[3] = {NN, (size_t)N, 1};
                double grad[3], norm;
                int axis;

                if (!IsSurface(occ, N, i, j, k))
                    continue;
                for (axis = 0; axis < 3; axis++) {
                    if (c[axis] == 0)
                        grad[axis] = (g[idx + step[axis]] - g[idx]) / 1.0;
                    else if (c[axis] == N - 1)
                        grad[axis] = (g[idx] - g[idx - step[axis]]) / 1.0;
                    else
                        grad[axis] = (g[idx + step[axis]] - g[idx - step[axis]]) / 2.0;
                    grad[axis] = -grad[axis];
                }
                norm = sqrt(grad[0] * grad[0] + grad[1] * grad[1] + grad[2] * grad[2]);
                for (axis = 0; axis < 3; axis++) {
                    cloud->pts[3 * n + axis] = ((double)c[axis] - N / 2.0 + 0.5) * 1.0;
                    cloud->nrm[3 * n + axis] = grad[axis] / (norm + 1e-9);
                }
                n++;
            }
    free(g);
}

/* ---- output ---------------------------------------------------------------- */

static void PutU32(FILE *f, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16),
                    (uint8_t)(v >> 24)};
    fwrite(b, 1, 4, f);
}

static void PutF32(FILE *f, double v)
{
    float x = (float)v;
    uint32_t u;

    memcpy(&u, &x, 4);
    PutU32(f, u);
}

static FILE *OpenOutput(Context *cx, const char *out, const char *base,
                        const char *ext)
{
    char path[4096];
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s%s", out, base, ext);
    f = fopen(path, "wb");
    if (!f) {
        fprintf(cx->log, "ship3d: cannot write %s\n", path);
        cx->failed = 1;
    }
    return f;
}

static void WritePly(Context *cx, const char *out, const char *base,
                     const Cloud *cloud, const uint8_t *col,
                     const uint8_t *nobs, const char *units)
{
    FILE *f = OpenOutput(cx, out, base, ".ply");
    int i, a;

    if (!f)
        return;
    fprintf(f, "ply\nformat binary_little_endian 1.0\n"
               "comment ship frame of the WC1 engine: nose = -z, up = +y, units = %s\n"
               "comment colours are unlit albedo (delit fusion); views = number of "
               "sprites that saw the point (0 = grey fill)\n"
               "element vertex %d\nproperty float x\nproperty float y\nproperty float z\n"
               "property float nx\nproperty float ny\nproperty float nz\n"
               "property uchar red\nproperty uchar green\nproperty uchar blue\n"
               "property uchar views\nend_header\n", units, cloud->count);
    for (i = 0; i < cloud->count; i++) {
        for (a = 0; a < 3; a++)
            PutF32(f, cloud->pts[3 * i + a]);
        for (a = 0; a < 3; a++)
            PutF32(f, cloud->nrm[3 * i + a]);
        fwrite(col + 3 * i, 1, 3, f);
        fwrite(nobs + i, 1, 1, f);
    }
    if (fclose(f) != 0)
        cx->failed = 1;
}

/* ---- ships: views and camera ------------------------------------------------ */

#define SPR 200                /* ship sprite raster size */
#define GRID 160               /* voxel grid, 1 voxel = 1 horizontal sprite pixel */
#define EXTENT 80.0

/* the engine's view tables: sprite per view (view sets 0 and 2) and the
 * left/right mirror flag (the same for every set) */
static const uint8_t kSpriteIndex[2][62] = {
    {0, 1, 2, 3, 4, 5, 6, 7, 6, 5, 4, 3, 2, 14, 13, 12, 11, 10, 9, 8, 9, 10,
     11, 12, 13, 15, 16, 17, 18, 19, 20, 21, 20, 19, 18, 17, 16, 28, 27, 26,
     25, 24, 23, 22, 23, 24, 25, 26, 27, 29, 30, 31, 32, 33, 34, 35, 34, 33,
     32, 31, 30, 36},
    {0, 1, 2, 3, 1, 3, 2, 1, 2, 3, 1, 3, 2, 4, 5, 6, 4, 6, 5, 4, 5, 6, 4, 6,
     5, 7, 8, 9, 7, 9, 8, 7, 8, 9, 7, 9, 8, 10, 11, 12, 10, 12, 11, 10, 11,
     12, 10, 12, 11, 13, 14, 15, 13, 15, 14, 13, 14, 15, 13, 15, 14, 16},
};
static const int kSin[12] = {0, 128, 221, 256, 221, 128, 0, -128, -221, -256, -221, -128};

static int FixedMul(int a, int b)
{
    int p = a * b;

    return p >= 0 ? p >> 8 : -((-p) >> 8);
}

static int Mirrored(int i)
{
    return i > 0 && i < 61 && (i - 1) % 12 >= 7;
}

/* the engine's screen axes per view (8.8 fixed point), right and up */
static void EngineAxes(int i, double *t1, double *t2)
{
    int ring, h, C, S;

    if (i == 0 || i == 61) {
        t1[0] = 1.0; t1[1] = 0.0; t1[2] = 0.0;
        t2[0] = 0.0; t2[1] = 0.0; t2[2] = i == 0 ? -1.0 : 1.0;
        return;
    }
    ring = (i - 1) / 12;
    h = (i - 1) % 12;
    C = kSin[(ring + 4) % 12];
    S = kSin[ring + 1];
    t1[0] = kSin[(h + 3) % 12] / 256.0;
    t1[1] = 0.0;
    t1[2] = kSin[h] / 256.0;
    t2[0] = FixedMul(C, kSin[h]) / 256.0;
    t2[1] = S / 256.0;
    t2[2] = -FixedMul(C, kSin[(h + 3) % 12]) / 256.0;
}

typedef struct {
    double D, EA, EB, asp, dx, dy;
    int fourFold;              /* Star Post: ring sprites reused four-fold */
    double ringAz[5];          /* per-ring azimuth offset of the renders, degrees */
} Camera;

typedef struct {
    double v[3], r[3], u[3];
    int sprite, mirrored;
    uint8_t *img, *mask;       /* SPR x SPR, flipped when mirrored */
} View;

static void CameraFor(const char *name, Camera *cam)
{
    memset(cam, 0, sizeof(*cam));
    cam->D = 250.0; cam->EA = 60.0; cam->EB = 30.0; cam->asp = 1.167;
    cam->dx = 1.0; cam->dy = 2.0;
    if (strncmp(name, "SHIPTYPE.", 9) == 0) {
        cam->D = 125.0; cam->dx = 0.5; cam->dy = 1.0;
    }
    if (strcmp(name, "SHIP.V21") == 0) {
        cam->EA = 75.0; cam->EB = 15.0; cam->fourFold = 1;
        cam->ringAz[1] = 45.0; cam->ringAz[3] = 45.0;
    }
}

static void SetViewImage(View *view, const Raster *sprite, int flip)
{
    int y, x;

    view->img = Alloc(SPR * SPR);
    view->mask = Alloc(SPR * SPR);
    for (y = 0; y < SPR; y++)
        for (x = 0; x < SPR; x++) {
            int sx = flip ? SPR - 1 - x : x;
            view->img[y * SPR + x] = sprite->img[y * SPR + sx];
            view->mask[y * SPR + x] = sprite->mask[y * SPR + sx];
        }
}

static void BuildViews(const Camera *cam, int vset, const Raster *sprites,
                       View *views)
{
    const double E[5] = {cam->EA, cam->EB, 0.0, cam->EB, cam->EA};
    int i, a;

    for (i = 0; i < 62; i++) {
        View *w = &views[i];
        double t1[3], t2[3], r[3], u[3], v[3];
        int sprite = kSpriteIndex[vset == 2][i], mir = Mirrored(i);

        EngineAxes(i, t1, t2);
        memcpy(r, t1, sizeof(r));
        memcpy(u, t2, sizeof(u));
        Cross3(r, u, v);
        for (a = 0; a < 3; a++)
            v[a] = -v[a];
        if (i == 0 || i == 61) {
            double r0[3], u0[3];
            memcpy(r0, r, sizeof(r0));
            memcpy(u0, u, sizeof(u0));
            for (a = 0; a < 3; a++) {
                if (i == 61) {          /* pole_rot +1: (r, u) = (u, -r) */
                    r[a] = u0[a]; u[a] = -r0[a];
                } else {                /* pole_rot -1: (r, u) = (-u, r) */
                    r[a] = -u0[a]; u[a] = r0[a];
                }
            }
            Cross3(r, u, v);
            for (a = 0; a < 3; a++)
                v[a] = -v[a];
        } else {
            int ring = (i - 1) / 12;
            double el = asin(v[1] < -1.0 ? -1.0 : v[1] > 1.0 ? 1.0 : v[1]);
            double az = atan2(v[0], v[2]);
            double e = fabs(el) > 1e-6 ? (el > 0 ? 1.0 : -1.0) * (E[ring] * (M_PI / 180.0)) : 0.0;
            double norm, up;

            v[0] = cos(e) * sin(az);
            v[1] = sin(e);
            v[2] = cos(e) * cos(az);
            up = v[1];
            u[0] = 0.0 - up * v[0];
            u[1] = 1.0 - up * v[1];
            u[2] = 0.0 - up * v[2];
            norm = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            for (a = 0; a < 3; a++)
                u[a] /= norm;
            Cross3(u, v, r);
            if (Dot3(r, t1) < 0)
                for (a = 0; a < 3; a++)
                    r[a] = -r[a];
        }
        memcpy(w->v, v, sizeof(v));
        memcpy(w->r, r, sizeof(r));
        memcpy(w->u, u, sizeof(u));
        w->sprite = sprite;
        w->mirrored = mir;
        if (cam->fourFold && i > 0 && i < 61) {
            int ring = (i - 1) / 12, h = (i - 1) % 12;
            w->sprite = 1 + ring * 3 + h % 3;
            w->mirrored = 0;
        }
        SetViewImage(w, &sprites[w->sprite], w->mirrored && !(cam->fourFold && i > 0 && i < 61));
        if (i > 0 && i < 61 && cam->ringAz[(i - 1) / 12] != 0.0) {
            double t = cam->ringAz[(i - 1) / 12] * (M_PI / 180.0);
            double c = cos(t), s = sin(t);
            double *vec[3] = {w->v, w->r, w->u};
            int n;
            for (n = 0; n < 3; n++) {
                double x = vec[n][0], y = vec[n][1], z = vec[n][2];
                vec[n][0] = c * x + 0.0 * y + s * z;
                vec[n][1] = 0.0 * x + 1.0 * y + 0.0 * z;
                vec[n][2] = -s * x + 0.0 * y + c * z;
            }
        }
    }
}

/* pixel position of a ship-frame point in a view (pixel i covers [i, i+1)) */
static void ProjectShip(const Camera *cam, const View *w, const double *P,
                        double *px, double *py, double *depth)
{
    double d = Dot3(P, w->v);
    double s = 1.0 / (1.0 - d / cam->D);
    double dx = w->mirrored ? -cam->dx : cam->dx;

    *px = (SPR / 2.0 + dx) + s * Dot3(P, w->r);
    *py = (SPR / 2.0 + cam->dy) - s * Dot3(P, w->u) / cam->asp;
    *depth = d;
}

/* ---- ships: hull ----------------------------------------------------------- */

static uint8_t *CarveShip(const Camera *cam, const View *views)
{
    size_t total = (size_t)GRID * GRID * GRID;
    int16_t *rej = Alloc(total * sizeof(int16_t));
    uint8_t *dm = Alloc(SPR * SPR);
    uint8_t *plain = Alloc(total), *vote = Alloc(total), *extra, *far, *big, *keep;
    int32_t *label;
    size_t *sizes, idx;
    int wi, i, j, k, components, anyBig = 0;

    for (wi = 0; wi < 62; wi++) {
        const View *w = &views[wi];
        int x, y, ox, oy;

        for (y = 0; y < SPR; y++)            /* silhouette dilated by 1 px */
            for (x = 0; x < SPR; x++) {
                uint8_t on = 0;
                for (oy = -1; oy <= 1 && !on; oy++)
                    for (ox = -1; ox <= 1 && !on; ox++) {
                        int a = x + ox, b = y + oy;
                        if (a >= 0 && a < SPR && b >= 0 && b < SPR && w->mask[b * SPR + a])
                            on = 1;
                    }
                dm[y * SPR + x] = on;
            }
        for (i = 0; i < GRID; i++)
            for (j = 0; j < GRID; j++)
                for (k = 0; k < GRID; k++) {
                    double P[3] = {(i - GRID / 2.0 + 0.5) * (2 * EXTENT / GRID),
                                   (j - GRID / 2.0 + 0.5) * (2 * EXTENT / GRID),
                                   (k - GRID / 2.0 + 0.5) * (2 * EXTENT / GRID)};
                    double px, py, depth;
                    int xi, yi;

                    ProjectShip(cam, w, P, &px, &py, &depth);
                    xi = (int)floor(px);
                    yi = (int)floor(py);
                    idx = ((size_t)i * GRID + j) * GRID + k;
                    if (!(xi >= 0 && xi < SPR && yi >= 0 && yi < SPR && dm[yi * SPR + xi]))
                        rej[idx]++;
                }
    }
    free(dm);

    /* hybrid carve: the plain carve plus those additions of the voting carve
     * (up to 2 rejecting views) that form protrusions: at least 3 voxels
     * beyond the plain hull, in pieces of 15 or more (26-connected), with
     * everything within 3.5 voxels of them */
    for (idx = 0; idx < total; idx++) {
        plain[idx] = rej[idx] <= 0;
        vote[idx] = rej[idx] <= 2;
    }
    free(rej);
    CloseCross(plain, GRID);
    CloseCross(vote, GRID);
    extra = Alloc(total);
    far = Alloc(total);
    for (idx = 0; idx < total; idx++)
        extra[idx] = vote[idx] && !plain[idx];
    free(vote);
    for (i = 0; i < GRID; i++)
        for (j = 0; j < GRID; j++)
            for (k = 0; k < GRID; k++) {
                idx = ((size_t)i * GRID + j) * GRID + k;
                far[idx] = extra[idx] && !Near(plain, GRID, i, j, k, 8);
            }
    label = Alloc(total * sizeof(int32_t));
    components = LabelComponents(far, GRID, 1, label, &sizes);
    big = Alloc(total);
    for (idx = 0; idx < total; idx++)
        if (label[idx] && sizes[label[idx]] >= 15) {
            big[idx] = 1;
            anyBig = 1;
        }
    free(label);
    free(sizes);
    free(far);
    keep = plain;
    if (components && anyBig)
        for (i = 0; i < GRID; i++)
            for (j = 0; j < GRID; j++)
                for (k = 0; k < GRID; k++) {
                    idx = ((size_t)i * GRID + j) * GRID + k;
                    if (extra[idx] && !keep[idx] && Near(big, GRID, i, j, k, 12))
                        keep[idx] = 1;
                }
    free(big);
    free(extra);
    CloseCross(keep, GRID);
    return keep;
}

/* ---- ships: colour ------------------------------------------------------------ */

typedef struct {
    int count;
    int *k;                    /* point */
    int *p;                    /* palette index */
    double *nv, *w;            /* n.l and its weight (n.l)^2 */
} Observations;

static void ObserveShip(const Camera *cam, const View *views, const Cloud *cloud,
                        Observations *ob)
{
    int n = cloud->count, cap = n * 8 + 1024, wi, i;
    int *xs = Alloc(sizeof(int) * n), *ys = Alloc(sizeof(int) * n);
    unsigned char *ok = Alloc(n);
    double *depth = Alloc(sizeof(double) * n);
    double *zb = Alloc(sizeof(double) * SPR * SPR);
    int *tk = Alloc(sizeof(int) * cap), *tp = Alloc(sizeof(int) * cap);
    double *tnv = Alloc(sizeof(double) * cap);
    int *start, *order, total = 0;

    for (wi = 0; wi < 62; wi++) {
        const View *w = &views[wi];

        for (i = 0; i < SPR * SPR; i++)
            zb[i] = -1e9;
        for (i = 0; i < n; i++) {
            double px, py;
            ProjectShip(cam, w, cloud->pts + 3 * i, &px, &py, &depth[i]);
            xs[i] = (int)floor(px);
            ys[i] = (int)floor(py);
            ok[i] = xs[i] >= 0 && xs[i] < SPR && ys[i] >= 0 && ys[i] < SPR;
            if (ok[i] && depth[i] > zb[ys[i] * SPR + xs[i]])
                zb[ys[i] * SPR + xs[i]] = depth[i];
        }
        for (i = 0; i < n; i++) {
            const double *P = cloud->pts + 3 * i, *N = cloud->nrm + 3 * i;
            double L[3], norm, nv;
            int at, a;

            if (!ok[i])
                continue;
            for (a = 0; a < 3; a++)
                L[a] = cam->D * w->v[a] - P[a];
            norm = sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
            for (a = 0; a < 3; a++)
                L[a] /= norm;
            nv = N[0] * L[0] + N[1] * L[1] + N[2] * L[2];
            at = ys[i] * SPR + xs[i];
            if (!(depth[i] >= zb[at] - 1.0 * 1.5 && w->mask[at] && nv > 0.3 &&
                  w->img[at] != 0))
                continue;
            if (total == cap) {
                cap *= 2;
                tk = realloc(tk, sizeof(int) * cap);
                tp = realloc(tp, sizeof(int) * cap);
                tnv = realloc(tnv, sizeof(double) * cap);
                if (!tk || !tp || !tnv)
                    exit(1);
            }
            tk[total] = i;
            tp[total] = w->img[at];
            tnv[total] = nv;
            total++;
        }
    }
    /* stable sort by point: counting sort keeps the view order per point */
    start = Alloc(sizeof(int) * (n + 1));
    order = Alloc(sizeof(int) * (total ? total : 1));
    for (i = 0; i < total; i++)
        start[tk[i] + 1]++;
    for (i = 0; i < n; i++)
        start[i + 1] += start[i];
    for (i = 0; i < total; i++)
        order[start[tk[i]]++] = i;
    ob->count = total;
    ob->k = Alloc(sizeof(int) * (total ? total : 1));
    ob->p = Alloc(sizeof(int) * (total ? total : 1));
    ob->nv = Alloc(sizeof(double) * (total ? total : 1));
    ob->w = Alloc(sizeof(double) * (total ? total : 1));
    for (i = 0; i < total; i++) {
        int o = order[i];
        ob->k[i] = tk[o];
        ob->p[i] = tp[o];
        ob->nv[i] = tnv[o];
        ob->w[i] = tnv[o] * tnv[o];
    }
    free(start); free(order); free(tk); free(tp); free(tnv);
    free(xs); free(ys); free(ok); free(depth); free(zb);
}

/* nearest palette entry among used[] to rgb (squared distance, first wins) */
static int NearestUsed(const double *rgb, const int *used, int nused,
                       const int pal[256][3])
{
    int best = used[0], j;
    double bestD = -1.0;

    for (j = 0; j < nused; j++) {
        double d0 = rgb[0] - pal[used[j]][0], d1 = rgb[1] - pal[used[j]][1],
               d2 = rgb[2] - pal[used[j]][2];
        double d = d0 * d0 + d1 * d1 + d2 * d2;
        if (bestD < 0 || d < bestD) {
            bestD = d;
            best = used[j];
        }
    }
    return best;
}

/* robust least-squares RGB albedo per point for one kappa; returns the
 * weighted mean residual */
static double FitAlbedo(const Observations *ob, int npts, const int pal[256][3],
                        const double *s, double *A, double *scratch)
{
    double *ww = scratch, *r = scratch + ob->count, *num = scratch + 2 * ob->count;
    double *den = num + 3 * (size_t)npts;
    int iter, i, c;

    for (i = 0; i < ob->count; i++)
        ww[i] = ob->w[i];
    for (iter = 0; iter < 3; iter++) {
        memset(num, 0, sizeof(double) * 3 * npts);
        memset(den, 0, sizeof(double) * npts);
        for (c = 0; c < 3; c++)
            for (i = 0; i < ob->count; i++)
                num[3 * ob->k[i] + c] += ww[i] * s[i] * pal[ob->p[i]][c];
        for (i = 0; i < ob->count; i++)
            den[ob->k[i]] += ww[i] * s[i] * s[i];
        for (i = 0; i < npts; i++)
            for (c = 0; c < 3; c++)
                A[3 * i + c] = num[3 * i + c] / (den[i] > 1e-9 ? den[i] : 1e-9);
        for (i = 0; i < ob->count; i++) {
            const double *a = A + 3 * ob->k[i];
            double e0 = fabs(a[0] * s[i] - pal[ob->p[i]][0]);
            double e1 = fabs(a[1] * s[i] - pal[ob->p[i]][1]);
            double e2 = fabs(a[2] * s[i] - pal[ob->p[i]][2]);
            double q = r[i] = (e0 + e1 + e2) / 3.0;
            ww[i] = ob->w[i] / (q / 20.0 > 1.0 ? q / 20.0 : 1.0);
        }
    }
    for (i = 0; i < ob->count; i++)
        r[i] *= ob->w[i];
    return PairwiseSum(r, ob->count) / PairwiseSum(ob->w, ob->count);
}

/* nearest entry to albedo * s for each non-decreasing s: the lower envelope
 * of the lines |P|^2 - 2 s (A.P), as bin/ship3dLight.py walks it */
static void NearestAlongRay(const double *albedo, const double *scales, int nscales,
                            const double (*entries)[3], const double *norms, int n,
                            int *out)
{
    double *dots = Alloc(sizeof(double) * n);
    double s = scales[0], bestV = 0;
    int best = 0, j, at = 0;

    for (j = 0; j < n; j++)
        dots[j] = albedo[0] * entries[j][0] + albedo[1] * entries[j][1] +
                  albedo[2] * entries[j][2];
    for (j = 0; j < n; j++) {
        double v = norms[j] - 2.0 * s * dots[j];
        if (j == 0 || v < bestV) {
            bestV = v;
            best = j;
        }
    }
    for (;;) {
        int haveSwitch = 0, next = best;
        double sw = 0;

        for (j = 0; j < n; j++) {
            double delta = dots[j] - dots[best], cross;
            if (delta <= 0.0)
                continue;
            cross = (norms[j] - norms[best]) / (2.0 * delta);
            if (!haveSwitch || cross < sw || (cross == sw && j < next)) {
                haveSwitch = 1;
                sw = cross;
                next = j;
            }
        }
        while (at < nscales && (!haveSwitch || scales[at] <= sw))
            out[at++] = best;
        if (at == nscales)
            break;
        best = next;
    }
    free(dots);
}

static int NearestAny(const int pal[256][3], const uint8_t *rgb)
{
    int best = 1, i;
    long bestD = -1;

    for (i = 1; i < 255; i++) {
        long d0 = pal[i][0] - rgb[0], d1 = pal[i][1] - rgb[1], d2 = pal[i][2] - rgb[2];
        long d = d0 * d0 + d1 * d1 + d2 * d2;
        if (bestD < 0 || d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

static int BuildShip(Context *cx, const char *gamedat, const char *out,
                     const char *name, const int pal[256][3])
{
    Raster sprites[64];
    View views[62];
    Camera cam;
    Cloud cloud;
    Observations ob;
    uint8_t *keep, *col, *nobs;
    int nsprites, vset = strcmp(name, "SHIP.V21") == 0 ? 2 : 0, i, c, wi;
    int used[256], nused = 0, unseen = 0, wrong = 0;
    long cnt[256] = {0};
    double *s, *A, *bestA, *scratch, kappa = 0, ref, bestRes = 0;
    float kappa32, ref32;
    char base[32];
    FILE *f;

    nsprites = LoadShipSprites(cx, gamedat, name, sprites, 64);
    if (nsprites < (vset == 2 ? 17 : 37)) {
        if (!cx->failed)
            fprintf(cx->log, "ship3d: %s has %d sprites, too few\n", name, nsprites);
        FreeRasters(sprites, nsprites);
        return -1;
    }
    CameraFor(name, &cam);
    BuildViews(&cam, vset, sprites, views);
    keep = CarveShip(&cam, views);
    SurfaceCloud(keep, GRID, 2.0, &cloud);
    free(keep);
    ObserveShip(&cam, views, &cloud, &ob);

    /* palette entries the sprites use (at least 3 pixels over the 62 views) */
    for (wi = 0; wi < 62; wi++)
        for (i = 0; i < SPR * SPR; i++)
            if (views[wi].mask[i] && views[wi].img[i] != 0)
                cnt[views[wi].img[i]]++;
    for (i = 0; i < 256; i++)
        if (cnt[i] >= 3)
            used[nused++] = i;

    /* kappa: the shading strength, best of 0, 0.1, .., 2 */
    s = Alloc(sizeof(double) * (ob.count + 1));
    A = Alloc(sizeof(double) * 3 * (cloud.count + 1));
    bestA = Alloc(sizeof(double) * 3 * (cloud.count + 1));
    scratch = Alloc(sizeof(double) * (2 * (size_t)ob.count + 4 * (size_t)cloud.count + 4));
    for (i = 0; i < ob.count; i++)
        s[i] = ob.nv[i] * ob.w[i];
    ref = PairwiseSum(s, ob.count) / PairwiseSum(ob.w, ob.count);
    for (c = 0; c <= 20 && ob.count; c++) {
        double kap = c == 20 ? 2.0 : c * 0.1 + 0.0, res;
        for (i = 0; i < ob.count; i++) {
            double v = 1 + kap * (ob.nv[i] - ref);
            s[i] = v > 0.05 ? v : 0.05;
        }
        res = FitAlbedo(&ob, cloud.count, pal, s, A, scratch);
        if (c == 0 || res < bestRes) {
            bestRes = res;
            kappa = kap;
            memcpy(bestA, A, sizeof(double) * 3 * cloud.count);
        }
    }
    free(scratch);

    col = Alloc(3 * (size_t)cloud.count + 1);
    nobs = Alloc((size_t)cloud.count + 1);
    for (i = 0; i < ob.count; i++)
        nobs[ob.k[i]]++;
    for (i = 0; i < cloud.count; i++) {
        if (nobs[i]) {
            int e = NearestUsed(bestA + 3 * i, used, nused, pal);
            for (c = 0; c < 3; c++)
                col[3 * i + c] = (uint8_t)pal[e][c];
        } else {
            col[3 * i] = col[3 * i + 1] = col[3 * i + 2] = 128;
            unseen++;
        }
    }

    for (i = 0; name[i] && i < 31; i++)
        base[i] = name[i] == '.' ? '_' : name[i];
    base[i] = 0;
    WritePly(cx, out, base, &cloud, col, nobs,
             "horizontal sprite pixels at the orbit centre (perspective camera, ship3d/camera.py)");

    /* .light, version 3: palette index per point at STEPS values of n.L,
     * then the RGB albedo (red < 0 where no sprite saw the point) */
    kappa32 = (float)kappa;
    ref32 = (float)ref;
    f = OpenOutput(cx, out, base, ".light");
    if (f) {
        double scales[SHADE_STEPS], one = 1.0, (*entries)[3], *norms;
        int shade[SHADE_STEPS], unlit;
        uint8_t row[SHADE_STEPS];

        entries = Alloc(sizeof(*entries) * (nused + 1));
        norms = Alloc(sizeof(double) * (nused + 1));
        for (i = 0; i < nused; i++) {
            for (c = 0; c < 3; c++)
                entries[i][c] = pal[used[i]][c];
            norms[i] = entries[i][0] * entries[i][0] + entries[i][1] * entries[i][1] +
                       entries[i][2] * entries[i][2];
        }
        for (i = 0; i < SHADE_STEPS; i++) {
            double v = 1.0 + (double)kappa32 * (i / (SHADE_STEPS - 1.0) - (double)ref32);
            scales[i] = v > 0.05 ? v : 0.05;
        }
        fwrite("S3DL", 1, 4, f);
        PutU32(f, 3);
        PutU32(f, (uint32_t)cloud.count);
        PutU32(f, SHADE_STEPS);
        PutF32(f, kappa32);
        PutF32(f, ref32);
        for (i = 0; i < cloud.count; i++) {
            if (!nobs[i]) {
                memset(row, NearestAny(pal, col + 3 * i), SHADE_STEPS);
            } else {
                double a32[3];
                for (c = 0; c < 3; c++)
                    a32[c] = (float)bestA[3 * i + c];
                NearestAlongRay(a32, scales, SHADE_STEPS, (const double (*)[3])entries,
                                norms, nused, shade);
                for (c = 0; c < SHADE_STEPS; c++)
                    row[c] = (uint8_t)used[shade[c]];
                NearestAlongRay(a32, &one, 1, (const double (*)[3])entries, norms,
                                nused, &unlit);
                unlit = used[unlit];
                if (pal[unlit][0] != col[3 * i] || pal[unlit][1] != col[3 * i + 1] ||
                    pal[unlit][2] != col[3 * i + 2])
                    wrong++;
            }
            fwrite(row, 1, SHADE_STEPS, f);
        }
        for (i = 0; i < cloud.count; i++)
            for (c = 0; c < 3; c++)
                PutF32(f, nobs[i] ? bestA[3 * i + c] : -1.0);
        if (fclose(f) != 0)
            cx->failed = 1;
        free(entries);
        free(norms);
    }
    fprintf(cx->log, "%s: %d points, %d never seen, kappa %.1f, %d unlit colours off\n",
            name, cloud.count, unseen, kappa, wrong);

    free(s); free(A); free(bestA); free(col); free(nobs);
    free(ob.k); free(ob.p); free(ob.nv); free(ob.w);
    free(cloud.pts); free(cloud.nrm);
    for (wi = 0; wi < 62; wi++) {
        free(views[wi].img);
        free(views[wi].mask);
    }
    FreeRasters(sprites, nsprites);
    return cx->failed ? -1 : 0;
}

/* ---- rocks ------------------------------------------------------------------ */

#define ROCK 96                /* rock sprite raster size */
#define ROCK_ASPECT 1.167

static const int kRockGroups[2] = {16, 17};
/* fitted spin axes in the camera frame of frame 0 (x right, y up, z towards
 * the camera); frame k = rotation by k * 360/N degrees about the axis */
static const double kRockAxes[2][3] = {
    {0.0803, -0.6554, 0.7510},
    {0.0530, 0.9490, -0.3107},
};

static void Rotation(const double *axis, double t, double R[3][3])
{
    double n = sqrt(Dot3(axis, axis)), a[3], K[3][3], M[3][3], KK[3][3],
           st = sin(t), ct = 1 - cos(t);
    int i, j;

    /* R = (I + sin t K) + ((1 - cos t) K) K, in the prototype's order */

    for (i = 0; i < 3; i++)
        a[i] = axis[i] / n;
    K[0][0] = 0; K[0][1] = -a[2]; K[0][2] = a[1];
    K[1][0] = a[2]; K[1][1] = 0; K[1][2] = -a[0];
    K[2][0] = -a[1]; K[2][1] = a[0]; K[2][2] = 0;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            M[i][j] = ct * K[i][j];
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            KK[i][j] = M[i][0] * K[0][j] + M[i][1] * K[1][j] + M[i][2] * K[2][j];
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            R[i][j] = ((i == j ? 1.0 : 0.0) + st * K[i][j]) + KK[i][j];
}

static void RotatePoint(double R[3][3], const double *P, double *Q)
{
    int i;

    for (i = 0; i < 3; i++)
        Q[i] = P[0] * R[i][0] + P[1] * R[i][1] + P[2] * R[i][2];
}

static int BuildRock(Context *cx, const char *gamedat, const char *out, int which,
                     const int pal[256][3])
{
    SpriteSpan spans[64];
    Raster frames[64];
    double (*R)[3][3];
    size_t len, top0, total, idx;
    uint8_t *d = ReadGameFile(cx, gamedat, "OBJECTS.VGA", &len), *occ, *col, *nobs;
    int group = kRockGroups[which], nframes, f, i, j, k, ext = 0, N, c, unseen = 0;
    int32_t *label;
    size_t *sizes;
    Cloud cloud;
    double lumOf[256], *obsLum, *obsNc, bestL[3] = {0, 0, 1}, a = 0, b = 0, bestR = -1;
    int *obsK, nobsTotal = 0, cap, *start, *order;
    double *albedo, theta;
    char base[16];
    FILE *lf;

    if (!d)
        return -1;
    /* top-level table: dword size, then 3-byte offsets with a type byte */
    top0 = len >= 8 ? U32(d + 4) & 0xffffff : 0;
    if ((size_t)(4 + 4 * group) + 4 > top0 || top0 > len) {
        fprintf(cx->log, "ship3d: OBJECTS.VGA has no group %d\n", group);
        free(d);
        return -1;
    }
    nframes = GroupSpans(d, len, U32(d + 4 + 4 * group) & 0xffffff, spans, 64);
    for (f = 0; f < nframes; f++) {
        /* the sprite body starts at the span's start + 8 */
        DecodeSprite(d, len, spans[f], ROCK, &frames[f]);
        for (k = 0; k < 4; k++)
            if (abs(frames[f].ext[k]) > ext)
                ext = abs(frames[f].ext[k]);
    }
    free(d);
    if (nframes < 2) {
        fprintf(cx->log, "ship3d: OBJECTS.VGA group %d has no frames\n", group);
        FreeRasters(frames, nframes);
        return -1;
    }
    ext += 4;
    N = 2 * ext;
    total = (size_t)N * N * N;
    theta = 2 * M_PI / nframes;
    R = Alloc(sizeof(*R) * nframes);
    for (f = 0; f < nframes; f++)
        Rotation(kRockAxes[which], f * theta, R[f]);

    /* carve: inside every frame's silhouette */
    occ = Alloc(total);
    for (i = 0; i < N; i++)
        for (j = 0; j < N; j++)
            for (k = 0; k < N; k++) {
                double P[3] = {(i - N / 2.0 + 0.5) * (2.0 * ext / N),
                               (j - N / 2.0 + 0.5) * (2.0 * ext / N),
                               (k - N / 2.0 + 0.5) * (2.0 * ext / N)}, Q[3];
                int in = 1;
                for (f = 0; f < nframes && in; f++) {
                    int xi, yi;
                    RotatePoint(R[f], P, Q);
                    xi = (int)floor(ROCK / 2.0 + 1.0 * Q[0]);
                    yi = (int)floor(ROCK / 2.0 - 1.0 * Q[1] / ROCK_ASPECT);
                    in = xi >= 0 && xi < ROCK && yi >= 0 && yi < ROCK &&
                         frames[f].mask[yi * ROCK + xi];
                }
                occ[((size_t)i * N + j) * N + k] = (uint8_t)in;
            }
    CloseCross(occ, N);
    label = Alloc(total * sizeof(int32_t));
    c = LabelComponents(occ, N, 0, label, &sizes);
    if (c > 1) {                       /* keep the largest piece */
        int bestLabel = 1;
        for (i = 2; i <= c; i++)
            if (sizes[i] > sizes[bestLabel])
                bestLabel = i;
        for (idx = 0; idx < total; idx++)
            occ[idx] = label[idx] == bestLabel;
    }
    free(label);
    free(sizes);
    SurfaceCloud(occ, N, 1.5, &cloud);
    free(occ);

    /* observations: luminance of the art at every visible (point, frame) */
    for (i = 0; i < 256; i++)
        lumOf[i] = ((double)pal[i][0] + pal[i][1] + pal[i][2]) / 3.0;
    cap = cloud.count * 4 + 1024;
    obsK = Alloc(sizeof(int) * cap);
    obsLum = Alloc(sizeof(double) * cap);
    obsNc = Alloc(sizeof(double) * 3 * cap);
    {
        double *depth = Alloc(sizeof(double) * (cloud.count + 1));
        int *xs = Alloc(sizeof(int) * (cloud.count + 1)), *ys = Alloc(sizeof(int) * (cloud.count + 1));
        double zb[ROCK * ROCK];

        for (f = 0; f < nframes; f++) {
            for (i = 0; i < ROCK * ROCK; i++)
                zb[i] = -1e9;
            for (i = 0; i < cloud.count; i++) {
                double Q[3];
                RotatePoint(R[f], cloud.pts + 3 * i, Q);
                xs[i] = (int)floor(ROCK / 2.0 + 1.0 * Q[0]);
                ys[i] = (int)floor(ROCK / 2.0 - 1.0 * Q[1] / ROCK_ASPECT);
                xs[i] = xs[i] < 0 ? 0 : xs[i] > ROCK - 1 ? ROCK - 1 : xs[i];
                ys[i] = ys[i] < 0 ? 0 : ys[i] > ROCK - 1 ? ROCK - 1 : ys[i];
                depth[i] = Q[2];
                if (Q[2] > zb[ys[i] * ROCK + xs[i]])
                    zb[ys[i] * ROCK + xs[i]] = Q[2];
            }
            for (i = 0; i < cloud.count; i++) {
                double nc[3];
                int at = ys[i] * ROCK + xs[i];
                RotatePoint(R[f], cloud.nrm + 3 * i, nc);
                if (!(depth[i] >= zb[at] - 1.0 * 1.5 && frames[f].mask[at] && nc[2] > 0.2))
                    continue;
                if (nobsTotal == cap) {
                    cap *= 2;
                    obsK = realloc(obsK, sizeof(int) * cap);
                    obsLum = realloc(obsLum, sizeof(double) * cap);
                    obsNc = realloc(obsNc, sizeof(double) * 3 * cap);
                    if (!obsK || !obsLum || !obsNc)
                        exit(1);
                }
                obsK[nobsTotal] = i;
                obsLum[nobsTotal] = lumOf[frames[f].img[at]];
                memcpy(obsNc + 3 * nobsTotal, nc, sizeof(nc));
                nobsTotal++;
            }
        }
        free(depth); free(xs); free(ys);
    }

    /* light: lum ~ a + b max(0, n.L), L from 4000 directions on a spiral */
    {
        double *sv = Alloc(sizeof(double) * (nobsTotal + 1));
        double *res = Alloc(sizeof(double) * (nobsTotal + 1));
        int t;

        for (t = 0; t < 4000 && nobsTotal >= 2; t++) {
            double h = t + 0.5, phi = acos(1 - 2 * h / 4000), th = M_PI * (1 + sqrt(5.0)) * h;
            double L[3] = {cos(th) * sin(phi), sin(th) * sin(phi), cos(phi)};
            double S = 0, SS = 0, Sl = 0, Ssl = 0, den, bb, aa, r;
            for (i = 0; i < nobsTotal; i++) {
                double v = Dot3(obsNc + 3 * i, L);
                sv[i] = v > 0 ? v : 0;
                S += sv[i]; SS += sv[i] * sv[i]; Sl += obsLum[i]; Ssl += sv[i] * obsLum[i];
            }
            den = nobsTotal * SS - S * S;
            bb = den != 0 ? (nobsTotal * Ssl - S * Sl) / den : 0;
            aa = (Sl - bb * S) / nobsTotal;
            for (i = 0; i < nobsTotal; i++) {
                double e = aa * 1.0 + sv[i] * bb - obsLum[i];
                res[i] = e * e;
            }
            r = sqrt(PairwiseSum(res, nobsTotal) / nobsTotal);
            if (bestR < 0 || r < bestR) {
                bestR = r; a = aa; b = bb;
                memcpy(bestL, L, sizeof(L));
            }
        }
        free(sv);
        free(res);
    }

    /* albedo = median of observed / predicted shade per point */
    albedo = Alloc(sizeof(double) * (cloud.count + 1));
    nobs = Alloc((size_t)cloud.count + 1);
    col = Alloc(3 * (size_t)cloud.count + 1);
    start = Alloc(sizeof(int) * (cloud.count + 2));
    order = Alloc(sizeof(double) * (nobsTotal + 1));
    for (i = 0; i < nobsTotal; i++)
        start[obsK[i] + 1]++;
    for (i = 0; i < cloud.count; i++)
        start[i + 1] += start[i];
    {
        int *fill = Alloc(sizeof(int) * (cloud.count + 1));
        double *ratio = (double *)order;
        for (i = 0; i < nobsTotal; i++) {
            double v = Dot3(obsNc + 3 * i, bestL), shade = a + b * (v > 0 ? v : 0);
            int at = obsK[i];
            ratio[start[at] + fill[at]++] = obsLum[i] / (shade > 1.0 ? shade : 1.0);
        }
        for (i = 0; i < cloud.count; i++) {
            int n = start[i + 1] - start[i];
            double m = 1.0, base_ = a + 0.5 * b, v;
            if (n) {
                double *r = ratio + start[i];
                qsort(r, (size_t)n, sizeof(double), CompareDoubles);
                m = n & 1 ? r[n / 2] : (r[n / 2 - 1] + r[n / 2]) / 2.0;
            } else {
                unseen++;
            }
            m = m < 0.3 ? 0.3 : m > 1.6 ? 1.6 : m;
            albedo[i] = m;
            nobs[i] = (uint8_t)(n > 255 ? 255 : n);
            v = m * base_;
            v = v < 0 ? 0 : v > 255 ? 255 : v;
            col[3 * i] = col[3 * i + 1] = col[3 * i + 2] = (uint8_t)v;
        }
        free(fill);
    }

    snprintf(base, sizeof(base), "ROCK_%d", group);
    WritePly(cx, out, base, &cloud, col, nobs,
             "horizontal sprite pixels; rock frame = camera frame of OBJECTS.VGA frame 0 "
             "(x right, y up, z towards the camera)");
    /* .light, version 4: fitted grey light, tumble axis and step, albedo */
    lf = OpenOutput(cx, out, base, ".light");
    if (lf) {
        fwrite("S3DL", 1, 4, lf);
        PutU32(lf, 4);
        PutU32(lf, (uint32_t)cloud.count);
        PutU32(lf, SHADE_STEPS);
        PutF32(lf, a);
        PutF32(lf, b);
        for (c = 0; c < 3; c++)
            PutF32(lf, kRockAxes[which][c]);
        PutF32(lf, theta);
        for (i = 0; i < cloud.count; i++)
            PutF32(lf, albedo[i]);
        if (fclose(lf) != 0)
            cx->failed = 1;
    }
    fprintf(cx->log, "OBJECTS.VGA group %d: %d points, %d never seen, light rms %.1f\n",
            group, cloud.count, unseen, bestR);

    free(albedo); free(nobs); free(col); free(start); free(order);
    free(obsK); free(obsLum); free(obsNc); free(R);
    free(cloud.pts); free(cloud.nrm);
    FreeRasters(frames, nframes);
    return cx->failed ? -1 : 0;
}

/* ---- entry ------------------------------------------------------------------ */

int Ship3dBuildModel(const char *gamedat, const char *out, const char *name,
                     FILE *log)
{
    Context cx;
    int pal[256][3];

    cx.log = log;
    cx.failed = 0;
    if (ReadPalette(&cx, gamedat, pal) != 0)
        return -1;
    if (strcmp(name, "OBJECTS.VGA") == 0) {
        if (BuildRock(&cx, gamedat, out, 0, pal) != 0)
            return -1;
        return BuildRock(&cx, gamedat, out, 1, pal);
    }
    if (strncmp(name, "SHIP.V", 6) == 0 || strncmp(name, "SHIPTYPE.V", 10) == 0)
        return BuildShip(&cx, gamedat, out, name, pal);
    fprintf(log, "ship3d: no model is built from %s\n", name);
    return -1;
}
