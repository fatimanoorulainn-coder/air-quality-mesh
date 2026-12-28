"""Copy built images into release/ with checksums, plus a deliberately damaged one."""
import hashlib, os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "release")
os.makedirs(OUT, exist_ok=True)


def write(name, data, original):
    with open(os.path.join(OUT, name + ".bin"), "wb") as f:
        f.write(data)
    with open(os.path.join(OUT, name + ".md5"), "w") as f:
        f.write(hashlib.md5(original, usedforsecurity=False).hexdigest())


for env in ("v110", "v120"):
    with open(os.path.join(HERE, ".pio", "build", env, "firmware.bin"), "rb") as f:
        image = f.read()
    write(env, image, image)
    if env == "v110":
        bad = bytearray(image)
        bad[len(bad) // 2] ^= 0xFF
        write("corrupt", bytes(bad), image)
print("release files ready in", OUT)
