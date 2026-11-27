"""Check the actual ELF placement and direct calls of the eBUS GPIO ISR."""
import argparse
import re
import subprocess

p = argparse.ArgumentParser()
p.add_argument("elf")
p.add_argument("--objdump", required=True)
a = p.parse_args()
text = subprocess.check_output([a.objdump, "-d", "--demangle", a.elf], text=True)
functions = {}
current = None
for line in text.splitlines():
    match = re.match(r"^([0-9a-f]+) <(.+)>:$", line)
    if match:
        current = match[2]
        functions[current] = (int(match[1], 16), [])
    elif current:
        functions[current][1].append(line)

def internal(address):
    return 0x40380000 <= address < 0x40400000

for name in ("ebus::BusFreeRtos::s_onFallingEdge(void*)", "ebus::BusFreeRtos::onFallingEdge()"):
    address, lines = functions[name]
    assert internal(address), f"{name} is in flash at {address:#x}"
    for line in lines:
        instruction = re.match(r"^\s*[0-9a-f]+:\s+[0-9a-f]+\s+([a-z.]+)\s", line)
        if not instruction or not (instruction[1].startswith("b") or instruction[1] in ("j", "jal", "jalr", "call", "tail")):
            continue  # Numeric immediates can also receive objdump symbol comments.
        for target in re.finditer(r"(?:#\s*|\s)([0-9a-f]{8}) <([^>]+)>", line):
            assert internal(int(target[1], 16)), f"Non-IRAM target: {line.strip()}"
    print(f"PASS {name}: {address:#x}; all symbolized direct targets in IRAM")
