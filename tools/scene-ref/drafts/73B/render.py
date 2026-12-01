import argparse, calendar, datetime, hashlib, json, os, subprocess, sys, unicodedata
from functools import lru_cache
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageChops
import numpy as np

# Frozen settings (1920x1080, pixel coordinates, seconds). Config copied into each individual package.
ROOT=Path(__file__).resolve().parents[1]
S=json.loads((ROOT/'inputs/settings.json').read_text())
W,H,FPS=1920,1080,25
N=150
WHITE=(248,245,234,255); BLACK=(29,41,43,255)
FONT_DIRS=['/usr/share/fonts/opentype/inter','/usr/share/fonts/truetype/noto']
def font_path(role):
    name=S['fonts'][role]['file']; expected=S['fonts'][role]['sha256']
    candidates=[ROOT/'fonts'/name]+[Path(d)/name for d in FONT_DIRS]
    if os.environ.get('DAFIN_FONT_DIR'): candidates.insert(0,Path(os.environ['DAFIN_FONT_DIR'])/name)
    for p in candidates:
        if p.is_file() and hashlib.sha256(p.read_bytes()).hexdigest()==expected: return str(p)
    raise RuntimeError('Exact font required: '+name+' SHA256 '+expected)
@lru_cache(None)
def font(role,size): return ImageFont.truetype(font_path(role),round(size),layout_engine=ImageFont.Layout.RAQM)
@lru_cache(maxsize=160)
def sprite(text,role,size):
    f=font(role,size); b=f.getbbox(text,anchor='ls'); m=Image.new('L',(max(1,b[2]-b[0]),max(1,b[3]-b[1]))); ImageDraw.Draw(m).text((-b[0],-b[1]),text,font=f,fill=255,anchor='ls'); return m,b,f.getlength(text)
def fit(text,role,size,maxw):
    while sprite(text,role,size)[0].width>maxw and size>18: size-=1
    if sprite(text,role,size)[0].width>maxw: raise ValueError('Text exceeds allowed width')
    return size
def smooth(x):
    x=max(0,min(1,x)); return x*x*(3-2*x)
def ease(t,a,b): return smooth((t-a)/(b-a))
def mix(a,b,p): return a+(b-a)*p
def tint(a,b,p): return tuple(round(mix(i,j,p)) for i,j in zip(a,b))
def layer(im,m,x,y,color,opacity=1):
    if opacity<=0:return
    alpha=m if opacity==1 else m.point(lambda v:round(v*opacity)); patch=Image.new('RGBA',m.size,color); patch.putalpha(alpha); im.alpha_composite(patch,(round(x),round(y)))
def centered(im,text,role,size,cx,cy,color,opacity=1):
    m,b,_=sprite(text,role,size); layer(im,m,cx-m.width/2,cy-m.height/2,color,opacity);return m.width,m.height

def crossline(t,text):
    im=Image.new('RGBA',(W,H)); d=ImageDraw.Draw(im); c=tuple(S['ink']); a=tuple(S['accent']); size=fit(text,'main',112,1250); m,_,_=sprite(text,'main',size); x=(W-m.width)/2; y=540-m.height/2
    # Rule grows from center; it then parts into two rails, opening a gap exactly around the text ink.
    q=ease(t,.12,.78); gap=ease(t,.70,1.65)*(m.width/2+36); reach=780*q
    if reach>gap:
        d.rectangle((round(960-reach),538,round(960-gap),541),fill=a)
        d.rectangle((round(960+gap),538,round(960+reach),541),fill=a)
    p=ease(t,.75,1.65); # letters rise 38px, fade from 0 to 1
    layer(im,m,x,y+38*(1-p),c,p)
    centered(im,S['secondary'],'small',30,960,690,c,ease(t,1.55,2.05))
    return im,dict(main_size=size,ink_box=[round(x),round(y),m.width,m.height],rule_half_gap=m.width/2+36)

def initial(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']); a=tuple(S['accent']); text=unicodedata.normalize('NFC',text)
    if len(text)<2 or unicodedata.combining(text[1]): raise ValueError('Use at least two Latin characters; complex graphemes unsupported')
    first,rest=text[0],text[1:]; size=fit(text,'main',144,1450); f=font('main',size); m1,b1,adv=sprite(first,'main',size); m2,b2,_=sprite(rest,'main',size)
    # Shared baseline, advance-based positioning, optically centered union of actual ink boxes.
    left=min(b1[0],adv+b2[0]); right=max(b1[2],adv+b2[2]); x=960-(left+right)/2; baseline=590
    p=ease(t,.68,1.55); sz=round(mix(330,size,p)); m,b,_=sprite(first,'main',sz)
    finalcx=x+b1[0]+m1.width/2; finalcy=baseline+b1[1]+m1.height/2
    cx=mix(960,finalcx,p); cy=mix(512,finalcy,p)
    layer(im,m,cx-m.width/2,cy-m.height/2,tint(a,c,p),ease(t,.10,.5))
    r=ease(t,1.55,2.05); # clip to a growing width, no glyph stretch
    width=round(m2.width*r)
    if width>0: layer(im,m2.crop((0,0,width,m2.height)),x+adv+b2[0],baseline+b2[1],c)
    centered(im,S['secondary'],'small',30,960,700,a,ease(t,1.95,2.3))
    return im,dict(main_size=size,first=first,rest=rest,baseline=baseline,first_final_center=[finalcx,finalcy],rest_ink_x=x+adv+b2[0])

@lru_cache(maxsize=100)
def extrusion(text,size,depth):
    m,_,_=sprite(text,'main',size); offx=depth; offy=round(depth*.72); sh=Image.new('L',(m.width+offx,m.height+offy));
    for i in range(depth+1):
        temp=Image.new('L',sh.size); temp.paste(m,(i,round(i*.72))); sh=ImageChops.lighter(sh,temp)
    return sh

def cast(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']); a=tuple(S['accent']); size=fit(text,'main',156,1470); m,_,_=sprite(text,'main',size); depth=round(38*ease(t,.65,1.7)); p=ease(t,.12,.65); x=(W-m.width)/2-19; y=540-m.height/2-14
    # Solid extrusion from union of translated glyph masks, not a blurred drop shadow.
    if depth: layer(im,extrusion(text,size,depth),x,y,a,p)
    layer(im,m,x,y,c,p)
    centered(im,S['secondary'],'small',30,960,690,c,ease(t,1.6,2.15))
    return im,dict(main_size=size,ink_box=[round(x),round(y),m.width,m.height],extrusion_max=[38,27])

def datecard(t,text):
    im=Image.new('RGBA',(W,H)); d=ImageDraw.Draw(im); c=tuple(S['ink']); a=tuple(S['accent']); dt=datetime.date.fromisoformat(S['date']); day=f'{dt.day:02d}'; month=calendar.month_name[dt.month].upper(); dow=calendar.day_name[dt.weekday()].upper(); yr=str(dt.year)
    # Large numeral, right-hand data column, seven-day strip; day highlight computed from actual ISO date.
    p=ease(t,.18,.9); centered(im,day,'main',250,684,526,a,p); q=ease(t,.45,1.25); d.rectangle((round(904),round(540-128*q),907,round(540+128*q)),fill=c if q>0 else (0,0,0,0))
    def left(txt,role,size,x,cy,opacity,color=c,maxw=520):
        size=fit(txt,role,size,maxw); m,_,_=sprite(txt,role,size);layer(im,m,x,cy-m.height/2,color,opacity)
    left(dow,'small',40,952,447,ease(t,.75,1.4));left(month+' '+yr,'main',62,952,520,ease(t,.95,1.6));left(text,'small',32,952,595,ease(t,1.15,1.8))
    for i,label in enumerate(['M','T','W','T','F','S','S']):
        r=ease(t,1.35+i*.065,1.8+i*.065); x=976+i*64
        if i==dt.weekday() and r>0: d.ellipse((x-24,683-24,x+24,683+24),fill=(*a[:3],round(255*r)))
        centered(im,label,'small',25,x,683,(24,37,37,255) if i==dt.weekday() else c,r)
    return im,dict(date=dt.isoformat(),weekday=dt.weekday(),weekday_name=dow,day=day,month=month,year=yr,selected_center=[976+dt.weekday()*64,683])
FUN={'crossline':crossline,'initial':initial,'cast':cast,'datecard':datecard}
def frame(t,text=None):
    im,geo=FUN[S['kind']](t,S['text'] if text is None else text)
    # Shared 0.32 sec fade out. Entire title layer uniformly fades; all motion frozen at hold.
    p=1-ease(t,5.55,5.96)
    if p<1: im.putalpha(im.getchannel('A').point(lambda v:round(v*p)))
    return im,geo

def cmd(out,alpha):
    base=['ffmpeg','-hide_banner','-loglevel','error','-y','-threads','1','-f','rawvideo','-pix_fmt','rgba' if alpha else 'rgb24','-video_size',f'{W}x{H}','-framerate',str(FPS),'-i','-','-an']
    return base+(['-c:v','qtrle','-pix_fmt','argb','-threads','1'] if alpha else ['-c:v','libx264','-preset','ultrafast','-crf','18','-pix_fmt','yuv420p','-threads','2','-movflags','+faststart'])+[str(out)]
def main():
    ap=argparse.ArgumentParser();ap.add_argument('--text');ap.add_argument('--date');ap.add_argument('--out',type=Path,default=ROOT/'output');ap.add_argument('--still',action='store_true');a=ap.parse_args();out=a.out;out.mkdir(parents=True,exist_ok=True)
    if a.date:S['date']=a.date
    text=a.text if a.text is not None else S['text']; bg=Image.new('RGBA',(W,H),tuple(S['plate'])); hold,g=frame(3,text); (out/'geometry.json').write_text(json.dumps(g,indent=2));Image.alpha_composite(bg,hold).convert('RGB').save(out/'hold.png'); ro,_=frame(3,'Ă Â Î Ș Ț ă â î ș ț');Image.alpha_composite(bg,ro).convert('RGB').save(out/'romanian.png'); bg.convert('RGB').save(out/'clean_plate.png')
    if a.still:return
    commands=[cmd(out/'preview.mp4',False),cmd(out/'alpha.mov',True)]; (out/'encode_commands.json').write_text(json.dumps(commands,indent=2))
    procs=[subprocess.Popen(c,stdin=subprocess.PIPE) for c in commands]; hashes=[]
    try:
        for i in range(N):
            im,_=frame(i/FPS,text); raw=im.tobytes();hashes.append(hashlib.sha256(raw).hexdigest());procs[0].stdin.write(Image.alpha_composite(bg,im).convert('RGB').tobytes());procs[1].stdin.write(raw)
    finally:
        for p in procs:p.stdin.close()
        for p in procs:
            if p.wait():raise RuntimeError('ffmpeg failed')
    (out/'source_rgba_sha256.txt').write_text('\n'.join(hashes)+'\n')
if __name__=='__main__':main()
