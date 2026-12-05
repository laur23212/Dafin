"""Dafin Stage 84 font-dependent source drafts. No substitute fonts in release mode."""
from pathlib import Path
import argparse, json, math, hashlib, subprocess, unicodedata, re, sys
from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont, ImageChops, features
from fontTools.ttLib import TTFont
ROOT=Path(__file__).resolve().parents[1]
W,H,FPS=1920,1080,25
SETTINGS={
 '84A':dict(name='PECETE',family='Kogaion SC FR',match='kogaion',title='SFÂNTUL NICOLAE',subtitle='Ierarh al Mirelor Lichiei',ink='#e8ca85',accent='#bc8b46',secondary='#f3e7cb',bg='#251d20',size=144),
 '84B':dict(name='CHENAR',family='Arhaic Atanasie',match='arhaicatanasie',title='Acatistul Bunei Vestiri',subtitle='Rugăciune și nădejde',ink='#70262a',accent='#9b713a',secondary='#44372b',bg='#f4ead5',size=134),
 '84C':dict(name='TRILOB',family='Arhaic Brâncovenesc',match='arhaicbrancovenesc',title='Mănăstirea Horezu',subtitle='Tradiție și credință',ink='#f5e7cc',accent='#bb9460',secondary='#e0cba6',bg='#303d39',size=137),
 '84D':dict(name='PSALM',family='Ponomar',match='ponomar',title='Doamne, miluiește',subtitle='Rugăciunea inimii',ink='#f8edd5',accent='#cfa965',secondary='#e2c99d',bg='#211e2c',size=154),
}
ROMANIAN='Ă Â Î Ș Ț ă â î ș ț'
ENTRY=2.0; EXIT=.64

def norm(s):return re.sub(r'[^a-z0-9]','',unicodedata.normalize('NFKD',s).encode('ascii','ignore').decode().lower())
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def validate(p,config,fixture=False):
    p=Path(p); f=TTFont(p)
    names=sorted({n.toUnicode() for n in f['name'].names if n.nameID in (1,4,6,16)})
    if not fixture and not any(config['match'] in norm(n) for n in names):raise ValueError(f"Expected {config['family']}; found {names}; fallback forbidden")
    cmap=f.getBestCmap(); missing=sorted(set(c for c in config['title']+config['subtitle']+ROMANIAN if not c.isspace() and ord(c) not in cmap))
    if missing:raise ValueError('Missing glyphs: '+', '.join(f'{c} U+{ord(c):04X}' for c in missing))
    result={'names':names,'sha256':sha(p),'version':f['name'].getDebugName(5),'weight':getattr(f.get('OS/2'),'usWeightClass',None),'fixture':fixture,'file':p.name,'variable_axes':[{ 'tag':a.axisTag,'default':a.defaultValue} for a in f['fvar'].axes] if 'fvar' in f else None}
    f.close();return result

def clamp(v):return max(0,min(1,v))
def ease(v):v=clamp(v);return v*v*(3-2*v)
def cue(t,a,b):return ease((t-a)/(b-a))
def rgba(h,a=255):return tuple(bytes.fromhex(h[1:]))+(round(a),)
def fade(im,p):
    if p>=1:return im
    o=im.copy();o.putalpha(im.getchannel('A').point([round(i*clamp(p)) for i in range(256)]));return o
@lru_cache(maxsize=128)
def mask(s,path,size,maxw):
    if not s.strip():return Image.new('L',(1,1)),size
    while size>=14:
        f=ImageFont.truetype(path,size);b=f.getbbox(s)
        if max(f.getlength(s),b[2]-b[0])<=maxw:break
        size-=1
    else:raise ValueError('Text too long')
    m=Image.new('L',(b[2]-b[0]+12,b[3]-b[1]+12));ImageDraw.Draw(m).text((6-b[0],6-b[1]),s,font=f,fill=255);return m,size

def text(s,path,size,maxw,color):
    m,_=mask(s,path,size,maxw);a=Image.new('RGBA',m.size,rgba(color,0));a.putalpha(m);return a

def put(im,layer,x,y,p=1):
    if p>0:im.alpha_composite(fade(layer,p),(round(x-layer.width/2),round(y-layer.height/2)))
def reveal(layer,p,axis='x',center=False):
    m=Image.new('L',layer.size);d=ImageDraw.Draw(m);w,h=layer.size
    if axis=='x':
        n=round(w*p); x=(w-n)//2 if center else 0
        if n>0:d.rectangle((x,0,x+n-1,h-1),fill=255)
    else:
        n=round(h*p);y=(h-n)//2 if center else 0
        if n>0:d.rectangle((0,y,w-1,y+n-1),fill=255)
    out=layer.copy();out.putalpha(ImageChops.multiply(layer.getchannel('A'),m));return out

def trace(d,pts,p,color,width=3):
    if p<=0:return
    dist=[math.dist(a,b) for a,b in zip(pts,pts[1:])];rem=sum(dist)*p;out=[pts[0]]
    for a,b,l in zip(pts,pts[1:],dist):
        if rem>=l:out.append(b);rem-=l
        else:
            if l:out.append(tuple(a[j]+(b[j]-a[j])*rem/l for j in (0,1)))
            break
    if len(out)>1:d.line(out,fill=color,width=width,joint='curve')
def diamond(d,x,y,r,c):d.polygon([(x,y-r),(x+r*.65,y),(x,y+r),(x-r*.65,y)],fill=c)
def arc_pts(cx,cy,rx,ry,a,b,n=120):return [(cx+rx*math.cos(math.radians(a+(b-a)*i/n)),cy+ry*math.sin(math.radians(a+(b-a)*i/n))) for i in range(n+1)]
def frame(id,c,path,t,duration):
    im=Image.new('RGBA',(W,H));d=ImageDraw.Draw(im);a=rgba(c['accent']); ink=rgba(c['ink']);x=960
    title=text(c['title'],path,c['size'],1400,c['ink']);sub=text(c['subtitle'],path,48,1240,c['secondary']);half=max(220,min(730,title.width/2+74))
    if id=='84A':
        # Engraver's seal: double medallion strokes converge, title lifts through a clipped ink window.
        for s in (-1,1):
            trace(d,arc_pts(x,301,53,53,-90 if s==1 else 90,90 if s==1 else 270),cue(t,.10,.95),a,3)
            trace(d,arc_pts(x,301,44,44,90 if s==1 else -90,270 if s==1 else 90),cue(t,.24,1.08),a,2)
        p=cue(t,.50,1.10)
        if p>0:
            d.line((x-19*p,301,x+19*p,301),fill=a,width=6);d.line((x,301-19*p,x,301+19*p),fill=a,width=6)
        q=cue(t,.40,1.55);put(im,reveal(title,q,'y',True),x,506,q)
        p=cue(t,1.13,1.85)
        for s in (-1,1):
            trace(d,[(x+s*18,637),(x+s*half,637)],p,a,2)
            if p==1:diamond(d,x+s*half,637,7,a)
        put(im,sub,x,709,cue(t,1.35,2.0))
    elif id=='84B':
        # Two intertwined manuscript paths, traced in opposite directions, with optical crossings.
        for y in (330,729):
            p=cue(t,.10,1.38);length=2*half
            for phase in (0,math.pi):
                pts=[(x-half+length*i/280,y+13*math.sin(phase+2*math.pi*7*i/280)) for i in range(281)]
                trace(d,pts if phase==0 else pts[::-1],p,a if phase==0 else ink,3)
            if p==1:
                for s in (-1,1):diamond(d,x+s*(half+12),y,8,a)
        q=cue(t,.47,1.62);put(im,reveal(title,q,'x',True),x,481)
        put(im,sub,x,612,cue(t,1.32,2.0))
    elif id=='84C':
        # Three-lobed architectural arch drawn from its two spring points. Geometry adapts to width.
        r=min(half,690);cy=417
        pts=[(x-r,676),(x-r,cy)]+[(x-r*math.cos(math.pi*i/160),cy-128*math.sin(math.pi*i/160)-35*math.sin(3*math.pi*i/160)**2) for i in range(161)]+[(x+r,676)]
        mid=len(pts)//2;p=cue(t,.12,1.50)
        trace(d,pts[:mid+1],p,a,4);trace(d,pts[mid:][::-1],p,a,4)
        # inset line with same geometry, separate actor
        inset=[(x+(px-x)*.965,py+12) for px,py in pts];trace(d,inset[:mid+1],cue(t,.34,1.70),a,2);trace(d,inset[mid:][::-1],cue(t,.34,1.70),a,2)
        q=cue(t,.55,1.72);put(im,title,x,500+round(22*(1-q)),q);put(im,sub,x,625,cue(t,1.36,2.0))
    else:
        # Prayer line: a fine gold rubric grows from center; glyph silhouettes are revealed in a measured reading direction.
        p=cue(t,.12,1.04)
        for s in (-1,1):trace(d,[(x+s*15,373),(x+s*half,373)],p,a,2)
        if p>0:diamond(d,x,373,9*p,a)
        q=cue(t,.40,1.78);put(im,reveal(title,q,'x'),x,510)
        put(im,sub,x,660+round(12*(1-cue(t,1.37,2.0))),cue(t,1.37,2.0))
    return fade(im,cue(t,0,.2)*cue(duration-t,0,EXIT))

def encode(id,c,path,out,duration):
    out.mkdir(parents=True,exist_ok=True);n=round(duration*FPS);duration=(n-1)/FPS
    common=['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgba','-s',f'{W}x{H}','-r',str(FPS),'-i','-','-filter_threads','1','-threads','2']
    # Both files are derived from the same straight-RGBA frames. Preview plate is independent.
    alpha=subprocess.Popen(common+['-c:v','ffv1','-pix_fmt','bgra',str(out/'alpha.mkv')],stdin=subprocess.PIPE)
    rgbcmd=['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s',f'{W}x{H}','-r',str(FPS),'-i','-','-filter_threads','1','-threads','2','-c:v','libx264','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'preview.mp4')]
    rgb=subprocess.Popen(rgbcmd,stdin=subprocess.PIPE)
    plate=Image.new('RGBA',(W,H),rgba(c['bg']));hashes=[]
    try:
        for i in range(n):
            im=frame(id,c,path,i/FPS,duration);data=im.tobytes();hashes.append(hashlib.sha256(data).hexdigest());alpha.stdin.write(data);rgb.stdin.write(Image.alpha_composite(plate,im).convert('RGB').tobytes())
    finally:
        for proc in (alpha,rgb):proc.stdin.close()
        for proc in (alpha,rgb):
            if proc.wait():raise RuntimeError('Encoder failed')
    (out/'source_frame_hashes.json').write_text(json.dumps(hashes));(out/'encoder.json').write_text(json.dumps({'alpha':alpha.args,'preview':rgbcmd},indent=2))

def main():
    p=argparse.ArgumentParser();p.add_argument('id',choices=SETTINGS);p.add_argument('--font',required=True,type=Path);p.add_argument('--title');p.add_argument('--subtitle');p.add_argument('--duration',type=float,default=6);p.add_argument('--out',type=Path);args=p.parse_args();c=SETTINGS[args.id].copy()
    if args.title is not None:c['title']=args.title
    if args.subtitle is not None:c['subtitle']=args.subtitle
    if not math.isfinite(args.duration) or not 4<=args.duration<=300:raise ValueError('Duration must be 4–300 seconds')
    info=validate(args.font,c);out=args.out or ROOT/args.id/'output';encode(args.id,c,str(args.font.resolve()),out,args.duration);(out/'font_provenance.json').write_text(json.dumps(info,indent=2,ensure_ascii=False));(out/'settings.json').write_text(json.dumps(c,indent=2,ensure_ascii=False))
if __name__=='__main__':main()
