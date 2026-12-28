"""Writes sample.bini, the binary ("BINI") form of sample.ini, for the fldata tests.

    python tests/fixtures/make_sample_bini.py

Layout: "BINI", uint32 version 1, uint32 string table offset; then per section uint16 name,
uint16 entry count; per entry uint16 name, uint8 value count; per value uint8 type
(1 int32, 2 float32, 3 string offset) and 4 bytes; then the NUL-terminated strings.
"""
import os
import re
import struct

here = os.path.dirname(os.path.abspath(__file__))
sections = []
for raw in open(os.path.join(here, "sample.ini"), encoding="latin-1"):
    line = raw.split(";", 1)[0].strip()
    if not line:
        continue
    if line.startswith("["):
        sections.append((line[1:line.index("]")].strip(), []))
    elif sections:
        key, _, value = line.partition("=")
        values = [v.strip() for v in value.split(",")] if value.strip() else []
        sections[-1][1].append((key.strip(), values))

strings = bytearray()
offsets = {}

def string(text):
    if text not in offsets:
        offsets[text] = len(strings)
        strings.extend(text.encode("latin-1") + b"\0")
    return offsets[text]

body = bytearray()
for name, entries in sections:
    body += struct.pack("<HH", string(name), len(entries))
    for key, values in entries:
        body += struct.pack("<HB", string(key), len(values))
        for value in values:
            if re.fullmatch(r"-?\d+", value):
                body += struct.pack("<Bi", 1, int(value))
            elif re.fullmatch(r"-?\d*\.\d+", value):
                body += struct.pack("<Bf", 2, float(value))
            else:
                body += struct.pack("<BI", 3, string(value))

data = b"BINI" + struct.pack("<II", 1, 12 + len(body)) + bytes(body) + bytes(strings)
with open(os.path.join(here, "sample.bini"), "wb") as out:
    out.write(data)
print("sample.bini: %d bytes, %d sections" % (len(data), len(sections)))
