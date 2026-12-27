#!/usr/bin/env python3
"""Index the exact local assembly, verified ROM banks and compiled C symbols."""
import argparse
from collections import defaultdict
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess as sp
from recover import read_cartridge, ROOT

def fields(row):
    return dict(re.findall(r'(\w+)=("[^"]*"|[^,\n]+)',row))

def linked_labels(debug):
    """Retain global ROM labels. Join the defining lines only after filtering."""
    files,segments,symbols={},{},[]
    with debug.open() as stream:
        for row in stream:
            if row.startswith("file\t"):
                f=fields(row)
                files[int(f['id'])]=f['name'].strip('"')
            elif row.startswith('seg\t'):
                f=fields(row)
                if 'ooffs' in f:
                    segments[f['id']]=int(f['start'],0),int(f['size'],0),int(f['ooffs'])
            elif row.startswith('sym\t') and 'type=lab' in row and 'name="@' not in row:
                f=fields(row)
                if f.get('seg') not in segments or not f.get('def'): continue
                addr=int(f['val'],0)
                start,size,offset=segments[f['seg']]
                if not start<=addr<start+size: continue
                name=f['name'].strip('"')
                if not re.fullmatch(r'[a-zA-Z_]\w*',name): continue
                pc=addr-start+offset
                if pc!=addr-0xc00000: raise ValueError('Unexpected mapping')
                symbols.append((addr,pc,name,int(f['def'].split('+')[0])))
    needed={s[-1] for s in symbols}
    lines={}
    pattern=re.compile(r'line\tid=(\d+),file=(\d+),line=(\d+)')
    with debug.open() as stream:
        for row in stream:
            if row.startswith('seg\t'): break
            if not row.startswith('line\t'): continue
            m=pattern.match(row)
            if m and int(m[1]) in needed:
                lines[int(m[1])]=(files[int(m[2])],int(m[3]))
    return sorted({(addr,pc,name,*lines[defn]) for addr,pc,name,defn in symbols if defn in lines})

def compiled_functions(binary,work):
    lines=sp.check_output(['nm','-an','--defined-only',binary],text=True).splitlines()
    addrs=[row.split()[0] for row in lines if re.match('^[a-fA-F0-9]+ [tT] ',row)]
    result=sp.run(['addr2line','-e',binary,'-f'],input='\n'.join(addrs)+'\n',
                  text=True,capture_output=True,check=True).stdout.splitlines()
    funcs=set()
    for name,location in zip(result[::2],result[1::2]):
        file,_,lineno=location.partition(':')
        if not file.startswith(str(work/'src')+'/') or '/vendor/' in file: continue
        path=Path(file).relative_to(work)
        if lineno.split()[0].isnumeric():
            funcs.add((name,str(path),int(lineno.split()[0])))
    if not funcs: raise SystemExit('Compile the debug target against the recovered C tree first')
    return sorted(funcs)

def write_table(path,header,rows):
    with path.open('w') as stream:
        table=csv.writer(stream,delimiter='\t',lineterminator='\n')
        table.writerow(header.split())
        table.writerows(rows)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('cartridge',type=Path,nargs='?',default=ROOT/'EarthBound.smc')
    p.add_argument('--work',type=Path,default=ROOT/'private/recovered')
    p.add_argument('--binary',type=Path,default=ROOT/'build/debug/eb-check')
    args=p.parse_args()
    os.umask(0o077)
    work=args.work.resolve()
    out=work/'build'
    rom=read_cartridge(args.cartridge)
    if (out/'earthbound.sfc').read_bytes()!=rom:
        raise SystemExit('Rebuild the baseline before indexing')
    banks=[]
    for i in range(48):
        start=i*65536
        data=rom[start:start+65536]
        banks.append([f'{0xc0+i:02X}',f'{start:06X}',hashlib.sha256(data).hexdigest()])
    write_table(out/'banks.tsv','cpu_bank file_offset sha256',banks)
    labels=linked_labels(out/'earthbound.dbg')
    functions=compiled_functions(args.binary.resolve(),work)
    names=defaultdict(list)
    for name,path,line in functions: names[name.upper()].append((name,path,line))
    write_table(out/'functions.tsv','name source line',functions)
    rows=[]
    for addr,pc,name,asm,line in labels:
        if not (work/asm).is_file(): raise RuntimeError(asm)
        matched=names.get(name.upper(),[])
        link=matched[0] if len(matched)==1 else ('','','')
        rows.append([f'{addr:06X}',f'{pc:06X}',name,asm,line,*link])
    write_table(out/'symbols.tsv','address offset label assembly line same_name_c c_file c_line',rows)
    as_json=json.dumps([rows,functions,banks],separators=(',',':')).replace('<','\\u003c')
    template=(Path(__file__).parent/'index.html').read_text()
    (work/'SOURCE.html').write_text(template.replace('/* LOCAL_SYMBOLS */',as_json))
    print(f'48 banks, {len(rows)} ROM labels, {len(functions)} compiled C definitions, '
          f'{sum(bool(r[5]) for r in rows)} unambiguous name matches')
    print(work/'SOURCE.html')
if __name__=='__main__': main()
