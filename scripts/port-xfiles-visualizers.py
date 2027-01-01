"""Turns the X-Files visualizers (C# on Win2D) into C++ on X-Amp/Visuals/Canvas.h.

    python scripts/port-xfiles-visualizers.py <x-files-uwp>/XFiles/Visualizers X-Amp/Visuals/XFiles [Name ...]

The code is carried over statement by statement, so a port looks and moves like the original.
Only syntax changes; CsShim.h and Canvas.h stand in for .NET and Win2D.
"""
import re
import sys
from pathlib import Path

STATICS = (r"Math|MathF|Color|Colors|Vector2|Vector3|Matrix3x2|Array|AudioVisualizerBase|AudioData|FontWeights|"
           r"DirectXPixelFormat|EffectBorderMode|EffectOptimization|EffectChannelSelect|"
           r"Canvas(?:Bitmap|Geometry|AlphaMode|ArcSize|Blend|CapStyle|Composite|EdgeBehavior|FigureLoop|"
           r"HorizontalAlignment|ImageInterpolation|SweepDirection|VerticalAlignment)")
AGGREGATES = {"CanvasGradientStop", "CanvasTextFormat", "Matrix5x4"}


def strip_comments(s):
    return re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/',
                  lambda m: m.group(0) if m.group(0)[0] == '"' else "", s, flags=re.S)


def match(s, i, pairs={"(": ")", "{": "}", "[": "]"}):
    """Index just past the bracket that closes the one at s[i]."""
    depth = 0
    in_string = False
    for j in range(i, len(s)):
        c = s[j]
        if c == '"' and s[j - 1] != "\\":
            in_string = not in_string
        if in_string:
            continue
        if c in "({[":
            depth += 1
        elif c in ")}]":
            depth -= 1
            if depth == 0:
                return j + 1
    raise ValueError("unbalanced: " + s[i:i + 80])


def split_top(s, sep=","):
    out, depth, last = [], 0, 0
    for j, c in enumerate(s):
        if c in "({[":
            depth += 1
        elif c in ")}]":
            depth -= 1
        elif c == sep and depth == 0:
            out.append(s[last:j])
            last = j + 1
    out.append(s[last:])
    return [x.strip() for x in out if x.strip()]


def types(s):
    """C# type names in C++ spelling."""
    s = re.sub(r"\bAction<(\w+)>", r"std::function<void(\1)>", s)
    s = re.sub(r"\b([A-Z_a-z]\w*)\[,,?\](?=\s*[\w>])", r"Grid<\1>", s)
    for _ in range(2):
        s = re.sub(r"\b((?:Arr<)?[A-Za-z_]\w*>?)\[\](?=\s*[\w>\[])", r"Arr<\1>", s)
    return s


def creations(s):
    """`new` in all its forms."""
    while True:
        m = re.search(r"\bnew\b\s*", s)
        if not m:
            return s
        i = m.end()
        # new[] { ... }
        t = re.compile(r"\[\]\s*\{").match(s, i)
        if t:
            end = match(s, t.end() - 1)
            s = s[:m.start()] + "MakeArray(" + s[t.end() - 1:end] + ")" + s[end:]
            continue
        # new T[] { ... }   new T[a, b] { ... }   new T[n]   new T[n][]
        t = re.compile(r"(\w+)((?:\[\])*)\[([^\[\]]*(?:\[[^\[\]]*\][^\[\]]*)*)\]((?:\[\])*)").match(s, i)
        if t:
            kind, size, inner = t.group(1), t.group(3).strip(), t.group(4) or t.group(2)
            kind = "Arr<" * (len(inner) // 2) + kind + ">" * (len(inner) // 2)
            rest = re.compile(r"\s*\{").match(s, t.end())
            if "," in size and len(split_top(size)) > 1 or size == ",":
                made = f"Grid<{kind}>"
            else:
                made = f"Arr<{kind}>"
            if rest:
                end = match(s, rest.end() - 1)
                s = s[:m.start()] + made + s[rest.end() - 1:end] + s[end:]
            else:
                s = s[:m.start()] + f"{made}({size})" + s[t.end():]
            continue
        # new T(...) { A = b }   new T { A = b }   new T(...)
        t = re.compile(r"([\w.]+(?:<(?:\([^()]*\)|[^<>()]|<[^<>]*>)*>)?)\s*").match(s, i)
        kind, j, args = t.group(1).split(".")[-1], t.end(), ""
        if s[j] == "(":
            end = match(s, j)
            args = s[j:end]
            j = end
        rest = re.compile(r"\s*\{").match(s, j)
        if not rest:
            s = s[:m.start()] + kind + (args or "{}") + s[j:]
            continue
        end = match(s, rest.end() - 1)
        fields = split_top(s[rest.end():end - 1])
        places = [ORDER[kind].index(re.match(r"\w+", f).group(0)) for f in fields] if kind in ORDER else []
        # Out of order, the fields are set one by one: what they are made from may count on that order.
        if not args and kind in AGGREGATES | STRUCTS and places == sorted(places):
            s = s[:m.start()] + kind + "{ " + ", ".join("." + f for f in fields) + " }" + s[end:]
        else:
            body = " ".join(f"_o.{f};" for f in fields)
            s = s[:m.start()] + "[&] { auto _o = " + kind + (args or "{}") + "; " + body + " return _o; }()" + s[end:]


STRUCTS = set()
# C++ wants the fields of an aggregate in the order they are declared.
ORDER = {"CanvasTextFormat": ["FontFamily", "FontSize", "FontWeight", "HorizontalAlignment", "VerticalAlignment", "WordWrapping"]}


def finallies(s):
    """`try { a } finally { b }` as a block that does b on its way out."""
    while True:
        m = re.search(r"\bfinally\s*\{", s)
        if not m:
            return s
        end = match(s, m.end() - 1)
        last = s[m.end():end - 1]
        start = next(t for t in reversed(list(re.finditer(r"\btry\s*\{", s[:m.start()])))
                     if match(s, t.end() - 1) <= m.start())
        # catches in between keep their `try` inside the block
        inner = s[start.end() - 1:m.start()].strip()
        if re.search(r"\bcatch\b", s[match(s, start.end() - 1):m.start()]):
            inner = "try " + inner
        s = s[:start.start()] + "{ Finally _last([&] {" + last + "}); " + inner + " }" + s[end:]


def grids(s):
    """`a[i, j]` as a(i, j)."""
    i = 0
    while True:
        m = re.compile(r"(?<=[\w\])])\[").search(s, i)
        if not m:
            return s
        end = match(s, m.start())
        inside = s[m.end():end - 1]
        if len(split_top(inside)) > 1:
            s = s[:m.start()] + "(" + inside + ")" + s[end:]
        i = m.end()


def body(s):
    """Everything that can appear in a method or an initializer."""
    s = s.replace("unchecked", "")
    s = re.sub(r"\bMicrosoft\.Graphics\.Canvas\.(?:\w+\.)?(?=Canvas)", "", s)
    s = re.sub(r"\bWindows\.UI\.(?:Text\.)?(?=FontWeights|Colors?\b)", "", s)
    s = re.sub(r"\bfixed\s*\((\w+)\*\s*(\w+)\s*=\s*([^)]+)\)", r"\1* \2 = \3.Data();", s)
    s = re.sub(r"catch \(Exception \w+\)", "catch (const std::exception&)", s)
    while "Log." in s:
        i = s.index("Log.")
        s = s[:i] + s[match(s, s.index("(", i)):]
    # `out float x` in a call declares x first
    s = re.sub(r"((?<=[;{}])\s*)([^;{}]*\bout (?:float|bool|int|byte) \w+[^;{}]*;)", lambda m: m.group(1) + " ".join(
        f"{k} {n}{{}};" for k, n in re.findall(r"\bout (float|bool|int|byte) (\w+)", m.group(2))) + " " +
        re.sub(r"\bout (?:float|bool|int|byte) ", "out ", m.group(2)), s)
    s = re.sub(r"\block\s*\(\w+\)", "", s)
    s = re.sub(r"\bref\s+(?:readonly\s+)?(\w+)\s+(\w+)\s*=\s*ref\s+", r"\1& \2 = ", s)
    s = re.sub(r"\(\w+\[\]\)Enum\.GetValues\(typeof\((\w+)\)\)", lambda m: "new " + m.group(1) + "[] { " + ", ".join(
        m.group(1) + "." + v for v in ENUM_VALUES[m.group(1)]) + " }", s)
    s = finallies(s)
    s = re.sub(r"\((\w+), (\w+)\) = \(\2, \1\);", r"std::swap(\1, \2);", s)
    s = re.sub(r"\((\w+)\*\)", r"(\1*)", s)
    s = re.sub(r"\bnull\b", "nullptr", s)
    s = re.sub(r"\bfloat\.(IsNaN|IsInfinity)\(", lambda m: {"IsNaN": "std::isnan(", "IsInfinity": "std::isinf("}[m.group(1)], s)
    s = re.sub(r"\bfloat\.MaxValue\b", "FLT_MAX", s)
    s = re.sub(r"\bfloat\.MinValue\b", "-FLT_MAX", s)
    s = re.sub(r"\bint\.MaxValue\b", "INT_MAX", s)
    s = re.sub(r"\bint\.MinValue\b", "INT_MIN", s)
    s = re.sub(r"(?<![\w.])(?<!\de-)(\d+)f\b", r"\1.0f", s)
    s = re.sub(r"(?<![\w.])(\d+\.\d+|\d+)d\b", r"\1", s)
    s = re.sub(r"\((\w+) (\w+), (\w+) (\w+)\)>", r"(\1 \2, \3 \4)>", s)
    # using (var x = ...) { }  becomes a block that owns x
    def using(s):
        while True:
            m = re.search(r"\busing\s*\(", s)
            if not m:
                return s
            end = match(s, m.end() - 1)
            held = s[m.end():end - 1]
            if not re.match(r"(var|\w+)\s+\w+\s*=", held):
                held = "auto _held = " + held
            k = end
            while s[k].isspace():
                k += 1
            if s[k] == "{":
                s = s[:m.start()] + "{ " + held + ";" + s[k + 1:]
            else:
                # `using` on `using`: one shared block
                inner_end = k
                while True:
                    n = re.compile(r"using\s*\(").match(s, inner_end)
                    if not n:
                        break
                    inner_end = match(s, n.end() - 1)
                    while s[inner_end].isspace():
                        inner_end += 1
                stop = match(s, inner_end) if s[inner_end] == "{" else s.index(";", inner_end) + 1
                s = s[:m.start()] + "{ " + held + "; " + s[k:stop] + " }" + s[stop:]
    s = using(s)
    s = creations(s)
    s = types(s)
    s = grids(s)
    s = re.sub(r"\bvar\b", "auto", s)
    s = re.sub(r"\bforeach\s*\((.+?)\s+in\s+", r"for (\1 : ", s)
    s = re.sub(r"\bconst (float|int|byte|uint|double)\b", r"constexpr \1", s)
    s = re.sub(r"\b(?:out|ref|in)\s+(?:auto\s+)?(?=[\w&])", "", s)
    s = re.sub(r"(?<=[(,])(\s*)[a-z]\w*:\s+(?!:)", r"\1", s)
    s = re.sub(r"\?\.", ".", s)
    s = re.sub(r"\b(" + STATICS + "|" + "|".join(ENUMS or ["_none_"]) + r")\.(?=[A-Z])", r"\1::", s)
    s = re.sub(r"\.DrawText\(", ".WriteText(", s)
    s = re.sub(r"(\w+(?:\.\w+)*)\.CompareTo\(", r"CompareTo(\1, ", s)
    s = re.sub(r"\((\w+), (\w+)\)\s*=>\s*([^;{]+?)\)(?=;)", r"[&](const auto& \1, const auto& \2) { return \3; })", s)
    return modulo(s)


def modulo(s):
    """`a % b` as Mod(a, b): C++ has no % on floats."""
    unary = re.compile(r"[\w.\]\)]")
    while "%" in s:
        i = s.index("%")
        assign = s[i + 1] == "="
        # the operand on the left: a name, call, index, or parenthesis, with a product before it
        j = i - 1
        while s[j].isspace():
            j -= 1
        k = j + 1
        if s[j - 1:j + 1] in ("++", "--"):
            k -= 2
        def operand_left(k):
            while k > 0:
                c = s[k - 1]
                if c in ")]":
                    depth, q = 0, k - 1
                    while True:
                        if s[q] in ")]":
                            depth += 1
                        elif s[q] in "([":
                            depth -= 1
                            if depth == 0:
                                break
                        q -= 1
                    k = q
                elif c.isalnum() or c in "_." or (c == ":" and (s[k - 2] == ":" or s[k] == ":")):
                    k -= 1
                else:
                    break
            return k
        k = operand_left(k)
        while True:
            q = k
            while q > 0 and s[q - 1].isspace():
                q -= 1
            if q > 0 and s[q - 1] in "*/" and not assign:
                q -= 1
                while s[q - 1].isspace():
                    q -= 1
                k = operand_left(q)
            else:
                break
        right = i + (2 if assign else 1)
        while s[right].isspace():
            right += 1
        e = right
        if assign:
            depth = 0
            while depth or s[e] != ";":
                depth += s[e] in "(["
                depth -= s[e] in ")]"
                e += 1
            s = s[:k] + f"{s[k:j + 1]} = Mod({s[k:j + 1]}, {s[right:e]})" + s[e:]
            continue
        if s[e] in "-!":
            e += 1
        while e < len(s):
            if s[e] in "([":
                e = match(s, e)
            elif s[e].isalnum() or s[e] in "_." or s[e:e + 2] == "::":
                e += 2 if s[e] == ":" else 1
            else:
                break
        s = s[:k] + f"Mod({s[k:j + 1]}, {s[right:e]})" + s[e:]
    return s


ENUMS = []
ENUM_VALUES = {}


def members(s):
    """The class body cut into its members."""
    out, i = [], 0
    while i < len(s):
        while i < len(s) and s[i].isspace():
            i += 1
        if i >= len(s):
            break
        if s[i] == "[":  # attribute
            i = match(s, i)
            continue
        j = i
        while True:
            c = s[j]
            if c in "([":
                j = match(s, j)
                continue
            if c == ";":
                j += 1
                break
            if c == "{":
                end = match(s, j)
                head = s[i:j]
                j = end
                if "=>" in head or "=" in re.sub(r"==|<=|>=|\(.*\)", "", head, flags=re.S):
                    continue  # an initializer: goes on to its `;`
                t = re.compile(r"\s*=[^;]*;").match(s, j)  # property with a default
                if t and re.search(r"\bget\b", s[i:j]):
                    j = t.end()
                break
            j += 1
        out.append(s[i:j].strip())
        i = j
    return out


MODS = r"(?:(?:public|private|internal|protected|readonly|sealed|unsafe|override|static|const|volatile)\s+)*"
OVERRIDES = {"Initialize", "Resize", "Update", "Draw", "ConfigurePipeline", "Dispose"}


def params(p):
    out = []
    for each in split_top(p):
        m = re.match(r"(?:(ref|out|in)\s+)?(.+?)\s+(\w+)(\s*=.+)?$", each, re.S)
        mode, kind, name, default = m.groups()
        kind = types(kind.split(".")[-1] + " x")[:-2]
        if kind == "PostProcessPipeline" or mode:
            kind += "&"
        out.append(f"{kind} {name}{body(default or '')}")
    return ", ".join(out)


def convert(src, owner):
    """The members of one class or struct in C++: types first, then constants, methods, and fields."""
    kinds, consts, statics, methods, tables, fields = [], [], [], [], [], []
    for m in members(src):
        t = re.match(MODS + r"(struct|class|enum)\s+(\w+)[^{]*\{", m, re.S)
        if t:
            inner = m[m.index("{") + 1:m.rindex("}")]
            if t.group(1) == "enum":
                kinds.append(f"enum class {t.group(2)} {{{inner}}};")
            else:
                kinds.append(f"struct {t.group(2)}\n{{\n{convert(inner, t.group(2))}\n}};")
            continue
        static = re.match(MODS, m).group(0)
        rest = m[len(static):]
        is_static, is_const = "static" in static, "const" in static
        # constructor
        t = re.match(rf"{owner}\s*\(", rest)
        if t:
            end = match(rest, t.end() - 1)
            methods.append(f"{owner}({params(rest[t.end():end - 1])})\n{body(rest[end:])}")
            continue
        # method
        t = re.match(r"((?:\([^()]*\)|[\w.<>\[\],]+(?:<[^()]*>)?)\s+)(\w+)\s*\(", rest)
        if t and "=" not in rest[:t.end()]:
            end = match(rest, t.end() - 1)
            code = rest[end:].strip()
            kind = types(t.group(1).strip() + " x")[:-2]
            if code.startswith("=>"):
                expr = body(code[2:].strip())
                code = "{ " + ("" if kind == "void" else "return ") + expr + " }"
            else:
                code = body(code)
            name = t.group(2)
            tail = " override" if name in OVERRIDES and owner.endswith("Visualizer") and not is_static else ""
            text = f"{'static ' if is_static else ''}{kind} {name}({params(rest[t.end():end - 1])}){tail}\n{code}"
            (statics if is_static else methods).append(text)
            continue
        # property
        t = re.match(r"([\w<>\[\]]+)\s+(\w+)\s*(=>|\{)", rest)
        if rest.startswith("object "):
            continue
        if t:
            kind, name = types(t.group(1) + " x")[:-2], t.group(2)
            if name in ("Name", "Id"):
                continue
            if "get;" in rest:
                d = re.search(r"\}\s*=\s*(.*);$", rest, re.S)
                fields.append(f"{kind} {name}{{{body(d.group(1)) if d else ''}}};")
            else:
                expr = rest[t.end():].strip() if t.group(3) == "=>" else re.search(r"get\s*(?:=>|\{\s*return)\s*(.*?;)", rest, re.S).group(1)
                methods.append(f"{kind} Get{name}() const {{ return {body(expr)} }}\n__declspec(property(get = Get{name})) {kind} {name};")
            continue
        # field or constant
        t = re.match(r"([\w.<>\[\],]+)\s+(.*);$", rest, re.S)
        if not t:
            raise ValueError("member not understood: " + m[:120])
        kind, names = types(t.group(1).split(".")[-1] + " x")[:-2], body(t.group(2).replace("\n", "\n"))
        if "=" not in names and not is_const:
            # A field of an effect holds none until the code makes and sets one up.
            names = ", ".join(n + ("{nullptr}" if kind.endswith("Effect") else "{}") for n in split_top(names))
        if is_const:
            consts.append(f"static constexpr {kind} {names};")
        elif is_static:
            tables.append(f"inline static {kind} {names};")
        else:
            fields.append(f"{kind} {names};")
    return "\n\n".join("\n".join(g) if g in (consts, tables, fields) else "\n\n".join(g)
                       for g in (kinds_first(consts, kinds)) + [statics, tables, methods, fields] if g)


def kinds_first(consts, kinds):
    return [consts, kinds]


FIXES = {}


def fix(name):
    def keep(f):
        FIXES[name] = f
        return f
    return keep


def swap(s, *pairs):
    for a, b in pairs:
        if a not in s:
            raise ValueError("fix no longer applies: " + a[:80])
        s = s.replace(a, b)
    return s


@fix("CrystalCave")
def _(s):
    return swap(s,
        ("new List<(float x, float y)>()", "new List<Tip>()"),
        ("private struct CycleDef", "private struct Tip { public float x, y; }\nprivate struct Prism { public float ang, len, w, ox, oy; }\nprivate struct CycleDef"),
        ("new List<(float ang, float len, float w, float ox, float oy)>(n)", "new List<Prism>(n)"),
        ("tips.Add((sx + MathF.Sin(3f + i) * 1.5f * S, baseY + len));", "tips.Add(Tip{sx + MathF.Sin(3f + i) * 1.5f * S, baseY + len});"),
        ("list.Add((ang, len, size * (0.07f + 0.06f * rng.Next()), (rng.Next() - 0.5f) * size * 0.35f, (rng.Next() - 0.5f) * size * 0.08f));",
         "list.Add(Prism{ang, len, size * (0.07f + 0.06f * rng.Next()), (rng.Next() - 0.5f) * size * 0.35f, (rng.Next() - 0.5f) * size * 0.08f});"))


@fix("NightCity")
def _(s):
    return swap(s,
        ("var tint = new Vector4(alpha / 255f, alpha / 255f, alpha / 255f, alpha / 255f);", ""),  # never read
        (".SizeInPixels.", ".Size."))  # the sprite is at 96 DPI, where the two agree


@fix("NeonHarbor")
def _(s):
    return swap(s,
        ("new List<(int x, int w, int top)>()", "new List<Mid>()"),
        ("private struct CycleDef", "private struct Mid { public int x, w, top; }\nprivate struct CycleDef"),
        ("mids.Add((x, tw, top));", "mids.Add(Mid{x, tw, top});"))


def colours(name):
    """A table of (r, g, b) tuples, given a type."""
    def f(s):
        i = s.index("(float r, float g, float b)[] " + name)
        end = match(s, s.index("{", i))
        table = re.sub(r"\(([^()]*)\)", r"{\1}", s[i:end].replace("(float r, float g, float b)[]", "Rgb[]"))
        start = s.rindex("private", 0, i)
        return s[:start] + "private struct Rgb { public float r, g, b; }\n" + s[start:i] + table + s[end:]
    return f


@fix("Kaleidoscope")
def _(s):
    """The gems' speeds take two random numbers in one product, which C++ may draw in either order."""
    start = i = s.index("_gems[i] = new GlassGem")
    end = s.index(";", match(s, s.index("{", i))) + 1
    fields = split_top(s[s.index("{", i) + 1:end - 2].rstrip().rstrip("}"))
    lines = ["var gem = new GlassGem();"]
    for f in fields:
        name, value = (x.strip() for x in f.split("=", 1))
        m = re.match(r"(\(.*\)) \* (\(_rng\.Next\(2\).*\))$", value, re.S)
        lines += [f"gem.{name} = {m[1]};", f"gem.{name} *= {m[2]};"] if m else [f"gem.{name} = {value};"]
    return s[:start] + "\n".join(lines) + "\n_gems[i] = gem;" + s[end:]


FIXES["BokehDusk"] = colours("PaletteRgb")
FIXES["LightTrails"] = colours("RibbonColors")


@fix("Plasma")
def _(s):
    """Its pixel shader never shipped (no Plasma.cso in the app), so X-Files itself always drew the other way."""
    for head in ("private static string[] BuildShaderProps", "private bool TryDrawWithShader", "private void BuildBandLevels",
                 "private static async Task EnsureShaderLoading"):
        i = s.index(head)
        s = s[:i] + s[match(s, s.index("{", i)):]
    s = re.sub(r"private static readonly string\[\] Shader\w+ = [^;]*;|private (?:static )?(?:volatile )?(?:bool|byte\[\]|PixelShaderEffect) _shader\w+;", "", s)
    return swap(s, ("EnsureShaderLoading();", ""), ("if (_shaderLoaded && TryDrawWithShader(ds)) return;", ""),
        ("_shaderEffect?.Dispose();", ""), ("_shaderEffect = null;", ""))


def main():
    source, out = Path(sys.argv[1]), Path(sys.argv[2])
    wanted = sys.argv[3:]
    out.mkdir(parents=True, exist_ok=True)
    files = [source / "PostProcessPipeline.cs"] + sorted((source / "Visualizers").glob("*.cs"))
    for path in files:
        name = path.stem.replace("Visualizer", "")
        if wanted and name not in wanted:
            continue
        raw = strip_comments(path.read_text(encoding="utf-8-sig").replace("\r\n", "\n"))
        if name in FIXES:
            raw = FIXES[name](raw)
        STRUCTS.clear()
        STRUCTS.update(re.findall(r"\bstruct\s+(\w+)", raw))
        ENUMS[:] = re.findall(r"\benum\s+(\w+)", raw)
        ENUM_VALUES.update({n: re.findall(r"(\w+)\s*(?:=[^,]*)?(?:,|$)", v.strip()) for n, v in re.findall(r"\benum\s+(\w+)[^{]*\{([^}]*)\}", raw)})
        for m in re.finditer(r"\bstruct\s+(\w+)[^{]*\{", raw):
            inside = raw[m.end():match(raw, m.end() - 1) - 1]
            ORDER[m.group(1)] = [n.split("=")[0].strip() for names in re.findall(r"public (?:readonly )?[\w\[\]]+ ([^;(){}]+);", inside) for n in names.split(",")]
        m = re.search(r"class\s+(\w+)[^{]*\{", raw)
        cls = m.group(1)
        code = convert(raw[m.end():match(raw, m.end() - 1) - 1], cls)
        code = re.sub(r"\n\s*\n\s*\n+", "\n\n", code)
        head = (f"// Made from {path.name} in X-Files by scripts/port-xfiles-visualizers.py.\n"
                "// Change the script or the original, not this file.\n")
        if name == "PostProcessPipeline":
            (out / "PostProcessPipeline.h").write_text(
                head + "#pragma once\n\n#include \"../AudioVisualizer.h\"\n\n#include <functional>\n\nnamespace XAmp::Visuals\n{\n"
                f"class {cls}\n{{\npublic:\n{code}\n}};\n}}\n", encoding="utf-8", newline="\n")
        else:
            (out / f"{name}.cpp").write_text(
                head + "#include \"PostProcessPipeline.h\"\n#include \"Registry.h\"\n\nnamespace XAmp::Visuals\n{\nnamespace\n{\n"
                f"class {cls} final : public IAudioVisualizer\n{{\npublic:\n{code}\n}};\n}}\n\n"
                f"std::unique_ptr<IAudioVisualizer> Make{name}()\n{{\n    return std::make_unique<{cls}>();\n}}\n}}\n",
                encoding="utf-8", newline="\n")
        print("ported", name)
    names = sorted(p.stem for p in out.glob("*.cpp") if p.stem != "Registry")
    makers = "\n".join(f"std::unique_ptr<IAudioVisualizer> Make{n}();" for n in names)
    (out / "Registry.h").write_text(
        "// Written by scripts/port-xfiles-visualizers.py.\n#pragma once\n\n#include \"../AudioVisualizer.h\"\n\n#include <string_view>\n\n"
        f"namespace XAmp::Visuals\n{{\n{makers}\n\n// The X-Files visualizer of this class name without its ending (`NightCity`), or null.\n"
        "std::unique_ptr<IAudioVisualizer> MakeXFilesVisualizer(std::string_view name);\n}\n", encoding="utf-8", newline="\n")
    tests = "\n".join(f"    if (name == \"{n}\")\n        return Make{n}();" for n in names)
    (out / "Registry.cpp").write_text(
        "// Written by scripts/port-xfiles-visualizers.py.\n#include \"Registry.h\"\n\nnamespace XAmp::Visuals\n{\n"
        f"std::unique_ptr<IAudioVisualizer> MakeXFilesVisualizer(std::string_view name)\n{{\n{tests}\n    return nullptr;\n}}\n}}\n",
        encoding="utf-8", newline="\n")


main()
