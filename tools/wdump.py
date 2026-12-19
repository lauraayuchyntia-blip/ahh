import os,sys,time,hashlib,re
OUT=sys.argv[1]; DUR=float(sys.argv[2]); os.makedirs(OUT,exist_ok=True)
BASE=0x400000; SIZE=0x1b7000
seen=set(); k=0; t0=time.time()
def cands():
    for p in os.listdir('/proc'):
        if not p.isdigit(): continue
        try: maps=open(f'/proc/{p}/maps').read()
        except: continue
        if re.search(r'^00400000-',maps,re.M) and 'hamsterball' in maps.lower(): yield int(p),maps
def dump(pid,maps):
    buf=bytearray(SIZE); n=0
    try: mem=open(f'/proc/{pid}/mem','rb',0)
    except Exception as e: return 0,None
    for l in maps.splitlines():
        a,b=[int(x,16) for x in l.split()[0].split('-')]
        if a>=BASE and b<=BASE+SIZE and 'r' in l.split()[1]:
            try: mem.seek(a); d=mem.read(b-a); buf[a-BASE:a-BASE+len(d)]=d; n+=len(d)
            except Exception: pass
    return n,bytes(buf)
while time.time()-t0<DUR:
    for pid,maps in cands():
        n,b=dump(pid,maps)
        if b:
            h=hashlib.md5(b).hexdigest()
            if h not in seen:
                seen.add(h); open(f'{OUT}/dump_{k:03d}.bin','wb').write(b)
                ss=len(re.findall(rb'[\x20-\x7e]{6,}',b)); print(f't={time.time()-t0:.1f} pid={pid} read={n} strings={ss} -> dump_{k:03d}',flush=True); k+=1
    time.sleep(0.25)
