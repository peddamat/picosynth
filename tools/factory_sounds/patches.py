"""Turns the text of a patch into its 128 bytes. The fields are read from the C++ header, so that both always agree."""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

NAMES = dict(
    mode="poly mono legato", wave="saw pulse triangle sine saws table1 table2 noise", subwave="sine square sine2 square2",
    lfowave="sine triangle fall square steps wander",
    effect="none chorus chorus2 ensemble rotary phaser flanger autopan",
    vowel="ah eh ee oh oo violin cello brass speaker")
SCALES = dict(interval=1, transpose=1, chord1=1, chord2=1, chord3=1, pitch=2, fine=2, vowelmove=32,
              lfo1=1.27, lfo2=1.27, lfo3=1.27, env1=1.27, env2=1.27, env3=1.27)
FLAGS = ("sync", "struck")


def fields_of(header, prefix, count):
    """The names of the enum in the order of their numbers, in lower case."""
    with open(os.path.join(ROOT, "src", "engine", header), encoding="utf-8") as f:
        body = re.search(r"enum %sField : uint8_t \{(.*?)\n\};" % prefix, f.read(), re.S).group(1)
    body = re.sub(r"//.*", "", body).split(count)[0]
    return [n.lower() for n in re.findall(r"\bk%s(\w+)" % prefix, body)]


def pack(name, text, fields, filters, tables=False):
    """The 128 bytes as hexadecimal digits."""
    data = bytearray(128)
    for field in SCALES:
        if field in fields:
            data[fields.index(field)] = 128
    if tables:
        data[96] = data[104] = 0xF0
    for word in text.split():
        key, value = word.split("=")
        if tables and key in ("table1", "table2"):
            assert len(value) == 16, name
            at = 96 if key == "table1" else 104
            data[at:at + 8] = bytes.fromhex(value)
            continue
        assert key in fields, f"{name}: {key}"
        kind = key.rstrip("12") if key.startswith("wave") else key
        if kind == "filter":
            byte = filters.split().index(value)
        elif kind in NAMES:
            number = NAMES[kind].split().index(value)
            byte = round(number * 255 / 8) if key == "vowel" else number
        elif key in SCALES:
            byte = 128 + round(float(value) * SCALES[key])
        elif key in FLAGS:
            byte = int(value)
        else:
            byte = round(float(value) * 2.55)
        assert 0 <= byte <= 255, f"{name}: {word}"
        data[fields.index(key)] = byte
    return data.hex()


def knobs(name, text, names, base):
    """The knobs as a sound names them. names: letter -> knob. All in percent."""
    values = {}
    for word in (base + " " + text).split():
        assert word[0] in names and 0 <= float(word[1:]) <= 100, f"{name}: {word}"
        values[names[word[0]]] = float(word[1:]) / 100
    return "".join(f" {n}={v:g}" for n, v in values.items())
