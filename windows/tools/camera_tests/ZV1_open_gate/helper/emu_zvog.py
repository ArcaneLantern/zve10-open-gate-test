# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Arcane Lantern <https://github.com/ArcaneLantern>
"""Run the built ZV-E10 kit-1 helper libraries (32-bit ARM code) in Unicorn against a model camera, and check every level.
Based on Arcane Lantern's emu_m3og.py (A7 III kit); ZV-E10: the model and the checks are for design og_zve10_v1, and the
libmpr / dmm / switch-byte parts are gone with the levels that used them.

    python -I -B emu_zvog.py                 every scenario against the real 2.03 av-cam.bin
    python -I -B emu_zvog.py --show dump     print the dump's result text

The firmware is not part of this kit. av-cam.bin is looked for in ZVOG_AVCAM, else in the bionz_x_map analysis tree next to
this repository (work/extracted/zve10_203/0700_part_image/dev/nflasha3/av-cam.bin). Without it this file says so and stops;
the runner's self-test then uses canned helper results.

The model camera: physical memory from 0x03160000 to the end of av-cam's reservation (0x048C6000) with av-cam.bin at
0x035C6000, a kernel-log ring at 0x035A5000, the log module's subsystem 3 header and its two areas (the camera core's
lines) where the 2.03 layout puts them, and the runtime drive-table rows of the two 4K drives filled in as the firmware's
own constructor builds them (zero in the file; the values come from the design, which ran that constructor in Unicorn);
/dev/mem served by pread64/pwrite64; a small /proc; /tmp_network (RAM tmpfs) and /tmp/jiritsu.
The library is loaded as the dynamic linker would (PT_LOAD segments, R_ARM_RELATIVE relocations) and its DT_INIT_ARRAY
entries are called. Every system call the library makes is handled here; any other one fails the run.
"""
import hashlib
import io
import json
import os
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DESIGN = HERE / 'og_zve10_v1.json'
AVCAM = Path(os.environ.get('ZVOG_AVCAM', HERE.parents[5] / 'bionz_x_map' / 'work' / 'extracted' / 'zve10_203' / '0700_part_image' / 'dev' / 'nflasha3' / 'av-cam.bin'))
LIBS = {n: HERE / ('libJit_zvog_%s.so' % n) for n in ('dump', 'test1', 'test2', 'test3', 'test4', 'putback')}
STEPS = ('test1', 'test2', 'test3', 'test4')
BASE, STACK, STACK_SZ, RET = 0x10000000, 0x7E000000, 0x100000, 0x7F000000
AV_PHYS, AV_END, KLOG_PHYS, KLOG_LEN = 0x035C6000, 0x048C6000, 0x035A5000, 0x20000
MEM_BASE = 0x03160000                   # just below the camera core's log areas
PHYS_DELTA = 0x60000000
T14, T14_STRIDE = 0x6426BC54, 0x78
EEXIST, ENOENT, EBADF, EFAULT = 17, 2, 9, 14
RESULT_PATHS = ('/tmp_network/zvog_result.txt', '/tmp/jiritsu/zvog_result.txt')


def available():
    try:
        import unicorn  # noqa: F401
        import elftools  # noqa: F401
    except ImportError:
        return False
    return AVCAM.is_file() and DESIGN.is_file() and all(p.is_file() for p in LIBS.values())


def design():
    return json.loads(DESIGN.read_text(encoding='utf-8'))


class Camera:
    """The model camera's memory and files."""

    def __init__(self, tmpfs=True, devmem=True, runtime_rows=True):
        d = design()
        img = AVCAM.read_bytes()
        self.mem = bytearray(AV_PHYS - MEM_BASE) + bytearray(img) + bytearray(AV_END - AV_PHYS - len(img))
        klog = (b'<6>[    0.000000] Booting Linux on physical CPU 0\n<6>[    1.234567] wlan0: address 12:34:56:ab:cd:ef\n'
                b'<4>[    2.000000] liro: resume (WBI)\n')
        self.mem[KLOG_PHYS - MEM_BASE:KLOG_PHYS - MEM_BASE + len(klog)] = klog
        cl = d['camera_log']
        sub = int(cl['subsystem_phys'], 16) - MEM_BASE
        self.mem[sub:sub + 12] = struct.pack('<III', 0x53425553, 3, cl['subsystem_total'])
        for key, text in (('first_lines', b'\x02\x00\x03\x00[DrvSgc0Start]mode4,syncMode1,H862,V1740,VdNum1 \x00\x00\x10\x00HVcyc: D0 20c0b2c T0 3430d6c\x00'),
                          ('last_lines', b'\x02\x00\x03\x00Lost CAMOUT_V now[9524 9524], camoutv[9523 9524]\x00\x01\x02lens 11:22:33:44:55:66 ok\x00')):
            phys, size = int(cl[key]['phys'], 16), cl[key]['size']
            p = phys - MEM_BASE
            start = phys + 0x24 + PHYS_DELTA
            self.mem[p:p + 0x24] = struct.pack('<9I', 0x46554252, start, size - 0x24, size - 0x25 - 0xA86, start, start + len(text), start, 0x24, 0)
            self.mem[p + 0x24:p + 0x24 + len(text)] = text
        if runtime_rows:
            for slot, h in d['runtime_t14_stock'].items():
                a = T14 + T14_STRIDE * int(slot) - PHYS_DELTA - MEM_BASE
                self.mem[a:a + T14_STRIDE] = bytes.fromhex(h)
        self.files = {'/proc/cmdline': b'console=ttyAM0 (simulated)\n', '/proc/version': b'Linux version 3.0.27 (simulated)\n',
                      '/proc/cpuinfo': b'Processor\t: ARMv7 Processor rev 1 (v7l)\nSerial\t\t: 0123456789abcdef\n',
                      '/proc/meminfo': b'MemTotal: 1 kB\n', '/proc/uptime': b'12.00 10.00\n',
                      '/proc/iomem': b'00000000-0fffffff : System RAM (simulated)\n', '/proc/modules': b'liro 1 0 - Live 0x00000000\n',
                      '/proc/mounts': b'tmpfs /tmp_network tmpfs rw 0 0\n', '/proc/self/maps': b'00008000-0000d000 r-xp 00000000 fc:0f 1 /usr/bin/im.elf\n'}
        self.dirs = {'/tmp_network', '/tmp/jiritsu'}
        if not tmpfs:
            self.dirs.discard('/tmp_network')
        self.devmem = devmem
        self.created = {}
        self.fail_write_at = None
        self.writes = []

    def rd(self, phys, n):
        o = phys - MEM_BASE
        if o < 0 or o + n > len(self.mem):
            return None
        return bytes(self.mem[o:o + n])

    def wr(self, phys, data):
        o = phys - MEM_BASE
        if o < 0 or o + len(data) > len(self.mem):
            return False
        self.mem[o:o + len(data)] = data
        return True


class Run:
    def __init__(self, lib, cam):
        from elftools.elf.elffile import ELFFile
        from unicorn import UC_ARCH_ARM, UC_HOOK_INTR, UC_MODE_ARM, Uc
        self.cam = cam
        self.fds = {}
        self.next_fd = 3
        self.bad = None
        self.calls = []
        data = Path(lib).read_bytes()
        self.uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        elf = ELFFile(io.BytesIO(data))
        hi = max(s['p_vaddr'] + s['p_memsz'] for s in elf.iter_segments() if s['p_type'] == 'PT_LOAD')
        self.uc.mem_map(BASE, (hi + 0xFFFF) & ~0xFFFF)
        for s in elf.iter_segments():
            if s['p_type'] == 'PT_LOAD':
                self.uc.mem_write(BASE + s['p_vaddr'], data[s['p_offset']:s['p_offset'] + s['p_filesz']])
        for sec in elf.iter_sections():
            if sec.name == '.rel.dyn':
                for r in sec.iter_relocations():
                    if r['r_info_type'] != 23:                        # R_ARM_RELATIVE only: the library has no imports
                        raise AssertionError('relocation type %d' % r['r_info_type'])
                    a = BASE + r['r_offset']
                    v = struct.unpack('<I', self.uc.mem_read(a, 4))[0]
                    self.uc.mem_write(a, struct.pack('<I', (v + BASE) & 0xFFFFFFFF))
        dyn = {t.entry.d_tag: t.entry.d_val for t in elf.get_section_by_name('.dynamic').iter_tags()}
        self.init = []
        if 'DT_INIT_ARRAY' in dyn:
            for k in range(dyn['DT_INIT_ARRAYSZ'] // 4):
                self.init.append(struct.unpack('<I', self.uc.mem_read(BASE + dyn['DT_INIT_ARRAY'] + 4 * k, 4))[0])
        self.uc.mem_map(STACK - STACK_SZ, STACK_SZ + 0x1000)
        self.uc.mem_map(RET, 0x1000)
        self.uc.hook_add(UC_HOOK_INTR, self.svc)

    def cstr(self, a):
        b = bytearray()
        while len(b) < 512:
            c = self.uc.mem_read(a + len(b), 1)
            if c == b'\0':
                break
            b += c
        return b.decode()

    def svc(self, uc, intno, _):
        from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R7
        if intno != 2:
            self.bad = 'interrupt %d' % intno
            uc.emu_stop()
            return
        n = uc.reg_read(UC_ARM_REG_R7)
        a = [uc.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5)]
        try:
            r = self.sys(n, a)
        except Exception as exc:  # noqa: BLE001
            self.bad = 'syscall %d: %r' % (n, exc)
            uc.emu_stop()
            return
        self.calls.append((n, r))
        uc.reg_write(UC_ARM_REG_R0, r & 0xFFFFFFFF)

    def sys(self, n, a):
        cam = self.cam
        if n == 5:                                                    # open
            path, flags = self.cstr(a[0]), a[1]
            fd = self.next_fd
            if path == '/dev/mem':
                if not cam.devmem:
                    return -ENOENT
                self.fds[fd] = ('mem', flags & 3)
            elif flags & 0x40:                                        # O_CREAT
                d = path.rsplit('/', 1)[0]
                if path in cam.created or path in cam.files:
                    return -EEXIST
                if d not in cam.dirs:
                    return -ENOENT
                if path not in RESULT_PATHS or not flags & 0x80:      # only the result file, only with O_EXCL
                    raise AssertionError('creates ' + path)
                cam.created[path] = bytearray()
                self.fds[fd] = ('out', path)
            else:
                if flags & 3:
                    raise AssertionError('opens %s for writing' % path)
                if path not in cam.files:
                    return -ENOENT
                self.fds[fd] = ('file', cam.files[path], 0)
            self.next_fd += 1
            return fd
        if n == 6:                                                    # close
            return 0 if self.fds.pop(a[0], None) else -EBADF
        if n == 3:                                                    # read
            f = self.fds.get(a[0])
            if not f or f[0] != 'file':
                return -EBADF
            chunk = f[1][f[2]:f[2] + a[2]]
            self.uc.mem_write(a[1], chunk)
            self.fds[a[0]] = ('file', f[1], f[2] + len(chunk))
            return len(chunk)
        if n == 4:                                                    # write
            f = self.fds.get(a[0])
            if not f or f[0] != 'out':
                raise AssertionError('write to fd %d (%r)' % (a[0], f and f[0]))
            cam.created[f[1]] += self.uc.mem_read(a[1], a[2])
            return a[2]
        if n in (180, 181):                                           # pread64 / pwrite64 (offset in r4:r5)
            f = self.fds.get(a[0])
            if not f or f[0] != 'mem':
                return -EBADF
            off = a[4] | (a[5] << 32)
            if n == 180:
                b = cam.rd(off, a[2])
                if b is None:
                    return -EFAULT
                self.uc.mem_write(a[1], b)
                return a[2]
            if f[1] != 2:
                raise AssertionError('pwrite on a read-only /dev/mem')
            if cam.fail_write_at is not None and len(cam.writes) == cam.fail_write_at:
                cam.writes.append((off, None))
                return -EFAULT
            data = bytes(self.uc.mem_read(a[1], a[2]))
            if not cam.wr(off, data):
                return -EFAULT
            cam.writes.append((off, data))
            return a[2]
        if n == 201:
            return 0                                                  # geteuid32: root
        if n == 20:
            return 1234                                               # getpid
        if n == 118:
            return 0                                                  # fsync
        raise AssertionError('system call %d is not one the helper may make' % n)

    def go(self):
        from unicorn import UcError
        from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP
        for fn in self.init:
            self.uc.reg_write(UC_ARM_REG_SP, STACK - 0x100)
            self.uc.reg_write(UC_ARM_REG_LR, RET)
            try:
                self.uc.emu_start(fn, RET, count=200_000_000)
            except UcError as exc:
                self.bad = 'fault %s at pc %#x' % (exc, self.uc.reg_read(UC_ARM_REG_PC))
            if self.bad:
                break
            if self.uc.reg_read(UC_ARM_REG_PC) != RET:
                self.bad = 'did not return (pc %#x)' % self.uc.reg_read(UC_ARM_REG_PC)
        return self


def run(level, cam, lib=None):
    # one session: the kit's runner deletes the result file after reading it, so each run starts without one
    cam.created.clear()
    cam.writes.clear()
    r = Run(lib or LIBS[level], cam).go()
    text = b''.join(bytes(v) for v in cam.created.values()).decode('utf8', 'replace')
    return r, text


def audit(path):
    """Static facts of a built library: imports, every instruction of .text, FP/SIMD instructions, and the system call
    numbers loaded into r7 before each svc (as emu_m3og.py's audit)."""
    import capstone
    from elftools.elf.elffile import ELFFile
    elf = ELFFile(io.BytesIO(Path(path).read_bytes()))
    dyn = elf.get_section_by_name('.dynamic')
    needed = [t.needed for t in dyn.iter_tags() if t.entry.d_tag == 'DT_NEEDED']
    undefined = [s.name for s in elf.get_section_by_name('.dynsym').iter_symbols() if s['st_shndx'] == 'SHN_UNDEF' and s.name]
    text = elf.get_section_by_name('.text')
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
    d, base = text.data(), text['sh_addr']
    ins, off, undecoded = [], 0, 0
    while off < len(d):
        got = False
        for i in md.disasm(d[off:], base + off):
            ins.append(i)
            got = True
            off = i.address + i.size - base
        if not got:
            undecoded += 4
            off += 4
    fp = [i for i in ins if i.mnemonic.startswith('v') or i.mnemonic in ('fmrx', 'fmxr', 'mcr', 'mrc', 'cdp', 'ldc', 'stc')]

    def writes_r7(p):
        ops = p.op_str.replace(' ', '')
        if p.mnemonic.startswith(('pop', 'ldm')) and 'r7' in ops:
            return True
        return ops.split(',')[0] == 'r7' and not p.mnemonic.startswith(('cmp', 'cmn', 'tst', 'teq', 'str', 'push', 'b'))

    def imm_r7(p):
        ops = p.op_str.replace(' ', '')
        return int(ops.split('#')[1], 0) if p.mnemonic in ('mov', 'movw') and ops.startswith('r7,#') else None

    all_imm = {imm_r7(i) for i in ins} - {None}
    calls = set()
    for k, p in enumerate(ins):
        v = imm_r7(p)
        if v is None:
            continue
        for q in ins[k + 1:k + 400]:
            if q.mnemonic == 'svc':
                calls.add(v)
                break
            ops = q.op_str.replace(' ', '')
            if writes_r7(q) or (q.mnemonic in ('bx', 'pop') and ('lr' in ops or 'pc' in ops)):
                break
    return {'needed': needed, 'undefined': undefined, 'insns': len(ins), 'undecoded': undecoded, 'fp_simd': len(fp),
            'syscalls': calls, 'r7_immediates': all_imm, 'svc': sum(1 for i in ins if i.mnemonic == 'svc')}


def main():
    if not available():
        print('emu_zvog: needs unicorn, pyelftools, capstone, the design og_zve10_v1.json and the 2.03 av-cam.bin (%s); '
              'not here, nothing checked' % AVCAM)
        sys.exit(2)
    d = design()
    blocks = {n: (int(b['va'], 16), bytes.fromhex(b['stock']), {s: bytes.fromhex(t) for s, t in b['targets'].items()})
              for n, b in d['blocks'].items()}
    P = lambda va: va - PHYS_DELTA - MEM_BASE   # noqa: E731  (model offset of a VA)
    if '--show' in sys.argv:
        _r, text = run(sys.argv[sys.argv.index('--show') + 1], Camera())
        print(text)
        return
    results = []

    def check(cond, what):
        results.append((bool(cond), what))
        print('%-4s %s' % ('pass' if cond else 'FAIL', what))

    def target_mem(step):
        """the stock model's memory with every block at step's bytes (stock where the step leaves it)"""
        m = bytearray(stock)
        for va, st, tg in blocks.values():
            m[P(va):P(va) + len(st)] = tg.get(step, st)
        return m

    def state_bytes(m):
        return {n: bytes(m[P(va):P(va) + len(st)]) for n, (va, st, _tg) in blocks.items()}

    def may_go_over(step, state):
        """the helper's rule: every byte now is the stock byte or step's byte"""
        for va, st, tg in blocks.values():
            now, want = tg.get(state, st), tg.get(step, st)
            if any(c != s and c != w for c, s, w in zip(now, st, want)):
                return False
        return True

    stock = Camera().mem
    build = d['build_id']
    # 1. dump on a stock camera
    cam = Camera()
    r, t = run('dump', cam)
    lines = t.split('\n')
    check(not r.bad, 'dump: runs to the end (%s)' % (r.bad or 'ok'))
    check(lines[0] == 'zvog zvog_v1 level dump for ZV-E10 2.03' and lines[1] == 'build ' + build,
          'dump: header names the ZV-E10 2.03, second line is the design\'s build id %s' % build)
    check(all(build.encode() in p.read_bytes() for p in LIBS.values()), 'all %d libraries carry the design\'s build id' % len(LIBS))
    check('VERDICT READY (stock)' in t and t.count('SAME as the 2.03 file') == 4 and t.count('  matches 2.03') == 16,
          'dump: LIRO header + 3 code ranges SAME, 16 image pages match, verdict READY (stock)')
    check(t.count('  STOCK\n') == len(blocks) == 18, 'dump: all %d blocks STOCK' % len(blocks))
    check(not cam.writes and cam.mem == stock, 'dump: memory untouched, no pwrite')
    check(t.count('== mem ') == 11 + len(blocks) and '!! read failed' not in t, 'dump: 11 table ranges and the %d blocks copied' % len(blocks))
    check('12:34:56' not in t and 'xx:xx:xx:xx:xx:xx' in t and 'Serial\t\t: (not copied by zvog)' in t and '0123456789abcdef' not in t,
          'dump: MAC addresses blanked in the logs, the CPU serial not copied')
    check('[DrvSgc0Start]mode4' in t and t.count('as expected, written up to') == 2 and 'camlog subsystem phys 0x03173054' in t,
          'dump: the camera core\'s log areas found where the 2.03 layout says, both copied')
    check(t.rstrip().split('\n')[-1].startswith('== done') and '\n!! ' not in t, 'dump: ends with the done line, no "!!" line')
    # 2. every test on a stock camera, then put back
    for step in STEPS:
        cam = Camera()
        r, t = run(step, cam)
        want = target_mem(step)
        changed = [i for i in range(len(want)) if want[i] != stock[i]]
        check(not r.bad and 'DONE: ' in t and 'NOT DONE' not in t and t.count('VERDICT ') == 2
              and t.split('VERDICT ')[1].startswith('READY (stock)') and t.split('VERDICT ')[2].startswith('READY (test %s applied)' % step[4:]),
              '%s on stock: DONE, verdict READY (stock) then READY (test %s applied)' % (step, step[4:]))
        check(cam.mem == want, '%s: memory equals the design\'s bytes exactly (%d bytes changed, all inside blocks)' % (step, len(changed)))
        n = int(t.split('DONE: ')[1].split()[0], 16)
        check(n == len(changed) and sum(len(w[1]) for w in cam.writes) == len(changed),
              '%s: the helper wrote %d bytes = the bytes that differ' % (step, n))
        r2, t2 = run(step, cam)
        check(not r2.bad and 'NOTHING TO DO' in t2 and cam.mem == want, '%s again: NOTHING TO DO, memory unchanged' % step)
        r3, t3 = run('putback', cam)
        check(not r3.bad and 'DONE: ' in t3 and cam.mem == stock and t3.split('VERDICT ')[-1].startswith('READY (stock)'),
              '%s then putback: DONE, memory equals 2.03 again byte for byte' % step)
    cam = Camera()
    r, t = run('putback', cam)
    check(not r.bad and 'NOTHING TO DO' in t and cam.mem == stock and not cam.writes, 'putback on stock: NOTHING TO DO, no pwrite')
    # 3. every test over every other: goes only where the helper's rule allows, and then lands exactly on its bytes
    for a in STEPS:
        for b in STEPS:
            if a == b:
                continue
            cam = Camera()
            cam.mem[:] = target_mem(a)
            r, t = run(b, cam)
            if may_go_over(b, a):
                ok = not r.bad and 'DONE: ' in t and 'NOT DONE' not in t and cam.mem == target_mem(b)
                check(ok, '%s over %s: goes (every byte is stock or %s\'s) and lands on %s\'s bytes' % (b, a, b, b))
            else:
                ok = not r.bad and 'NOT DONE: block ' in t and 'another test is applied' in t and cam.mem == target_mem(a) and not cam.writes
                check(ok, '%s over %s: refused (another test is applied), nothing written' % (b, a))
            r, t = run('putback', cam)
            check(not r.bad and cam.mem == stock, '%s over %s, then putback: 2.03 again' % (b, a))
    # 4. refusals and failures
    cam = Camera()
    a = 0x63798000 + 0x123
    cam.mem[P(a)] ^= 0xFF
    for step in ('test4', 'putback'):
        r, t = run(step, cam)
        check(not r.bad and 'VERDICT NOT READY (av-cam is not where or what the 2.03 file says)' in t and 'NOT DONE: av-cam identity' in t
              and not cam.writes and 'DIFFERS from the 2.03 file' in t, '%s with one code byte changed: NOT READY, nothing written' % step)
    cam = Camera()
    cam.mem[AV_PHYS - MEM_BASE + 4] ^= 1
    r, t = run('test2', cam)
    check(not r.bad and 'lirohdr' in t and '== blocks' not in t and not cam.writes, 'LIRO header differs (another firmware): no block read, nothing written')
    r, t = run('dump', cam)
    check(not r.bad and '== mem ' not in t and '== klog' in t, 'LIRO header differs: the dump copies no av-cam range, still the kernel log')
    cam = Camera(devmem=False)
    r, t = run('test1', cam)
    check(not r.bad and 'VERDICT NOT READY (no /dev/mem)' in t, 'no /dev/mem: NOT READY')
    cam = Camera(tmpfs=False)
    r, t = run('test1', cam)
    check(not r.bad and list(cam.created) == [RESULT_PATHS[1]] and 'DONE: ' in t, 'no /tmp_network: the result goes to /tmp/jiritsu, the step runs')
    cam = Camera()
    cam.files[RESULT_PATHS[0]] = b'old'
    r, t = run('test1', cam)
    check(not r.bad and not cam.created and not cam.writes and cam.mem == stock, 'an earlier result file is there: the helper does nothing at all')
    cam = Camera(runtime_rows=False)
    r, t = run('test1', cam)
    check(not r.bad and 'OTHER' in t and 'NOT DONE: block rt_16_hv' in t and not cam.writes,
          'runtime drive rows not as the constructor builds them (here zero): NOT DONE, nothing written')
    cam = Camera()
    va = blocks['cc_record_0a'][0]
    cam.mem[P(va) + 0x100] ^= 0x55
    r, t = run('test2', cam)
    check(not r.bad and 'OTHER' in t and 'NOT DONE: block cc_record_0a' in t and not cam.writes,
          'a camera-core record byte that is neither 2.03\'s nor a test\'s: NOT DONE, nothing written')
    r, t = run('putback', cam)
    check(not r.bad and 'NOT DONE: block cc_record_0a' in t and not cam.writes, 'the same for putback: it writes only stock or test bytes back')
    cam = Camera()
    run('test4', cam)
    nw = len(cam.writes)
    check(nw > 10, 'test4 writes in %d runs' % nw)
    for at in (0, nw // 2, nw - 1):
        cam = Camera()
        cam.fail_write_at = at
        r, t = run('test4', cam)
        check(not r.bad and 'putting back' in t and 'everything written was put back' in t and cam.mem == stock,
              'write failure at run %d of %d: rolled back, memory equals 2.03' % (at + 1, nw))
    # 5. the built files: size, no imports, no FP/SIMD instruction, no system call outside the list
    for n, p in LIBS.items():
        facts = audit(p)
        check(0 < p.stat().st_size <= 65520, '%s: %d bytes, fits one upload packet; sha256 %s' % (p.name, p.stat().st_size, hashlib.sha256(p.read_bytes()).hexdigest()[:16]))
        check(not facts['needed'] and not facts['undefined'] and facts['fp_simd'] == 0,
              '%s: no imports; %d instructions, none FP/SIMD' % (p.name, facts['insns']))
        allowed = {0, 3, 4, 5, 6, 20, 118, 180, 201} | ({181} if n != 'dump' else set())
        check(facts['syscalls'] <= allowed and (181 in facts['r7_immediates']) == (n != 'dump'),
              '%s: %d svc sites, system call numbers %s%s' % (p.name, facts['svc'], sorted(facts['syscalls']),
                                                             '' if n != 'dump' else ' (181 = pwrite64 never loaded in the read-only build)'))
    bad = [w for ok, w in results if not ok]
    print('\n%d checks, %d failed' % (len(results), len(bad)))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
