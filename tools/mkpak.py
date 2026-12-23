import os,sys,struct
src,out=sys.argv[1],sys.argv[2]
skip={'hamsterball.exe','unins000.exe','unins000.dat','esellerateengine.dll','bass.dll','Desktop.ini','readme.html','TOURNAMENT.SAV'}
files=[]
for r,_,fs in os.walk(src):
    for f in fs:
        if f in skip: continue
        p=os.path.join(r,f);files.append((os.path.relpath(p,src).replace(os.sep,'/'),p))
files.sort()
with open(out,'wb') as o:
    o.write(struct.pack('<I',len(files)))
    for n,p in files:
        d=open(p,'rb').read();nb=n.encode();o.write(struct.pack('<H',len(nb))+nb+struct.pack('<I',len(d))+d)
print(len(files),'files',os.path.getsize(out))
