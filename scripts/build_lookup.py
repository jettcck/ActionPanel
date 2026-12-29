"""Build ActionPanel search data from a Quicker manual TOC and the pinned ECDICT CSV."""
from pathlib import Path
import argparse
import csv
import hashlib
import html
import re
import struct
import zlib


def build_manual(source):
    pages = {}
    levels = []
    pattern = r'<div class="toc-level-(\d+) [^"]*toc-item">\s*<span class="name p-1">\s*(.*?)\s*</span>'
    for depth, value in re.findall(pattern, source.read_text(encoding="utf-8-sig"), re.S):
        levels = levels[:int(depth) - 1]
        label = " ".join(html.unescape(re.sub("<[^>]+>", "", value)).split())
        link = re.search(r'href="/KC/Manual/Doc/([A-Za-z0-9_-]+)"', value)
        if link and label:
            pages[link[1]] = [link[1], label, " / ".join(levels) or "使用教程"]
        levels.append(label)
    if len(pages) < 100 or not {"searching", "settings-searchsettings", "gestures"} <= pages.keys():
        raise ValueError("Unexpected manual table of contents")
    print(len(pages), "manual topics")
    return "".join("\t".join(row) + "\n" for row in pages.values()).encode()


def build_dictionary(source):
    if hashlib.sha256(source.read_bytes()).hexdigest() != "d1ecbdf9ee2b920afb6f430ca6b6bb9f559588cf0dff86e04bd255f9390843cc":
        raise ValueError("Expected ecdict.csv from skywind3000/ECDICT at 39cfb9672c0906b63569e0453c2e6abfb9ab182a")
    entries = {}
    with source.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            word, phonetic, meaning = (" ".join(row[field].split()) for field in ("word", "phonetic", "translation"))
            if not meaning or not word or not word.isascii() or not word.isprintable():
                continue
            key = word.lower().encode()
            line = f"{word}\t{phonetic}\t{meaning}\n".encode()
            if key not in entries or word == word.lower():
                entries[key] = line

    # Index offsets are relative to the payload. Each block uses Qt's qCompress
    # framing (big-endian uncompressed length followed by a zlib stream).
    keys = sorted(entries)
    index = bytearray()
    payload = bytearray()
    for i in range(0, len(keys), 256):
        raw = b"".join(entries[key] for key in keys[i:i+256])
        if len(raw) > 1024 * 1024:
            raise ValueError("Dictionary block too large")
        block = struct.pack(">I", len(raw)) + zlib.compress(raw, 9)
        index.extend(keys[i] + f"\t{len(payload)}\t{len(block)}\n".encode())
        payload.extend(block)
    print(len(entries), "dictionary entries", len(index), "index bytes", len(payload), "payload bytes")
    return b"APD1" + struct.pack(">I", len(index)) + index + payload


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="Directory with manual.html and ecdict.csv")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    manual = build_manual(args.input / "manual.html")
    dictionary = build_dictionary(args.input / "ecdict.csv")
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "manual.tsv").write_bytes(manual)
    (args.output / "english.apd").write_bytes(dictionary)
