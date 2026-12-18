#!/usr/bin/env python3
"""Build ns_abi_probe.c with the HSM side (arm-zephyr-eabi-gcc, flags of the real
SPE compile commands) and with the R5F side (TI Arm Clang, flags of this app),
extract the tables and compare them.

usage: abi_probe_check.py --tfm-build <tfm build dir> --api-ns <api_ns dir>
                          --ticlang <ti-cgt-armllvm dir> --gcc-prefix <.../arm-zephyr-eabi/bin/arm-zephyr-eabi-> --out <dir>
"""
import argparse, json, os, re, shlex, struct, subprocess, sys

ap = argparse.ArgumentParser()
ap.add_argument("--tfm-build", required=True)
ap.add_argument("--api-ns", required=True)
ap.add_argument("--ticlang", required=True)
ap.add_argument("--gcc-prefix", required=True)
ap.add_argument("--out", required=True)
a = ap.parse_args()
here = os.path.dirname(os.path.abspath(__file__))
app = os.path.dirname(here)
os.makedirs(a.out, exist_ok=True)
NA = 0xFFFFFFFF

names = re.findall(r"^X\(\s*\w+\s*,\s*(\w+)\s*,", open(os.path.join(app, "ns_abi_probe_list.h")).read(), re.M)

def spe_cmd(substr):
    for e in json.load(open(os.path.join(a.tfm_build, "compile_commands.json"))):
        if e["file"].endswith(substr):
            return e
    sys.exit("no compile command for " + substr)

def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("FAILED: %s\n%s%s" % (" ".join(cmd), r.stdout, r.stderr))

def table(objcopy, obj, tag):
    binf = os.path.join(a.out, tag + ".bin")
    run([objcopy, "-O", "binary", "--only-section=.rodata.nsabi", obj, binf])
    data = open(binf, "rb").read()
    vals = struct.unpack("<%dI" % (len(data) // 4), data)
    if len(vals) != len(names):
        sys.exit("%s: %d entries, expected %d" % (tag, len(vals), len(names)))
    return dict(zip(names, vals))

def gcc_spe_variant(tag, src_suffix, extra=()):
    """Compile the probe with the exact flags of a real SPE translation unit."""
    e = spe_cmd(src_suffix)
    toks = shlex.split(e["command"])
    out = []
    skip = 0
    for t in toks[1:]:
        if skip:
            skip -= 1
            continue
        if t in ("-o", "-MF", "-MT", "-MQ"):
            skip = 1
            continue
        if t in ("-c", "-MD", "-MMD") or t == e["file"]:
            continue
        out.append(t)
    obj = os.path.join(a.out, tag + ".o")
    run([toks[0]] + out + list(extra) + ["-I" + app, "-c", os.path.join(app, "ns_abi_probe.c"), "-o", obj])
    return table(a.gcc_prefix + "objcopy", obj, tag)

A = a.api_ns
ti_flags = ["-mcpu=cortex-r5", "-mthumb", "-Os", "-Wall",
            "-I" + os.path.join(app, "am263px-lp", "r5fss0-0_nortos", "tfm_ns_shim"),
            "-I" + app, "-I" + A + "/interface/include", "-I" + A + "/interface/include/multi_core",
            "-I" + A + "/platform/include",
            "-DTFM_MULTI_CORE_TOPOLOGY", "-DTFM_ISOLATION_LEVEL=1", "-DMAILBOX_IS_UNCACHED_S=1",
            "-DMAILBOX_IS_UNCACHED_NS=1", "-DTFM_PSA_CRYPTO_CLIENT_ONLY", "-DPLATFORM_DEFAULT_CRYPTO_KEYS",
            '-DTF_PSA_CRYPTO_CONFIG_FILE="%s/interface/include/mbedtls/tf_psa_crypto_config.h"' % A,
            "-DTFM_PARTITION_CRYPTO", "-DTFM_PARTITION_INTERNAL_TRUSTED_STORAGE", "-DCONFIG_TFM_PARTITION_META"]
src = os.path.join(app, "ns_abi_probe.c")

# 1. TI Arm Clang, as the app builds it
ti_obj = os.path.join(a.out, "ticlang_r5f.o")
run([os.path.join(a.ticlang, "bin", "tiarmclang"), "-c", "-mfloat-abi=hard", "-mfpu=vfpv3-d16",
     "-Wno-#pragma-messages", "-I" + os.path.join(a.ticlang, "include", "c")] + ti_flags + [src, "-o", ti_obj])
ti = table(os.path.join(a.ticlang, "bin", "tiarmobjcopy"), ti_obj, "ticlang_r5f")

# 2. GCC with the very same defines/includes: pure compiler difference
gns_obj = os.path.join(a.out, "gcc_same_flags.o")
run([a.gcc_prefix + "gcc"] + ti_flags + ["-mcpu=cortex-m4", "-mfloat-abi=soft", "-c", src, "-o", gns_obj])
gns = table(a.gcc_prefix + "objcopy", gns_obj, "gcc_same_flags")

# 3-5. GCC with the flags of real HSM-side translation units
gsrv = gcc_spe_variant("gcc_spe_server", "tfm_spe_mailbox.c", ["-DNSABI_SPE_CONFIG_FIRST"])
gplat = gcc_spe_variant("gcc_spe_platform", "platform_spe_mailbox.c")
gcry = gcc_spe_variant("gcc_spe_crypto", "crypto_key_management.c")

# Differences that are by design (client view vs service view)
def expected_diff(n, ti_v, other, which):
    if which == "crypto":
        if n == "sizeof_psa_key_attributes_t":
            return other == ti_v + 4           # TFM_CRYPTO_KEY_ATTR_OFFSET_CLIENT_SERVER
        if n.startswith("sizeof_psa_") and n.endswith("_op_t"):
            return True                        # client holds a handle, service the context
    return False

cols = [("TI clang R5F", ti), ("GCC same flags", gns), ("GCC SPE server", gsrv),
        ("GCC SPE platform", gplat), ("GCC SPE crypto", gcry)]
print("%-46s" % "item" + "".join("%17s" % c[0] for c in cols))
bad = 0
bad_by = {}
for n in names:
    vals = [c[1][n] for c in cols]
    f = lambda v: "n/a" if v == NA else str(v)
    notes = []
    for i in (1, 2, 3, 4):
        v = vals[i]
        if v == NA or vals[0] == NA or v == vals[0]:
            continue
        if expected_diff(n, vals[0], v, "crypto" if i in (3, 4) else "x"):
            notes.append("(by design)")
            continue
        notes.append("<-- MISMATCH vs %s" % cols[i][0])
        bad += 1
        bad_by[cols[i][0]] = bad_by.get(cols[i][0], 0) + 1
    print("%-46s" % n + "".join("%17s" % f(v) for v in vals) + ("  " + " ".join(notes) if notes else ""))
print("\nmismatches: %d  %s" % (bad, bad_by))
sys.exit(1 if bad else 0)
