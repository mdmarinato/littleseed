Import("env")
import os
import shutil

def after_build(source, target, env):
    os.makedirs("dist", exist_ok=True)
    # The target[0] is the firmware.bin (app only)
    src_bin = str(target[0])
    dst_bin = os.path.join("dist", "mdma-adv-launcher.bin")
    shutil.copy(src_bin, dst_bin)
    print(f"Wrote {dst_bin}")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", after_build)