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

def stamp(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']); a=tuple(S['accent']); size=fit(text,'main',145,1350)
    m,b,_=sprite(text,'main',size); w=m.width+100; h=m.height+66
    # A stationary deterministic grain pattern, shared by ink and frame; never animates during hold.
    mm=Image.new('L',(w,h)); d=ImageDraw.Draw(mm); d.rounded_rectangle((3,3,w-4,h-4),radius=10,outline=255,width=5); mm.paste(m,(50,33))
    ar=np.array(mm); rng=np.random.default_rng(751); grain=rng.random(ar.shape); ar=np.where(grain<.022,(ar.astype(np.float32)*.56).astype(np.uint8),ar); mm=Image.fromarray(ar)
    p=ease(t,.12,.48); q=ease(t,.48,.84); scale=1+.16*(1-p)-.025*math.sin(math.pi*q); angle=-5*(1-p)+1.4*math.sin(math.pi*q)
    if p>0:
        z=Image.new('RGBA',mm.size,c);z.putalpha(mm.point(lambda v:round(v*p)));z=z.resize((round(w*scale),round(h*scale)),Image.Resampling.BICUBIC).rotate(angle,Image.Resampling.BICUBIC,expand=True);im.alpha_composite(z,(round(960-z.width/2),round(520-z.height/2)))
    centered(im,S['secondary'],'small',32,960,710,a,ease(t,.82,1.45))
    return im,dict(main_size=size,stamp_bounds=[round(960-w/2),round(520-h/2),w,h],frame_width=5,seed=751,grain_probability=.022)

def punctuate(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']);a=tuple(S['accent']); mark=S['mark']
    if mark not in ('?','!','.',':'):raise ValueError('Choose ?, !, ., or :')
    size=fit(text+mark,'main',154,1510); f=font('main',size); m,b,adv=sprite(text,'main',size); n,nb,_=sprite(mark,'main',size)
    whole=f.getbbox(text+mark,anchor='ls'); left=960-(whole[0]+whole[2])/2; baseline=570
    target_x=left+f.getlength(text+mark)-f.getlength(mark)+nb[0]+n.width/2; target_y=baseline+nb[1]+n.height/2
    p=ease(t,.10,.50); q=ease(t,.50,1.42); sz=round(mix(min(390,size*2.5),size,q)); nm,_,_=sprite(mark,'main',sz)
    layer(im,nm,mix(960,target_x,q)-nm.width/2,mix(510,target_y,q)-nm.height/2,a,p)
    r=ease(t,1.42,2.0); k=round(m.width*r)
    # Text appears from right to left, behind the retreating punctuation; no letter scaling.
    if k: layer(im,m.crop((m.width-k,0,m.width,m.height)),left+b[0]+m.width-k,baseline+b[1],c)
    centered(im,S['secondary'],'small',33,960,690,a,ease(t,1.95,2.3))
    return im,dict(main_size=size,baseline=baseline,mark=mark,mark_center=[target_x,target_y],text_origin=[left+b[0],baseline+b[1]])

def balance(t,text):
    im=Image.new('RGBA',(W,H));d=ImageDraw.Draw(im);c=tuple(S['ink']);a=tuple(S['accent']); neg=tuple(S['negative']); value=S['value']; limit=S['limit']
    if type(value) not in (int,float) or type(limit) not in (int,float) or not math.isfinite(value) or not math.isfinite(limit) or not 0<limit<=1000000 or abs(value)>limit:raise ValueError('Finite signed value must lie within ± positive limit (max 1e6)')
    p=ease(t,.12,.55);q=ease(t,.55,1.85); val=value*q; col=a if value>=0 else neg
    def fmt(v):return f'{v:+.1f}%' if abs(v)>=.05 else '0.0%'
    def fade(z):return (*z[:3],round(z[3]*p))
    centered(im,text,'small',45,960,340,c,p); centered(im,fmt(val),'main',160,960,500,col,p)
    # Symmetric signed scale. One input drives numeric readout, extent and direction; zero draws no fill.
    half=580; base=tuple(S['inactive']); d.rounded_rectangle((380,650,1539,681),radius=4,fill=fade(base)); extent=round(half*abs(val)/limit)
    if extent:d.rectangle((960 if val>=0 else 960-extent,650,959+extent if val>=0 else 959,681),fill=fade(col))
    d.rectangle((959,637,960,649),fill=fade(c)); d.rectangle((959,682,960,694),fill=fade(c));
    for label,x in [(f'−{limit:g}%',380),('0',960),(f'+{limit:g}%',1540)]:centered(im,label,'small',30,x,725,c,p)
    centered(im,S['secondary'],'small',28,960,820,c,ease(t,1.75,2.2))
    return im,dict(main_size=160,value=value,limit=limit,visible_value=val,extent_px=extent,half_width=half,zero_x=960,bar_y=[650,681])

def lens(t,text):
    im=Image.new('RGBA',(W,H));c=tuple(S['ink']);a=tuple(S['accent']);size=fit(text,'main',145,1350);m,b,_=sprite(text,'main',size);x=round(960-m.width/2);y=round(520-m.height/2)
    p=ease(t,.12,.55); layer(im,m,x,y,c,p)
    # Optical magnification of title ink only. Transparent foreground outside the magnified glyphs.
    q=ease(t,.60,1.62); show=ease(t,.52,.78)*(1-ease(t,1.65,2.05)); radius=round(116*show); cx=round(mix(x+min(100,m.width/3),x+m.width-min(100,m.width/3),q));cy=520
    if radius>2:
        # Remove the ordinary glyphs within lens; resample actual text mask around lens center.
        lensmask=Image.new('L',(2*radius+1,2*radius+1)); ImageDraw.Draw(lensmask).ellipse((0,0,2*radius,2*radius),fill=255)
        crop=im.crop((cx-radius,cy-radius,cx+radius+1,cy+radius+1)); crop.putalpha(ImageChops.multiply(crop.getchannel('A'),ImageChops.invert(lensmask)));im.paste(crop,(cx-radius,cy-radius))
        z=Image.new('L',(2*radius+1,2*radius+1)); fac=1+.40*show
        z=m.transform(z.size,Image.Transform.AFFINE,(1/fac,0,cx-x-radius/fac,0,1/fac,cy-y-radius/fac),Image.Resampling.BICUBIC)
        z=ImageChops.multiply(z,lensmask);layer(im,z,cx-radius,cy-radius,c,p)
        d=ImageDraw.Draw(im);d.ellipse((cx-radius,cy-radius,cx+radius,cy+radius),outline=(*a[:3],round(255*show)),width=4)
    centered(im,S['secondary'],'small',32,960,690,a,ease(t,1.85,2.3))
    return im,dict(main_size=size,ink_box=[x,y,m.width,m.height],max_radius=116,max_magnification=1.4,center_x=cx,center_y=cy)
FUN={'stamp':stamp,'punctuate':punctuate,'balance':balance,'lens':lens}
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
    ap=argparse.ArgumentParser();ap.add_argument('--text');ap.add_argument('--mark');ap.add_argument('--value',type=float);ap.add_argument('--limit',type=float);ap.add_argument('--date');ap.add_argument('--count',type=int);ap.add_argument('--total',type=int);ap.add_argument('--previous');ap.add_argument('--out',type=Path,default=ROOT/'output');ap.add_argument('--still',action='store_true');a=ap.parse_args();out=a.out;out.mkdir(parents=True,exist_ok=True)
    if a.date:S['date']=a.date
    for key in ('count','total','previous','mark','value','limit'):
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
