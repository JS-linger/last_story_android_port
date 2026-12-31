"""60 frames a second by the engine's own slow motion.

The engine has one global speed (the object at -0x6718(r13), +0x3A4): 1.0, less in slow motion.
118 places read it through that pointer. At 60 frames a second the game's update runs twice as
often, so each of those reads is handed half the speed (tls.cpp's g_tls_speed): the world moves
in half steps, as it does in slow motion, and twice as often.

This patches the recompiled C++ (build/recomp/recomp_*.cpp), after wiikit.recomp:
  - every `lfs fN, 0x3a4(rX)` whose rX was loaded from -0x6718(r13) just before,
  - except in a function that also stores the speed (it computes the next speed from it),
  - and the getter at 802F0988.

    python tools/speed60.py build/extract/sys/main.dol build/recomp
"""
import glob, re, struct, sys

GETTERS = {0x802F0988}


# SLSEXJ CharaTask movement (TheSoraHD/TheLastStoryDecomp d5f74f9,
# src/game/CharaTask.cpp). Match the instruction AND its guest address.
# Unrelated uses of the same constants must retain their original behaviour.
MOTION = {
    0x8013CCE8: "fmuls f0, f31, f5",   # heading
    0x8013CE00: "fadds f3, f5, f3",    # turn response
    0x8013CE38: "fadds f0, f4, f0",    # forward inertia
    0x8013CE58: "fmuls f0, f0, f30",   # lateral damping, X and Z
    0x8013CE74: "fmuls f0, f0, f30",
    0x80140700: "fadds f0, f4, f0",    # sliding
    0x80140720: "fmuls f0, f0, f31",
    0x8014073C: "fmuls f0, f0, f31",
    0x801429B8: "fadds f3, f5, f3",    # alternate movement path
    0x801429F0: "fadds f0, f4, f0",
    0x80142A10: "fmuls f0, f0, f31",
    0x80142A2C: "fmuls f0, f0, f31",
}


def patch_motion(text, seen):
    for site, insn in MOTION.items():
        marker = f"// {site:08X} "
        if marker not in text:
            continue
        dst = insn.split()[1][1:-1]
        expr, rhs = ("a + b", "b") if insn.startswith("fadds") else ("a * cc", "cc")
        old = f"fp_single(c, {dst}, {expr}); }}  {marker}{insn}\n"
        if site in seen or text.count(marker) != 1 or text.count(old) != 1:
            sys.exit(f"speed60: unexpected movement instruction at {site:08X}")
        new = f"tls_motion60(0x{site:08X}u, a, {rhs})"
        text = text.replace(old, old.replace(expr, new))
        seen.add(site)
    return text


# Each translation keeps scratch variables local to a single invocation.
# A recursive call or a different party member cannot consume stale state.
TRAVEL = {
    0x8013CB68: (27, 30, 0x8013CE38, "801404A4 stfs f2, 0x57c(r27)",
                 ("8013CEB8 fmuls f3, f3, f4", "8013CED4 fmuls f0, f0, f3"),
                 ("8013D198 fadds f5, f5, f8", "8013D19C fadds f3, f3, f6")),
    0x80140588: (27, 31, None, "80141640 stfs f2, 0x57c(r27)", (),
                 ("801408C8 fadds f3, f3, f0", "801408EC fadds f3, f4, f3")),
    0x801426A4: (29, 31, 0x801429F0, "80143784 psq_st f1, 0x574(r29), 0, 0",
                 ("80142A70 fmuls f3, f3, f4", "80142A90 fmuls f5, f4, f5"),
                 ("80142C5C fadds f3, f3, f0", "80142C80 fadds f3, f4, f3")),
}


def patch_travel(text, seen):
    for start, (actor, dt, inertia, last, turns, adds) in TRAVEL.items():
        header = f"void f_{start:08X}(PPCContext& c) {{"
        if header not in text:
            continue
        if start in seen or text.count(header) != 1:
            sys.exit(f"speed60: duplicate movement path {start:08X}")
        begin = text.index(header)
        end = text.index("\n}", begin)
        block = text[begin:end]

        def replace(old, new):
            nonlocal block
            if block.count(old) != 1:
                sys.exit(f"speed60: unexpected movement path {start:08X} at {old}")
            block = block.replace(old, new)

        replace(header, header + "\n    float tls_x[2]{}, tls_z[2]{};")
        if inertia:
            replace(header, header + "\n    double tls_prior = 0., tls_dx = 0., tls_dz = 0.;")
            call = f"tls_motion60(0x{inertia:08X}u, a, b)"
            replace(call, f"(tls_prior = a / .85f, {call})")
        for axis, marker in zip("xz", turns):
            dst = marker.split()[2][1:-1]
            expr = f"fp_single(c, {dst}, a * cc); }}  // {marker}"
            replace(expr, f"tls_d{axis} = (a - tls_prior) * cc; " + expr)
        for axis, marker in zip("xz", adds):
            dst = marker.split()[2][1:-1]
            expr = f"fp_single(c, {dst}, a + b); }}  // {marker}"
            change = f"tls_d{axis}" if inertia else "0."
            call = f"tls_travel60({str(dt == 30).lower()}, a, b, c.f[{dt}], {change}, tls_{axis})"
            replace(expr, expr.replace("a + b", call))
        replace("// " + last, f"// {last}\n    tls_carry60(c.r[{actor}], tls_x, tls_z);")
        text = text[:begin] + block + text[end:]
        seen.add(start)
    return text


def main(dol_path, out_dir):
    d = open(dol_path, 'rb').read()
    off = struct.unpack('>18I', d[0:72]); addr = struct.unpack('>18I', d[72:144]); size = struct.unpack('>18I', d[144:216])
    o, base, n = off[1], addr[1], size[1]
    w = struct.unpack('>%dI' % (n // 4), d[o:o + n])

    def from_singleton(i, rb):
        for j in range(1, 20):
            y = w[i - j]
            if y >> 26 == 32 and (y >> 21) & 31 == rb and (y >> 16) & 31 == 13 and y & 0xFFFF == 0x98E8:
                return True
        return False

    reads, writes = [], []
    for i, x in enumerate(w):
        if x & 0xFFFF != 0x03A4 or x >> 26 not in (48, 52):
            continue
        if from_singleton(i, (x >> 16) & 31):
            (reads if x >> 26 == 48 else writes).append(base + 4 * i)

    funcs = []
    for line in open(out_dir + '/symbols.tsv'):
        p = line.split('\t')
        try:
            funcs.append((int(p[0], 16), int(p[1])))
        except ValueError:
            pass
    funcs.sort()

    def func_of(a):
        lo, hi = 0, len(funcs) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if funcs[mid][0] <= a: lo = mid
            else: hi = mid - 1
        return funcs[lo][0]

    writers = {func_of(a) for a in writes}
    targets = {a for a in reads if func_of(a) not in writers} | GETTERS
    pat = re.compile(r'double v = \(double\)as_f32\(ld32\(ea\)\); (.*)//\s+([0-9A-F]{8}) lfs f\d+, 0x3a4\(')
    done = 0
    motion, travel = set(), set()
    for path in sorted(glob.glob(out_dir + '/recomp_*.cpp')):
        s = open(path).read()
        if 'tls_speed(' in s:
            sys.exit('%s is already patched: run wiikit.recomp again first' % path)
        hit = [0]

        def sub(m):
            if int(m.group(2), 16) not in targets:
                return m.group(0)
            hit[0] += 1
            return m.group(0).replace('as_f32(ld32(ea));', 'as_f32(ld32(ea)) * tls_speed(0x%s);' % m.group(2), 1)

        t = pat.sub(sub, s)
        # 8013CB68 (characters' movement) multiplies the step it is handed (already scaled by the
        # speed) by the speed once more: at half the speed that squares to a quarter. Its
        # f29 = f29 * f30 takes the full speed back out of f30 (tls_unspeed: 1 / the speed).
        line = 'fp_single(c, 29, a * cc); }  // 8013CC98 fmuls f29, f29, f30'
        if line in t:
            t = t.replace(line, 'fp_single(c, 29, a * cc * tls_unspeed()); }  // 8013CC98 fmuls f29, f29, f30')
            hit[0] += 1
        before = len(motion)
        t = patch_motion(t, motion)
        if before != len(motion):
            t = patch_travel(t, travel)
        if hit[0] or before != len(motion):
            k = t.index('\n', t.rindex('#include')) + 1
            declarations = 'double tls_speed(uint32_t site);\ndouble tls_unspeed();\ndouble tls_motion60(uint32_t, double, double);\n'
            if before != len(motion):
                declarations += ('double tls_travel60(bool, double, double, double, double, float*);\n'
                                 'void tls_carry60(uint32_t, const float*, const float*);\n')
            t = t[:k] + declarations + t[k:]
            open(path, 'w').write(t)
            done += hit[0]
    missing = (MOTION.keys() - motion) | (TRAVEL.keys() - travel)
    if missing:
        sys.exit("speed60: missing movement sites " + ", ".join(f"{pc:08X}" for pc in sorted(missing)))
    print(f"speed60: verified {len(motion)} movement adjustments")
    print('speed60: %d reads of the speed, %d stores; %d functions store it; %d reads patched of %d wanted'
          % (len(reads), len(writes), len(writers), done, len(targets) + 1))
    if done != len(targets) + 1:
        sys.exit('speed60: some reads were not found in the recompiled code')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
