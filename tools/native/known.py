# known.py <out> <file or folder>...: every address in the game's code range that the runtime's sources name, in any spelling.
# Give it the generated ones too (gen/ffx/x87local.inc calls 21 functions of the game by name): what is missing here breaks the game.
# Too many are harmless: they only keep all flags and registers. Only addresses come out, no code of the game.
import sys,re,os
num=re.compile(r'(?:0[xX]|sub_|_|\b)([0-9A-Fa-f]{6,8})(?![0-9A-Fa-f])'); out=set(); n=0
for a in sys.argv[2:]:
    for p in [a] if os.path.isfile(a) else [os.path.join(d,f) for d,_,fs in os.walk(a) for f in fs if f.endswith(('.c','.h','.inc','.cpp'))]:
        n+=1; out|={v for v in (int(m[1],16) for m in num.finditer(open(p,encoding='latin-1').read())) if 0x401000<=v<0x3000000}
open(sys.argv[1],'w',newline='\n').write(''.join('%08X\n'%v for v in sorted(out))); print(n,'files,',len(out),'addresses')
