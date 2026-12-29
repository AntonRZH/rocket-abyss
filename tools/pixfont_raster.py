from PIL import Image, ImageDraw, ImageFont
S=10; EM=11
CH=[chr(c) for c in range(32,127)]
CYR='АБВГҐДЕЄЖЗИІЇЙКЛМНОПРСТУФХЦЧШЩЬЮЯ'
def glyph(ch,ttf,ox,oy):
    f=ImageFont.truetype(ttf,EM*S)
    im=Image.new('L',(20*S,16*S),0); d=ImageDraw.Draw(im); d.text((ox+2*S,oy+S),ch,font=f,fill=255)
    return im.resize((20,16),Image.BOX)
def sc(im): return sum(min(v,255-v) for v in im.tobytes())
def best(ch,ttf,oy):
    b=None
    for ox in range(10):
        g=glyph(ch,ttf,ox,oy); s=sc(g)
        if b is None or s<b[0]: b=(s,g)
    return b
# global oy
tot={}
for oy in range(10):
    tot[oy]=sum(best(c,'/tmp/pf/latin.ttf',oy)[0] for c in 'AHOX0158')
OY=min(tot,key=tot.get)
out={}
for c in CH+list(CYR):
    ttf='/tmp/pf/cyrillic.ttf' if c in CYR else '/tmp/pf/latin.ttf'
    s,g=best(c,ttf,OY)
    rows=[[1 if g.getpixel((x,y))>110 else 0 for x in range(20)] for y in range(16)]
    out[c]=(rows,s)
import pickle; pickle.dump((OY,out),open('/tmp/pf/glyphs.pkl','wb'))
print('OY',OY, 'worst', sorted(((v[1],k) for k,v in out.items()),reverse=True)[:8])
