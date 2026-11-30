#!/usr/bin/env python3
"""Render one calibrated view and measure PSNR against its reference photograph."""

import argparse
import csv
import json
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

from PIL import Image

from benchmark import TOTAL_RE
from psnr import load, psnr


GAUSSIANS_RE = re.compile(r"^Loaded (\d+) Gaussians\b", re.MULTILINE)
IMAGE_SUFFIXES = {".jpg", ".jpeg", ".png", ".bmp", ".tif", ".tiff", ".webp"}


def read_camera(path: Path, index: int) -> dict:
    cameras = json.loads(path.read_text(encoding="utf-8-sig"))
    if not isinstance(cameras, list) or not 0 <= index < len(cameras):
        raise ValueError(f"camera index {index} is out of range in {path}")
    camera = cameras[index]
    if (
        not isinstance(camera, dict)
        or type(camera.get("id")) is not int
        or not isinstance(camera.get("img_name"), str)
        or not camera["img_name"]
        or any(type(camera.get(key)) is not int or camera[key] <= 0 for key in ("width", "height"))
    ):
        raise ValueError(f"invalid metadata for camera {index} in {path}")
    return camera


def find_reference(directory: Path, image_name: str) -> Path:
    name = image_name.casefold()
    matches = [
        path for path in directory.iterdir()
        if path.is_file() and path.suffix.casefold() in IMAGE_SUFFIXES
        and name in (path.name.casefold(), path.stem.casefold())
    ]
    if len(matches) != 1:
        raise ValueError(f"expected one reference for {image_name} in {directory}, found {len(matches)}")
    return matches[0]


def evaluate(args: argparse.Namespace) -> None:
    scene = args.scene_dir.resolve()
    ply = scene / "point_cloud" / "iteration_30000" / "point_cloud.ply"
    if not ply.is_file():
        raise ValueError(f"missing pretrained model {ply}")

    cameras_path = scene / "cameras.json"
    camera = read_camera(cameras_path, args.camera)
    image_name = camera["img_name"]
    reference = find_reference(args.reference_dir.resolve(), image_name)
    with Image.open(reference) as image:
        width, height = image.size

    camera_width, camera_height = camera["width"], camera["height"]
    rounding_error = abs(width * camera_height - height * camera_width)
    if rounding_error > max(camera_width, camera_height):
        raise ValueError(
            f"reference dimensions {width}x{height} do not match the aspect ratio "
            f"of camera {args.camera} ({camera_width}x{camera_height})"
        )

    output = args.out.resolve() / scene.name
    output.mkdir(parents=True, exist_ok=True)
    run_dir = Path(tempfile.mkdtemp(prefix=f"camera-{args.camera}-", dir=output))
    render = run_dir / "render.png"
    log = run_dir / "render.log"
    command = [
        str(args.exe.resolve()), "--ply", str(ply), "--cameras", str(cameras_path),
        "--camera", str(args.camera), "--width", str(width), "--height", str(height),
        "--threads", str(args.threads), "-o", str(render),
    ]

    print(f"rendering {scene.name} camera {args.camera} ({image_name}) at {width}x{height}", flush=True)
    result = subprocess.run(command, capture_output=True, text=True)
    log.write_text(
        f"{shlex.join(command)}\nreference: {reference}\n\n{result.stdout}{result.stderr}",
        encoding="utf-8",
    )
    if result.returncode != 0:
        raise ValueError(f"renderer exited with status {result.returncode}, see {log}")

    camera_line = f"Camera {args.camera} (id {camera['id']}): {image_name}"
    count = GAUSSIANS_RE.search(result.stdout)
    elapsed = TOTAL_RE.search(result.stdout)
    if camera_line not in result.stdout.splitlines() or count is None or elapsed is None:
        raise ValueError(f"renderer did not confirm the selected camera and render statistics, see {log}")

    score = psnr(load(render), load(reference))
    gaussians = int(count[1])
    render_ms = float(elapsed[1])
    row = {
        "scene": scene.name,
        "camera_index": args.camera,
        "image_name": image_name,
        "width": width,
        "height": height,
        "gaussians": gaussians,
        "psnr_db": f"{score:.4f}",
        "render_ms": render_ms,
        "threads": args.threads,
        "reference": str(reference),
    }
    with (run_dir / "result.csv.part").open("w", newline="", encoding="utf-8") as csv_file:
        writer = csv.DictWriter(csv_file, fieldnames=row.keys())
        writer.writeheader()
        writer.writerow(row)
    (run_dir / "result.csv.part").replace(run_dir / "result.csv")

    print("| Scene | Gaussians | PSNR (dB) | Render time |")
    print("| --- | ---: | ---: | ---: |")
    print(f"| {scene.name} | {gaussians:,} | {score:.2f} | {render_ms / 1000:.3f} s |")
    print(f"render, log, and result.csv saved in {run_dir}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scene_dir", type=Path, help="downloaded scene folder containing cameras.json and the PLY")
    parser.add_argument("reference_dir", type=Path, help="folder containing the matching reference photographs")
    parser.add_argument("--exe", type=Path, required=True, help="path to gs_render")
    parser.add_argument("--camera", type=int, default=0, help="zero-based index in cameras.json (default: 0)")
    parser.add_argument("--threads", type=int, default=0, help="CPU thread count (0 uses the OpenMP default)")
    parser.add_argument("--out", type=Path, default=Path("out/evaluation"), help="output directory")
    args = parser.parse_args()
    if args.camera < 0 or args.threads < 0:
        parser.error("--camera and --threads must be non-negative")
    try:
        evaluate(args)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"error: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
