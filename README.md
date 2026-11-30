# CPU Gaussian Splatting Renderer

CS 4361.501 Computer Graphics final project, Fall 2026.
Dhruv Sharma · Prateek Banda · Rishabh Sabnavis · Orvin Ahmed

Renders pretrained 3D Gaussian Splatting scenes entirely on the CPU, in C++17.

## Setup

The command-line renderer requires CMake 3.20 or newer, a C++17 compiler, and Git. CMake downloads the C++ dependencies on the first configure. It enables CPU multithreading when OpenMP is available. FFmpeg is needed to encode video, and PSNR evaluation uses Python 3 with NumPy and Pillow.

Run the commands from the repository root.

### Ubuntu and WSL

```bash
sudo apt update
sudo apt install build-essential cmake git ffmpeg

cmake -S . -B build/wsl -DCMAKE_BUILD_TYPE=Release -DGS_BUILD_PREVIEW=OFF
cmake --build build/wsl --parallel 4
ctest --test-dir build/wsl --output-on-failure
./build/wsl/gs_render --test-scene --width 320 --height 180 --threads 1 -o out/test.png
```

### Windows (PowerShell)

Install Visual Studio 2022 with the **Desktop development with C++** workload, CMake, and Git for Windows. The Windows build was tested with CMake 3.31.6.

```powershell
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64 -DGS_BUILD_PREVIEW=OFF
cmake --build build/windows --config Release --parallel 4
ctest --test-dir build/windows -C Release --output-on-failure
.\build\windows\Release\gs_render.exe --test-scene --width 320 --height 180 --threads 1 -o out/test.png
```

The Windows and WSL build directories can coexist in the same checkout. On macOS, install the compiler tools and run `brew install cmake libomp ffmpeg`. Use the same CMake commands as Ubuntu with a build directory such as `build/macos`.

Open `out/test.png` to check the built-in three-Gaussian scene. It works before downloading any scenes. The commands above build the CLI. To build the optional SDL2 window, install the SDL2 development package and configure with `-DGS_BUILD_PREVIEW=ON`.

## Layout

```
include/gs/   shared interfaces (everyone codes against these)
src/          implementation, one file per component
apps/         gs_render (CLI), gs_preview (SDL2 window)
tests/        unit tests
scripts/      PSNR, benchmarks, video export
scenes/       downloaded .ply scenes (not in Git, see scenes/README.md)
out/          rendered images (not in Git)
docs/         task list and notes
```

## Render Garden

Follow the [scene download instructions](scenes/README.md) to get Garden's PLY and `cameras.json`. The examples below use Bash. In Git Bash on Windows, change the `render` path below to `./build/windows/Release/gs_render.exe`.

### Select a camera

`--camera` takes a zero-based index in `cameras.json`. Use `--cameras <path>` to provide the file explicitly. With `--camera` alone, the renderer checks next to the PLY and then at the scene root for the standard `point_cloud/iteration_*` layout. Passing `--cameras` by itself selects entry 0. The renderer prints the selected image name and uses the original dimensions unless `--width` or `--height` is provided.

The command below renders Garden camera 0 (`DSC07956`) at 1296×840.

```bash
render=./build/wsl/gs_render
garden=scenes/garden/point_cloud/iteration_30000/point_cloud.ply

"$render" --ply "$garden" --camera 0 --width 1296 --height 840 --threads 12 \
  -o out/garden/garden-camera-0.png
```

### Render a turntable

| Option | Meaning |
| --- | --- |
| `--turntable N` | Render `N` numbered frames to the directory passed with `-o` |
| `--orbit-center X Y Z` | Set the point the camera circles and looks at |
| `--orbit-radius R` | Set the distance from the center within the orbit plane |
| `--orbit-height H` | Offset the orbit along its vertical axis. Negative values raise the camera |
| `--orbit-up X Y Z` | Set the scene's up direction. The default is `0 -1 0` |

The following settings align the orbit with Garden's capture plane and produce a four-second clip at 30 fps. Use the `render` and `garden` variables from the still example.

```bash
"$render" --ply "$garden" --camera 0 --turntable 120 --width 640 --height 414 \
  --threads 12 --orbit-center 0.414 1.514 1.096 --orbit-radius 3.65 \
  --orbit-height -1.69 --orbit-up -0.009 -0.882 -0.471 \
  -o out/garden/turntable-frames

bash scripts/make_video.sh out/garden/turntable-frames out/garden/garden-turntable.mp4 30 120
```

The video script calls `ffmpeg` from your PATH and reads the numbered PNGs in order. The optional fourth argument sets the exact frame count and checks that those frames exist before encoding. The scene assets and generated output are Git-ignored.

## Evaluate and benchmark

On Ubuntu or WSL, install the evaluation dependencies with `sudo apt install python3-numpy python3-pil`.

Use the source dataset's undistorted photographs. For Garden, the matching image set is `garden/images_4` in the [Mip-NeRF 360 dataset](https://jonbarron.info/mipnerf360/). If you place those photos in `scenes/garden/images_4`, evaluate camera 0 with the same `render` variable as above.

```bash
python3 scripts/evaluate.py scenes/garden scenes/garden/images_4 \
  --exe "$render" --camera 0 --threads 12
```

The evaluator looks up the camera's image name, renders at the reference photo's resolution, and prints the PSNR, Gaussian count, and render time. Each run saves a PNG, renderer log, and CSV under `out/evaluation/`. For Bicycle or Truck, pass the corresponding scene and reference folders. If you already have a matching render and reference, compare them directly with `psnr.py`.

```bash
"$render" --ply "$garden" --camera 0 --trim 0.05 -o out/garden/trimmed.png
python3 scripts/psnr.py out/scene.png reference.png
python3 scripts/benchmark.py --exe "$render" --ply "$garden" --threads 1 2 4 8
```

See the [task list](docs/TASKS.md) for project responsibilities.
