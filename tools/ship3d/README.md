# wc1-ship3d: point clouds from the Wing Commander 1 ship sprites

Wing Commander 1 draws ships from pre-rendered sprites, not polygons. `wc1-ship3d` rebuilds a coloured point cloud for
each ship by carving the sprites' silhouettes from the engine's own view directions, and two asteroids from their
tumble animations. The SDL port draws them with `--ship3d` and `--rock3d` (see the main README).

It is plain C99 and needs only the C library and libm, so it builds wherever the game does.

## Building the models

    make ship3d

builds `out-modern/wc1-ship3d` (also `make ship3d-tool`) and runs it on `data/full/GAMEDAT`, the Kilrathi Saga tree
that `make run-check` extracts. Set `SHIP3D_GAMEDAT=` for another folder; the DOS release's files are identical. The
models go to `ship3d/` at the top of the checkout, where the game finds them. A full build takes about 20 s.

The tool on its own:

    wc1-ship3d [--gamedat DIR] [--out DIR] [NAME ...]

`--gamedat` defaults to `GAMEDAT` in the current folder, or `data/full/GAMEDAT` if that has no `GAME.PAL`, and `--out`
to `ship3d`. So in an installed game folder, running `wc1-ship3d` with no arguments puts the models where the game
looks for them. `NAME` builds only some models: `SHIP.V04` .. `SHIP.V21`, `SHIPTYPE.V00` .. `SHIPTYPE.V14`, or
`OBJECTS.VGA` for the rocks (`--help` lists them).

Only `SHIP.Vxx`, `SHIPTYPE.Vxx`, `OBJECTS.VGA` and `GAME.PAL` are read. For each model the tool writes a `.ply` point
cloud and a `.light` file: 12 `SHIP_Vxx`, 10 `SHIPTYPE_Vxx` and `ROCK_16`/`ROCK_17`. The output is deterministic, and
the Makefile compiles without FMA contraction (`-ffp-contract=off`), so every platform builds the same models.

## Files

| file | what it does |
|---|---|
| `ship3dgen.c`, `ship3dgen.h` | the generator: sprite decoding, views, camera, carve, colour fit, rocks, output |
| `main.c` | the `wc1-ship3d` command line |

`Ship3dBuildModel()` builds one model and keeps no state between calls, so the game also links it: with
`--point-cloud` (on with `--enhanced`) it rebuilds, on background threads at start-up, the models whose files are
missing or not newer than their sprite file (`src/port/graphics/pointcloud.c`). It exits only if memory runs out.

## How it works

1. **Views.** The engine picks a ship sprite from 62 view directions: two poles and five rings of 12 headings 30
   degrees apart. Headings 7-11 of each ring reuse the sprites of headings 5-1 mirrored, so 37 sprites cover the 62
   views. The sprite and mirror tables are the engine's own (in the Kilrathi Saga `WC1.EXE` at file offsets `0x6CB28`
   and `0x6CBE8`). The screen axes are rebuilt the way the engine computes them, in 8.8 fixed point. `SHIP.V21`, the
   Star Post, uses the engine's 17-sprite view set 2.
2. **Camera.** The sprites are perspective renders with non-square pixels, not orthographic ones. The camera is a
   pinhole 250 sprite pixels from the ship's centre, with art elevations of +-60 / +-30 degrees (the engine's own) and a
   pixel aspect of 1.167 (the NTSC Amiga's). The ship's centre is at (+1, +2) px from the sprite origin. The
   `SHIPTYPE.Vxx` sprites are half-size copies of the same renders (distance 125, centre offset (+0.5, +1)). The Star
   Post's rings B and D were rendered with the station turned 45 degrees and fit at 75/15 degrees, with each ring's
   three sprites reused four-fold. These values were fitted by how well each sprite's silhouette is predicted from the
   others.
3. **Hull.** A 160^3 voxel grid (1 voxel = 1 horizontal sprite pixel) is carved: a voxel survives if it projects inside
   every sprite's silhouette, with 1 px tolerance. A voting carve, which lets up to 2 views reject a voxel, recovers thin
   parts the plain carve clips, such as nacelles and spear points. Only those of its additions that form protrusions are
   kept: pieces of at least 15 voxels reaching 3 or more voxels beyond the plain hull, with everything within 3.5
   voxels of them. Normals are the gradient of the occupancy smoothed by a Gaussian.
4. **Colour.** Each surface point collects the palette colour every sprite shows there (z-buffered, n.l > 0.3). The art
   was shaded by a headlight at the camera and then quantised to the palette. So each point gets an RGB albedo such that
   the palette entry (among those the ship's sprites use) nearest to `albedo * (1 + kappa (n.l - c))` matches what the
   sprites show. `kappa` is the best of 0, 0.1, .., 2 per ship; the albedo per point comes from reweighted least
   squares.
5. **Rocks.** `OBJECTS.VGA` groups 16 (14 frames) and 17 (13 frames) each show one full turn of a rock under a fixed
   camera and light. Each frame is the rock turned by 360/N degrees about a fitted spin axis, and the hull is carved from
   all frames. The art is grey, so a directional light plus ambient is fitted, and each point stores albedo = observed /
   predicted shade.

The method was worked out in a numpy/scipy prototype. The C code adds and filters in the prototype's order, so it
gives the same models: point positions, colours and every `.light` table are byte-identical, and normals differ by at
most a few units in the last bit.

## Output format

* **PLY** (binary little-endian): per point position, normal, RGB colour and `views`, the number of sprites that saw
  it (0 = never seen; such points are grey). Open it in MeshLab or Blender as a point cloud.
* **Frame:** the engine's ship frame, nose = -z, up = +y; 1 unit = 1 horizontal sprite pixel at the ship centre's
  depth. Rocks use the camera frame of their frame 0 (x right, y up, z towards the camera). Sprites are scaled per
  ship, so there is no common scale between ships.
* **Colour** is the unlit albedo, i.e. the colour seen at n.l = c.

## Relighting: the `.light` file

All little-endian, indexed by PLY vertex. Ships, version 3:

    char[4]   "S3DL"
    uint32    3, point count, steps (64)
    float32   kappa, c
    uint8     shade[count][steps]    palette index at n.L = step / (steps - 1)
    float32   albedo_rgb[count][3]   red < 0 where no sprite saw the point

A point's colour under a light L (unit vector from the surface towards the light, ship frame) is the entry, among the
palette entries the ship's sprites use, nearest to `albedo_rgb * max(1 + kappa (clip(n.L, 0, 1) - c), 0.05)`. Because
that depends only on clip(n.L, 0, 1), `shade` tabulates it, and the renderer needs no knowledge of the model. Points no
sprite saw keep their stored grey. Because the renderer emits palette indices, the game's own palette fades still act
on the ships. `albedo_rgb` lets the GL layer shade in true colour instead.

Rocks, version 4:

    char[4]   "S3DL"
    uint32    4, point count, steps (64)
    float32   ambient, diffuse
    float32   axis[3], step          tumble axis (rock frame) and radians per sprite frame
    float32   albedo[count]          luminance = albedo * (ambient + diffuse * max(n.L, 0))

They carry no hue, so the renderer takes the rocks' colours from the palette entries their own sprites use.

## Known limits

* The carved hull cannot show concavities, and the extreme tips (nose probes, gun barrels) are still clipped: a cloud's
  length is about 0.88 of its top-view sprite's.
* The Star Post's arms are still short (about 0.8 of their span in the sprites).
* The colour fit only saw n.l between 0.3 and 1, so light from the side or behind is an extrapolation.
* Each rock's spin axis has a depth-mirrored twin that fits the silhouettes equally well. The exported one fits the
  lighting slightly better, so the choice is only weakly supported. One pole of rock 16 never turns into view (25% of
  its points are unobserved).
