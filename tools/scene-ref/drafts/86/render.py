"""Stage 86 v3: transparent, text-led liturgical titles. No generated images or background inputs."""
from pathlib import Path
import argparse, io, math, hashlib, json, subprocess, sys
import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
from fontTools.ttLib import TTFont
import cairosvg
W,H,FPS=1920,1080,25
ENTRY,EXIT=2.16,.72
SEED=863
SPECS={
 '86A_VECERNIE_v3':dict(title='Vecernie',subtitle='Lumină din lumină',x=1080,y=480,size=210,maxw=1130,suby=731,subsize=68,ornx=325,orny=525, font='Kogaion SC FR v39.ttf',sha='3c3679927b6025abcab9ce0ae13676e0ff97bb667cbb960cc902a2f3b0fb61be',archive='kogaion_sc_fr.zip',license='Personal use only; commercial permission required'),
 '86B_PASCHA_v3':dict(title='Troparul Învierii',subtitle='Hristos a înviat!',x=960,y=520,size=178,maxw=1510,suby=766,subsize=76,ornx=960,orny=255,font='Ponomar-Regular.ttf',sha='993e3b12863b26483630ba61c01b4501d4aae6948cd02b8d81e98a2be7678ac6',archive='ponomar.zip',license='SIL OFL 1.1')}
SUBSHA='96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0'
GOLD=(220,182,112); IVORY=(250,239,214)
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def cue(t,a,b):
 p=max(0,min(1,(t-a)/(b-a))); return p*p*p*(p*(p*6-15)+10)
def fade(im,p):
 if p>=1:return im
 out=im.copy();out.putalpha(im.getchannel('A').point([round(i*max(0,p)) for i in range(256)]));return out
def put(im,layer,x,y,p=1):
 if p>0:im.alpha_composite(fade(layer,p),(round(x-layer.width/2),round(y-layer.height/2)))
def masktext(text,path,size,maxw):
 if not text.strip():return Image.new('L',(1,1))
 while size>=18:
  f=ImageFont.truetype(path,size);b=f.getbbox(text)
  if max(f.getlength(text),b[2]-b[0])<=maxw:break
  size-=1
 else:raise ValueError('text cannot fit')
 m=Image.new('L',(b[2]-b[0]+32,b[3]-b[1]+32));ImageDraw.Draw(m).text((16-b[0],16-b[1]),text,font=f,fill=255);return m

def metal(m,seed=SEED):
 # Signed-distance bevel derived from real glyph or ornament silhouettes; smooth, fixed light.
 a=np.asarray(m,dtype=np.float32)/255;inside=a>.5;d=distance_transform_edt(inside)-distance_transform_edt(~inside)+a-.5
 z=gaussian_filter(np.clip(d/4.5,0,1),.85);dy,dx=np.gradient(z);light=np.clip(-dx*1.6-dy*2.7,-.8,.85)
 yy,xx=np.mgrid[:m.height,:m.width];rng=np.random.default_rng(seed);grain=gaussian_filter(rng.normal(0,1,a.shape),.7)*.035
 # Satin gold, subtle highlights at the bevel, no repeated bands or glitter.
 v=.86+.105*np.cos(yy/max(1,m.height)*math.pi)+.028*np.sin(xx*.009+yy*.013)+grain+light*.51
 rgb=np.clip(v[...,None]*np.array([247,205,132])+np.maximum(light,0)[...,None]*np.array([12,25,48]),0,255).astype('uint8')
 ink=Image.fromarray(np.dstack((rgb,np.asarray(m))),'RGBA')
 sh=Image.new('RGBA',m.size,(24,12,7,0));sh.putalpha(m.filter(ImageFilter.GaussianBlur(2.2)).point(lambda n:round(n*.55)));sh.alpha_composite(ink);return sh

def ivory(m):
 im=Image.new('RGBA',m.size,IVORY+(255,));im.putalpha(m);return im

def svg(w,h,body):
 s=f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">{body}</svg>'
 return Image.open(io.BytesIO(cairosvg.svg2png(bytestring=s.encode()))).convert('RGBA')
def goldsvg(w,h,body):return metal(svg(w,h,body).getchannel('A'))

def leaf(x,y,angle,scale=1):
 return f'<path transform="translate({x} {y}) rotate({angle}) scale({scale})" d="M0 0 C5 -11 17 -16 29 -15 C25 -3 13 3 0 0Z" fill="white"/>'
def sprigs(cx,cy,s=1):
 b=f'<g transform="translate({cx} {cy}) scale({s})">'
 for k in (-1,1):
  b+=f'<g transform="scale({k} 1)"><path d="M24 0 C64 -8 91 -27 136 -26 S207 -8 251 -24" fill="none" stroke="white" stroke-width="2.5" stroke-linecap="round"/><path d="M58 -10 C76 13 108 18 115 4 C119 -6 106 -10 102 -4" stroke="white" stroke-width="2" fill="none"/>'
  for j in range(6):
   x=53+j*29;y=-8-17*math.sin(j*.55);b+=leaf(x,y,-44,.77)+leaf(x+10,y+2,43,.66)
  b+='</g>'
 return b+'</g>'
def cross(cx,cy,s):
 # One unified silhouette, quatrefoil terminals; no overlapping stroke edges.
 b=f'<g transform="translate({cx} {cy}) scale({s})" fill="white"><path d="M-7 -55 H7 V-7 H48 V7 H7 V69 H-7 V7 H-48 V-7 H-7Z"/>'
 for x,y in [(0,-55),(0,69),(-48,0),(48,0)]:
  b+=f'<circle cx="{x}" cy="{y}" r="10"/>'
  for dx,dy in ([(-8,0),(8,0)] if x==0 else [(0,-8),(0,8)]):b+=f'<circle cx="{x+dx}" cy="{y+dy}" r="5.7"/>'
 return b+'</g>'
def divider(w,pas):
 mid=w/2;b=f'<path d="M22 44 H{mid-270} M{mid+270} 44 H{w-22}" stroke="white" stroke-width="1.7"/>'+sprigs(mid,44,.96)
 b+=cross(mid,43,.22) if pas else f'<path d="M{mid} 33 l8 11 -8 11 -8 -11Z" fill="white"/>'
 return goldsvg(w,88,b)
def lamp():
 # Small liturgical lamp, a discrete ornamental actor rather than a full scene.
 w,h=370,530;b='<defs><linearGradient id="b" x1="0%" y1="0%" x2="100%" y2="0%"><stop stop-color="#604019"/><stop offset=".22" stop-color="#c49a58"/><stop offset=".4" stop-color="#f3d9a1"/><stop offset=".63" stop-color="#aa7539"/><stop offset=".85" stop-color="#d7b16e"/><stop offset="1" stop-color="#66441e"/></linearGradient><linearGradient id="r"><stop stop-color="#3e1019"/><stop offset=".32" stop-color="#81232e"/><stop offset=".49" stop-color="#c34b3c"/><stop offset=".72" stop-color="#76202e"/><stop offset="1" stop-color="#39101a"/></linearGradient></defs>'
 for s in (-1,1):
  for i in range(13):
   y=24+i*15;x=185+s*(27+i*5.2);b+=f'<ellipse cx="{x}" cy="{y}" rx="4.8" ry="9.4" transform="rotate({-s*18} {x} {y})" stroke="url(#b)" stroke-width="2.8" fill="none"/>'
 b+='<circle cx="185" cy="15" r="10" fill="none" stroke="url(#b)" stroke-width="3"/><path d="M86 218 Q185 201 284 218 L266 288 Q185 317 104 288Z" fill="url(#r)" stroke="#d7a260" stroke-width="1.7"/><ellipse cx="185" cy="218" rx="99" ry="13" fill="#4e1721" stroke="url(#b)" stroke-width="4"/><path d="M103 232 Q109 267 119 279" stroke="#f5a78c" stroke-opacity=".6" stroke-width="3" fill="none"/><path d="M101 288 Q185 311 269 288 Q258 363 219 380 Q185 400 151 380 Q112 363 101 288Z" fill="url(#b)" stroke="#e3bc76" stroke-width="1.5"/><ellipse cx="185" cy="292" rx="85" ry="10" fill="none" stroke="#f1d395" stroke-width="3"/><path d="M151 380 Q185 397 219 380 L207 402 Q185 415 163 402Z" fill="url(#b)"/><path d="M168 409 Q185 430 202 409 L190 437 H180Z" fill="url(#b)"/>'
 for i in range(19):
  x=107+8.6*i;y=300+9*math.sin(i*math.pi/18);b+=f'<circle cx="{x}" cy="{y}" r="2" fill="#f6d69a" stroke="#755022" stroke-width=".6"/>'
 for s in (-1,1):
  b+=f'<g transform="translate(185 341) scale({s} 1)"><path d="M29 4 C65 -24 80 4 54 18 C40 23 37 9 47 5 M26 -6 Q52 -31 67 -19" stroke="#795024" stroke-width="2" fill="none"/><path d="M38 -10 Q46 -27 62 -22 Q55 -12 38 -10Z" fill="#f0ce8e"/></g>'
 b+='<circle cx="185" cy="342" r="26" fill="#80572d" stroke="#edca8d" stroke-width="2"/><circle cx="185" cy="342" r="22" fill="url(#b)"/>'
 # emblem and pendant gold as independent shape
 im=svg(w,h,b);put(im,goldsvg(74,76,cross(37,34,.24)),185,343);put(im,goldsvg(86,100,cross(43,45,.43)),185,468)
 return im

def flame():
 # Small continuous flame shape and soft radial light. No moving texture or per-frame noise.
 m=svg(140,160,'<path d="M70 18 C68 45 93 66 86 91 Q80 110 67 110 Q48 106 48 90 C44 70 65 44 70 18Z" fill="#e6a14e"/><path d="M70 41 C71 62 82 76 77 94 Q69 108 60 95 C54 77 66 59 70 41Z" fill="#fff1c8"/>');a=m.getchannel('A');g=Image.new('RGBA',m.size,(255,186,80,0));g.putalpha(a.filter(ImageFilter.GaussianBlur(15)).point(lambda n:round(n*.38)));g.alpha_composite(m);return g

def pascha():
 # An open, fine engraved arch; no opaque backing or massive light bloom.
 w,h=650,340;b='<path d="M70 268 A255 238 0 0 1 580 268 M82 268 A243 226 0 0 1 568 268" stroke="white" stroke-width="2.2" fill="none"/>'
 for s in (-1,1):
  b+=f'<g transform="translate(325 220) scale({s} 1)"><path d="M110 19 C170 -1 179 -67 210 -113" fill="none" stroke="white" stroke-width="2.7"/>'
  for j in range(6):
   x=112+j*17;y=18-j*22;b+=leaf(x,y,-103,.82)+leaf(x+4,y-8,-22,.72)
  b+='</g>'
 b+=cross(325,142,1.35)
 # narrow rays, arranged with symmetry, not a dense starburst.
 for j in range(13):
  a=math.radians(195+j*12.5);r=112;R=129+(j%2)*13;x=325;y=144
  b+=f'<path d="M{x+r*math.cos(a)} {y+r*math.sin(a)} L{x+R*math.cos(a)} {y+R*math.sin(a)}" stroke="white" stroke-width="1.4"/>'
 return goldsvg(w,h,b)

def reveal(layer,p,center=False):
 if p>=1:return layer
 if p<=0:return fade(layer,0)
 w,h=layer.size;x=np.arange(w,dtype=np.float32);feather=100
 if center:x=np.abs(x-(w-1)/2);lim=p*((w-1)/2+feather)
 else:lim=p*(w+feather)
 a=np.clip((lim-x)/feather,0,1);out=layer.copy();out.putalpha(Image.fromarray((np.asarray(layer.getchannel('A'))*a[None,:]).round().astype('uint8')));return out

def light_sweep(layer,p):
 if not 0<p<1:return Image.new('RGBA',layer.size)
 w,h=layer.size;x=np.arange(w);band=np.exp(-((x-(p*(w+260)-130))/65)**2)*math.sin(math.pi*p)**2*.36
 im=Image.new('RGBA',layer.size,(255,240,185,0));im.putalpha(Image.fromarray((np.asarray(layer.getchannel('A'))*band[None,:]).round().astype('uint8')));return im

def fontinfo(path,text,expected,role,archive,licence):
 f=TTFont(path);cm=f.getBestCmap();missing=''.join(sorted({ch for ch in text if not ch.isspace() and ord(ch) not in cm}));h=sha(path)
 if h!=expected:raise ValueError('wrong font bytes '+str(path))
 if missing:raise ValueError('missing glyphs '+missing)
 d=dict(role=role,family=f['name'].getDebugName(1),style=f['name'].getDebugName(2),weight=f['OS/2'].usWeightClass,file=Path(path).name,version=f['name'].getDebugName(5),package_or_url=archive,sha256=h,licence=licence,included_in_package=False,variable_axes=None,missing_romanian=''.join(ch for ch in 'ĂÂÎȘȚăâîșț' if ord(ch) not in cm));f.close();return d

class Scene:
 def __init__(self,c,font,subfont,pas):
  self.c=c;self.pas=pas;self.title=metal(masktext(c['title'],font,c['size'],c['maxw']));self.sub=ivory(masktext(c['subtitle'],subfont,c['subsize'],c['maxw']));self.div=divider(min(c['maxw'],max(610,self.title.width-30)),pas);self.orn=pascha() if pas else lamp();self.flame=flame()
 def frame(self,t,end):
  c=self.c;im=Image.new('RGBA',(W,H));p=cue(t,.03,1.16);x=c['x'];y=c['y'];ox=c['ornx'];oy=c['orny'];
  if self.pas:put(im,self.orn,ox,oy,p)
  else:
   # no animated camera, no oscillation or moving type. Lamp is anchored; flame lights separately.
   put(im,self.orn,ox,oy,p);put(im,self.flame,ox,oy-77,cue(t,.38,1.13))
  put(im,reveal(self.title,cue(t,.42,1.82),self.pas),x,y)
  if .78<t<2.10:put(im,light_sweep(reveal(self.title,cue(t,.42,1.82),self.pas),(t-.78)/1.32),x,y,.6)
  put(im,reveal(self.div,cue(t,1.1,1.93),True),x,650 if not self.pas else 675)
  put(im,self.sub,x,c['suby'],cue(t,1.46,ENTRY))
  return fade(im,cue(end-t,0,EXIT))

def main():
 p=argparse.ArgumentParser();p.add_argument('--asset',choices=SPECS,required=True);p.add_argument('--font',required=True);p.add_argument('--subfont',required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--title');p.add_argument('--subtitle');p.add_argument('--duration',type=float,default=6);p.add_argument('--still',action='store_true');a=p.parse_args();c=SPECS[a.asset].copy();c.update({k:v for k,v in [('title',a.title),('subtitle',a.subtitle)] if v is not None});n=round(a.duration*FPS);end=(n-1)/FPS
 if not 4<=a.duration<=300:raise ValueError('duration 4–300 sec')
 fonts=[fontinfo(a.font,c['title'],c['sha'],'title',c['archive'],c['license']),fontinfo(a.subfont,c['subtitle'],SUBSHA,'subtitle','Noto Serif Display Italic; local Noto distribution','SIL OFL 1.1')];s=Scene(c,a.font,a.subfont,'PASCHA' in a.asset);o=a.out;o.mkdir(parents=True,exist_ok=True);bg=Image.new('RGBA',(W,H),(0,0,0,255));hold=s.frame(3,end);Image.alpha_composite(bg,hold).convert('RGB').save(o/'hold.png');hold.save(o/'hold_alpha.png');(o/'settings.json').write_text(json.dumps(c,ensure_ascii=False,indent=2));(o/'font_provenance.json').write_text(json.dumps(fonts,ensure_ascii=False,indent=2));
 if a.still:return
 base=['ffmpeg','-v','error','-y','-f','rawvideo','-s',f'{W}x{H}','-r',str(FPS)];ac=base+['-pix_fmt','rgba','-i','-','-filter_threads','1','-threads','2','-c:v','ffv1','-pix_fmt','bgra',str(o/'alpha.mkv')];rc=base+['-pix_fmt','rgb24','-i','-','-filter_threads','1','-threads','2','-c:v','libx264','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(o/'preview.mp4')];ap=subprocess.Popen(ac,stdin=subprocess.PIPE);rp=subprocess.Popen(rc,stdin=subprocess.PIPE);hashes=[];hb=hold.tobytes();hr=Image.alpha_composite(bg,hold).convert('RGB').tobytes()
 for i in range(n):
  t=i/FPS
  if ENTRY<=t<=end-EXIT:raw,rgb=hb,hr
  else:
   im=s.frame(t,end);raw=im.tobytes();rgb=Image.alpha_composite(bg,im).convert('RGB').tobytes()
  hashes.append(hashlib.sha256(raw).hexdigest());ap.stdin.write(raw);rp.stdin.write(rgb)
 for pr in (ap,rp):pr.stdin.close()
 for pr in (ap,rp):
  if pr.wait():raise RuntimeError('encoder failed')
 (o/'source_frame_hashes.json').write_text(json.dumps(hashes));(o/'encoder.json').write_text(json.dumps(dict(alpha=ac,mp4=rc),indent=2));print(a.asset, 'rendered',n,flush=True)
if __name__=='__main__':main()
