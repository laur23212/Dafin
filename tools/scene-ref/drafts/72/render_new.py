#!/usr/bin/env python3
"""Stage 72: six original full-text highlight renderers, using the Stage 71 layout core."""
import argparse,json,math
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFilter
import base_renderer as B
STYLES={'dry_ink':((202,157,110),245,28,23),'watercolor':((130,180,174),220,32,24),'ribbon':((50,91,108),255,37,22),'pastel':((224,156,177),235,27,23),'ink_bleed':((164,155,211),235,28,23),'highlighter_pen':((232,222,73),218,26,20)}
B.STYLES.update(STYLES)
def smooth(x):
 x=np.clip(x,0,1);return x*x*(3-2*x)
def noise(rng,w,h,cols,rows):
 a=Image.fromarray(np.uint8(rng.random((rows,cols))*255));return np.asarray(a.resize((w,h),Image.Resampling.BICUBIC),dtype=np.float32)/255
class Renderer(B.Renderer):
 def template(self,box,k):return []
 def __init__(self,c,font_path=B.FONT):
  super().__init__(c,font_path);self.plates=[];self.fields=[]
  for k,q in enumerate(self.boxes):
   l,t,r,b=q['box'];w,h=r-l,b-t;rng=np.random.default_rng(7200+k);x=np.linspace(0,1,w,dtype=np.float32)[None,:];y=np.linspace(0,1,h,dtype=np.float32)[:,None];n=noise(rng,w,h,28,12);fine=rng.random((h,w),dtype=np.float32);coarse=noise(rng,w,h,9,5)
   center=.5+.018*np.sin(2*np.pi*x+1.4);d=np.abs(y-center);end=np.minimum(x,1-x);a=None
   if self.style=='dry_ink':
    # Dry bristle gaps are persistent, concentrated around the edges and ends.
    strand=noise(rng,w,h,13,65);half=.45+.023*np.sin(13*x)+.035*(n-.5);body=smooth((half-d)*h/2);tip=smooth((end-.008-.025*(strand>.65))*w/3);edge=smooth((d-.24)/.20);dry=np.clip(1-.75*edge*(strand>.54)-.38*(end<.11)*(strand>.58)-.15*strand,0,1);a=body*tip*dry
   elif self.style=='watercolor':
    # Low-frequency pigment pools and a narrow capillary edge; no frame-random noise.
    half=.425+.045*(n-.5)+.015*np.sin(17*x);edge=smooth((half-d)*h/7)*smooth((end-.012-.009*(n-.5))*w/12);rim=np.exp(-((half-d)/.037)**2);a=edge*np.clip(.43+.34*coarse+.15*n+.16*rim,0,1)
   elif self.style=='pastel':
    # Fine stipple from a fixed paper-tooth field, with a soft, irregular perimeter.
    edge=smooth((.435+.035*(n-.5)-d)*h/5)*smooth((end-.014-.01*(n-.5))*w/8);grain=np.where(fine>.22,.84+.16*fine,.27+.25*fine);a=edge*grain*(.75+.25*coarse)
   elif self.style=='ink_bleed':
    # Arrival time field: horizontal transport plus outward diffusion from centerline.
    radius=.44+.04*(n-.5);body=smooth((radius-d)*h/2.5)*smooth((end-.006)*w/4);arrival=.59*x+.41*(d/.48)**1.35+.035*(n-.5);a=body*(.87+.13*coarse);self.fields.append(arrival.astype(np.float32))
   elif self.style=='highlighter_pen':
    # Chisel pressure varies slowly along the stroke; translucent nib rails.
    pressure=.90+.10*np.sin(2*np.pi*x-.9)+.026*np.sin(15*x);half=.445*pressure;center=.49+.024*np.sin(2*np.pi*x+.8);d=np.abs(y-center);edge=smooth((half-d)*h/1.7);ends=smooth((x-.009-.018*(y-.5))*w/2)*smooth((.994-x+.014*(y-.5))*w/2);rail=.84+.13*np.exp(-((d-half+.04)/.035)**2)+.035*np.sin(y*35);a=edge*ends*rail*(.95+.05*coarse)
   if a is None:self.plates.append(None)
   else:self.plates.append(Image.fromarray(np.uint8(np.clip(a*self.opacity,0,255))))
 def marker(self,t):
  out=Image.new('RGBA',self.roi);cover=Image.new('L',self.roi)
  for k,q in enumerate(self.boxes):
   l,y,r,b=q['box'];w,h=r-l,b-y;start=.64+k*min(.36,1/max(1,len(self.boxes)-1));p=B.ease(t,start,start+1.02)
   if p<=0:continue
   if self.style=='ribbon':
    # Unfolded front panel grows from the left; moving fold returns to a fixed terminal notch.
    S=2;im=Image.new('RGBA',(w*S,h*S));d=ImageDraw.Draw(im);end=min(w-1,max(1,w*p));fold=min(24,h*.23,w*.09,end*.45);top=3;bottom=h-4;light=tuple(round(c+(255-c)*.18) for c in self.color);dark=tuple(round(c*.67) for c in self.color)
    def poly(pts,col):d.polygon([(round(x*S),round(yy*S)) for x,yy in pts],fill=(*col,self.opacity))
    poly([(0,top+fold*.33),(end-fold,top+fold*.33),(end-fold,bottom),(0,bottom)],self.color)
    poly([(end-fold,top+fold*.33),(end,top),(end,bottom-fold*.6),(end-fold,bottom)],light)
    poly([(0,top+fold*.33),(min(fold*.55,end*.3),top),(min(fold*.55,end*.3),top+fold*.33)],dark)
    m=im.resize((w,h),Image.Resampling.LANCZOS);out.alpha_composite(m,(l,y));cover.paste(m.getchannel('A'),(l,y));continue
   plate=self.plates[k]
   if self.style=='ink_bleed':
    # At p=1 return complete plate, preserving an exactly static hold.
    a=np.asarray(plate,dtype=np.float32)*smooth((p*1.12-self.fields[k])/.075);m=plate if p>=1 else Image.fromarray(np.uint8(np.rint(a)))
   elif self.style=='watercolor':
    # Broad wet front with a softer transition than a pen nib.
    m=B.Renderer.reveal(self,plate,p,30)
    if p<1:
     xx=np.arange(w)[None,:];soft=smooth((p*(w+48)-24-xx+24)/48);m=Image.fromarray(np.uint8(np.asarray(m)*soft))
   else:m=B.Renderer.reveal(self,plate,p,{'dry_ink':24,'pastel':12,'highlighter_pen':32}[self.style])
   out.alpha_composite(B.layer(m,self.color),(l,y))
  return out,cover
 def frame(self,n):
  t=n/B.FPS;fade=B.ease(t,0,.32)*(1-B.ease(t,self.duration-.72,self.duration-.2));full=Image.new('RGBA',(B.W,B.H))
  if fade<=0:return full
  marker,cov=self.marker(t)
  if self.style=='ribbon':
   # White ink only where the opaque ribbon actually covers text.
   ink=Image.composite(Image.new('RGB',self.roi,self.active),Image.new('RGB',self.roi,self.ink),cov).convert('RGBA');ink.putalpha(self.tm)
  else:ink=self.base
  marker.alpha_composite(ink)
  if fade<1:marker.putalpha(marker.getchannel('A').point([round(i*fade) for i in range(256)]))
  full.paste(marker,(0,self.y0));return full
 def geometry(self):
  g=super().geometry();g.update({'mechanism':self.style,'animation':{'text_fade':[0,.32],'marker_start':.64,'marker_sweep':1.02,'line_stagger':'min(.36,1/max(1,fragment_count-1))','hold':[3.4,self.duration-.72],'exit':[self.duration-.72,self.duration-.2]},'texture_seed':7200});return g
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--config',type=Path,default=Path(__file__).resolve().parents[1]/'config.json');p.add_argument('--font',type=Path,default=B.FONT);p.add_argument('--out',type=Path,default=Path(__file__).resolve().parents[1]/'output');p.add_argument('--text');p.add_argument('--color');p.add_argument('--duration',type=float);p.add_argument('--font-size',type=int);p.add_argument('--range',action='append');p.add_argument('--still',type=Path);p.add_argument('--frame',type=int,default=100);a=p.parse_args();c=json.loads(a.config.read_text());
 if a.text is not None:c['text']=a.text;c['selection_mode']='all';c.pop('ranges',None)
 if a.range:c['selection_mode']='ranges';c['ranges']=[list(map(int,s.split(':'))) for s in a.range]
 if a.color:c.setdefault('appearance',{})['color']=list(bytes.fromhex(a.color.lstrip('#')))
 if a.duration is not None:c['duration']=a.duration
 if a.font_size:c['font_size']=a.font_size
 r=Renderer(c,a.font)
 if a.still:
  im=Image.new('RGBA',(B.W,B.H),(*r.bg,255));im.alpha_composite(r.frame(a.frame));a.still.parent.mkdir(parents=True,exist_ok=True);im.convert('RGB').save(a.still)
 else:r.render(a.out)
