"""Dafin Stage 83 — original Orthodox-inspired title reference renderer.
All geometry local 1600x800, centered in 1920x1080; straight RGBA.
Font files acquired independently (see fonts/ACQUISITION.json).
"""
import argparse, json, math, os, subprocess, hashlib, sys
from functools import lru_cache
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ROOT=Path(__file__).resolve().parents[1]
W,H=1600,800; FPS=25; SEED=8301
FONTS={'regular':'NotoSerifDisplay-Regular.ttf','italic':'NotoSerifDisplay-Italic.ttf','bold':'NotoSerifDisplay-Bold.ttf'}
FONT_DIRS=[ROOT/'fonts',Path(os.environ.get('DAFIN_FONT_DIR','/usr/share/fonts/truetype/noto'))]
SETTINGS={'entry_end':2.0,'exit_duration':.60,'default_duration':6.,'canvas_offset':[160,140],'seed':SEED,'fps':FPS}
def locate(role):
    for p in FONT_DIRS:
        f=p/FONTS[role]
        if f.is_file():return f
    raise FileNotFoundError(FONTS[role]+'; set DAFIN_FONT_DIR')
def clamp(x):return max(0.,min(1.,x))
def smooth(x):x=clamp(x);return x*x*(3-2*x)
def cue(t,a,b):return smooth((t-a)/(b-a))
def col(c):return tuple(c)
def opacity(im,k):
    if k>=1:return im
    out=im.copy();out.putalpha(im.getchannel('A').point([round(i*clamp(k)) for i in range(256)]));return out
def over(im,layer,x,y,k=1):
    if k>0:im.alpha_composite(opacity(layer,k),(round(x),round(y)))
def center(im,layer,x,y,k=1):over(im,layer,x-layer.width/2,y-layer.height/2,k)
@lru_cache(maxsize=64)
def font(role,size):return ImageFont.truetype(str(locate(role)),size)
@lru_cache(maxsize=128)
def mask(s,role,size,maxw):
    f=font(role,size)
    while (f.getlength(s)>maxw or f.getbbox(s)[2]-f.getbbox(s)[0]>maxw) and size>12:
        size-=1;f=font(role,size)
    b=f.getbbox(s);m=Image.new('L',(max(1,b[2]-b[0]+12),max(1,b[3]-b[1]+12)));ImageDraw.Draw(m).text((6-b[0],6-b[1]),s,font=f,fill=255)
    if f.getlength(s)>maxw:raise ValueError('text too long')
    return m,size

def tint(m,c):
    out=Image.new('RGBA',m.size,tuple(c[:3])+(0,));out.putalpha(m.point([round(i*c[3]/255) for i in range(256)]));return out

def txt(s,role,size,maxw,c):return tint(mask(s,role,size,maxw)[0],c)
def bez(a,b,c,d,n=65):return [tuple((1-u)**3*a[j]+3*u*(1-u)**2*b[j]+3*u*u*(1-u)*c[j]+u**3*d[j] for j in (0,1)) for u in np.linspace(0,1,n)]
def drawpath(d,pts,fill,width,p=1):
    if p<=0:return
    if p>=1:d.line(pts,fill=fill,width=width,joint='curve');return
    lens=[math.dist(a,b) for a,b in zip(pts,pts[1:])];rem=p*sum(lens);out=[pts[0]]
    for a,b,l in zip(pts,pts[1:],lens):
        if rem>=l:out.append(b);rem-=l
        else:
            if l:out.append(tuple(a[j]+(b[j]-a[j])*rem/l for j in (0,1)))
            break
    if len(out)>1:d.line(out,fill=fill,width=width,joint='curve')
def leaf(d,x,y,angle,length,width,color,p=1):
    if p<=0:return
    cs,sn=math.cos(angle),math.sin(angle);length*=p;width*=p
    pts=[]
    for side in (1,-1):
        for t in (np.linspace(0,1,16) if side==1 else np.linspace(1,0,16)):
            u=length*t;v=side*width*math.sin(math.pi*t)**.8;pts.append((x+u*cs-v*sn,y+u*sn+v*cs))
    d.polygon(pts,fill=color)
def diamond(d,x,y,r,c):d.polygon([(x,y-r),(x+r*.62,y),(x,y+r),(x-r*.62,y)],fill=c)
def cross(d,x,y,r,c,p=1):
    # Equal-armed flared cross, original geometric ornament; not a specific icon.
    if p<=0:return
    r*=p;pts=[]
    for j in range(4):
        a=j*math.pi/2
        for u,v in [(r*.22,r*.22),(r*.34,r*.76),(r*.34,r),(0,r*.88),(-r*.34,r),(-r*.34,r*.76),(-r*.22,r*.22)]:
            pts.append((x+u*math.cos(a)+v*math.sin(a),y-u*math.sin(a)+v*math.cos(a)))
    d.polygon(pts,fill=c)
@lru_cache(maxsize=32)
def gilded(s,ink,accent):
    m,_=mask(s,'regular',146,1360);a=np.asarray(m);h,w=a.shape;yy,xx=np.mgrid[:h,:w];rng=np.random.default_rng(SEED)
    # Irregular rectilinear tesserae; stable color variation, fine gold leaf grain, not an image texture.
    row=yy//17; shifted=xx+(row%2)*9;cell=shifted//22; table=rng.uniform(-.12,.13,(h//17+2,w//22+3));v=table[row,cell]
    grain=rng.normal(0,1.15,(h,w)); seam=(yy%17==0)|(shifted%22==0)
    rgb=np.array(ink[:3])[None,None,:]*(1+v[...,None])+grain[...,None]+(np.sin(xx/61+yy/22)*2)[...,None]
    rgb=np.where(seam[...,None],rgb*.88,rgb);rgb=np.clip(rgb,0,255).astype(np.uint8)
    return a,rgb

def aurum(c,t):
    im=Image.new('RGBA',(W,H));d=ImageDraw.Draw(im);ink=col(c['ink']);gold=col(c['accent']);subcol=col(c['secondary'])
    p=cue(t,.15,1.18);cx=800;cy=212
    # Cross inside a fine medallion. Opposed arcs converge; vine shoots extend toward either side.
    if p>0:
        d.arc((cx-48,cy-48,cx+48,cy+48),-90,-90+180*p,fill=gold,width=3)
        d.arc((cx-48,cy-48,cx+48,cy+48),90,90+180*p,fill=gold,width=3)
        cross(d,cx,cy,32,gold,cue(t,.38,1.18))
    for side in (-1,1):
        pts=bez((cx+side*64,cy),(cx+side*155,cy-40),(cx+side*240,cy+48),(cx+side*338,cy-4))
        q=cue(t,.28,1.5);drawpath(d,pts,gold,2,q)
        for j in (13,24,35,46,57):
            x,y=pts[j];k=cue(q,j/64,min(1,j/64+.15))
            leaf(d,x,y,(-.85 if side==1 else math.pi+.85),31,7,gold,k)
            if j%2==0:leaf(d,x,y,(.85 if side==1 else math.pi-.85),25,6,gold,k)
        if q>=1:diamond(d,cx+side*349,cy-4,5,gold)
    a,rgb=gilded(c['title'],ink,gold);h,w=a.shape; x=np.arange(w)[None,:];q=cue(t,.40,1.85)
    f=np.clip((q*1.22-.10-x/max(1,w))/ .16,0,1);f=f*f*(3-2*f)
    # Fine gilding travels over the glyphs; after reveal, the leaf variation stays fixed.
    band=np.exp(-((x/max(1,w)-(q*1.22-.10))/.045)**2)*math.sin(math.pi*q)
    ar=np.round(a*f).astype(np.uint8); rr=np.clip(rgb+band[...,None]*np.array([24,19,10]),0,255).astype(np.uint8)
    center(im,Image.fromarray(np.dstack((rr,ar))),800,386)
    title_width=w-12; q2=cue(t,1.10,1.88);length=min(title_width*.64,720)*q2
    if length>0:
        d=ImageDraw.Draw(im);d.line((800-length/2,484,800+length/2,484),fill=gold,width=2);diamond(d,800,484,5,gold)
    center(im,txt(c['subtitle'],'italic',45,1260,subcol),800,551,cue(t,1.26,2.0))
    return im

def rubric(c,t):
    im=Image.new('RGBA',(W,H));d=ImageDraw.Draw(im);ink=col(c['ink']);red=col(c['accent']);gold=col(c['secondary'])
    # Manuscript headpiece: symmetrical acanthus-inspired vines; no random glyphs or faux writing.
    p=cue(t,.10,1.25)
    for side in (-1,1):
        pts=bez((800,172),(800+side*106,121),(800+side*238,224),(800+side*387,163))
        drawpath(d,pts,gold,3,p)
        for j in (8,18,28,38,48,58):
            x,y=pts[j];k=cue(p,j/64,min(1,j/64+.16));angle=(-.95 if j%20==8 else .95)
            if side<0:angle=math.pi-angle
            leaf(d,x,y,angle,35,9,red,k)
        q=cue(t,.7,1.3)
        if q>0:d.line((800+side*401,163,800+side*(401+90*q),163),fill=gold,width=2)
    cross(d,800,172,20,red,cue(t,.26,1.0))
    # First letter is the actual first grapheme (Romanian NFC input). One measured baseline for all title glyphs.
    s=c['title'];f=font('bold',133)
    while f.getlength(s)>1120 and f.size>14:f=font('bold',f.size-1)
    if not s:raise ValueError('empty title')
    first=s[0];rest=s[1:];advance=f.getlength(s);x0=800-advance/2;baseline=377; x1=x0+f.getlength(first)
    # Fine ornament around initial only: two curling strokes, not an enclosing UI box.
    b=f.getbbox(first,anchor='ls');l=x0+b[0]-23;r=x0+b[2]+23;top=baseline+b[1]-16;bot=baseline+b[3]+16
    q=cue(t,.24,1.28)
    for side in (-1,1):
        x=l if side<0 else r;yy=top if side<0 else bot;sign=1 if side<0 else -1
        pts=bez((x+sign*38,yy),(x-sign*16,yy-sign*6),(x-sign*13,yy+sign*43),(x,yy+sign*56));drawpath(d,pts,gold,2,q)
        if q>0:leaf(d,x,yy+sign*38,-math.pi/4 if side<0 else 3*math.pi/4,18,4,red,q)
    # Separate colored first glyph, rest of title on same baseline. Fade through an ink-height wipe.
    line=Image.new('RGBA',(W,250));ld=ImageDraw.Draw(line);base=160
    ld.text((round(x0),base),first,font=f,fill=red,anchor='ls')
    ld.text((round(x1),base),rest,font=f,fill=ink,anchor='ls')
    q=cue(t,.42,1.52);a=np.array(line.getchannel('A'));yy=np.arange(250)[:,None];a=np.round(a*np.clip((q*310-yy)/30,0,1)).astype(np.uint8);line.putalpha(Image.fromarray(a));over(im,line,0,baseline-base)
    center(im,txt(c['subtitle'],'regular',105,1330,ink),800,477+12*(1-cue(t,.95,1.8)),cue(t,.95,1.8))
    center(im,txt(c['caption'],'italic',39,1260,red),800,602,cue(t,1.36,2.0))
    return im

@lru_cache(maxsize=16)
def lamp_base(gold,red):
    # Original procedural brass and glass. Draw supersampled locally for the curved silhouette.
    w,h=300,410;S=2;im=Image.new('RGBA',(w*S,h*S));d=ImageDraw.Draw(im)
    def poly(pts,c):d.polygon([(round(x*S),round(y*S)) for x,y in pts],fill=c)
    def path(pts,c,ww=2):d.line([(round(x*S),round(y*S)) for x,y in pts],fill=c,width=ww*S,joint='curve')
    # suspension chains, crown
    for end in (76,150,224):
        for j in range(18):
            u=(j+.5)/18;x=150+(end-150)*u;y=28+142*u
            d.ellipse(((x-3)*S,(y-6)*S,(x+3)*S,(y+6)*S),outline=gold,width=2*S)
    d.ellipse((140*S,12*S,160*S,32*S),outline=gold,width=3*S)
    # red glass vessel: per-scanline silhouette plus longitudinal shading. Rounded bowl.
    yy,xx=np.mgrid[:h*S,:w*S];X=xx/S;Y=yy/S
    width=np.interp(Y,[177,196,226,250,265],[77,74,60,37,8]);u=(X-150)/np.maximum(width,1)
    m=(Y>=177)&(Y<=265)&(abs(u)<=1)
    light=.65+.35*np.sqrt(np.maximum(0,1-u*u))+.18*np.exp(-((u+.42)/.10)**2)
    rgb=np.clip(np.array(red[:3])[None,None,:]*light[...,None]+np.exp(-((X-150)/37)**2-((Y-190)/45)**2)[...,None]*np.array([42,26,10]),0,255).astype(np.uint8)
    bowl=Image.fromarray(np.dstack((rgb,np.where(m,255,0).astype(np.uint8))));im.alpha_composite(bowl);d=ImageDraw.Draw(im)
    for y,rx,ry in [(174,82,12),(180,80,8),(253,36,7),(264,17,5)]:
        d.ellipse(((150-rx)*S,(y-ry)*S,(150+rx)*S,(y+ry)*S),fill=(83,55,31,255),outline=gold,width=3*S)
        d.arc(((150-rx+3)*S,(y-ry+2)*S,(150+rx-3)*S,(y+ry-2)*S),200,335,fill=(245,217,154,255),width=2*S)
    for k in (-1,1):
        pts=bez((150+k*71,187),(150+k*85,226),(150+k*42,258),(150+k*8,264));path(pts,gold,3)
    # hanging finial and flared metallic rim
    poly([(136,268),(164,268),(156,282),(150,296),(144,282)],gold)
    d.ellipse((146*S,295*S,154*S,303*S),fill=gold)
    return im.resize((w,h),Image.Resampling.LANCZOS)

def kandela(c,t):
    im=Image.new('RGBA',(W,H));gold=col(c['accent']);ink=col(c['ink']);red=col(c['secondary']);p=cue(t,.10,1.30)
    # Subtle swing on arrival, fixed hold. Lamp and light independent of the text.
    lamp=lamp_base(gold,red).copy();angle=6*math.sin(p*math.pi*2)*(1-p)
    x=253;y=210-40*(1-p)
    # Flame follows the lamp's suspension pivot, settles into a fixed organic silhouette.
    flame=Image.new('RGBA',(300,300));fd=ImageDraw.Draw(flame);a=cue(t,.70,1.55);cy=150;cx=150
    if a>0:
        # glow from a Gaussian field, not a solid rectangle
        yy,xx=np.mgrid[:300,:300];r=((xx-cx)/53)**2+((yy-cy)/72)**2;g=np.round(60*np.exp(-r)*a).astype(np.uint8)
        glow=Image.new('RGBA',(300,300),(236,146,52,0));glow.putalpha(Image.fromarray(g));flame.alpha_composite(glow)
        pts=bez((cx,cy+18),(cx-26*a,cy+9),(cx+9*a,cy-22),(cx+2*a,cy-40*a),32)+bez((cx+2*a,cy-40*a),(cx+26*a,cy-9),(cx+22*a,cy+13),(cx,cy+18),32)
        ImageDraw.Draw(flame).polygon(pts,fill=(235,153,49,round(255*a)))
        ImageDraw.Draw(flame).ellipse((cx-7*a,cy-8*a,cx+7*a,cy+14*a),fill=(255,239,183,round(255*a)))
        center(lamp,flame,150,144)
    lamp=lamp.rotate(angle,Image.Resampling.BICUBIC,expand=False,center=(150,20));over(im,lamp,x,y,p)
    # An adjustable title block uses optical left alignment and actual measured width.
    tx=620;main=txt(c['title'],'regular',112,880,ink);sub=txt(c['subtitle'],'italic',43,880,gold);q=cue(t,.65,1.72)
    d=ImageDraw.Draw(im);line=cue(t,.58,1.42);d.line((tx-38,330,tx-38,330+158*line),fill=gold,width=3) if line>0 else None
    over(im,main,tx+18*(1-q),353-main.height/2,q);over(im,sub,tx,446-sub.height/2,cue(t,1.20,2.0))
    q=cue(t,1.22,1.94);rw=min(740,max(main.width,sub.width)-12)
    if q>0:
        d=ImageDraw.Draw(im);d.line((tx,500,tx+rw*q,500),fill=gold,width=2);diamond(d,tx+rw*q,500,4,gold)
    return im

EFFECTS={'AURUM':aurum,'RUBRIC':rubric,'KANDELA':kandela}
def frame(c,t,duration):
    if duration<3 or not math.isfinite(duration):raise ValueError('duration >= 3 seconds required')
    # exact first/last transparent; fixed entrance and exit, extend only hold.
    if t<0 or t>=duration-1/FPS-1e-8:return Image.new('RGBA',(W,H))
    im=EFFECTS[c['effect']](c,min(t,2.0));return opacity(im,cue(t,0,.12)*(1-cue(t,duration-.64,duration-1/FPS)))
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def render(c,out,duration):
    out.mkdir(parents=True,exist_ok=True);n=round(duration*FPS);duration=n/FPS
    # Render one RGBA stream, pad without modifying transparent edges, split into alpha and preview.
    bg='0x'+''.join(f'{v:02x}' for v in c['background'][:3]);filt=f'[0:v]format=rgba,pad=1920:1080:160:140:color=black@0,split=2[a][b];color=c={bg}:s=1920x1080:r=25[bg];[bg][b]overlay=shortest=1:format=rgb,format=yuv420p[p]'
    cmd=['ffmpeg','-hide_banner','-loglevel','error','-y','-filter_complex_threads','1','-f','rawvideo','-pix_fmt','rgba','-s',f'{W}x{H}','-r',str(FPS),'-i','pipe:0','-filter_complex',filt,'-map','[p]','-c:v','libx264','-preset','veryfast','-crf','17','-threads','2','-pix_fmt','yuv420p','-frames:v',str(n),'-movflags','+faststart',str(out/'preview.mp4'),'-map','[a]','-c:v','ffv1','-level','3','-threads','2','-pix_fmt','bgra','-frames:v',str(n),str(out/'alpha.mkv')]
    hashes=[];p=subprocess.Popen(cmd,stdin=subprocess.PIPE)
    try:
        for i in range(n):
            im=frame(c,i/FPS,duration);raw=im.tobytes();hashes.append(hashlib.sha256(raw).hexdigest());p.stdin.write(raw)
        p.stdin.close();rc=p.wait()
        if rc:raise RuntimeError('ffmpeg failed '+str(rc))
    finally:
        if p.poll() is None:p.kill();p.wait()
    (out/'encoder.json').write_text(json.dumps({'command':cmd,'frames':n,'local_rgba_sha256':hashes},indent=2));print(c['effect'],sha(out/'preview.mp4'),flush=True)
def main():
    p=argparse.ArgumentParser();p.add_argument('--config',type=Path,default=ROOT/'settings.json');p.add_argument('--output',type=Path,default=ROOT/'output');p.add_argument('--duration',type=float,default=6.);p.add_argument('--still',type=float);args=p.parse_args();c=json.loads(args.config.read_text())
    if args.still is not None:
        args.output.mkdir(parents=True,exist_ok=True);im=frame(c,args.still,args.duration);base=Image.new('RGBA',(1920,1080),col(c['background']));base.alpha_composite(im,(160,140));base.convert('RGB').save(args.output/'still.png');return
    render(c,args.output,args.duration)
if __name__=='__main__':main()
