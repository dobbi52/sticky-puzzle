import math, json, sys
from PIL import Image, ImageDraw, ImageFont
N=32
BLK, GRY, LGT, WHT = 255, 128, 64, 0
def canvas(): im=Image.new('L',(N,N),WHT); return im, ImageDraw.Draw(im)
def mono(im):
    out=Image.new('1',(N,N),0)
    for y in range(N):
        for x in range(N):
            v=im.getpixel((x,y))
            on = v>=200 or (v>=100 and (x+y)%2==0) or (v>=40 and v<100 and x%2==0 and y%2==0)
            out.putpixel((x,y),1 if on else 0)
    return out
def ring(d,cx,cy,r,w,col=BLK,fillc=None):
    d.ellipse((cx-r,cy-r,cx+r,cy+r),fill=col)
    d.ellipse((cx-r+w,cy-r+w,cx+r-w,cy+r-w),fill=WHT if fillc is None else fillc)
def thick(d,p,q,w,col=BLK): d.line([p,q],fill=col,width=w)
def gear(d,cx,cy,R,r,teeth,col=BLK,tw=6,tl=4):
    for k in range(teeth):
        a=2*math.pi*k/teeth; ux,uy=math.cos(a),math.sin(a); px,py=-uy,ux
        h=tw/2; r0=R-3; r1=R+tl
        pts=[(cx+ux*r0+px*h,cy+uy*r0+py*h),(cx+ux*r1+px*(h-1),cy+uy*r1+py*(h-1)),(cx+ux*r1-px*(h-1),cy+uy*r1-py*(h-1)),(cx+ux*r0-px*h,cy+uy*r0-py*h)]
        d.polygon(pts,fill=col)
    d.ellipse((cx-R,cy-R,cx+R,cy+R),fill=col)
def cloud_shape(d,ox,oy,col,s=1.0):
    d.ellipse((ox+0,oy+8,ox+12,oy+20),fill=col); d.ellipse((ox+6,oy+0,ox+22,oy+16),fill=col)
    d.ellipse((ox+16,oy+6,ox+28,oy+18),fill=col); d.rectangle((ox+5,oy+12,ox+23,oy+20),fill=col)
def eyes(d,x1,x2,y,col=BLK,h=2):
    d.rectangle((x1,y,x1+1,y+h),fill=col); d.rectangle((x2,y,x2+1,y+h),fill=col)
def smile(d,cx,y,col=BLK):
    d.point([(cx-2,y),(cx+2,y)],fill=col); d.line([(cx-1,y+1),(cx+1,y+1)],fill=col)

S={}
# ---------- 1. 깔끔한 아이콘풍 ----------
st={}
im,d=canvas(); ring(d,16,16,14,2)
for k in range(12):
    a=2*math.pi*k/12; r1=10 if k%3 else 9
    d.line([(16+r1*math.cos(a),16+r1*math.sin(a)),(16+11*math.cos(a),16+11*math.sin(a))],fill=BLK,width=2 if k%3==0 else 1)
thick(d,(16,16),(16,8),2); thick(d,(16,16),(21,19),2); d.rectangle((15,15,17,17),fill=BLK); st['clock']=im
im,d=canvas()
ring(d,10,10,6,2)
for k in range(8):
    a=2*math.pi*k/8; d.line([(10+8*math.cos(a),10+8*math.sin(a)),(10+10*math.cos(a),10+10*math.sin(a))],fill=BLK,width=2)
cloud_shape(d,3,10,WHT); cloud_shape(d,3,10,BLK)
im2,d2=canvas(); cloud_shape(d2,5,12,255)
# 구름 안쪽 비우기
inner=Image.new('L',(N,N),0); di=ImageDraw.Draw(inner)
di.ellipse((3+2,10+8+2,3+12-2,10+20-2),fill=255); di.ellipse((3+6+2,10+2,3+22-2,10+16-2),fill=255); di.ellipse((3+16+2,10+6+2,3+28-2,10+18-2),fill=255); di.rectangle((3+5,10+12,3+23,10+18),fill=255)
for y in range(N):
    for x in range(N):
        if inner.getpixel((x,y)): im.putpixel((x,y),WHT)
st['weather']=im
im,d=canvas()
# 퍼즐 조각 (윤곽 2px): 몸통 + 위·오른쪽 혹
body=(5,9,23,27)
mask=Image.new('L',(N,N),0); dm=ImageDraw.Draw(mask)
dm.rectangle((4,9,23,28),fill=255); dm.rectangle((11,7,16,10),fill=255); dm.ellipse((9,2,18,11),fill=255)
dm.rectangle((22,16,25,21),fill=255); dm.ellipse((23,14,31,23),fill=255); dm.ellipse((0,14,8,23),fill=0)
inner=mask.copy()
for _ in range(2):
    e=Image.new('L',(N,N),0)
    for y in range(N):
        for x in range(N):
            if inner.getpixel((x,y)) and all(0<=x+a<N and 0<=y+b<N and inner.getpixel((x+a,y+b)) for a,b in ((1,0),(-1,0),(0,1),(0,-1))): e.putpixel((x,y),255)
    inner=e
for y in range(N):
    for x in range(N):
        if mask.getpixel((x,y)) and not inner.getpixel((x,y)): im.putpixel((x,y),BLK)
st['puzzle']=im
im,d=canvas(); gear(d,16,16,10,4,8); d.ellipse((16-8,16-8,16+8,16+8),fill=WHT); d.ellipse((16-6,16-6,16+6,16+6),fill=BLK); d.ellipse((16-3,16-3,16+3,16+3),fill=WHT)
st['settings']=im
S['1 깔끔한 아이콘']=st

# ---------- 2. 귀여운 도트 그림 ----------
st={}
im,d=canvas()
d.ellipse((2,2,11,11),fill=BLK); d.ellipse((21,2,30,11),fill=BLK)   # 종
thick(d,(7,27),(4,30),2); thick(d,(25,27),(28,30),2)               # 다리
ring(d,16,17,12,2)
eyes(d,11,19,14,h=3); smile(d,16,21)
d.point([(9,19),(23,19)],fill=GRY); d.rectangle((8,19,9,20),fill=LGT); d.rectangle((23,19,24,20),fill=LGT)
st['clock']=im
im,d=canvas()
d.ellipse((2,2,18,18),fill=GRY)
for k in range(8):
    a=2*math.pi*k/8; d.line([(10+10*math.cos(a),10+10*math.sin(a)),(10+13*math.cos(a),10+13*math.sin(a))],fill=BLK,width=2)
d.ellipse((2,2,18,18),outline=BLK,width=2)
cloud_shape(d,3,11,BLK); 
inner=Image.new('L',(N,N),0); di=ImageDraw.Draw(inner)
di.ellipse((3+2,11+8+2,3+12-2,11+20-2),fill=255); di.ellipse((3+6+2,11+2,3+22-2,11+16-2),fill=255); di.ellipse((3+16+2,11+6+2,3+28-2,11+18-2),fill=255); di.rectangle((3+5,11+12,3+23,11+18),fill=255)
for y in range(N):
    for x in range(N):
        if inner.getpixel((x,y)): im.putpixel((x,y),WHT)
eyes(d,13,19,20,h=2); smile(d,16,24)
st['weather']=im
im,d=canvas()
mask=Image.new('L',(N,N),0); dm=ImageDraw.Draw(mask)
dm.rectangle((4,9,24,28),fill=255); dm.ellipse((10,2,19,11),fill=255); dm.ellipse((21,13,30,22),fill=255)
for y in range(N):
    for x in range(N):
        if mask.getpixel((x,y)): im.putpixel((x,y),GRY)
d=ImageDraw.Draw(im)
# 윤곽
for y in range(N):
    for x in range(N):
        if mask.getpixel((x,y)) and any(not(0<=x+a<N and 0<=y+b<N) or not mask.getpixel((x+a,y+b)) for a,b in ((1,0),(-1,0),(0,1),(0,-1))): im.putpixel((x,y),BLK)
d.rectangle((9,15,19,23),fill=WHT)
eyes(d,11,16,17,h=2); smile(d,14,21)
st['puzzle']=im
im,d=canvas(); gear(d,16,16,11,4,8)
d.ellipse((16-8,16-8,16+8,16+8),fill=WHT)
eyes(d,12,19,13,h=3); smile(d,16,19)
st['settings']=im
S['2 귀여운 도트 그림']=st

# ---------- 3. 사실적인 그림 ----------
st={}
im,d=canvas()
d.rounded_rectangle((3,3,29,27),radius=4,fill=BLK)            # 탁상시계 몸통
d.rounded_rectangle((20,5,27,25),radius=3,fill=GRY)            # 오른쪽 그늘
d.ellipse((6,5,24,23),fill=WHT); d.ellipse((6,5,24,23),outline=BLK,width=1)
for k in range(12):
    a=2*math.pi*k/12; d.point([(15+7*math.cos(a),14+7*math.sin(a))],fill=BLK)
thick(d,(15,14),(15,8),2); thick(d,(15,14),(19,16),1)
d.rectangle((5,28,8,30),fill=BLK); d.rectangle((24,28,27,30),fill=BLK)
st['clock']=im
im,d=canvas()
d.ellipse((3,2,17,16),fill=BLK)
for k in range(10):
    a=2*math.pi*k/10; d.line([(10+9*math.cos(a),9+9*math.sin(a)),(10+12*math.cos(a),9+12*math.sin(a))],fill=BLK,width=1)
cloud_shape(d,3,11,WHT)
cloud_shape(d,4,11,LGT)
d.rectangle((8,26,27,31),fill=WHT)
d.ellipse((6,24,30,32),fill=WHT)
# 구름: 위 밝게, 아래 회색 그늘, 바깥선
mask=Image.new('L',(N,N),0); dm=ImageDraw.Draw(mask); cloud_shape(dm,3,10,255)
for y in range(N):
    for x in range(N):
        if mask.getpixel((x,y)):
            edge=any(not(0<=x+a<N and 0<=y+b<N) or not mask.getpixel((x+a,y+b)) for a,b in ((1,0),(-1,0),(0,1),(0,-1)))
            im.putpixel((x,y), BLK if edge else (GRY if y>=25 else WHT))
st['weather']=im
im,d=canvas()
mask=Image.new('L',(N,N),0); dm=ImageDraw.Draw(mask)
dm.rectangle((3,8,21,26),fill=255); dm.rectangle((10,6,15,9),fill=255); dm.ellipse((8,1,17,10),fill=255)
dm.rectangle((20,14,23,19),fill=255); dm.ellipse((21,12,29,21),fill=255); dm.ellipse((-1,13,7,21),fill=0)
for y in range(N):
    for x in range(N):
        if x+3<N and y+3<N and mask.getpixel((x,y)): im.putpixel((x+3,y+3),GRY)   # 그림자
for y in range(N):
    for x in range(N):
        if mask.getpixel((x,y)):
            edge=any(not(0<=x+a<N and 0<=y+b<N) or not mask.getpixel((x+a,y+b)) for a,b in ((1,0),(-1,0),(0,1),(0,-1)))
            im.putpixel((x,y), BLK if edge else WHT)
d=ImageDraw.Draw(im); d.line([(6,11),(6,12)],fill=LGT,width=2)
st['puzzle']=im
im,d=canvas(); gear(d,16,16,11,4,10)
d.ellipse((16-8,16-8,16+8,16+8),fill=GRY); d.ellipse((16-4,16-4,16+4,16+4),fill=WHT); d.ellipse((16-4,16-4,16+4,16+4),outline=BLK,width=1)
d.arc((16-11,16-11,16+11,16+11),200,290,fill=WHT,width=1)
st['settings']=im
S['3 사실적인 그림']=st

rows=lambda im:[''.join('#' if im.getpixel((x,y)) else '.' for x in range(N)) for y in range(N)]
out={k:{n:rows(mono(v)) for n,v in st.items()} for k,st in S.items()}
json.dump(out,open('big.json','w'),ensure_ascii=False)
