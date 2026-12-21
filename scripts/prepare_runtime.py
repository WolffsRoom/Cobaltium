#!/usr/bin/env python3
"""Extract the Cobalt runtime that Cobaltium loads from the Cobalt Evergreen CRX.

Cobaltium does not ship Google's binaries. Get the matching Cobalt Evergreen
package (7.20.2, arm-hardfp, Starboard 18, release) yourself and run:

    python scripts/prepare_runtime.py path/to/cobalt_evergreen_7.20.2_arm-hardfp_sbversion-18_release.crx

It writes runtime/libcobalt.so and runtime/content/ (icudtl.dat,
cobalt_shell.pak, ssl/). The fonts come from assets/content/fonts.
"""
import hashlib, io, os, sys, zipfile

CRX_SHA256 = "2a93a134acf82013414d4f9777425c503806c320fb708c60086b0321e6a00aa4"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "runtime")

def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    digest = hashlib.sha256(data).hexdigest()
    if digest != CRX_SHA256:
        sys.exit("unexpected CRX (sha256 %s), expected %s" % (digest, CRX_SHA256))
    z = zipfile.ZipFile(io.BytesIO(data[data.find(b"PK\x03\x04"):]))
    n = 0
    for name in z.namelist():
        if name.endswith("/"):
            continue
        if name == "lib/libcobalt.so":
            dest = os.path.join(OUT, "libcobalt.so")
        elif name.startswith("content/") and not name.startswith("content/fonts/"):
            dest = os.path.join(OUT, *name.split("/"))
        else:
            continue
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as f:
            f.write(z.read(name))
        n += 1
    print("runtime ready: %d files in %s" % (n, OUT))

if __name__ == "__main__":
    main()
