"""Convert the probe's --list output on stdin to a Markdown parameter reference."""
import re
import sys

print("# SRS 参数表\n")
print("引擎选择器 ID 1，取值 0–3。索引 4（SRS WOW XT / COM_WOWXT）当前已禁用，不可选择，但参数仍保留以兼容旧工程。枚举使用从 0 开始的 CLAP 索引；prop 为 DLL 实际值。")
count = 0
for line in sys.stdin:
    line = line.strip()
    if line.startswith("Engine "):
        print("\n\n## " + line.split("  [")[0] + "\n")
    elif line.startswith("description:"):
        print(line.removeprefix("description: ") + "\n")
        print("| ID | 参数 | 范围 | 默认 | 说明 |")
        print("|---:|---|---|---:|---|", end="")
    elif line.startswith("["):
        pid, name, limits, default = re.search(
            r'id=(\d+) .*name="(.+)" kind=.*range=(\S+) def=(\S+)', line
        ).groups()
        print(f"\n| {pid} | {name} | {limits} | {default} | ", end="")
        count += 1
    elif line.startswith("desc:"):
        print(line[6:].replace("|", r"\|"), end="")
    elif line.startswith("choices:"):
        print("<br>" + line[9:], end="")
    elif line.startswith("CLAP["):
        break
print()
assert count == 83
