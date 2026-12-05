# Dafin Stage88: final source. CONFIG is injected at creation, never changed during replay.
CONFIG = {'id': '88C_LUT_v1', 'mode': 'paint', 'title': 'Pământ românesc', 'subtitle': 'Tradiție, suflet și lumină', 'title_size': 151, 'sub_size': 61, 'maxw': 1430, 'x': 960, 'y': 470, 'title_color': '#264b70', 'sub_color': '#3f5265', 'accent': ['#2d5477', '#88a2aa', '#a64f3f'], 'bg': '#f4ecda', 'fonts': [{'role': 'title', 'family': 'Noto Serif Display', 'style': 'Bold', 'weight': 700, 'file': 'NotoSerifDisplay-Bold.ttf', 'version': 'Version 2.003; ttfautohint (v1.8.3) -l 8 -r 50 -G 200 -x 14 -D latn -f none -a qsq -X ""', 'package_or_url': 'Debian fonts-noto-core 20201225-2; https://packages.debian.org/bookworm/fonts-noto-core', 'sha256': '8666c2488e681a31670f9fc0b5d59fa4f21f2a0664a76876fe49ebd832f673c7', 'licence': 'SIL OFL 1.1', 'included_in_package': False, 'variable_axes': None}, {'role': 'subtitle', 'family': 'Noto Serif Display', 'style': 'Italic', 'weight': 400, 'file': 'NotoSerifDisplay-Italic.ttf', 'version': 'Version 2.003; ttfautohint (v1.8.3) -l 8 -r 50 -G 200 -x 14 -D latn -f none -a qsq -X ""', 'package_or_url': 'Debian fonts-noto-core 20201225-2; https://packages.debian.org/bookworm/fonts-noto-core', 'sha256': '96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0', 'licence': 'SIL OFL 1.1', 'included_in_package': False, 'variable_axes': None}], 'intent': 'Hand-painted ceramic-inspired editorial title for Romanian folk culture and landscapes.', 'minspan': 980, 'maxspan': 1460, 'padding': 170}
from pathlib import Path
import argparse, hashlib, json, math, subprocess, sys
from functools import lru_cache
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops, features
from fontTools.ttLib import TTFont
W,H,FPS=1920,1080,25
ROOT=Path(__file__).resolve().parents[1]
SEED=88
ENTRY=2.28
EXIT=.76

def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def cl(x):return max(0,min(1,x))
def ease(x):x=cl(x);return x*x*(3-2*x)
def cue(t,a,b):return ease((t-a)/(b-a))
def rgba(h,a=255):return tuple(bytes.fromhex(h.lstrip('#')))+(a,)
def fade(im,p):
 if p>=1:return im
 o=im.copy();o.putalpha(im.getchannel('A').point([round(i*cl(p)) for i in range(256)]));return o

def put(im,layer,x,y,p=1):
 if p>0:im.alpha_composite(fade(layer,p),(round(x-layer.width/2),round(y-layer.height/2)))

def reveal(im,p,feather=64):
 if p>=1:return im
 a=np.abs(np.arange(im.width)-(im.width-1)/2)
 q=np.clip((p*(im.width/2+feather)-a)/feather,0,1)
 o=im.copy();o.putalpha(Image.fromarray(np.round(np.array(im.getchannel('A'))*q[None,:]).astype('uint8')));return o

def textlayer(text,path,size,maxw,col,material=False,tracking=0):
 if not text.strip():return Image.new('RGBA',(1,1))
 cm=TTFont(path).getBestCmap();missing=sorted({x for x in text if not x.isspace() and ord(x) not in cm});
 if missing:raise ValueError('Missing glyphs: '+''.join(missing))
 while size>=24:
  f=ImageFont.truetype(str(path),size);b=f.getbbox(text)
  if max(f.getlength(text),b[2]-b[0])<=maxw:break
  size-=1
 else:raise ValueError('Text cannot fit')
 m=Image.new('L',(b[2]-b[0]+24,b[3]-b[1]+24));ImageDraw.Draw(m).text((12-b[0],12-b[1]),text,font=f,fill=255)
 if not material:
  o=Image.new('RGBA',m.size,rgba(col));o.putalpha(m);return o
 # Low-amplitude wood grain and shallow carved bevel, strictly glyph-masked.
 a=np.asarray(m,dtype=np.float32)/255;soft=np.asarray(m.filter(ImageFilter.GaussianBlur(2.0)),dtype=np.float32)/255
 dy,dx=np.gradient(soft); bevel=np.clip((-.7*dx-dy)*4,-.36,.40)
 yy,xx=np.mgrid[:m.height,:m.width];rng=np.random.default_rng(SEED)
 grain=.04*np.sin(yy*.47+np.sin(xx*.023)*2.1)+.022*np.sin(yy*1.35+xx*.009)+rng.normal(0,.012,a.shape)
 base=np.array(rgba(col)[:3],dtype=float);rgb=np.clip(base*(1+grain[...,None]+bevel[...,None])+np.maximum(bevel,0)[...,None]*24,0,255).astype('uint8')
 return Image.fromarray(np.dstack((rgb,np.array(m))),'RGBA')

def woven(w,h,c):
 # actual warp/weft interlacing: alternating over/under strands, fixed texture, no temporal noise.
 yy,xx=np.mgrid[:h,:w]; cell=5; ix=xx//cell; iy=yy//cell
 edge=np.minimum(xx,w-1-xx); edgezone=edge<150
 u=np.abs((edge%50)-25);v=np.abs(yy-h/2);diamond=(u+v*.54<28)&edgezone;cut=(u+v*.54<10)&edgezone
 trim=(yy<9)|(yy>=h-9); inner=(yy>=12)&(yy<16)|(yy>=h-16)&(yy<h-12)
 rgb=np.zeros((h,w,3),float);rgb[:]=rgba(c['accent'][0])[:3];rgb[diamond]=rgba(c['accent'][1])[:3];rgb[cut]=rgba(c['accent'][0])[:3];rgb[trim|inner]=rgba(c['accent'][2])[:3]
 horizontal=(ix+iy)%2==0;phase=np.where(horizontal,yy%cell,xx%cell);light=.83+.19*np.sin(math.pi*(phase+.5)/cell)+.035*np.cos(xx*1.6+yy*.3)
 rgb=np.uint8(np.clip(rgb*light[...,None],0,255));im=Image.fromarray(np.dstack((rgb,np.full((h,w),255,np.uint8))),'RGBA')
 return im

def fringe(h,c):
 im=Image.new('RGBA',(72,h+12));d=ImageDraw.Draw(im)
 for i in range(0,h-4,5):
  y=i+6;length=50+7*math.sin(i*.18);co=c['accent'][1] if i%15==0 else c['accent'][2];d.line((71,y,71-length,y+2*math.sin(i*.3)),fill=rgba(co),width=3);d.line((71,y-1,71-length,y+2*math.sin(i*.3)-1),fill=(255,239,188,100),width=1)
 return im

def relief(mask,c):
 a=np.asarray(mask,dtype=np.float32)/255;soft=np.asarray(mask.filter(ImageFilter.GaussianBlur(2.2)),dtype=np.float32)/255;dy,dx=np.gradient(soft);yy,xx=np.mgrid[:mask.height,:mask.width]
 shade=.96+np.clip((-dx-dy)*4,-.44,.45)+.045*np.sin(xx*.17+np.sin(yy*.04)*2)+.022*np.sin(xx*.8+yy*.03);rgb=np.uint8(np.clip(np.array(rgba(c)[:3])*shade[...,None],0,255));return Image.fromarray(np.dstack((rgb,np.asarray(mask))),'RGBA')

def post(c):
 # Carved openwork stile: repeated angular chevron incisions, drilled diamonds, twisted border.
 w,h=146,388;m=Image.new('L',(w,h));d=ImageDraw.Draw(m);d.polygon([(7,0),(139,0),(139,350),(113,388),(33,388),(7,350)],fill=255)
 d.rectangle((19,10,127,344),outline=0,width=3);d.rectangle((26,17,120,337),outline=0,width=2)
 for y in range(40,315,55):
  d.polygon([(73,y-17),(94,y),(73,y+17),(52,y)],fill=0);d.polygon([(73,y-8),(82,y),(73,y+8),(64,y)],fill=255)
  for x in (38,108):d.line((x-6,y-23,x+6,y-12,x-6,y-1),fill=0,width=3)
 for x in (13,133):
  for y in range(12,350,13):d.line((x-4,y,x+4,y+9),fill=0,width=2)
 return relief(m,c['accent'][0])

def lintel(w,c):
 m=Image.new('L',(w,64));d=ImageDraw.Draw(m);d.rounded_rectangle((0,2,w-1,58),radius=6,fill=255);d.line((9,10,w-10,10),fill=0,width=2);d.line((9,49,w-10,49),fill=0,width=2)
 for x in range(w//2%44,w,44):
  d.polygon([(x,19),(x+12,30),(x,41),(x-12,30)],outline=0,width=2)
 return relief(m,c['accent'][0])

def paint_sprig(p,c):
 # Cobalt slip-painted branch: tapered brush path; leaves grow from their attachment points.
 w,h=370,184;ss=2;im=Image.new('RGBA',(w*ss,h*ss));d=ImageDraw.Draw(im);co=rgba(c['accent'][0]);hi=rgba(c['accent'][1]);red=rgba(c['accent'][2])
 def point(u):return np.array([18+332*u,143-88*u-26*math.sin(math.pi*u)])
 def poly(points,col):d.polygon([tuple(np.array(z)*ss) for z in points],fill=col)
 n=100;u=np.linspace(0,p,max(2,round(n*p)));pts=[point(t) for t in u]
 if p>0:
  for i in range(len(pts)-1):
   t=u[i];d.line([tuple(pts[i]*ss),tuple(pts[i+1]*ss)],fill=co,width=max(2,round((9-6*t)*ss)))
 for j,t in enumerate([.17,.30,.43,.56,.69,.82]):
  q=ease((p-t)/.18)
  if q<=0:continue
  o=point(t);ang=(-1 if j%2==0 else 1);v=np.array([.56,ang*.83]);v=v/np.linalg.norm(v);normal=np.array([-v[1],v[0]]);L=(52-13*t)*q;B=13*q
  outline=[o+v*L*r+normal*(math.sin(math.pi*r)**.85)*B for r in np.linspace(0,1,24)]+[o+v*L*r-normal*(math.sin(math.pi*r)**.85)*B for r in np.linspace(1,0,24)]
  poly(outline,co);d.line([tuple((o+v*L*.15)*ss),tuple((o+v*L*.8)*ss)],fill=hi,width=2)
 for j,t in enumerate([.34,.66,.92]):
  q=ease((p-t)/.08)
  if q<=0:continue
  x,y=point(t)+np.array([6,-23]);r=6*q;d.ellipse(((x-r)*ss,(y-r)*ss,(x+r)*ss,(y+r)*ss),fill=red)
 return im.resize((w,h),Image.Resampling.LANCZOS)

class Scene:
 def __init__(self,c,fontdir):
  self.c=c;self.mode=c['mode'];self.fontdir=Path(fontdir)
  for f in c['fonts']:
   assert sha(self.fontdir/f['file'])==f['sha256'],f"Wrong font {f['file']}"
  self.title=textlayer(c['title'],self.fontdir/c['fonts'][0]['file'],c['title_size'],c['maxw'],c['title_color'])
  self.sub=textlayer(c['subtitle'],self.fontdir/c['fonts'][1]['file'],c['sub_size'],c['maxw'],c['sub_color'])
  self.span=max(c['minspan'],min(c['maxspan'],max(self.title.width,self.sub.width)+c['padding']));self.span=int(self.span//2*2)
  self.anchor=[960,c['y']]
  if self.mode=='weave':self.orn=woven(self.span,216,c);self.f=fringe(216,c)
  elif self.mode=='gate':self.orn=lintel(self.span,c);self.post=post(c)
  else:self.orn=paint_sprig(1,c)
 def frame(self,t,end):
  c=self.c;im=Image.new('RGBA',(W,H));x=960;y=c['y'];p=cue(t,.05,1.58);q=cue(t,.52,1.66);s=cue(t,1.2,2.1)
  if self.mode=='weave':
   # Unroll from left edge with narrow curl highlight, then reveal letters on fabric.
   w=round(self.span*p);left=x-self.span/2
   if w>0:
    band=self.orn.crop((0,0,w,216));im.alpha_composite(band,(round(left),y-108));put(im,self.f,left-36,y,p);put(im,self.f.transpose(Image.Transpose.FLIP_LEFT_RIGHT),left+w+36,y,p)
    if p<1:
     curl=Image.new('RGBA',(18,216));d=ImageDraw.Draw(curl)
     for j in range(18):d.line((j,0,j,215),fill=(255,226,165,round(75*math.sin(math.pi*j/18)*(1-p))),width=1)
     put(im,curl,left+w-9,y)
   q=cue(t,.93,1.98);put(im,reveal(self.title,q),x,y,q);put(im,self.sub,x,y+188,s)
  elif self.mode=='gate':
   # Posts align to lintel ends, approach independently; lintel reveals outward from centre.
   a=cue(t,.04,1.1);dx=(1-a)*95
   for side in (-1,1):put(im,self.post if side<0 else self.post.transpose(Image.Transpose.FLIP_LEFT_RIGHT),x+side*(self.span/2-73+dx),y-5,a)
   put(im,reveal(self.orn,p,34),x,y-205,p);put(im,self.title,x,y-5+18*(1-q),q);put(im,self.sub,x,y+117,s)
  else:
   put(im,reveal(self.title,q,90),x,y-46,q);put(im,self.sub,x,y+77,s)
   branch=paint_sprig(cue(t,.06,1.72),c);put(im,branch,x-275,y+194);put(im,branch.transpose(Image.Transpose.FLIP_LEFT_RIGHT),x+275,y+194)
   r=Image.new('RGBA',(170,24));d=ImageDraw.Draw(r);k=cue(t,1.0,1.85);d.line((85-65*k,12,85+65*k,12),fill=rgba(c['accent'][0]),width=2);d.ellipse((80,7,90,17),fill=rgba(c['accent'][2]));put(im,r,x,y+194,k)
  return fade(im,cue(t,0,.2)*cue(end-t,0,EXIT))

def main():
 p=argparse.ArgumentParser();p.add_argument('--font-dir',type=Path,required=True);p.add_argument('--out',type=Path,default=ROOT/'output');p.add_argument('--title');p.add_argument('--subtitle');p.add_argument('--duration',type=float,default=6);p.add_argument('--still',action='store_true');p.add_argument('--time',type=float,default=3);p.add_argument('--settings',type=Path);a=p.parse_args();c=CONFIG.copy()
 if a.settings:c.update(json.loads(a.settings.read_text()))
 if a.title is not None:c['title']=a.title
 if a.subtitle is not None:c['subtitle']=a.subtitle
 if not 4<=a.duration<=300:raise ValueError('duration 4–300 seconds')
 n=round(a.duration*FPS);end=(n-1)/FPS;s=Scene(c,a.font_dir);o=a.out;o.mkdir(parents=True,exist_ok=True);plate=Image.new('RGBA',(W,H),rgba(c['bg']));hold=s.frame(ENTRY,end)
 def rgb(im):return Image.alpha_composite(plate,im).convert('RGB')
 if a.still:rgb(s.frame(a.time,end)).save(o/'hold.png');return
 rgb(hold).save(o/'hold.png');(o/'settings.json').write_text(json.dumps(c,ensure_ascii=False,indent=2));(o/'geometry.json').write_text(json.dumps({'title_layer_size':s.title.size,'subtitle_layer_size':s.sub.size,'span':s.span,'ornament_width':s.span,'ornament_height':s.orn.height,'ornament_anchor':s.anchor}));
 base=['ffmpeg','-v','error','-y','-f','rawvideo','-s',f'{W}x{H}','-r',str(FPS)];ac=base+['-pix_fmt','rgba','-i','-','-filter_threads','1','-threads','2','-c:v','ffv1','-level','3','-pix_fmt','bgra',str(o/'alpha.mkv')];rc=base+['-pix_fmt','rgb24','-i','-','-filter_threads','1','-threads','2','-c:v','libx264','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(o/'preview.mp4')];ap=subprocess.Popen(ac,stdin=subprocess.PIPE);rp=subprocess.Popen(rc,stdin=subprocess.PIPE);hashes=[];hb=hold.tobytes();hr=rgb(hold).tobytes();hh=hashlib.sha256(hb).hexdigest()
 try:
  for i in range(n):
   t=i/FPS
   if ENTRY<=t<=end-EXIT:raw,rr,h=hb,hr,hh
   else:
    im=s.frame(t,end);raw=im.tobytes();rr=rgb(im).tobytes();h=hashlib.sha256(raw).hexdigest()
   hashes.append(h);ap.stdin.write(raw);rp.stdin.write(rr)
 finally:
  for proc in (ap,rp):proc.stdin.close()
 codes=[proc.wait() for proc in (ap,rp)]
 if codes!=[0,0]:raise RuntimeError(codes)
 (o/'source_frame_hashes.json').write_text(json.dumps(hashes));(o/'encoder.json').write_text(json.dumps({'alpha':ac,'mp4':rc},indent=2))
if __name__=='__main__':main()
