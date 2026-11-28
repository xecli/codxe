"""Check that the IW5 usermaps hook path takes no memory from the plugin's heap.

The code between the markers "// hook-path begin" and "// hook-path end" in src/game/iw5/mp/components/usermaps.cpp runs on
the game's threads (file opens, the fastfile reader). A heap block taken there can grow the plugin's heap into
title memory, which the kernel frees at title exit while the plugin stays loaded; candidate 18 then faulted
inside RtlAllocateHeap on the next launch (MP -> SP -> MP). This check fails on any heap user in that range and
on calls to helpers that return std::string.
Since C40 the asset registration hook in usermaps.cpp also calls OverridesNoteMapImage in overrides.cpp; that file
carries its own pair of markers around the function and is checked the same way.
Usage: python -I check-usermaps-hook-alloc.py <codxe source root>"""
import re, sys

root = sys.argv[1]
def check(path):
    text = open(path, encoding='utf-8').read()
    begin, end = text.find('// hook-path begin'), text.find('// hook-path end')
    if begin < 0 or end < begin:
        print('markers missing in ' + path)
        return 1
    body = text[begin:end]
    # Comments may name what is forbidden; only code counts. They are blanked, not removed, so a match keeps its place.
    code = re.sub(r'//[^\n]*', lambda c: ' ' * len(c.group(0)), body)
    forbidden = [
        (r'std::string', 'std::string'), (r'std::vector', 'std::vector'), (r'std::map', 'std::map'),
        (r'std::sort', 'std::sort (may allocate)'), (r'\bnew\s', 'new'), (r'\bmalloc\s*\(', 'malloc'),
        (r'\brealloc\s*\(', 'realloc'), (r'\bcalloc\s*\(', 'calloc'), (r'_aligned_malloc', '_aligned_malloc'),
        (r'\bstrdup\s*\(|_strdup\s*\(', 'strdup'), (r'sha256::ToHex', 'sha256::ToHex (returns std::string)'),
        (r'usermaps::ZoneNameFromFastfilePath', 'usermaps::ZoneNameFromFastfilePath (returns std::string)'),
        (r'usermaps::FastfilePath', 'usermaps::FastfilePath (returns std::string)'),
        (r'filesystem::JoinPath', 'filesystem::JoinPath (returns std::string)'),
        (r'Config::ResolveModPath', 'Config::ResolveModPath (returns std::string)'),
    ]
    problems = 0
    for pattern, name in forbidden:
        for m in re.finditer(pattern, code):
            line = text.count('\n', 0, begin + m.start()) + 1
            print('heap use on the hook path: %s (line %d)' % (name, line))
            problems += 1
    functions = len(re.findall(r'^\w[\w\s\*&:<>]*\([^;]*\)\s*\{', code, re.M))
    print('%s hook path: %d lines, %d functions, problems: %d' % (path.split('/')[-1], code.count('\n'), functions, problems))
    return problems


total = sum(check(root + '/src/game/iw5/mp/components/' + name) for name in ('usermaps.cpp', 'overrides.cpp'))
sys.exit(1 if total else 0)
