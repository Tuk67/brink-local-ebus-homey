"""Reject images that cannot be installed on the supported stock OTA layout."""
import hashlib
import json
from pathlib import Path
import sys

image = Path(sys.argv[1])
data = image.read_bytes()
assert 24 <= len(data) <= 0x140000, f"Image does not fit stock slot: {len(data)} bytes"
assert data[0] == 0xE9, "Not an ESP application image"
assert int.from_bytes(data[12:14], "little") == 5, "Not an ESP32-C3 image"
print(json.dumps({"image": image.name, "bytes": len(data),
                  "slot_margin": 0x140000 - len(data),
                  "sha256": hashlib.sha256(data).hexdigest()}))
