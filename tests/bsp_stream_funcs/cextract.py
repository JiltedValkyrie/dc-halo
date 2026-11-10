"""Tiny C top-level splitter + dependency closure used by tests/test_bsp_stream.py (a regex copy of level.c, done by name with brace
matching instead of by fixed marker text, so a changed function body or an added static helper is picked up without editing the test).

split_items(src)   -> list of Item (pp lines, function definitions / prototypes, variables, typedefs, enums), source order
Index(src)         -> name -> [Item]; closure(seeds, provided, skip) -> items in source order that the seeds need (transitively)
"""
import re

IDENT = re.compile(r"[A-Za-z_]\w*")
KEYWORDS = set("""auto break case char const continue default do double else enum extern float for goto if inline int long register
return short signed sizeof static struct switch typedef union unsigned void volatile while _Bool _Static_assert __attribute__
uint8_t uint16_t uint32_t uint64_t int8_t int16_t int32_t int64_t size_t NULL""".split())


def blank(src):
    """Same length: comments become spaces, string / char literal contents become spaces (quotes kept), newlines kept."""
    out = list(src)
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if c == '/' and i + 1 < n and src[i + 1] == '/':
            j = src.find('\n', i)
            j = n if j < 0 else j
            for k in range(i, j):
                out[k] = ' '
            i = j
        elif c == '/' and i + 1 < n and src[i + 1] == '*':
            j = src.find('*/', i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if src[k] != '\n':
                    out[k] = ' '
            i = j
        elif c == '"' or c == "'":
            j = i + 1
            while j < n and src[j] != c:
                if src[j] == '\\':
                    j += 1
                j += 1
            for k in range(i + 1, min(j, n)):
                if src[k] != '\n':
                    out[k] = ' '
            i = j + 1
        else:
            i += 1
    return ''.join(out)


def poc_branch(text, enabled=False):
    """Select marked crossplay branch, keeping source offsets and line numbers. The baseline #else is optional: a POC-only block
    without one (level.c's native postgame helpers) is all blank when disabled, never run on to the next block's #else."""
    pattern = re.compile(
        r'^#if [^\n]*/\* POC-ONLY BEGIN \*/\n(.*?)'
        r'(?:^#else /\* POC-ONLY BASELINE \*/\n(.*?))?'
        r'^#endif /\* POC-ONLY END \*/[^\n]*\n', re.M | re.S)
    def select(match):
        group = 1 if enabled else 2
        def blank_part(part):
            return ''.join('\n' if ch == '\n' else ' ' for ch in part)
        if match.group(group) is None:   # no baseline branch
            return blank_part(match.group(0))
        begin, end = match.span(group)
        return (blank_part(text[match.start():begin]) + match.group(group)
                + blank_part(text[end:match.end()]))
    return pattern.sub(select, text)


def multiplayer_branch(text, enabled=False):
    """Select known MP guards; preserve offsets, strings and unknown guards."""
    # A directive may open a multi-line comment. Removing only that directive
    # would leave an orphan comment tail; blank comments before projecting.
    original, clean = text, blank(text)
    chars = list(clean)
    for literal in re.finditer(r'"[^"]*"|\'[^\']*\'', clean):
        chars[literal.start():literal.end()] = original[literal.start():literal.end()]
    text = ''.join(chars)
    stack, active, output = [], True, []
    def empty(line):
        return ''.join('\n' if ch == '\n' else ' ' for ch in line)
    for line in text.splitlines(keepends=True):
        match = re.match(r'\s*#\s*(if|ifdef|ifndef|else|elif|endif)\b(.*)', line)
        if match:
            op, expression = match.groups()
            expression = expression.strip()
            keep = False
            if op in ('if', 'ifdef', 'ifndef'):
                condition = None
                if op == 'if':
                    normalized = re.sub(r'\s+', '', expression)
                    if normalized in ('DCE_MULTIPLAYER', 'defined(DCE_MULTIPLAYER)&&DCE_MULTIPLAYER'):
                        condition = enabled
                    elif not enabled and normalized.startswith('DCE_MULTIPLAYER&&'):
                        condition = False
                elif expression == 'DCE_MULTIPLAYER':
                    condition = op == 'ifdef'
                keep = active and condition is None
                stack.append((active, condition))
                active = active and condition is not False
            elif op == 'else' and stack:
                parent, condition = stack[-1]
                keep = parent and condition is None
                active = parent and condition is not True
            elif op == 'elif' and stack:
                parent, condition = stack[-1]
                keep = parent and condition is None
                active = parent and condition is not True
                stack[-1] = (parent, None if active else True)
            elif op == 'endif' and stack:
                active, condition = stack.pop()
                keep = active and condition is None
            output.append(line if keep else empty(line))
        else:
            output.append(line if active else empty(line))
    return ''.join(output)


class Item:
    __slots__ = ("kind", "start", "end", "text", "clean", "names", "order")

    def __repr__(self):
        return "<%s %s %d-%d>" % (self.kind, ",".join(self.names) or "-", self.start, self.end)


def _strip_attrs(head):
    while True:
        m = re.search(r"__attribute__\s*\(\(", head)
        if not m:
            return head
        i, depth = m.end() - 2, 0
        j = i
        while j < len(head):
            if head[j] == '(':
                depth += 1
            elif head[j] == ')':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        head = head[:m.start()] + ' ' + head[j + 1:]


def _drop_groups(text, open_c, close_c):
    out, depth = [], 0
    for ch in text:
        if ch == open_c:
            depth += 1
            if depth == 1:
                out.append(open_c)
        elif ch == close_c:
            depth -= 1
            if depth == 0:
                out.append(close_c)
        elif depth == 0:
            out.append(ch)
    return ''.join(out)


def _split_commas(text):
    parts, depth, cur = [], 0, []
    for ch in text:
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(''.join(cur))
            cur = []
        else:
            cur.append(ch)
    parts.append(''.join(cur))
    return parts


def _declarator_names(text):
    """Names declared by 'static float a, *b = x, c[3];' (without the trailing ;)."""
    text = _strip_attrs(text)
    text = _drop_groups(text, '{', '}')
    names = []
    for k, part in enumerate(_split_commas(text)):
        part = part.split('=')[0] if '=' in part else part
        m = re.search(r"\(\s*\*+\s*(\w+)\s*\)", part)
        if m:
            names.append(m.group(1))
            continue
        part = re.sub(r"\[[^\]]*\]", " ", part)
        ids = [x for x in IDENT.findall(part) if x not in KEYWORDS]
        if ids:
            names.append(ids[-1])
    return names


def item_names(kind, clean):
    t = clean.strip()
    if kind == "pp":
        m = re.match(r"#\s*define\s+(\w+)", t)
        return [m.group(1)] if m else []
    t = _strip_attrs(t)
    names = []
    for m in re.finditer(r"enum\s*(\w*)\s*\{([^}]*)\}", t):
        if m.group(1):
            names.append(m.group(1))
        for e in m.group(2).split(','):
            em = IDENT.match(e.strip())
            if em:
                names.append(em.group(0))
    for m in re.finditer(r"\b(?:struct|union)\s+(\w+)", t):
        names.append(m.group(1))
    if kind == "func":
        head = t.split('{')[0]
        m = re.search(r"(\w+)\s*\(", head)
        if m:
            names.append(m.group(1))
        return names
    body = t.rstrip(';').strip()
    if body.startswith("typedef"):
        body = body[len("typedef"):]
        body_nb = _drop_groups(body, '{', '}')
        m = re.search(r"\(\s*\*+\s*(\w+)\s*\)", body_nb)
        if m:
            names.append(m.group(1))
        else:
            names += _declarator_names(body_nb) if True else []
        return names
    head_nb = _drop_groups(body, '{', '}')
    if '=' not in head_nb and re.search(r"\w\s*\(", head_nb) and not re.search(r"\(\s*\*", head_nb):
        m = re.search(r"(\w+)\s*\(", _strip_attrs(head_nb))
        if m:
            names.append(m.group(1))        # a prototype
        return names
    if re.match(r"\s*(?:static\s+|const\s+)*(?:enum|struct|union)\b[^=;()]*\{[^}]*\}\s*$", body):
        return names                        # a bare tag definition
    names += _declarator_names(body)
    return names


def split_items(src):
    clean = blank(src)
    n = len(clean)
    items = []
    i = 0
    while i < n:
        while i < n and clean[i] in " \t\r\n":
            i += 1
        if i >= n:
            break
        start = i
        if clean[i] == '#':
            j = i
            while j < n:
                e = clean.find('\n', j)
                e = n if e < 0 else e
                if e > j and clean[e - 1] == '\\':
                    j = e + 1
                    continue
                j = e
                break
            kind, end = "pp", j
        else:
            depth_b = depth_p = 0
            j = i
            kind = "decl"
            end = None
            while j < n:
                ch = clean[j]
                if ch == '(':
                    depth_p += 1
                elif ch == ')':
                    depth_p -= 1
                elif ch == '{':
                    if depth_b == 0 and depth_p == 0:
                        head = _strip_attrs(clean[start:j]).rstrip()
                        if head.endswith(')') and '=' not in _drop_groups(head, '(', ')') and re.search(r"\w\s*\(", head):
                            d = 0
                            k = j
                            while k < n:
                                if clean[k] == '{':
                                    d += 1
                                elif clean[k] == '}':
                                    d -= 1
                                    if d == 0:
                                        break
                                k += 1
                            kind, end = "func", k + 1
                            break
                    depth_b += 1
                elif ch == '}':
                    depth_b -= 1
                elif ch == ';' and depth_b == 0 and depth_p == 0:
                    end = j + 1
                    break
                j += 1
            if end is None:
                end = n
        it = Item()
        it.kind, it.start, it.end = kind, start, end
        it.text, it.clean = src[start:end], clean[start:end]
        it.names = [x for x in item_names(kind, it.clean) if x]
        it.order = len(items)
        items.append(it)
        i = end
    return items


class Index:
    def __init__(self, src):
        self.src = src
        self.items = split_items(src)
        self.by_name = {}
        for it in self.items:
            for nm in it.names:
                self.by_name.setdefault(nm, []).append(it)
        self.deps_cache = {}

    def deps(self, it):
        d = self.deps_cache.get(id(it))
        if d is None:
            body = it.clean
            if it.kind == "pp":
                body = re.sub(r"^\s*#\s*define\s+\w+", "", body)
            d = {x for x in IDENT.findall(body) if x in self.by_name and x not in KEYWORDS}
            self.deps_cache[id(it)] = d
        return d

    def closure(self, seeds, provided=(), skip=(), extra_items=()):
        """Items (source order) needed by `seeds` (names). Names in provided / skip are not followed. Returns (items, missing seeds, trail)."""
        provided, skip = set(provided), set(skip)
        todo = []
        chosen = {}
        trail = {}
        missing = []
        for s in seeds:
            if s not in self.by_name:
                if s not in provided:
                    missing.append(s)
                continue
            todo.append((s, "seed"))
        for it in extra_items:
            chosen[it.order] = it
            for d in self.deps(it):
                todo.append((d, "marker"))
        seen = set()
        while todo:
            nm, why = todo.pop()
            if nm in seen or nm in provided or nm in skip:
                continue
            seen.add(nm)
            for it in self.by_name.get(nm, []):
                if it.kind == "pp" and not it.names:
                    continue
                if it.order in chosen:
                    continue
                chosen[it.order] = it
                trail[it.order] = (nm, why)
                for d in self.deps(it):
                    if d not in seen:
                        todo.append((d, nm))
        return [chosen[k] for k in sorted(chosen)], missing, trail

    def between_markers(self, begin, end):
        """Items lying between '/* begin */' and '/* end */' comment markers (any number of pairs)."""
        out = []
        pos = 0
        while True:
            a = self.src.find(begin, pos)
            if a < 0:
                break
            b = self.src.find(end, a)
            if b < 0:
                raise ValueError("marker %r without %r" % (begin, end))
            out += [it for it in self.items if it.start >= a and it.end <= b]
            pos = b + len(end)
        return out
