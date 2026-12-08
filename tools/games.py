import json
from PIL import Image, ImageDraw
N=32
def blank(): im=Image.new('1',(N,N),0); return im, ImageDraw.Draw(im)
rows=lambda im:[''.join('#' if im.getpixel((x,y)) else '.' for x in range(N)) for y in range(N)]
out={}
# 스도쿠: 바깥 2px, 3x3 상자선 2px, 칸 안 작은 점
im,d=blank()
d.rectangle((1,1,30,30),outline=1,width=2)
for v in (10,20): d.rectangle((v,1,v+1,30),fill=1); d.rectangle((1,v,30,v+1),fill=1)
for (cx,cy) in [(0,0),(1,1),(2,2),(2,0)]:
    x=3+cx*10+2; y=3+cy*10+2; d.rectangle((x,y,x+2,y+2),fill=1)
out['sudoku']=rows(im)
# 후토시키: 칸 두 개 + 굵은 <
im,d=blank()
d.rectangle((0,8,10,23),outline=1,width=2); d.rectangle((21,8,31,23),outline=1,width=2)
for y in range(9,24):
    x=12+round(abs(y-16)*5/7)
    d.rectangle((x,y,x+2,y),fill=1)
out['futoshiki']=rows(im)
# 켄켄: L자 묶음 + 작은 +
im,d=blank()
pts=[(1,1),(17,1),(17,14),(30,14),(30,30),(1,30)]
d.line(pts+[pts[0]],fill=1,width=2)
d.rectangle((5,6,11,7),fill=1); d.rectangle((7,4,8,10),fill=1)
out['kenken']=rows(im)
menu=json.load(open('big.json'))['1 깔끔한 아이콘']
allicons={**menu, **out}
json.dump(allicons,open('final.json','w'))
from PIL import Image
S=4; img=Image.new('L',(len(allicons)*150,150),255); dr=ImageDraw.Draw(img)
for n,(k,g) in enumerate(allicons.items()):
    for y,r in enumerate(g):
        for x,c in enumerate(r):
            if c=='#': dr.rectangle((n*150+10+x*S,10+y*S,n*150+10+x*S+S-1,10+y*S+S-1),fill=0)
img.save('final.png')
