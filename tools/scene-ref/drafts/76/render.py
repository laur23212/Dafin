import math, argparse, calendar, datetime, hashlib, json, os, subprocess, sys, unicodedata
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

from decimal import Decimal, InvalidOperation, ROUND_HALF_UP

def halftone(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']);a=tuple(S['accent']);size=fit(text,'main',180,1500);m,b,_=sprite(text,'main',size);x=round(960-m.width/2);y=round(520-m.height/2)
    # Dot grid sampled from actual glyph coverage; coherent diagonal wave into full ink.
    p=ease(t,.12,.48); q=ease(t,.48,1.75); step=10
    if p and q<1:
        dot=Image.new('L',m.size);d=ImageDraw.Draw(dot); ar=np.asarray(m); hh,ww=ar.shape
        for yy in range(5,hh,step):
            for xx in range(5,ww,step):
                coverage=ar[max(0,yy-4):yy+5,max(0,xx-4):xx+5].mean()/255
                if coverage>.04:
                    phase=max(0,min(1,(q-0.45*xx/max(1,ww))/.55));r=4.3*math.sqrt(coverage)*p*(1-.45*phase)
                    if r>.3:d.ellipse((round(xx-r),round(yy-r),round(xx+r),round(yy+r)),fill=round(255*(1-phase)))
        layer(im,dot,x,y,a)
    if q>0:
        ramp=np.clip((q*1.5-np.linspace(0,.65,m.width))/.65,0,1);ramp=ramp*ramp*(3-2*ramp)
        mask=Image.fromarray(np.rint(np.asarray(m)*ramp[None,:]).astype(np.uint8));layer(im,mask,x,y,c)
    centered(im,S['secondary'],'small',32,960,685,a,ease(t,1.65,2.25))
    return im,dict(main_size=size,ink_bounds=[x,y,m.width,m.height],grid_step=step)

def reflect(t,text):
    im=Image.new('RGBA',(W,H));c=tuple(S['ink']);a=tuple(S['accent']);size=fit(text,'main',148,1450);m,b,_=sprite(text,'main',size);x=round(960-m.width/2);floor=583;y=floor-m.height-16
    p=ease(t,.12,.85); q=ease(t,.62,1.65); yy=round(y-45*(1-p));layer(im,m,x,yy,c,p)
    # Mirror glyphs below a horizontal plane with a vertical attenuation gradient.
    rheight=max(1,round(m.height*.72)); refl=m.transpose(Image.Transpose.FLIP_TOP_BOTTOM).resize((m.width,rheight),Image.Resampling.BICUBIC)
    ramp=(1-np.linspace(0,1,rheight))**1.7; rm=Image.fromarray(np.rint(np.asarray(refl)*ramp[:,None]).astype(np.uint8));layer(im,rm,x,floor+16+45*(1-p),a,.42*q)
    d=ImageDraw.Draw(im);half=round((m.width/2+55)*ease(t,.48,1.35));
    if half:d.line((960-half,floor,960+half,floor),fill=(*a[:3],round(160*p)),width=2)
    centered(im,S['secondary'],'small',29,960,775,a,ease(t,1.7,2.25))
    return im,dict(main_size=size,ink_bounds=[x,y,m.width,m.height],floor_y=floor,reflection_height=rheight,reflection_opacity=.42)

def money_values():
    try:o=Decimal(str(S['original'])); s=Decimal(str(S['sale']))
    except InvalidOperation:raise ValueError('Invalid price')
    if not o.is_finite() or not s.is_finite() or not 0<o<=100000 or not 0<=s<=o or o!=o.quantize(Decimal('.01')) or s!=s.quantize(Decimal('.01')):raise ValueError('Use 0 <= sale <= original, original positive, max 100000, at most two decimal places')
    return o,s,(100*(o-s)/o).quantize(Decimal('.1'),rounding=ROUND_HALF_UP)

def discount(t,text):
    im=Image.new('RGBA',(W,H));d=ImageDraw.Draw(im);c=tuple(S['ink']);a=tuple(S['accent']);o,s,pct=money_values();cur=S['currency'];p=ease(t,.12,.55);q=ease(t,.55,1.2);r=ease(t,1.0,1.85)
    centered(im,text,'small',fit(text,'small',48,1400),960,305,c,p)
    original=f'{cur}{o:,.2f}';sale=f'{cur}{s:,.2f}';om,_,_=sprite(original,'small',76);ox=round(960-om.width/2);oy=390
    layer(im,om,ox,oy,c,p*.72)
    if q:d.line((ox-12,oy+om.height//2,round(ox-12+(om.width+24)*q),oy+om.height//2),fill=(*a[:3],255),width=5)
    centered(im,sale,'main',fit(sale,'main',164,1400),960,565,c,r)
    label=f'SAVE {pct:.1f}%';bm,_,_=sprite(label,'small',42);bw=bm.width+58;bh=bm.height+32; bx=round(960-bw/2);by=690
    k=ease(t,1.65,2.25)
    if k:
        d.rounded_rectangle((bx,by,bx+bw,by+bh),radius=8,fill=(*a[:3],round(255*k)));layer(im,bm,bx+29,by+16,WHITE,k)
    centered(im,S['secondary'],'small',28,960,825,c,ease(t,1.85,2.25))
    return im,dict(main_size=164,original=str(o),sale=str(s),discount=str(pct),badge_bounds=[bx,by,bw,bh])

def rating_value():
    try:v=Decimal(str(S['rating']))
    except InvalidOperation:raise ValueError('Invalid rating')
    if not v.is_finite() or not 0<=v<=5 or v!=v.quantize(Decimal('.1')):raise ValueError('Rating must be 0–5 with at most one decimal place')
    return v

def rating(t,text):
    im=Image.new('RGBA',(W,H));c=tuple(S['ink']);a=tuple(S['accent']);v=rating_value();p=ease(t,.12,.55);q=ease(t,.55,1.95);vis=float(v)*q
    centered(im,text,'small',fit(text,'small',52,1400),960,315,c,p);centered(im,f'{vis:.1f} / 5','main',136,960,485,c,p)
    # Five independent vector stars, each filled by the exact fractional target using horizontal clipping.
    for i in range(5):
        x=round(960+(i-2)*134-53); y=620;mask=Image.new('L',(107,107));d=ImageDraw.Draw(mask);pts=[]
        for j in range(10):
            angle=-math.pi/2+j*math.pi/5;rad=51 if j%2==0 else 23;pts.append((53+rad*math.cos(angle),53+rad*math.sin(angle)))
        d.polygon(pts,fill=255); layer(im,mask,x,y,(105,119,126,255),p); fraction=max(0,min(1,vis-i)); extent=round(107*fraction)
        if extent:layer(im,mask.crop((0,0,extent,107)),x,y,a,p)
    centered(im,S['secondary'],'small',29,960,810,a,ease(t,1.75,2.25))
    return im,dict(main_size=136,rating=str(v),visible=vis,star_count=5,star_width=107,spacing=134,filled_fractions=[max(0,min(1,float(v)-i)) for i in range(5)])
FUN={'halftone':halftone,'reflect':reflect,'discount':discount,'rating':rating}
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
    ap=argparse.ArgumentParser();ap.add_argument('--text');ap.add_argument('--original');ap.add_argument('--sale');ap.add_argument('--rating');ap.add_argument('--mark');ap.add_argument('--value',type=float);ap.add_argument('--limit',type=float);ap.add_argument('--date');ap.add_argument('--count',type=int);ap.add_argument('--total',type=int);ap.add_argument('--previous');ap.add_argument('--out',type=Path,default=ROOT/'output');ap.add_argument('--still',action='store_true');a=ap.parse_args();out=a.out;out.mkdir(parents=True,exist_ok=True)
    if a.date:S['date']=a.date
    for key in ('count','total','previous','mark','value','limit','original','sale','rating'):
        if getattr(a,key) is not None:S[key]=getattr(a,key)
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
