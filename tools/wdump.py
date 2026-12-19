import os,sys,time,hashlib,re
OUT=sys.argv[1]; DUR=float(sys.argv[2]); os.makedirs(OUT,exist_ok=True)
BASE=0x400000; SIZE=0x1b7000
seen=set(); k=0; t0=time.time(); lastlog=0
def procs():
    for p in os.listdir('/proc'):
        if not p.isdigit(): continue
        try: maps=open(f'/proc/{p}/maps').read(); cmd=open(f'/proc/{p}/cmdline','rb').read().replace(b'\0',b' ')[:80]
        except Exception: continue
        if re.search(r'^00400000-',maps,re.M): yield int(p),maps,cmd
def dump(pid,maps):
    buf=bytearray(SIZE); n=0
    try: mem=open(f'/proc/{pid}/mem','rb',0)
    except Exception: return 0,None
    for l in maps.splitlines():
        a,b=[int(x,16) for x in l.split()[0].split('-')]
        if a>=BASE and b<=BASE+SIZE and 'r' in l.split()[1]:
            try: mem.seek(a); d=mem.read(b-a); buf[a-BASE:a-BASE+len(d)]=d; n+=len(d)
            except Exception: pass
    return n,bytes(buf)
while time.time()-t0<DUR:
    for pid,maps,cmd in procs():
        n,b=dump(pid,maps)
        if time.time()-lastlog>2: print(f't={time.time()-t0:.1f} pid={pid} cmd={cmd!r} read={n}',flush=True); lastlog=time.time()
        if b:
            # ignore dumps whose .text is still high-entropy-looking? keep anything that changed in .text region
            h=hashlib.md5(b[0x1000:0xde000]).hexdigest()
            if h not in seen and len(seen)<40:
                seen.add(h); open(f'{OUT}/dump_{k:03d}.bin','wb').write(b)
                z=sum(1 for x in b[0x1000:0x21000] if x==0)
                print(f'  NEW dump_{k:03d} t={time.time()-t0:.1f} zeros_in_first_text_page_chunk={z}',flush=True); k+=1
    time.sleep(0.2)
