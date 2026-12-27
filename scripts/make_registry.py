#!/usr/bin/env python3
"""Compile the retail asset *layout*, without embedding any cartridge assets.

Run after recover.py. The reference port compiles a directory of packed files
into the program. Instead, keep the exact ABI and generate import instructions
that read those resources from a user-provided cartridge at first launch.
"""
from collections import Counter
from pathlib import Path
import argparse
import hashlib
import re
import struct
import sys
from sources import ROOT, ENGINE
from recover import read_cartridge, SHA


def c_array(name, kind, entries, width=1):
    values = list(entries)
    assert values
    return (f"static const {kind} {name}[] = {{\n" +
            "".join("    " + ",".join(map(str, values[i:i+width])) + ",\n"
                    for i in range(0, len(values), width)) + "};\n")


def word(data, pos, n=4):
    return int.from_bytes(data[pos:pos+n], "little")


def compile_dialogue(work, doc, rom, flat):
    """Discover relocations and dictionary runs, without copying literal text."""
    from ebtools.cli.pack_all import _original_dialogue_label_addrs, _text_ref_macro_name
    blocks = {b.name: b.offset for b in doc.dumpEntries if b.extension == "ebtxt"}
    orig = {_text_ref_macro_name(k): a for k, a in _original_dialogue_label_addrs(doc).items()}
    header = (work / "src/data/text_refs.h").read_text()
    assert header == (ENGINE / "src/data/text_refs.h").read_text(), "text label layout changed"
    refs = {k: int(a, 16) for k, a in re.findall(r"#define (\w+)\s+0x([0-9A-F]+)u", header)}
    for name in refs.keys() - orig.keys():
        block, offset = re.fullmatch(r"TXT_AUTO_(.*)_([0-9A-F]+)", name).groups()
        orig[name] = 0xc00000 + blocks[block] + int(offset, 16)
    mapping = {orig[k]: v for k, v in refs.items()}
    assert len(mapping) == len(refs)
    dict_ptr = next(e.offset for e in doc.dumpEntries if e.name == "compressed_text_ptrs")
    dictionary = []
    for n in range(768):
        src = word(rom, dict_ptr + n*4) - 0xc00000
        dictionary.append(rom[src:rom.index(0, src)])
    # Each instruction copies 0..63 literal bytes from the ROM, then either
    # continues, expands a dictionary token, relocates a pointer or normalizes
    # an alternate glyph. Noncontiguous labels start new source spans.
    items = sorted(mapping.items(), key=lambda pair: pair[1])
    cmds, spans = [], []
    src = -1
    run = 0

    def emit(op):
        nonlocal run
        while run > 63:
            cmds.append(63 << 2)
            run -= 63
        if run or op:
            cmds.append(run << 2 | op)
        run = 0

    for (addr, dest), (_, end) in zip(items, items[1:] + [(0, 0x100000+len(flat))]):
        if src != addr - 0xc00000:
            emit(0)
            src = addr - 0xc00000
            spans.append((src, len(cmds)))
        dest -= 0x100000
        end -= 0x100000
        while dest < end:
            ch = rom[src]
            if 21 <= ch <= 23 and (frag := dictionary[(ch-21)*256+rom[src+1]]) and flat.startswith(frag, dest):
                emit(1)
                src += 2
                dest += len(frag)
            elif mapping.get(word(rom, src)) == word(flat, dest):
                emit(2)
                src += 4
                dest += 4
            elif ch == flat[dest]:
                run += 1
                src += 1
                dest += 1
            elif (ch, flat[dest]) in ((141, 171), (142, 173)):
                emit(3)
                src += 1
                dest += 1
            else:
                raise ValueError(f"unrecognized text transformation at {src:x}")
        assert dest == end
    emit(0)
    spans.append((0,len(cmds)))
    source = f"#define DICTIONARY_OFFSET {dict_ptr}u\n"
    source += c_array("text_labels", "Pair", ("{%d,%d}" % p for p in sorted(mapping.items())), 5)
    source += c_array("text_spans", "Pair", ("{%d,%d}" % p for p in spans), 4)
    source += c_array("text_ops", "uint8_t", cmds, 30)
    return mapping, source


def rebase_fields(name, before, after, mapping, inline, short_labels):
    """Find only those pointer fields that the reference compiler relocated."""
    assert len(before) == len(after)
    patches = []
    i = 0
    while i < len(before):
        event = name.startswith("US/events/")
        width = 3 if name == "data/timed_delivery_table.bin" else 4
        a, b = word(before, i, width), word(after, i, width)
        if event:
            a, b = (a >> 16) | (a & 255) << 16, (b >> 16) | (b & 255) << 16
        if mapping.get(a) == b:
            patches.append((i, 1 if event else 2 if width == 3 else 0))
            i += width
        elif not event and a in mapping and b < len(inline):
            short_labels.add(b)
            patches.append((i, 3+b))
            i += width
        else:
            assert before[i] == after[i], (name, i)
            i += 1
    return patches


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--work", type=Path, default=ROOT / "private/recovered")
    p.add_argument("--output", type=Path, default=ROOT / "native/layout")
    args = p.parse_args()
    work = args.work.resolve()
    sys.path.insert(0, str(work))
    from ebtools.config import load_dump_doc
    from ebtools.hallz import decompress
    g = work / "build/reference/generated"
    packed = g.parent / "packed_assets"
    b = work / "asm/bin"
    rom = read_cartridge(work / "build/earthbound.sfc")
    files = re.findall(r'INCBIN\((\w+), "(.*?)"\);', (g / "embedded_assets.inc.c").read_text())
    assert len(files) == 1228
    doc = load_dump_doc(work / "earthbound.yml")
    flat = (packed / "dialogue/dialogue.bin").read_bytes()
    inline = (packed / "text/inline_strings.bin").read_bytes()
    mapping, source = compile_dialogue(work, doc, rom, flat)
    rules, fields, short_labels, symbols, manifest = [], [], set(), [], []
    # The only extra layout data authored outside the ROM is the upstream
    # widescreen edge fill, defined in src/custom_assets/maps/gutter_overrides.json.
    source += c_array("wide_edges", "uint8_t", (packed / "maps/gutter_overrides.bin").read_bytes(), 25)
    blob = bytearray()
    for key, filename in files:
        path = Path(filename)
        name = path.relative_to(packed if path.is_relative_to(packed) else b).as_posix()
        data = path.read_bytes()
        blob.extend(bytes(-len(blob) % 16))
        dst = len(blob)
        blob.extend(data)
        symbols.append((key,dst,len(data)))
        src = rom.find(data)
        count, start, aux, kind = len(data), 0, 0, "COPY"
        if src >= 0:
            pass
        elif name == "dialogue/dialogue.bin":
            src, count, kind = 0, 0, "TEXT"
            text_base = dst
        elif name == "text/inline_strings.bin":
            src, count, kind = 0, 0, "INLINE"
        elif name == "maps/gutter_overrides.bin":
            src, count, kind = 0, 0, "EDGES"
        else:
            file = b / name.replace(".raw",".lzhal").replace(".bundled",".lzhal")
            if not file.exists():
                file = b / "US" / name
            original = file.read_bytes()
            count = len(original)
            src = rom.find(original)
            assert src >= 0, name
            if name.endswith(".raw"):
                assert decompress(original) == data
                kind = "UNPACK"
            elif name.endswith(".lzhal"):
                # Repack, as the human-editable PNG round trip uses a
                # different compressor and omits one gas-station pad byte.
                raw = decompress(data)
                assert decompress(original)[:len(raw)] == raw
                kind, aux = "REPACK", len(raw)
            elif name.endswith(".bundled"):
                kind, aux = "BUNDLE", len(decompress(original))
            else:
                changes = rebase_fields(name, original, data, mapping, inline, short_labels)
                kind, start, aux = "FIELDS", len(fields), len(changes)
                fields.extend(changes)
        rules.append((kind,src,count,dst,len(data),start,aux))
        manifest.append(f"{key}\t{dst}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{name}\n")
    assert min(short_labels) == 0
    ranges = []
    for a,z in zip(sorted(short_labels),sorted(short_labels)[1:]+[len(inline)]):
        pos = flat.find(inline[a:z])
        assert pos >= 0, (a,z)
        ranges.append((pos,z-a))
    source += f"#define TEXT_BASE {text_base}u\n"
    source += c_array("inline_spans", "Pair", ("{%d,%d}" % pair for pair in ranges), 7)
    source += c_array("fields", "Field", ("{%d,%d}" % pair for pair in fields), 8)
    source += c_array("rules", "Rule", ("{%s,%d,%d,%d,%d,%d,%d}" % r for r in rules))
    digest = hashlib.sha256(blob).hexdigest()
    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    (out/"conversion.inc").write_text("/* Generated by scripts/make_registry.py. Layout only. */\n"+source)
    (out/"layout.h").write_text(f"""#pragma once
#define ROM_BYTES {len(rom)}u
#define ROM_SHA "{SHA}"
#define PACK_BYTES {len(blob)}u
#define PACK_SHA "{digest}"
#define RESOURCE_COUNT {len(rules)}
""")
    decl = ['#pragma once', '#include "layout.h"', 'extern unsigned char eb_data[PACK_BYTES];',
            'extern const unsigned int eb_sizes[RESOURCE_COUNT];']
    for i, (key, pos, size) in enumerate(symbols):
        decl += [f'#define {key}Data (eb_data + {pos}u)', f'#define {key}Size eb_sizes[{i}]']
    (out/"embedded_assets_decl.h").write_text("\n".join(decl)+"\n")
    for f in ("items_generated.h", "music_generated.h", "embedded_assets.h", "asset_ids.h"):
        text = (g/f).read_text()
        text = re.sub(r'#ifdef (?:ITEMS?|MUSIC)_INCLUDE_NAMES.*?#endif[^\n]*', '', text, flags=re.S)
        (out/f).write_text(text.replace("INCBIN-generated size variable", "size in eb_sizes"))
    registry = (g/"embedded_assets_array.c").read_text()
    sizes = c_array("eb_sizes", "unsigned int", (s for _,_,s in symbols), 16).replace("static const", "const")
    (out/"registry.c").write_text('#include "embedded_assets.h"\n'+sizes+
        registry[registry.index("#ifndef EBASSET_TABLE_ATTR"):])
    (work/"build/resource-hashes.tsv").write_text("id\toffset\tbytes\tsha256\tpath\n"+"".join(manifest))
    (work/"build/reference.ebdata").write_bytes(blob)
    print(f"{len(files)} resources · {len(mapping)} labels · {len(fields)} relocated fields")
    print(dict(Counter(r[0] for r in rules)))
    print(f"{len(blob)} aligned bytes · {digest}")


if __name__ == "__main__":
    main()
