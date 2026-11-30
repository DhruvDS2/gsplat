# Scenes

Scene files are large (hundreds of MB), so they are **not** committed to Git. Each teammate downloads them locally into this folder.

## Where to get them (quick way)

```
python3 scripts/download_scenes.py            # garden, bicycle, truck (~3.6 GB)
python3 scripts/download_scenes.py truck      # just one (~630 MB, smallest)
```

This pulls only the files we use out of the official 14.7 GB `models.zip`
(via HTTP range requests), so everyone has identical files. Layout:

```
scenes/
  garden/  cameras.json  cfg_args  point_cloud/iteration_30000/point_cloud.ply   (5.8M Gaussians, 1.45 GB)
  bicycle/ cameras.json  cfg_args  point_cloud/iteration_30000/point_cloud.ply   (6.1M Gaussians, 1.52 GB)
  truck/   cameras.json  cfg_args  point_cloud/iteration_30000/point_cloud.ply   (2.5M Gaussians, 0.63 GB)
```

All three are SH degree 3 (45 `f_rest` properties).

The source is the "Pre-trained Models" link in the official repo's README:
https://github.com/graphdeco-inria/gaussian-splatting. You can also download the full zip
and unzip it here by hand.

Good scenes to start with: `garden`, `bicycle`, `truck`. For fast iteration, trim first:

```
./build/gs_render --ply scenes/garden/point_cloud/iteration_30000/point_cloud.ply --trim 0.05 -o out/garden.png
```

Reference images for PSNR come from the matching dataset (Mip-NeRF 360 / Tanks and Temples).
Credit the dataset in slides and the report.
