# Convert Inter TTF to anti-aliased VLW fonts (C arrays) for M5GFX.
# usage: pip install freetype-py && python tools/mkvlw.py <folder with Inter-Medium.ttf, Inter-SemiBold.ttf> src/fonts_inter.h
import os, sys, struct, freetype
FONT_DIR=sys.argv[1]
def vlw(ttf, px):
    f=freetype.Face(ttf); f.set_pixel_sizes(0,px)
    recs=[];bmps=[]
    for cp in range(0x20,0x7F):
        f.load_char(chr(cp), freetype.FT_LOAD_RENDER|freetype.FT_LOAD_TARGET_LIGHT)
        gl=f.glyph;b=gl.bitmap;w,h=b.width,b.rows
        data=bytes(b.buffer[r*b.pitch:r*b.pitch+w][i] for r in range(h) for i in range(w)) if w and h else b''
        adv=(gl.advance.x+32)>>6
        recs.append((cp,h,w,adv,gl.bitmap_top,gl.bitmap_left,0));bmps.append(data)
    asc=(f.size.ascender+32)>>6;desc=abs((f.size.descender-32)>>6)
    out=struct.pack('>6i',len(recs),11,px,0,asc,desc)
    for r in recs: out+=struct.pack('>7i',*r)
    for d in bmps: out+=d
    return out
spec=[('INTER10','Inter-Medium.ttf',10),('INTER15','Inter-SemiBold.ttf',15),('INTER26','Inter-SemiBold.ttf',26),('INTER36','Inter-SemiBold.ttf',36)]
with open(sys.argv[2],'w') as o:
    o.write('// Inter (SIL OFL 1.1, rsms.me/inter) converted to VLW anti-aliased fonts\n#pragma once\n#include <stdint.h>\n')
    for n,f,p in spec:
        d=vlw(os.path.join(FONT_DIR,f),p)
        o.write(f'static const uint8_t {n}[{len(d)}] = {{')
        o.write(','.join(str(x) for x in d)); o.write('};\n')
        print(n,len(d))
