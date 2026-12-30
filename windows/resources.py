"""Generate the program's native Windows icon group, UTF-16 version block and manifest."""
from pathlib import Path
from struct import pack
from math import hypot
import sys


def aligned(x):
    return x + bytes(-len(x)%4)

def word(s):
    return (s+'\0').encode('utf-16le')

def entry(kind, number, data, lang=0x804):
    return (pack('<IIHHHHIHHII',len(data),32,65535,kind,65535,number,
                 0,0x1030 if kind else 0,lang,0,0) + aligned(data))

def node(name, value=b'', children=(), text=True):
    head = aligned(pack('<HHH', 0, len(value)//(2 if text else 1), int(text))+word(name))
    block = head+value
    for child in children:
        block = aligned(block)+child
    return pack('<H',len(block))+block[2:]

def version():
    fields={'FileDescription':'网盘中性灰 · 百度网盘窗口亮度调节',
            'CompanyName':'4T影音工作室', 'ProductName':'网盘中性灰',
            'FileVersion':'1.0.2.0', 'ProductVersion':'1.0.2.0',
            'InternalName':'NetdiskGray','OriginalFilename':'网盘中性灰.exe',
            'LegalCopyright':'© 2026 4T影音工作室'}
    values=[node(k,word(v)) for k,v in fields.items()]
    strings=node('StringFileInfo',children=[node('080404B0',children=values)])
    lang=node('VarFileInfo',children=[node('Translation',pack('<HH',0x804,1200),text=False)])
    fixed=pack('<13I',0xFEEF04BD,0x10000,0x10000,0x20000,0x10000,0x20000,63,0,0x40004,1,0,0,0)
    return node('VS_VERSION_INFO',fixed,[strings,lang],False)

def symbol(n,off):
    # Native BGRA DIB. The two halves represent the visible and shaded window.
    px=bytearray()
    for y in reversed(range(n)):
        for x in range(n):
            total=[0,0,0,0]
            for sy in range(4):
                for sx in range(4):
                    u=(x+(sx+0.5)/4)/n-.5
                    v=(y+(sy+0.5)/4)/n-.5
                    if hypot(max(abs(u)-.265,0),max(abs(v)-.265,0))>.219:
                        continue
                    col=(47,59,76) if off else (24,79,102)
                    r=hypot(u,v)
                    if r<.356: col=(232,246,247)
                    if r<.289 and (u>0 or off): col=(50,63,79) if off else (107,164,180)
                    if not off and r<.289 and u<=0: col=(242,252,251)
                    for i,c in enumerate((*reversed(col),255)): total[i]+=c
            px+=bytes(round(t/16) for t in total)
    mask=bytes(((n+31)//32)*4*n)
    return pack('<IiiHHIIiiII',40,n,2*n,1,32,0,len(px),0,0,0,0)+px+mask

if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: python resources.py OUTPUT.res")
    res=entry(0,0,b'',0)
    for variant in range(2):
        sizes=(16,20,24,32,48,64,128)
        group=pack('<HHH',0,1,len(sizes))
        for i,n in enumerate(sizes):
            k=1+i+10*variant
            dib=symbol(n,variant)
            res+=entry(3,k,dib,0)
            group+=pack('<BBBBHHIH',n,n,0,0,1,32,len(dib),k)
        res+=entry(14,101+variant,group,0)
    res+=entry(16,1,version())
    res+=entry(24,1,Path(__file__).with_name('app.manifest').read_bytes(),0)
    Path(sys.argv[1]).write_bytes(res)
