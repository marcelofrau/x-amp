"""Turns the WGSL three.js writes for pulsrweb's looks into compiled Direct3D 11 shaders.

    python shaders.py <folder of .wgsl> <out.bin> <naga.exe> <fxc.exe>

Each is kept under a hash of its WGSL and its entry point (see KeyOf in PulsrStage.cpp).
"""
import glob
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

folder, out, naga, fxc = sys.argv[1:5]
# Direct3D 11 has one row of slots of each kind, this long, where WebGPU has groups with places in them.
# What a shader reads is packed into the rows, and where it went is written down beside the shader.
ROWS = {"b": 14, "t": 128, "s": 16}
DIGITS = 12


def key_of(wgsl, entry):
    kept, digits = [], -1
    for c in wgsl.replace("\r", ""):
        if c == ".":
            digits = 0
        elif digits >= 0 and c in "0123456789":
            digits += 1
            if digits > DIGITS:
                continue
        else:
            digits = -1
        kept.append(c)
    key = 14695981039346656037
    for b in "".join(kept).encode() + b"\0" + entry.encode():
        key = ((key ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return key


def slots(hlsl, wgsl):
    """Gives everything a slot of its own, and says which: (kind, group, binding, slot) for each."""
    samplers = {}
    places = {}

    def slot(kind, group, binding):
        taken = [p for p in places if p[0] == kind]
        place = places.setdefault((kind, group, binding), len(taken))
        assert place < ROWS[kind], f"too many of {kind}"
        return place
    for a, b, name in re.findall(r"@(?:group|binding)\s*\(\s*(\d+)\s*\)\s*@(?:group|binding)\s*\(\s*(\d+)\s*\)\s*var\s+(\w+)\s*:\s*sampler", wgsl):
        first_is_group = re.search(r"@(group|binding)[^@]*@(?:group|binding)[^@]*var\s+%s\b" % name, wgsl).group(1) == "group"
        samplers[name] = (int(a), int(b)) if first_is_group else (int(b), int(a))
    hlsl = re.sub(r"^(?:SamplerState naga|SamplerComparisonState naga|StructuredBuffer<uint> naga).*\n", "", hlsl, flags=re.M)

    def sampler(m):
        group, binding = samplers[m.group(2).rstrip("_") if m.group(2) not in samplers else m.group(2)]
        return f"{m.group(1)} {m.group(2)} : register(s{slot('s', group, binding)});"
    hlsl = re.sub(r"static const (Sampler\w*State) (\w+) = naga\w+\[.*?\]\];", sampler, hlsl)

    def register(m):
        kind, binding, group = m.group(1), int(m.group(2)), int(m.group(3) or 0)
        return f"register({kind}{slot(kind, group, binding)})"
    hlsl = re.sub(r"register\(([bt])(\d+)(?:, space(\d+))?\)", register, hlsl)
    return hlsl, [("bts".index(kind), group, binding, place) for (kind, group, binding), place in places.items()]


made = {}
with tempfile.TemporaryDirectory() as temp:
    for path in sorted(glob.glob(folder + "/*.wgsl")):
        wgsl = open(path, encoding="utf-8", newline="").read()
        hlsl = Path(temp, "x.hlsl")
        subprocess.run([naga, path, str(hlsl), "--shader-model", "50"], check=True)
        text, places = slots(hlsl.read_text(encoding="utf-8"), wgsl)
        hlsl.write_text(text, encoding="utf-8")
        for stage, entry in re.findall(r"@(vertex|fragment)\s+fn\s+(\w+)", wgsl):
            code = Path(temp, "x.cso")
            done = subprocess.run([fxc, "/nologo", "/O3", "/T", "vs_5_0" if stage == "vertex" else "ps_5_0", "/E", entry, "/Fo", str(code), str(hlsl)], capture_output=True, text=True)
            if done.returncode:
                sys.exit(f"{path} {entry}:\n{done.stdout}{done.stderr}")
            made[key_of(wgsl, entry)] = (places, code.read_bytes())
with open(out, "wb") as file:
    file.write(struct.pack("<I", len(made)))
    for key, (places, code) in made.items():
        file.write(struct.pack("<QII", key, len(places), len(code)) + b"".join(struct.pack("<4B", *p) for p in places) + code)
print(f"{len(made)} shaders, {Path(out).stat().st_size // 1024} KB")
