# Проверяет, что первая строка тела каждой функции — многострочный комментарий
# с автором этой функции и описанием аргументов и результата.

import re
import sys

EXPECTED = """\
    /*
     * Автор: имя автора этой функции
     * Принимает: что функция принимает
     * Возвращает: что функция возвращает
     */"""

MASK_RE = re.compile(
    r'R"([^\s()\\]*)\([\s\S]*?\)\1"'
    r'|"(?:\\.|[^"\\])*"'
    r"|'(?:\\.|[^'\\])*'"
    r'|//[^\n]*'
    r'|/\*[\s\S]*?\*/'
    r'|^[ \t]*#(?:\\(?:\r?\n)|[^\n])*',
    re.MULTILINE,
)

SKIP_HEAD = {
    "if", "else", "for", "while", "do", "switch", "try", "catch", "case", "default",
    "namespace", "class", "struct", "union", "enum", "extern", "return",
}
SUFFIX_WORDS = {"const", "volatile", "override", "final", "mutable", "noexcept", "try"}


def _mask_source(source):
    clean = list(MASK_RE.sub(lambda m: re.sub(r"[^\n]", " ", m.group()), source))
    depth = 0
    for i, ch in enumerate(clean):
        if ch == "(":
            depth += 1
        elif ch == ")" and depth > 0:
            depth -= 1
        elif depth > 0 and ch != "\n":
            clean[i] = " "
    return "".join(clean)


def _is_function_header(header):
    if not header:
        return False
    first = re.match(r"[A-Za-z_]\w*", header)
    if first and first.group() in SKIP_HEAD:
        return False
    if header.endswith("]"):
        return not header.endswith("operator[]")
    if "(" not in header:
        return False
    tail = header.rsplit(")", 1)[-1]
    end_id = re.search(r"([A-Za-z_]\w*)$", header)
    if end_id and end_id.group(1) not in SUFFIX_WORDS and "->" not in tail:
        return False
    return True


def _check_body(source, path, brace_pos):
    line = source.count("\n", 0, brace_pos) + 1
    line_end = source.find("\n", brace_pos)
    if line_end == -1:
        line_end = len(source)
    if source[brace_pos + 1:line_end].strip():
        return f"{path}:{line}: первая строка тела функции должна быть комментарием.\n{EXPECTED}"

    rest = source[line_end + 1:]
    first_line = rest.split("\n", 1)[0].lstrip()
    if not first_line.startswith("/*"):
        return f"{path}:{line + 1}: первая строка тела функции должна быть многострочным комментарием.\n{EXPECTED}"

    end = rest.find("*/", rest.find("/*") + 2)
    if end == -1:
        return f"{path}:{line + 1}: комментарий в теле функции не закрыт."
    comment = rest[rest.find("/*"):end + 2]
    if "\n" not in comment:
        return f"{path}:{line + 1}: комментарий в теле функции должен быть многострочным.\n{EXPECTED}"

    lines = [ln.strip().lstrip("*").strip() for ln in comment[2:-2].splitlines()]
    lines = [ln for ln in lines if ln]
    for i, label in enumerate(("Автор", "Принимает", "Возвращает")):
        m = re.match(rf"^{label}\s*:\s*(.+)$", lines[i]) if i < len(lines) else None
        if not m or not re.search(r"[0-9A-Za-zА-Яа-яЁё]", m.group(1)):
            return f"{path}:{line + 1}: строка {i + 1} комментария должна начинаться с «{label}:».\n{EXPECTED}"
    return None


def check_source(path, source):
    clean = _mask_source(source)
    errors = []
    stmt_start = -1
    for i, ch in enumerate(clean):
        if ch == "{":
            header = clean[stmt_start + 1:i].strip()
            if _is_function_header(header):
                error = _check_body(source, path, i)
                if error:
                    errors.append(error)
            stmt_start = i
        elif ch in ";}":
            stmt_start = i
    return errors


def check_file(path):
    with open(path, encoding="utf-8-sig") as handle:
        return check_source(path, handle.read())


def main(argv):
    if len(argv) < 2:
        print("usage: check_function_comments.py <file>...", file=sys.stderr)
        return 2
    errors = []
    for path in argv[1:]:
        errors.extend(check_file(path))
    for error in errors:
        print(error, file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
