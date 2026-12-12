"""Every exact-site hook window is the span safetyhook relocates.

exact_attach::attach refuses a hook whose window is not the trampoline's copy of the original bytes, which is the first
instructions at the site that cover a 5-byte jump. This test finds each `mid image` site of tools/patch_sites.txt in its
attach file and the byte array that is its window: beside the site in an `{{site, bytes}, callback}` hook or a
`{site, bytes, callback}` row, never in a `checks` list, or in its row of an `image-rows` table. A window may be
`std::span(bytes).first(n)`. It decodes the window and checks that it ends where those instructions end. A site whose
window is built some other way (a length and a byte string in a row, a template) is listed as unchecked. It needs
capstone: it runs under re/tools/py when python3 has none, and skips when no Python has it.
"""

import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NATIVE = os.path.join(ROOT, 'native')
SITES = os.path.join(NATIVE, 'tools', 'patch_sites.txt')
PY = os.path.join(ROOT, 're', 'tools', 'py')
JUMP = 5

sys.path.insert(0, os.path.join(ROOT, 're', 'tools'))
import sigdecl  # noqa: E402

ENTRY = re.compile(r'^(core/capacity/\S+): .*=> mid (.*)$')
ARRAY = re.compile(r'\b(?:std::)?uint8_t\s+(\w+)\s*\[\s*\w*\s*\]\s*=\s*\{([^}]*)\}')
WORD = re.compile(r'[A-Za-z_]\w*|0[xX][0-9A-Fa-f]+')


def groups(text):
    """(start, end) of every brace group, end past its closing brace."""
    out, stack = [], []
    for k, ch in enumerate(text):
        if ch == '{':
            stack.append(k)
        elif ch == '}' and stack:
            out.append((stack.pop(), k + 1))
    return out


def arrays(text):
    return {m.group(1): bytes(int(v, 0) for v in m.group(2).split(',') if v.strip()) for m in ARRAY.finditer(text)}


def window_bytes(group, known):
    """The window a hook group names: its one byte array, or the first n bytes of std::span(array).first(n)."""
    first = re.search(r'std::span\((\w+)\)\.first\((\w+)\)', group)
    if first and first.group(1) in known:
        return known[first.group(1)][:int(first.group(2), 0)]
    names = [w for w in WORD.findall(group) if w in known]
    return known[names[0]] if len(names) == 1 else None


def windows_of(text, token, table):
    """(label, window) for each hook use of token, window None when the use names no single byte array; [] when the
    file builds the token's hooks some other way."""
    known = arrays(text)
    spans = groups(text)

    def parent(g):
        outer = [o for o in spans if o[0] < g[0] and g[1] < o[1]]
        return min(outer, key=lambda o: o[1] - o[0]) if outer else None

    def in_checks(g):
        p = parent(g)
        while p:
            head = text[max(0, p[0] - 40):p[0]]
            if re.search(r'checks\s*(\[\s*\])?\s*=?\s*$', head):
                return True
            if ';' in text[p[0]:p[1]]:
                return False
            p = parent(p)
        return False

    out = []
    if table:
        m = re.search(r'\b%s\s*(?:\[\s*\w*\s*\]\s*=\s*)?\{' % re.escape(token), text)
        if not m:
            return []
        start = m.end() - 1
        end = next(e for s, e in spans if s == start)
        rows = [(s, e) for s, e in spans if start < s and e < end]
        top = [r for r in rows if not any(o[0] < r[0] and r[1] < o[1] for o in rows)]
        if len(top) == 1 and any(top[0][0] < r[0] for r in rows):
            inner = [r for r in rows if top[0][0] < r[0] and r[1] < top[0][1]]
            top = [r for r in inner if not any(o[0] < r[0] and r[1] < o[1] for o in inner)]
        for s, e in top:
            if any(w in known for w in WORD.findall(text[s:e])):
                out.append((text[s:e].strip()[:60], window_bytes(text[s:e], known)))
        return out
    for m in re.finditer(r'(?<![\w])%s(?![\w])' % re.escape(token), text):
        inside = [(s, e) for s, e in spans if s < m.start() < e and ';' not in text[s:e]]
        if not inside:
            continue
        g = min(inside, key=lambda x: x[1] - x[0])
        body = text[g[0] + 1:g[1] - 1]
        if in_checks(g) or not any(w in known for w in WORD.findall(body)):
            continue
        p = parent(g)
        hook = p and ';' not in text[p[0]:p[1]] and text[p[0] + 1:g[0]].strip() == '' and re.match(
            r'\s*,\s*[A-Za-z_][\w:<>]*\s*}', text[g[1]:p[1]])
        row = len([x for x in body.split(',') if x.strip()]) >= 3
        if hook or row:
            out.append(('', window_bytes(body, known)))
    return out


def relocated(code, cs):
    """The length safetyhook copies at a site starting with code: whole instructions until 5 bytes, or None."""
    n = 0
    for insn in cs.disasm(code, 0):
        n += insn.size
        if n >= JUMP:
            return n
    return None


def main():
    from capstone import Cs, CS_ARCH_X86, CS_MODE_64
    cs = Cs(CS_ARCH_X86, CS_MODE_64)
    failures, unchecked, checked = [], [], 0
    for line in open(SITES):
        m = ENTRY.match(line.strip())
        if not m:
            continue
        path = os.path.join(NATIVE, 'src', m.group(1))
        text = sigdecl.strip_comments(open(path).read())
        words = m.group(2).split()
        k = 0
        while k < len(words):
            if words[k] not in ('image', 'image-rows'):
                k += 1
                continue
            table = words[k] == 'image-rows'
            k += 2
            while k < len(words) and words[k] not in ('image', 'image-rows'):
                token = words[k].partition(':')[0]
                k += 1
                found = windows_of(text, token, table)
                if not found:
                    unchecked.append(f'{m.group(1)}: {token}')
                    continue
                for where, window in found:
                    label = f'{m.group(1)}: {token}' + (f' row {where}' if where else '')
                    if window is None:
                        unchecked.append(f'{label} (its group names several byte arrays)')
                        continue
                    checked += 1
                    need = relocated(window, cs)
                    if need != len(window):
                        failures.append(f'{label}: the window has {len(window)} bytes, the hook relocates '
                                        f'{need if need else "past them"}')
    for u in unchecked:
        print('unchecked', u)
    for f in failures:
        print('FAIL', f)
    print(f'{checked} hook windows checked, {len(failures)} wrong, {len(unchecked)} sites built another way')
    return 1 if failures or not checked else 0


if __name__ == '__main__':
    try:
        import capstone  # noqa: F401
    except ImportError:
        if os.environ.get('HOOK_WINDOWS_CHILD'):
            sys.exit(1)
        probe = subprocess.run([PY, '-c', 'import capstone'], capture_output=True)
        if probe.returncode:
            print('skipped: no Python with capstone (re/tools/py)')
            sys.exit(0)
        env = dict(os.environ, HOOK_WINDOWS_CHILD='1')
        sys.exit(subprocess.run([PY, '-I', os.path.abspath(__file__)], env=env).returncode)
    sys.exit(main())
