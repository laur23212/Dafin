# Dafin Stage87: final source. CONFIG is injected at creation, never changed during replay.
CONFIG = {'id': '87C_UNIRE_v1', 'mode': 'rosette', 'title': 'Marea Unire', 'subtitle': '1 DECEMBRIE 1918', 'title_size': 148, 'sub_size': 44, 'maxw': 1090, 'x': 1190, 'y': 470, 'orn_x': 420, 'title_color': '#d9b477', 'sub_color': '#f0dfc1', 'rule_color': '#a87945', 'accent': ['#c89c60', '#765039', '#e6c28a'], 'bg': '#241e1a', 'fonts': [{'role': 'title', 'family': 'Noto Serif Display', 'style': 'Bold', 'weight': 700, 'file': 'NotoSerifDisplay-Bold.ttf', 'version': 'Version 2.003; ttfautohint (v1.8.3) -l 8 -r 50 -G 200 -x 14 -D latn -f none -a qsq -X ""', 'package_or_url': 'Debian fonts-noto-core 20201225-2; https://packages.debian.org/bookworm/fonts-noto-core', 'sha256': '8666c2488e681a31670f9fc0b5d59fa4f21f2a0664a76876fe49ebd832f673c7', 'licence': 'SIL OFL 1.1', 'included_in_package': False, 'variable_axes': None}, {'role': 'subtitle', 'family': 'Noto Sans', 'style': 'Regular', 'weight': 400, 'file': 'NotoSans-Regular.ttf', 'version': 'Version 2.004; ttfautohint (v1.8.3) -l 8 -r 50 -G 200 -x 14 -D latn -f none -a qsq -X ""', 'package_or_url': 'Debian fonts-noto-core 20201225-2; https://packages.debian.org/bookworm/fonts-noto-core', 'sha256': '89c3c497f618fdaa0b2d1e98fef93582f28c71debd2c4a8cdf41f190ced2909d', 'licence': 'SIL OFL 1.1', 'included_in_package': False, 'variable_axes': None}], 'intent': 'Solemn historical chapter opener with original faceted wood-carving inspired rosette and relief type.'}
from pathlib import Path
import argparse, hashlib, json, math, subprocess, sys
from functools import lru_cache
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops, features
from fontTools.ttLib import TTFont
W,H,FPS=1920,1080,25
ROOT=Path(__file__).resolve().parents[1]
SEED=87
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

def stitch_plan(n):
 # Original eight-point stepped diamond repeat, not a reconstruction of a named regional motif.
 # Each cell is two crossing strands; order is center outward, then top to bottom.
 cells=set()
 for y in range(-4,5):
  for x in range(-4,5):
   a,b=abs(x),abs(y)
   if a+b==4 or (a==0 and b<=2) or (b==0 and a<=2) or (a==1 and b==1):cells.add((x,y))
 allc=[]
 for j in range(-(n//2),n//2+1):
  for x,y in cells:
   allc.append((j*12+x,y,0 if j%2==0 else 1))
  if j<n//2:
   for x,y in [(5,0),(6,1),(7,0),(6,-1)]:allc.append((j*12+x,y,2))
 return sorted(allc,key=lambda c:(abs(c[0]),c[1],c[0]))

def stitches(n,p,colors,cell=10):
 plan=stitch_plan(n);width=(12*n+2)*cell;height=12*cell
 # 2x local raster, independent per-stitch grow; fixed coordinates and shading.
 s=2;im=Image.new('RGBA',(width*s,height*s));d=ImageDraw.Draw(im);cx=width*s/2;cy=height*s/2
 for j,(x,y,k) in enumerate(plan):
  v=cl(p*len(plan)-j);v=ease(v)
  if v==0:continue
  X=cx+x*cell*s;Y=cy+y*cell*s;r=cell*s*.37
  for dx,dy in [(1,1),(-1,1)]:
   x0,y0=X-dx*r,Y-dy*r;x1,y1=x0+2*dx*r*v,y0+2*dy*r*v
   d.line((x0,y0+1,x1,y1+1),fill=rgba('#412720',150),width=6)
   d.line((x0,y0,x1,y1),fill=rgba(colors[k]),width=5)
   d.line((x0,y0-1,x1,y1-1),fill=rgba('#f5dfb2',100),width=1)
 return im.resize((width,height),Image.Resampling.LANCZOS)

def ribbon(width,p,colors):
 # Three colored regions of one continuously unfolding cloth band, blue/yellow/red in reading order.
 h=76;w=width;im=Image.new('RGBA',(w+24,h+50));d=ImageDraw.Draw(im)
 length=w*p
 if length<=0:return im
 left=12+(w-length)/2;right=12+(w+length)/2
 # A decaying traveling wave displaces both cloth edges; no moving camera or changing texture.
 xs=np.linspace(left,right,max(8,round(length/3)));v=(xs-left)/length
 y=25+22*(1-p)*np.sin(2*math.pi*(v*1.25-p*.7));th=48-9*(1-p)*np.cos(2*math.pi*(v-p))
 for i in range(len(xs)-1):
  x0,x1=xs[i:i+2];u=(x0+x1-2*left)/(2*length);k=min(2,max(0,int(u*3)))
  shade=.98+.20*(1-p)*math.cos(2*math.pi*(u*1.25-p*.7))
  c=tuple(round(min(255,z*shade)) for z in rgba(colors[k])[:3])+(255,)
  d.polygon([(x0,y[i]),(x1+1,y[i+1]),(x1+1,y[i+1]+th[i+1]),(x0,y[i]+th[i])],fill=c)
 # At hold draw exact boundaries, no discretization artifacts or stripe overlap.
 if p>=1:
  for k in range(3):
   for row in range(48):
    shade=.91+.105*math.sin(math.pi*(row+.5)/48)+.018*math.sin(row*1.9)
    col=tuple(round(min(255,z*shade)) for z in rgba(colors[k])[:3])+(255,)
    d.line((12+round(w*k/3),25+row,12+round(w*(k+1)/3)-1,25+row),fill=col,width=1)
 # cloth selvage, smooth ends. keep narrow subdued seam, not a glow.
 for i in range(len(xs)-1):
  d.line((xs[i],y[i]+2,xs[i+1],y[i+1]+2),fill=(255,247,225,95),width=2)
  d.line((xs[i],y[i]+th[i]-3,xs[i+1],y[i+1]+th[i+1]-3),fill=(20,15,12,105),width=2)
 return im

def rosette(p,colors):
 # Eight carved facets, generated geometry, smooth sector growth from the centre.
 size=340;ss=2;im=Image.new('RGBA',(size*ss,size*ss));d=ImageDraw.Draw(im);c=size*ss/2
 def xy(r,a):return (c+r*ss*math.cos(a),c+r*ss*math.sin(a))
 for j in range(8):
  q=ease(cl(p*9-j*.42));a=-math.pi/2+j*math.pi/4
  if q<=0:continue
  tip=xy(146*q,a);v1=xy(65*q,a-math.pi/8);v2=xy(65*q,a+math.pi/8);ridge=xy(61*q,a)
  d.polygon([(c,c),v1,tip,ridge],fill=rgba(colors[0]));d.polygon([(c,c),ridge,tip,v2],fill=rgba(colors[1]))
  d.line([v1,tip,v2],fill=rgba(colors[2]),width=2)
  # inner chisel marks follow the petal ridge
  for h in (0.50,.72):
   d.line([xy(65*q*h,a-math.pi/10),xy(146*q*h,a),xy(65*q*h,a+math.pi/10)],fill=rgba(colors[2],130),width=2)
 r=158*ss;d.arc((c-r,c-r,c+r,c+r),-90,-90+360*p,fill=rgba(colors[2]),width=3)
 r=151*ss;d.arc((c-r,c-r,c+r,c+r),-90,-90+360*p,fill=rgba(colors[1]),width=2)
 return im.resize((size,size),Image.Resampling.LANCZOS)

class Scene:
 def __init__(self,c,fontdir):
  self.c=c;self.mode=c['mode'];self.fontdir=Path(fontdir)
  for font in c['fonts']:
   path=self.fontdir/font['file'];assert sha(path)==font['sha256'],f'Wrong font: {path.name}'
  self.title=textlayer(c['title'],self.fontdir/c['fonts'][0]['file'],c['title_size'],c['maxw'],c['title_color'],self.mode=='rosette')
  self.sub=textlayer(c['subtitle'],self.fontdir/c['fonts'][1]['file'],c['sub_size'],c['maxw'],c['sub_color'])
  self.span=max(360,min(c['maxw'],self.title.width+48));self.n=max(3,min(9,2*round((self.span/120-1)/2)+1))
  self.ribbon_width=round(self.span*.88)
 def frame(self,t,end):
  c=self.c;im=Image.new('RGBA',(W,H));x=c['x'];y=c['y'];v=cue(t,.18,1.42);sp=cue(t,1.05,1.91)
  if self.mode=='stitch':
   p=cue(t,.02,1.60);put(im,stitches(self.n,p,c['accent']),x,y-184)
   put(im,reveal(self.title,v),x,y+12*(1-v),v)
   put(im,self.sub,x,y+134,sp)
   put(im,stitches(max(3,self.n-2),cue(t,.70,2.13),c['accent'],7),x,y+224)
  elif self.mode=='ribbon':
   p=cue(t,.06,1.78);q=cue(t,.36,1.56)
   # Cloth begins at title baseline, descends as the title emerges. No baked type in cloth.
   ry=y+154-115*(1-p)
   put(im,reveal(self.title,q),x,y+22*(1-q),q)
   put(im,ribbon(self.ribbon_width,p,c['accent']),x,ry,cue(t,0,.3))
   put(im,self.sub,x,y+230,sp)
  else:
   p=cue(t,.02,1.54);put(im,rosette(p,c['accent']),c['orn_x'],y+37,cue(t,0,.28))
   put(im,reveal(self.title,v),x,y,v)
   # rule scales with title ink width; short diamond at its start.
   r=Image.new('RGBA',(round(self.span),14));d=ImageDraw.Draw(r);w=round((r.width-12)*cue(t,.75,1.75));d.line((8,7,8+w,7),fill=rgba(c['rule_color']),width=2);d.polygon([(0,7),(7,0),(14,7),(7,14)],fill=rgba(c['rule_color']));put(im,r,x,y+99,sp)
   put(im,self.sub,x,y+158,sp)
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
 rgb(hold).save(o/'hold.png');(o/'settings.json').write_text(json.dumps(c,ensure_ascii=False,indent=2));(o/'geometry.json').write_text(json.dumps({'title_layer_size':s.title.size,'subtitle_layer_size':s.sub.size,'span':s.span,'stitch_repeats':s.n,'ribbon_width':s.ribbon_width}));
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
