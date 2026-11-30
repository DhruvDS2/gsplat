#!/usr/bin/env python3
"""Download pretrained 3DGS scenes into scenes/ without fetching the whole 14.7 GB zip.

The official pretrained models (graphdeco-inria/gaussian-splatting README, "Pre-trained Models")
ship as one big models.zip. The server supports HTTP range requests, so we read the zip's
directory remotely and pull only the files we need: the final (iteration_30000) point cloud,
cameras.json, and cfg_args for each scene. Standard library only.

    python3 scripts/download_scenes.py                 # garden bicycle truck (~3.6 GB)
    python3 scripts/download_scenes.py garden          # one scene
    python3 scripts/download_scenes.py --list          # list all scenes in the zip
"""
import argparse
import io
import os
import shutil
import sys
import urllib.request
import zipfile

URL = "https://repo-sam.inria.fr/fungraph/3d-gaussian-splatting/datasets/pretrained/models.zip"
DEFAULT_SCENES = ["garden", "bicycle", "truck"]
FILES = ["cameras.json", "cfg_args", "point_cloud/iteration_30000/point_cloud.ply"]


class HttpRangeFile(io.RawIOBase):
    """Read-only, seekable file backed by HTTP range requests (enough for zipfile)."""

    def __init__(self, url):
        self.url, self.pos = url, 0
        head = urllib.request.urlopen(urllib.request.Request(url, method="HEAD"))
        self.size = int(head.headers["Content-Length"])

    def readable(self):
        return True

    def seekable(self):
        return True

    def tell(self):
        return self.pos

    def seek(self, offset, whence=0):
        self.pos = {0: offset, 1: self.pos + offset, 2: self.size + offset}[whence]
        return self.pos

    def readinto(self, buf):
        n = min(len(buf), self.size - self.pos)
        if n <= 0:
            return 0
        req = urllib.request.Request(self.url, headers={"Range": f"bytes={self.pos}-{self.pos + n - 1}"})
        data = urllib.request.urlopen(req).read()
        buf[: len(data)] = data
        self.pos += len(data)
        return len(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("scenes", nargs="*", default=DEFAULT_SCENES)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "scenes"))
    ap.add_argument("--list", action="store_true", help="list scenes available in the zip")
    args = ap.parse_args()

    zf = zipfile.ZipFile(io.BufferedReader(HttpRangeFile(URL), buffer_size=8 << 20))
    names = set(zf.namelist())
    if args.list:
        print("\n".join(sorted({n.split("/")[0] for n in names if "/" in n})))
        return 0

    for scene in args.scenes:
        for rel in FILES:
            member = f"{scene}/{rel}"
            if member not in names:
                sys.exit(f"{member} not found in zip (try --list)")
            dest = os.path.join(args.out, member)
            size = zf.getinfo(member).file_size
            if os.path.exists(dest) and os.path.getsize(dest) == size:
                print(f"skip {member} (already downloaded)")
                continue
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            print(f"get  {member} ({size / 1e6:.0f} MB)", flush=True)
            with zf.open(member) as src, open(dest + ".part", "wb") as dst:
                shutil.copyfileobj(src, dst, 8 << 20)
            os.replace(dest + ".part", dest)
    return 0


if __name__ == "__main__":
    sys.exit(main())
