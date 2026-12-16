#!/usr/bin/env python3
"""Generate an MSVC-friendly .inc with a Lua payload split into raw-string
chunks (sequential string literals concatenated by the compiler).

Usage: python tools/gen_lua_inc.py <input.lua> <output.inc> <PREFIX> <CHUNK>
Example: python tools/gen_lua_inc.py src/executor/src/lua/saveinstance.lua \
             build/gen/saveinstance_lua.inc POTSI 16000

The delimiter is PREFIX+N (e.g. POTSI0); chunks are split on line
boundaries so no chunk ever contains the closing delimiter sequence.
"""
import sys
from pathlib import Path

def main() -> int:
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    src = Path(sys.argv[1]).read_text(encoding="utf-8")
    out = Path(sys.argv[2])
    prefix = sys.argv[3]
    chunk_size = int(sys.argv[4])

    lines = src.splitlines(keepends=True)
    chunks, cur = [], []
    cur_len = 0
    for line in lines:
        if cur and cur_len + len(line) > chunk_size:
            chunks.append("".join(cur))
            cur, cur_len = [], 0
        cur.append(line)
        cur_len += len(line)
    if cur:
        chunks.append("".join(cur))

    parts = []
    for i, chunk in enumerate(chunks):
        # Delimiter must never occur in the payload: use a long unique tag.
        # NOTE: the delimiter goes right after R" and before the '(' - writing
        # R"(DELIM( would mean an EMPTY delimiter (the first )" in the payload
        # would then terminate the literal).
        delim = f"{prefix}OK{i}OK"
        for attempt in range(100):
            if f'){delim}"' not in chunk:
                break
            delim += "X"
        assert f'){delim}"' not in chunk, f"delimiter collision in chunk {i}"
        parts.append(f'R"{delim}({chunk}){delim}"')
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(parts) + "\n", encoding="utf-8")
    print(f"{out.name}: {len(chunks)} chunks, {len(src)} chars")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
