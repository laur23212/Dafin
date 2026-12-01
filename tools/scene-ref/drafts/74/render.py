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

def inkset(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']); a=tuple(S['accent']); size=fit(text,'main',154,1510); f=font('main',size)
    b=f.getbbox(text,anchor='ls',stroke_width=2); mask=Image.new('L',(b[2]-b[0],b[3]-b[1])); d=ImageDraw.Draw(mask); d.text((-b[0],-b[1]),text,font=f,anchor='ls',fill=0,stroke_width=2,stroke_fill=255)
    fill=Image.new('L',mask.size);ImageDraw.Draw(fill).text((-b[0],-b[1]),text,font=f,anchor='ls',fill=255)
    x=(W-mask.width)/2;y=520-mask.height/2
    p=ease(t,.12,.65); q=ease(t,.65,1.65); k=round(mask.height*q)
    layer(im,mask,x,y,a,p*(1-q))
    if k: layer(im,fill.crop((0,mask.height-k,mask.width,mask.height)),x,y+mask.height-k,c)
    centered(im,S['secondary'],'small',32,960,690,a,ease(t,1.55,2.15))
    return im,dict(main_size=size,ink_box=[round(x),round(y),mask.width,mask.height],stroke_width=2)

def flipboard(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']); a=tuple(S['accent']); old=S['previous']; size=min(fit(text,'main',134,1280),fit(old,'main',134,1280)); m,_,_=sprite(text,'main',size); n,_,_=sprite(old,'main',size)
    w=max(m.width,n.width)+100; h=220; x=round((W-w)/2);y=410;mid=h//2
    def panel(word):
        z=Image.new('RGBA',(w,h),a); centered(z,word,'main',size,w/2,h/2,c);return z
    oldp=panel(old);newp=panel(text); z=oldp.copy(); q=ease(t,.85,1.35); r=ease(t,1.35,1.85)
    if t>=.85:
        z.paste(newp.crop((0,0,w,mid)),(0,0)); height=round(mid*math.cos(q*math.pi/2))
        if height>0:
            z.paste(oldp.crop((0,0,w,mid)).resize((w,height),Image.Resampling.BICUBIC),(0,mid-height))
        height=round(mid*math.sin(r*math.pi/2))
        if height>0: z.paste(newp.crop((0,mid,w,h)).resize((w,height),Image.Resampling.BICUBIC),(0,mid))
    # A thin hinge line is visible during motion only, then the new headline resolves uninterrupted.
    seam=round(100*math.sin(math.pi*max(0,min(1,(t-.85)/1.0))))
    if seam: z.alpha_composite(Image.new('RGBA',(w,2),(10,18,20,seam)),(0,mid-1))
    p=ease(t,.12,.55);z.putalpha(z.getchannel('A').point(lambda v:round(v*p)));im.alpha_composite(z,(x,y+round(24*(1-p))))
    centered(im,S['secondary'],'small',32,960,705,cfg_color('label'),ease(t,1.8,2.2))
    return im,dict(main_size=size,panel=[x,y,w,h],hinge=y+mid,previous=old)

def cfg_color(key):return tuple(S[key])
def tally(t,text):
    im=Image.new('RGBA',(W,H));d=ImageDraw.Draw(im); c=tuple(S['ink']); a=tuple(S['accent']); count=S['count']; total=S['total']
    if type(count) is not int or type(total) is not int or not 1<=total<=24 or not 0<=count<=total:raise ValueError('Require integer 1<=total<=24 and 0<=count<=total')
    n=math.floor(count*ease(t,.55,1.85)+1e-9); p=ease(t,.12,.55)
    centered(im,text,'small',43,960,358,c,p)
    centered(im,f'{n} / {total}','main',150,960,520,c,p)
    gap=14; cell=min(66,math.floor((1320-(total-1)*gap)/total)); width=total*cell+(total-1)*gap; x=round((W-width)/2)
    for i in range(total):
        z=a if i<n else tuple(S['inactive']); d.rounded_rectangle((x+i*(cell+gap),661,x+i*(cell+gap)+cell-1,701),radius=7,fill=(*z[:3],round(z[3]*p)))
    centered(im,S['secondary'],'small',30,960,780,c,ease(t,1.75,2.15))
    return im,dict(count=count,total=total,visible_count=n,cell_width=cell,cell_gap=gap,first_x=x,cell_y=661)

def trackset(t,text):
    im=Image.new('RGBA',(W,H)); c=tuple(S['ink']); a=tuple(S['accent']); text=unicodedata.normalize('NFC',text)
    if not text or len(text)>70 or any(unicodedata.combining(ch) for ch in text):raise ValueError('Use 1–70 precomposed Latin characters')
    size=fit(text,'main',142,1200); f=font('main',size); p=ease(t,.12,.75);q=ease(t,.35,1.65)
    # Prefix advances retain pair kerning at each boundary; independent glyph masks, Latin proof only.
    track=min(22,max(0,(1530-f.getlength(text))/max(1,len(text)-1)))*(1-q)
    positions=[f.getlength(text[:i+1])-f.getlength(ch)+i*track for i,ch in enumerate(text)]
    bounds=[sprite(ch,'main',size)[1] for ch in text]; left=min(pos+b[0] for pos,b in zip(positions,bounds));right=max(pos+b[2] for pos,b in zip(positions,bounds)); start=960-(left+right)/2
    for i,ch in enumerate(text):
        if ch.isspace():continue
        m,b,_=sprite(ch,'main',size);layer(im,m,start+positions[i]+b[0],570+b[1],c,p)
    r=ease(t,1.25,1.9); d=ImageDraw.Draw(im); reach=(right-left)/2*r
    if reach>0:d.rectangle((round(960-reach),628,round(960+reach),631),fill=a)
    centered(im,S['secondary'],'small',32,960,710,a,ease(t,1.7,2.2))
    return im,dict(main_size=size,tracking=track,baseline=570,ink_bounds=[start+left,start+right],glyph_positions=positions)
FUN={'inkset':inkset,'flipboard':flipboard,'tally':tally,'trackset':trackset}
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
    ap=argparse.ArgumentParser();ap.add_argument('--text');ap.add_argument('--date');ap.add_argument('--count',type=int);ap.add_argument('--total',type=int);ap.add_argument('--previous');ap.add_argument('--out',type=Path,default=ROOT/'output');ap.add_argument('--still',action='store_true');a=ap.parse_args();out=a.out;out.mkdir(parents=True,exist_ok=True)
    if a.date:S['date']=a.date
    for key in ('count','total','previous'):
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
