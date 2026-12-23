"""Build the crab's firmware in Docker, on Windows, macOS or Linux.

    python crab/build.py            firmware and preview, into crab/out/
    python crab/build.py preview    only the preview picture (seconds, not minutes)

The first run downloads the toolchain: about 5 GB and 15 minutes or more.
"""
import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
out = os.path.join(here, "out")
os.makedirs(out, exist_ok=True)


def run(*a):
    try:
        r = subprocess.run(a)
    except FileNotFoundError:
        sys.exit("Docker is not installed. Get Docker Desktop, start it, and try again.")
    if r.returncode:
        sys.exit("That did not work. Is Docker running? The error is above.")


# The Dockerfile copies nothing from the repo, so it gets an empty context.
with open(os.path.join(here, "Dockerfile"), "rb") as f:
    if subprocess.run(["docker", "build", "--platform", "linux/amd64", "-t", "blink-crab", "-"], stdin=f).returncode:
        sys.exit("Could not prepare the toolchain. Is Docker running? The error is above.")
run("docker", "run", "--rm", "--platform", "linux/amd64", "-v", root + ":/src:ro", "-v", out + ":/out",
    "blink-crab", "bash", "/src/crab/build.sh", *sys.argv[1:2])
print("\nDone. Look at", os.path.join("crab", "out", "preview.png"))
