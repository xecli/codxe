"""Checks that keep an IW5 build safe for Xbox Live sign-in.

Xbox Live sign-in, the guide and the profile pages take their memory from the console's system pool (4 KB pages,
about 340 free at the MW3 main menu). The plugin is a system module: its image, anything its constructors allocate
and every thread it creates on a system thread come out of that pool. Builds that took pages there made sign-in fail
(d0000017, 8015190E with "XBL timeout triggered") or froze the console. Three checks, each one a sub-command:

  source <codxe source root>
      Every call that can take whole pages or create a thread (XPhysicalAlloc, VirtualAlloc, ExCreateThread, ...) in
      the code an IW5 launch runs must be listed in ALLOWED below, with the reason it is safe. A new call site fails
      until it is reviewed and listed.

  image <codxe.exe before imagexex> [more .exe ...]
      The image's size in memory (PE SizeOfImage) must not exceed IMAGE_BUDGET_BYTES. The image is resident system
      memory from boot; fixed tables in .data or .bss grow it without any allocation call.

  log <codxe.log from the console> [more logs ...]
      The lines CodXe writes at each launch: its start took no system pages, the first main menu was not below the
      risk level (below the floor but above it is the build's "low" verdict: a pass with a note),
      the page arena came from title memory, the pool never ran nearly dry, and the frame thread never stopped for
      long while the title was at the frontend.

  stock <codxe source root> <TU24 default_mp image as a PE .exe>
      Every "address and the stock words expected there" pair in the IW5 sources (NAME_ADDRESS with NAME_PROLOGUE,
      NameAddress with NameWords, and {0x82......, {words}} table rows) is read from the title image. A pair that
      does not match was taken from another image: on the console its check refuses and the feature is silently
      off (once seen with PMem_Init: no page arena and no CUSTOM MAPS page).

Exit code 0 when everything passes, 1 otherwise. Usage: python -I check-live-safety.py <sub-command> <path> [...]"""
import os, re, struct, sys

# (file, call) -> (count, why it cannot take system pages). Paths are relative to the source root.
ALLOWED = {
    ('src/common/log.cpp', 'ExCreateThread'): (2, 'the log writer and the debug-link printer: two system threads, '
                                                  'created once per boot, before "plugin start" is measured'),
    ('src/notifications.cpp', 'ExCreateThread'): (2, 'the start-up notice: one title thread per notice and one system '
                                                     'thread at module load, both end'),
    ('src/xbox360.cpp', 'ExCreateThread'): (1, 'a toast: a title thread that ends after XNotifyQueueUI'),
    ('src/game/iw5/mp/components/asset_pools.cpp', 'XPhysicalAlloc'): (1, 'behind CodxeMemoryAllows: title threads '
                                                                          'only'),
    ('src/game/iw5/mp/components/overrides.cpp', 'XPhysicalAlloc'): (2, 'the image dump command, behind '
                                                                        'CodxeMemoryAllows, freed before it returns'),
    ('src/game/iw5/mp/components/weapon_packs.cpp', 'XPhysicalAlloc'): (1, 'TitleAlloc: refuses unless the thread is '
                                                                           'a title thread'),
}
CALLS = ['XPhysicalAllocEx', 'XPhysicalAlloc', 'XMemAllocDefault', 'XMemAlloc', 'VirtualAllocEx', 'VirtualAlloc',
         'MmAllocatePhysicalMemoryEx', 'MmAllocatePhysicalMemory', 'NtAllocateVirtualMemory', 'ExAllocatePoolWithTag',
         'ExAllocatePoolTypeWithTag', 'ExAllocatePool', 'HeapCreate', 'RtlCreateHeap', 'ExCreateThread',
         'CreateThread', '_beginthreadex', '_beginthread', 'XamAlloc', 'MmCreateKernelStack']
# The code of other games' plugins never runs in an MW3 launch.
OTHER_GAMES = re.compile(r'^src/game/(?!iw5/)')
# The image (every game's plugin linked in) is 0x33FC00 bytes, 831 pages; with it the console has 384 system pages
# free at plugin start and 338 to 340 at the MW3 main menu. Room for 16 more pages; raise it only together with the
# main-menu figure of a console run of the larger build.
IMAGE_BUDGET_BYTES = 0x34E000
# The same figures as weapon_packs.h (CODXE_LIVE_INIT_MAX_PAGES, CODXE_LIVE_FLOOR_PAGES, CODXE_LIVE_RISK_PAGES).
# FLOOR is the comfortable level; a launch without a reboot has about 240 and Xbox Live sign-in works there. Below
# RISK sign-in has failed on the console.
INIT_MAX_PAGES, FLOOR_PAGES, RISK_PAGES = 8, 280, 200
# A pool this low at the frontend is one sign-in away from empty; the frame thread must not stop this long there.
DANGER_PAGES, STALL_SECONDS = 48, 3.0


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    return re.sub(r'//[^\n]*', lambda m: ' ' * len(m.group(0)), text)


def check_source(root):
    found, problems = {}, 0
    for base, _, files in os.walk(os.path.join(root, 'src')):
        for name in files:
            if not name.endswith(('.cpp', '.h', '.inl', '.inc')):
                continue
            path = os.path.join(base, name)
            rel = os.path.relpath(path, root).replace('\\', '/')
            if OTHER_GAMES.match(rel):
                continue
            code = strip_comments(open(path, encoding='utf-8', errors='replace').read())
            for call in CALLS:
                for m in re.finditer(r'(?<![\w:])' + re.escape(call) + r'\s*\(', code):
                    line = code.count('\n', 0, m.start()) + 1
                    text = code[code.rfind('\n', 0, m.start()) + 1:m.start()]
                    if re.search(r'\b(NTSYSAPI|WINAPI|NTAPI|extern)\b', text):
                        continue  # a declaration
                    found.setdefault((rel, call), []).append(line)
    for key in sorted(found):
        lines = found[key]
        allowed = ALLOWED.get(key)
        if not allowed:
            print('FAIL %s: %s at line(s) %s is not listed: say why it cannot take system pages, then list it'
                  % (key[0], key[1], ', '.join(map(str, lines))))
            problems += 1
        elif len(lines) != allowed[0]:
            print('FAIL %s: %s is called %d time(s) (line(s) %s), %d listed' %
                  (key[0], key[1], len(lines), ', '.join(map(str, lines)), allowed[0]))
            problems += 1
    for key in sorted(ALLOWED):
        if key not in found:
            print('FAIL %s: %s is listed and no longer called: take it off the list' % key)
            problems += 1
    # The guard itself: a block is only ever given on a title thread.
    guard = open(os.path.join(root, 'src/game/iw5/mp/components/weapon_packs.cpp'), encoding='utf-8').read()
    if 'known && titleThread && free >= pages + floor' not in guard:
        print('FAIL weapon_packs.cpp: CodxeMemoryAllows no longer refuses system threads')
        problems += 1
    print('source: %d call site(s) in %d group(s), problems: %d' % (sum(map(len, found.values())), len(found), problems))
    return problems


def check_image(path):
    data = open(path, 'rb').read(4096)
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    if data[:2] != b'MZ' or data[pe:pe + 4] != b'PE\0\0':
        print('FAIL %s: not a PE image (give the .exe the linker wrote, not the .xex)' % path)
        return 1
    size = struct.unpack_from('<I', data, pe + 24 + 56)[0]
    ok = size <= IMAGE_BUDGET_BYTES
    print('%s image %s: %u bytes in memory (%u pages), budget %u' %
          ('ok  ' if ok else 'FAIL', os.path.basename(path), size, size // 4096, IMAGE_BUDGET_BYTES))
    return 0 if ok else 1


def check_stock(root, image_path):
    d = open(image_path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    if d[:2] != b'MZ' or d[pe:pe + 4] != b'PE\x00\x00':
        print('FAIL %s: not a PE image' % image_path)
        return 1
    count, optional = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
    base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
    sections = [struct.unpack_from('<IIII', d, pe + 24 + optional + 40 * i + 8) for i in range(count)]

    def words(address, n):
        for vsize, va, rsize, raw in sections:
            if va <= address - base and address - base + 4 * n <= va + rsize:
                return list(struct.unpack_from('>%dI' % n, d, raw + address - base - va))
        return None

    def hexes(text):
        return [int(w, 16) for w in re.findall(r'0x([0-9A-Fa-f]{8})u?', text)]

    pairs, problems = [], 0
    for base_dir, _, files in os.walk(os.path.join(root, 'src', 'game', 'iw5')):
        for name in files:
            if not name.endswith(('.cpp', '.h')):
                continue
            rel = os.path.relpath(os.path.join(base_dir, name), root).replace(os.sep, '/')
            code = strip_comments(open(os.path.join(base_dir, name), encoding='utf-8', errors='replace').read())
            for m in re.finditer(r'\b(\w+?)(_ADDRESS|Address)\s*=\s*0x([0-9A-Fa-f]{8})u?\b', code):
                suffix = '_PROLOGUE' if m.group(2) == '_ADDRESS' else 'Words'
                w = re.search(r'\b' + m.group(1) + suffix + r'\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}', code)
                if w:
                    pairs.append((rel, m.group(1), int(m.group(3), 16), hexes(w.group(1))))
            for m in re.finditer(r'\{\s*0x(8[23][0-9A-Fa-f]{6})u?\s*,\s*\{((?:\s*0x[0-9A-Fa-f]{8}u?\s*,?)+)\s*\}', code):
                pairs.append((rel, 'table row', int(m.group(1), 16), hexes(m.group(2))))
    for rel, name, address, expected in pairs:
        actual = words(address, len(expected))
        if actual != expected:
            print('FAIL %s: %s at %08X expects %s, the image holds %s' %
                  (rel, name, address, ' '.join('%08X' % w for w in expected),
                   ' '.join('%08X' % w for w in actual) if actual else 'nothing (not in the image file)'))
            problems += 1
    names = set(name for _, name, _, _ in pairs)
    if 'PMEM_INIT' not in names or 'PickerPoolTake' not in names:
        print('FAIL: the page arena pairs (PMEM_INIT, PickerPoolTake) were not found in the sources')
        problems += 1
    print('stock: %d address/words pair(s) read from %s, problems: %d' %
          (len(pairs), os.path.basename(image_path), problems))
    return problems


def check_log(path):
    problems, notes = [], []
    took = menu = None
    arena = live = None
    lowest, last_cost, frontend, proxy, step = None, None, True, None, None
    version = ''
    for n, raw in enumerate(open(path, encoding='utf-8', errors='replace'), 1):
        line = raw.rstrip('\n')
        if n == 1 or (not version and 'CodXe' in line and 'built' in line):
            version = line.strip()[:120]
        m = re.match(r'(\d+\.\d+) ', line)
        t = float(m.group(1)) if m else None
        m = re.search(r'init: system pages (\d+) before, (\d+) after \(CodXe took (-?\d+)\)', line)
        if m:
            took = int(m.group(3))
        m = re.search(r'after init: system pages (\d+) free', line)
        if m and took is None:
            start = re.search(r'plugin start: system pages (\d+) free', open(path, encoding='utf-8', errors='replace').read())
            if start:
                took = int(start.group(1)) - int(m.group(1))
        m = re.search(r'\[Memory\] main menu: system pages (\d+) free', line)
        if m and menu is None:
            menu = int(m.group(1))
        m = re.search(r'\[Memory\] [^:]*: system pages (\d+) free.*\(process type 1\)', line)
        if m and proxy is None:
            proxy = int(m.group(1))
        m = re.search(r'Live check (ok|low|FAILED)[^:]*: (.*)', line)
        if m and live is None:
            live = (m.group(1), m.group(2))
            m2 = re.search(r'(\d+) system pages free at the main menu', line)
            if m2 and menu is None:
                menu = int(m2.group(1))
        if 'page arena: ' in line and 'of title memory' in line:
            arena = 'title'
        if 'page arena not taken' in line or ('PMem_Init' in line and 'not hooked' in line):
            arena = line[line.find('[CustomMaps]'):][:160]
        if 'page arena compiled out' in line:
            arena = 'compiled out'
        m = re.search(r'arena step (\d)', line)
        if m:
            step = int(m.group(1))
        if 'step=page-arena-call XPhysicalAlloc' in line:
            arena = 'system pool (XPhysicalAlloc at plugin start)'
        if 'in a match' in line:
            frontend = False
        elif 'at the frontend' in line or 'main menu' in line:
            frontend = True
        for m in re.finditer(r'system pages (\d+) free|low-water mark: (\d+) free', line):
            v = int(m.group(1) or m.group(2))
            if lowest is None or v < lowest[0]:
                lowest = (v, n)
        if '[Cost] 10 s' in line and t is not None:
            if last_cost is not None and frontend and t - last_cost > 10.0 + STALL_SECONDS:
                problems.append('line %d: the frame thread stopped for about %.1f s at the frontend (cost lines %.1f s '
                                'apart)' % (n, t - last_cost - 10.0, t - last_cost))
            last_cost = t
        if 'guard:' in line and 'refused' in line:
            notes.append('line %d: %s' % (n, line[line.find('guard:'):][:140]))
    if took is None:
        problems.append('no "init: ... (CodXe took n)" or "after init" line: not a log of a build with the memory lines')
    elif took > INIT_MAX_PAGES:
        problems.append('CodXe took %d system pages at start (limit %d)' % (took, INIT_MAX_PAGES))
    if menu is None and proxy is not None:
        menu = proxy
        notes.append('no main-menu line: the first frame-thread figure (%d) stands for it' % proxy)
    if menu is None:
        problems.append('no main-menu figure ("[Memory] main menu" or "Live check"): the run did not reach the menu')
    elif menu < RISK_PAGES:
        problems.append('%d system pages free at the first main menu (risk below %d)' % (menu, RISK_PAGES))
    elif menu < FLOOR_PAGES:
        notes.append('%d system pages free at the first main menu: low (below the floor %d, not below the risk level '
                     '%d; usual after a relaunch without a reboot)' % (menu, FLOOR_PAGES, RISK_PAGES))
    if live and live[0] == 'FAILED':
        problems.append('the build reported: Live check FAILED: ' + live[1][:120])
    if arena is None:
        notes.append('no page-arena line (custom maps module off, or an older build)')
    elif arena == 'compiled out':
        notes.append('the fallback build: page arena compiled out, no CUSTOM MAPS page')
    elif arena != 'title':
        problems.append('custom maps page arena: ' + arena)
    if step is not None and step != 6:
        problems.append('the launch stopped inside the PMem_Init hook: the last line is arena step %d of 6' % step)
    if lowest and lowest[0] < DANGER_PAGES:
        problems.append('the system pool went down to %d free pages (line %d): below %d the next sign-in can empty it'
                        % (lowest[0], lowest[1], DANGER_PAGES))
    print('%s log %s' % ('FAIL' if problems else 'ok  ', os.path.basename(path)))
    print('     %s' % version)
    print('     start took %s, first main menu %s, lowest %s, arena %s, build verdict %s' %
          (took, menu, lowest[0] if lowest else None, arena, live[0] if live else 'none (older build)'))
    for p in problems:
        print('     FAIL: ' + p)
    for p in notes:
        print('     note: ' + p)
    return len(problems)


def main(argv):
    if len(argv) == 4 and argv[1] == 'stock':
        return 1 if check_stock(argv[2], argv[3]) else 0
    if len(argv) < 3 or argv[1] not in ('source', 'image', 'log'):
        print(__doc__)
        return 2
    check = {'source': check_source, 'image': check_image, 'log': check_log}[argv[1]]
    return 1 if sum(check(p) for p in argv[2:]) else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
