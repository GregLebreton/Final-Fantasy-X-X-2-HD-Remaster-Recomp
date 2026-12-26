# opencheck.py <converter options file> <dump folder> [runtime source]...: from the game's own files: every function that can be entered by address must be marked so.
# A module's start, its exports, everything its relocations point to (all absolute addresses it holds), and what it holds at any byte.
import sys,os,struct,re
def u32(d,o): return struct.unpack_from('<I',d,o)[0]
def u16(d,o): return struct.unpack_from('<H',d,o)[0]
def module(path,at):
    d=open(path,'rb').read(); pe=u32(d,60); n=u16(d,pe+6); opt=pe+24; sec=opt+u16(d,pe+20); base=u32(d,opt+28); at=at or base; img=bytearray(u32(d,opt+56)); hd=u32(d,opt+60); img[:hd]=d[:hd]
    for i in range(n):
        s=sec+40*i; vs,va,rs,ra=struct.unpack_from('<4I',d,s+8); k=min(rs,len(d)-ra); img[va:va+k]=d[ra:ra+k]
    dirs=[struct.unpack_from('<2I',d,opt+96+8*i) for i in range(16)]; why={at+u32(d,opt+16):'start'}; e,_=dirs[0]
    if e:
        f=u32(img,e+28)
        for i in range(u32(img,e+20)): why.setdefault(at+u32(img,f+4*i),'export')
    r,size=dirs[5]; q=r
    while q<r+size and u32(img,q+4):
        page,ln=u32(img,q),u32(img,q+4)
        for k in range(q+8,q+ln,2):
            w=u16(img,k)
            if w>>12==3: a=page+(w&4095); v=(u32(img,a)-base+at)&0xFFFFFFFF; struct.pack_into('<I',img,a,v); why.setdefault(v,'relocated')
        q+=ln
    return at,img,why
a=open(sys.argv[1]).read().split('\n'); mods=[(a[i+1],int(a[i+2],16),a[i+3]) for i,x in enumerate(a) if x=='-m']; bad=tot=opened=0; C={}
run={int(x,16) for p in sys.argv[3:] for x in re.findall(r'\b(?:sub_|0x)([0-9A-F]{6,8})',open(p,encoding='latin-1').read())}
for pre,at,path in mods:
    fns={}
    for x in open(os.path.join(sys.argv[2],(pre or 'exe')+'.txt'),'rb'):
        if x[:1]==b'@': fns[int(x[3:11],16)]=x[1:2]
    at,img,why=module(path,at); b=bytes(img)
    for v in run: why.setdefault(v,'named by the runtime')
    for k in range(4):
        m=len(b)-k>>2
        for v in set(memoryview(b[k:k+4*m]).cast('I'))&fns.keys(): why.setdefault(v,'found in the file')
    for v,w in why.items():
        if v in fns:
            tot+=1; C[w]=C.get(w,0)+1
            if fns[v]==b'c':
                bad+=1
                if bad<8: print('%08X in %s: %s, but taken for closed'%(v,pre or 'exe',w))
    opened+=len(fns)
print(len(mods),'modules',opened,'functions;',tot,'can be entered by address',C,';',bad,'not marked'); sys.exit(bad!=0)
