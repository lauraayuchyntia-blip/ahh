import os,re,sys,time,struct,subprocess,csv,threading
OUT=sys.argv[2] if len(sys.argv)>2 else 'out'; os.makedirs(OUT,exist_ok=True)
DUR=float(sys.argv[1]) if len(sys.argv)>1 else 150
X=struct.pack('<f',23.360000610351562); Z=struct.pack('<f',-13.354804992675781)
PAT=re.compile(re.escape(X)+b'.{4}'+re.escape(Z),re.S)
t0=time.time()
def log(*a):
    s=f't={time.time()-t0:6.1f} '+' '.join(str(x) for x in a); print(s,flush=True)
def game_pid():
    for p in os.listdir('/proc'):
        if p.isdigit():
            try:
                m=open(f'/proc/{p}/maps').read()
            except Exception: continue
            if 'hamsterball.exe' in m.lower() and re.search(r'^00400000-',m,re.M): return int(p),m
    return None,None
def xd(*args):
    subprocess.run(['xdotool',*args],env=dict(os.environ),stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
def shot(i):
    if i<60: subprocess.run(['import','-window','root',f'{OUT}/shot_{i:03d}.png'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
# --- UI driver thread: blind clicking + screenshots
state={'hits':[], 'found_t':None}
def driver():
    pts=[(512,384),(512,470),(512,300),(640,384),(380,384),(512,560),(512,200)]
    i=0;k=0
    while time.time()-t0<DUR:
        if state['found_t'] is None:
            x,y=pts[i%len(pts)]; xd('mousemove',str(x),str(y)); time.sleep(0.15); xd('click','1'); i+=1
            if i%5==0: xd('key','Return')
        else:
            dt=time.time()-state['found_t']
            tgt=(512,384)
            if 8<=dt<14: tgt=(700,384)
            elif 14<=dt<20: tgt=(512,200)
            elif 20<=dt<26: tgt=(300,384)
            elif 26<=dt<32: tgt=(512,560)
            xd('mousemove',str(tgt[0]),str(tgt[1]))
        shot(k); k+=1; time.sleep(1.5)
threading.Thread(target=driver,daemon=True).start()
def scan(pid,maps):
    hits=[]
    try: mem=open(f'/proc/{pid}/mem','rb',0)
    except Exception as e: return hits
    for l in maps.splitlines():
        parts=l.split()
        if 'rw' not in parts[1]: continue
        a,b=[int(x,16) for x in parts[0].split('-')]
        if b-a>300*1024*1024 or a>=0x7f0000000000: continue
        try: mem.seek(a); d=mem.read(b-a)
        except Exception: continue
        for m in PAT.finditer(d): hits.append(a+m.start())
    return hits
pid=None; track=None; wr=None; lastscan=0
while time.time()-t0<DUR:
    if pid is None:
        pid,maps=game_pid()
        if pid: log('game pid',pid)
        else: time.sleep(0.5); continue
    if track is None and time.time()-lastscan>1.0:
        lastscan=time.time(); maps=open(f'/proc/{pid}/maps').read(); h=scan(pid,maps)
        if h:
            log('HITS',[hex(x) for x in h]); state['hits']=h; state['found_t']=time.time(); track=h
            f=open(f'{OUT}/track.csv','w'); wr=csv.writer(f); wr.writerow(['t','addr','x','y','z','dx','dy','dz','raw0','raw1','raw2'])
            mem=open(f'/proc/{pid}/mem','rb',0)
            for a in h:
                mem.seek(a-0x20); open(f'{OUT}/obj_{a:x}.bin','wb').write(mem.read(0x400))
    if track:
        mem=open(f'/proc/{pid}/mem','rb',0)
        for a in track:
            try:
                mem.seek(a); x,y,z=struct.unpack('<3f',mem.read(12)); mem.seek(a+0x18); dx,dy,dz=struct.unpack('<3f',mem.read(12))
                mem.seek(a-0x20); r=struct.unpack('<3I',mem.read(12))
                wr.writerow([round(time.time()-t0,3),hex(a),x,y,z,dx,dy,dz,*r])
            except Exception: pass
        time.sleep(0.02)
    else: time.sleep(0.2)
log('done')
