"""Dafin Stage 82 renderer. All coordinates in full-resolution local 1600x800 px canvas,
centered at (160,140) in 1920x1080. No raster source assets. Straight RGBA.
Usage: python render/render.py [--config FILE] [--output DIR] [--still TIME] [--duration SEC].
"""
import argparse, json, math, os, shutil, subprocess, tempfile, hashlib
from pathlib import Path
from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
W,H=1600,800; FPS=25; SEED=8204
FONT_NAMES={'serif':'NotoSerifDisplay-Regular.ttf','italic':'NotoSerifDisplay-Italic.ttf','sans':'NotoSansDisplay-Regular.ttf','bold':'NotoSansDisplay-Bold.ttf'}
FONT_DIRS=[ROOT/'fonts',Path(os.environ.get('DAFIN_FONT_DIR','/usr/share/fonts/truetype/noto'))]
def locate(role):
    for d in FONT_DIRS:
        f=d/FONT_NAMES[role]
        if f.is_file(): return f
    raise FileNotFoundError(FONT_NAMES[role]+'; set DAFIN_FONT_DIR')
def clamp(x): return max(0.,min(1.,x))
def smooth(x): x=clamp(x); return x*x*(3-2*x)
def cue(t,a,b): return smooth((t-a)/(b-a))
def col(v): return tuple(v)
def opacity(im,k):
    if k>=1: return im
    out=im.copy(); out.putalpha(im.getchannel('A').point([round(i*clamp(k)) for i in range(256)])); return out
def composite(dest,src,x=0,y=0,k=1): dest.alpha_composite(opacity(src,k),(round(x),round(y)))
@lru_cache(maxsize=128)
def textmask(s,role,size,maxw):
    f=ImageFont.truetype(str(locate(role)),size)
    while f.getlength(s)>maxw and size>12:
        size-=1; f=ImageFont.truetype(str(locate(role)),size)
    b=f.getbbox(s); im=Image.new('L',(max(1,b[2]-b[0]+8),max(1,b[3]-b[1]+8)))
    ImageDraw.Draw(im).text((4-b[0],4-b[1]),s,font=f,fill=255)
    return im,size
def tint(mask,c):
    im=Image.new('RGBA',mask.size,tuple(c[:3])+(0,)); im.putalpha(mask.point([round(i*c[3]/255) for i in range(256)])); return im
def text(s,role,size,maxw,c): return tint(textmask(s,role,size,maxw)[0],c)
def center(im,layer,x,y,k=1): composite(im,layer,x-layer.width/2,y-layer.height/2,k)
def path(points,t):
    if len(points)<2 or t<=0:return []
    t=clamp(t); distances=np.array([math.dist(a,b) for a,b in zip(points,points[1:])]); target=t*distances.sum(); out=[points[0]]
    for a,b,l in zip(points,points[1:],distances):
        if target>=l: out.append(b);target-=l
        elif l>0:
            out.append((a[0]+(b[0]-a[0])*target/l,a[1]+(b[1]-a[1])*target/l));break
    return out

def bez(p0,p1,p2,p3,n=100):
    return [tuple((1-u)**3*p0[j]+3*(1-u)**2*u*p1[j]+3*(1-u)*u*u*p2[j]+u**3*p3[j] for j in (0,1)) for u in np.linspace(0,1,n)]
def draw_path(d,p,c,w,k=1):
    pp=path(p,k)
    if len(pp)>1:d.line(pp,fill=tuple(c),width=w,joint='curve')
def diamond(d,x,y,r,c,ratio=1):
    d.polygon([(x,y-r),(x+r*.34*ratio,y),(x,y+r),(x-r*.34*ratio,y)],fill=c)

def evergreen(c,t):
    im=Image.new('RGBA',(W,H)); d=ImageDraw.Draw(im)
    ivory=col(c['ink']); gold=col(c['accent']); pine=col(c['secondary']); berry=(179,66,59,255)
    title=text(c['title'],'italic',148,1370,ivory); sub=text(c['subtitle'],'sans',37,1300,gold)
    # Twin sprigs grow from a central stem; individual needles emerge only when branch front reaches them.
    p=cue(t,.12,1.72); rng=np.random.default_rng(SEED)
    for side in (-1,1):
        pts=bez((800,537),(800+side*155,565),(800+side*365,572),(800+side*560,464))
        draw_path(d,pts,gold,3,p)
        for j in range(4,96,3):
            u=j/99; q=cue(p,u,min(1,u+.13)); x,y=pts[j]
            for k in (-1,1):
                dx=side*(21+19*(1-u)+rng.uniform(-8,8)); dy=k*(25+34*(1-u)+rng.uniform(-8,8))
                tip=(x+dx*q,y+dy*q)
                if q>0:d.line([(x,y),tip],fill=pine if (j+k)%3 else (134,172,140,255),width=3)
            if j in (19,43,70):
                for a in range(3):
                    ang=(a*2.15+side*.4); rr=7*q; xx=x+math.cos(ang)*13; yy=y+math.sin(ang)*13-10
                    if rr>0:d.ellipse((xx-rr,yy-rr,xx+rr,yy+rr),fill=berry)
    # small central botanical ornament; subtitle independent
    center(im,title,800,330+18*(1-cue(t,.38,1.48)),cue(t,.38,1.48))
    center(im,sub,800,438,cue(t,1.12,1.9))
    d=ImageDraw.Draw(im); q=cue(t,1.32,1.9)
    if q>0:diamond(d,800,537,13*q,gold)
    return im

@lru_cache(maxsize=16)
def frost_data(s,ink,accent):
    m,_=textmask(s,'serif',150,1380); a=np.asarray(m); h,w=a.shape
    yy,xx=np.mgrid[:h,:w]; rng=np.random.default_rng(SEED); step=38
    # Seeded Voronoi crystal cells. Distance and second-nearest distance provide thin facet seams.
    best=np.full((h,w),1e9,np.float32); second=best.copy(); ids=np.zeros((h,w),np.int32); seeds=[]
    for y in range(-step,h+step,step):
        for x in range(-step,w+step,step): seeds.append((x+rng.uniform(-13,13),y+rng.uniform(-13,13)))
    for i,(x,y) in enumerate(seeds):
        # local tiles suffice for nearest/second-nearest within 3 grid intervals
        l=max(0,int(x-3*step));r=min(w,int(x+3*step+1));top=max(0,int(y-3*step));bot=min(h,int(y+3*step+1))
        if l>=r or top>=bot:continue
        sl=np.s_[top:bot,l:r]; dist=(xx[sl]-x)**2+(yy[sl]-y)**2; b=best[sl]; sec=second[sl]; new=dist<b
        second[sl]=np.where(new,b,np.minimum(sec,dist));best[sl]=np.minimum(b,dist);ids[sl]=np.where(new,i,ids[sl])
    fac=rng.uniform(-.13,.09,len(seeds))[ids]; seam=(np.sqrt(second)-np.sqrt(best))<1.6
    base=np.array(ink[:3]); ac=np.array(accent[:3]); rgb=np.clip(base[None,None,:]+fac[...,None]*(base-ac)[None,None,:]*3,0,255)
    rgb=np.where(seam[...,None],np.clip(rgb*.88+ac*.12,0,255),rgb).astype(np.uint8)
    # Per-cell crystallization order (diagonal wave + stable jitter), then fine seams remain on settled ice.
    order=np.array([.78*x/max(w,1)+.22*y/max(h,1)+rng.uniform(-.055,.055) for x,y in seeds])[ids]
    return a,rgb,order

def frost(c,t):
    im=Image.new('RGBA',(W,H)); d=ImageDraw.Draw(im); ink=col(c['ink']); accent=col(c['accent'])
    a,rgb,order=frost_data(c['title'],ink,accent); q=cue(t,.12,1.86)*1.24-.12
    weight=np.clip((q-order)/.115,0,1); weight=weight*weight*(3-2*weight)
    alpha=np.round(a*weight).astype(np.uint8)
    rgba=np.dstack((rgb,alpha)); layer=Image.fromarray(rgba,'RGBA'); center(im,layer,800,355)
    sub=text(c['subtitle'],'sans',37,1220,accent);center(im,sub,800,473,cue(t,1.22,2.0))
    # Delicate sixfold snow crystal, drawn from center, fixed after entrance.
    cx,cy=800,198; p=cue(t,.2,1.15)
    for j in range(6):
        a0=math.pi*j/3-math.pi/2; dx,dy=math.cos(a0),math.sin(a0)
        d.line([(cx,cy),(cx+dx*49*p,cy+dy*49*p)],fill=accent,width=3)
        for z in (.55,.78):
            k=clamp((p-z)/.20); x,y=cx+49*z*dx,cy+49*z*dy
            for s in (-1,1):
                a1=a0+math.pi+s*math.pi/3
                if k:d.line([(x,y),(x+18*k*math.cos(a1),y+18*k*math.sin(a1))],fill=accent,width=2)
    return im

def giftwrap(c,t):
    im=Image.new('RGBA',(W,H)); ink=col(c['ink']); accent=col(c['accent']); red=col(c['secondary'])
    title=text(c['title'],'bold',116,1250,ink); sub=text(c['subtitle'],'italic',44,1290,accent)
    half=max(310,title.width/2+68); y=374; height=152; p=cue(t,.28,1.36); q=cue(t,.05,.95)
    d=ImageDraw.Draw(im)
    # Ribbon unfolds out from the knot, with folded tails and subtly lit fabric edges.
    left=800-half*p; right=800+half*p; tail=65*p
    if p>0:
        for s in (-1,1):
            edge=800+s*half*p; x2=edge+s*tail
            d.polygon([(edge,y-45),(x2,y-31),(x2-s*22,y),(x2,y+55),(edge,y+70)],fill=(111,33,45,255))
            d.polygon([(edge,y-45),(edge-s*19,y-63),(edge-s*19,y+63),(edge,y+70)],fill=(83,24,34,255))
        # vertical tonal shading (true ribbon surface, not a glow)
        for j in range(height):
            u=j/(height-1); k=.89+.16*math.sin(math.pi*u)+.05*math.cos(2*math.pi*u)
            d.line([(left,y-height/2+j),(right,y-height/2+j)],fill=tuple(min(255,round(v*k)) for v in red[:3])+(255,),width=1)
        d.line([(left+3,y-65),(right-3,y-65)],fill=accent,width=2)
        d.line([(left+3,y+65),(right-3,y+65)],fill=accent,width=2)
    # Bow: two wide, filled fabric loops; both surfaces are revealed from the knot.
    for s in (-1,1):
        outer=bez((800,y-77),(800+s*67,y-182),(800+s*230,y-214),(800+s*216,y-120),65)
        back=bez(outer[-1],(800+s*195,y-68),(800+s*66,y-78),(800,y-77),65)
        loop=outer+back[1:]
        inner=bez((800,y-77),(800+s*100,y-149),(800+s*196,y-167),(800+s*184,y-123),65)
        innerback=bez(inner[-1],(800+s*158,y-101),(800+s*55,y-93),(800,y-77),65)
        full=Image.new('RGBA',(W,H)); fd=ImageDraw.Draw(full)
        fd.polygon(loop,fill=red);fd.polygon(inner+innerback[1:],fill=(96,24,38,255))
        fd.line(outer,fill=(229,145,145,255),width=3,joint='curve');fd.line(back,fill=(102,30,44,255),width=4,joint='curve')
        fd.polygon([(800,y-79),(800+s*90,y-119),(800+s*57,y-78)],fill=(194,77,88,255))
        tail=[(800,y-76),(800+s*18,y-99),(800+s*104,y-111),(800+s*153,y-83),(800+s*128,y-88),(800+s*138,y-68),(800+s*80,y-81)]
        fd.polygon(tail,fill=(139,36,51,255))
        crop=Image.new('L',(W,H));cd=ImageDraw.Draw(crop);edge=800+s*240*q;cd.rectangle((min(edge,800),y-245,max(edge,800),y-55),fill=255)
        full.putalpha(Image.fromarray((np.asarray(full.getchannel('A'),dtype=np.uint16)*np.asarray(crop,dtype=np.uint16)//255).astype('uint8')));im.alpha_composite(full)
    d=ImageDraw.Draw(im)
    if q>0:d.rounded_rectangle((780,y-96,820,y-61),radius=11,fill=red,outline=accent,width=2)
    # Text clipped to measured ribbon, fixed in its final location.
    tx=round(800-title.width/2);ty=round(y-title.height/2); mask=Image.new('L',title.size); md=ImageDraw.Draw(mask)
    md.rectangle((max(0,left-tx),0,min(title.width,right-tx),title.height),fill=255)
    ta=np.asarray(title.getchannel('A'),dtype=np.uint16); ma=np.asarray(mask,dtype=np.uint16)
    temp=title.copy();temp.putalpha(Image.fromarray((ta*ma//255).astype('uint8')));composite(im,temp,tx,ty,cue(t,.68,1.5))
    center(im,sub,800,519,cue(t,1.3,1.93));return im

def star(c,t):
    im=Image.new('RGBA',(W,H)); gold=col(c['accent']); ink=col(c['ink']); d=ImageDraw.Draw(im)
    # Bethlehem star: a continuously drawn tapered vector trail travels to its final crown position.
    p=cue(t,.08,1.48); pts=bez((230,260),(510,48),(990,80),(800,205),150); pp=path(pts,p)
    if len(pp)>1:
        for i in range(1,len(pp)):
            u=i/(len(pp)-1); d.line([pp[i-1],pp[i]],fill=tuple(gold[:3])+(round(180*u*cue(t,.08,.42)*(1-cue(t,1.45,2.04))),),width=max(1,round(4*u)))
    if pp:
        x,y=pp[-1]; k=cue(t,.08,.5); size=(28+28*cue(t,.88,1.48))*k
        # four primary rays, four small secondary rays, crisp pointed contours
        points=[]
        for j in range(16):
            a=j*math.pi/8-math.pi/2
            r=(size*(1.55 if j%8==0 else .9 if j%4==0 else .48)) if j%2==0 else size*.17
            points.append((x+math.cos(a)*r,y+math.sin(a)*r))
        d.polygon(points,fill=gold);d.ellipse((x-5*k,y-5*k,x+5*k,y+5*k),fill=ink)
    title=text(c['title'],'serif',142,1360,ink);sub=text(c['subtitle'],'italic',57,1180,gold)
    # Main headline rises behind its own measured mask; no separate background slab.
    p2=cue(t,.72,1.72); x0=round(800-title.width/2); y0=round(365-title.height/2); dy=round(36*(1-p2))
    clip=Image.new('RGBA',title.size); composite(clip,title,0,dy,p2); composite(im,clip,x0,y0)
    center(im,sub,800,487,cue(t,1.36,2.08)); d=ImageDraw.Draw(im)
    q=cue(t,1.5,2.05); tw=min(455,sub.width/2+90)
    if q>0:
        for s in (-1,1):d.line([(800+s*tw,487),(800+s*(tw+120*q),487)],fill=gold,width=2)
    return im

RENDER={'evergreen':evergreen,'frost':frost,'giftwrap':giftwrap,'star':star}
def frame(c,t,duration):
    # fixed entrance ends by 2.12s; hold extends independently; 0.60s exit.
    local=min(t,2.2); im=RENDER[c['effect']](c,local)
    k=cue(t,0,.24)*(1-cue(t,duration-.64,duration-1/FPS))
    return opacity(im,k)
def bghex(c): return '0x'+''.join(f'{x:02x}' for x in c['background'][:3])
def encode_cmd(c,frames,out,duration):
    n=round(duration*FPS)
    return ['ffmpeg','-hide_banner','-loglevel','error','-y','-threads','2','-framerate',str(FPS),'-i',str(frames/'%04d.png'),'-f','lavfi','-i',f'color=c={bghex(c)}:s=1920x1080:r=25','-filter_complex_threads','1','-filter_complex','[0:v]format=rgba,pad=1920:1080:160:140:color=black@0,split=2[a][b];[1:v][b]overlay=format=rgb:shortest=1,format=yuv420p[v]','-map','[a]','-frames:v',str(n),'-c:v','ffv1','-level','3','-threads','2','-pix_fmt','bgra',str(out/'alpha.mkv'),'-map','[v]','-frames:v',str(n),'-c:v','libx264','-threads','2','-preset','veryfast','-crf','17','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'preview.mp4')]
def run(c,out,duration):
    if duration<3.2:raise ValueError('duration must be at least 3.2 seconds')
    out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='dafin82-') as tmp:
        frames=Path(tmp); hold=None; hashes=[]
        for i in range(round(duration*FPS)):
            t=i/FPS; dest=frames/f'{i:04d}.png'
            if 2.2<=t<=duration-.64 and hold is not None: os.link(hold,dest)
            else:
                im=frame(c,t,duration);im.save(dest,compress_level=1)
                if 2.2<=t<=duration-.64:hold=dest
            # source RGBA digest at crop scale, for decoded-alpha proof
            hashes.append(hashlib.sha256(dest.read_bytes()).hexdigest())
        cmd=encode_cmd(c,frames,out,duration);subprocess.run(cmd,check=True)
        (out/'encoder.json').write_text(json.dumps(cmd,indent=2));(out/'source_png_sha256.json').write_text(json.dumps(hashes))
    # Romanian editable config rendered by exact same frame() and geometry
    ro=dict(c);ro.update(title='Ă Â Î Ș Ț — Crăciun',subtitle='ă â î ș ț • Sărbători fericite!')
    still=frame(ro,3,duration if duration>3.64 else 6)
    canvas=Image.new('RGBA',(1920,1080),tuple(c['background']));canvas.alpha_composite(still,(160,140));canvas.convert('RGB').save(out/'romanian.png')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--config',type=Path,default=ROOT/'settings.json');p.add_argument('--output',type=Path,default=ROOT/'output');p.add_argument('--duration',type=float,default=6.0);p.add_argument('--still',type=float);args=p.parse_args();c=json.loads(args.config.read_text())
    if args.still is not None:
        args.output.mkdir(parents=True,exist_ok=True);frame(c,args.still,args.duration).save(args.output/'still.png')
    else:run(c,args.output,args.duration)
