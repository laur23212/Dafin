#!/usr/bin/env python3
"""Stage 71: full text smart highlights, independent procedural style extension."""
import sys, json, math, argparse
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import base_renderer as B
STYLES={
 'chisel':((246,207,106),255,26,16),
 'rise':((183,213,194),255,19,15),
 'frame':((57,109,126),255,25,20),
 'swell':((198,183,229),255,27,18),
 'hatch':((232,166,139),255,20,17),
 'rails':((38,76,86),255,24,20),
}
B.STYLES.update(STYLES)
class Renderer(B.Renderer):
 def template(self,box,k): return []
 def __init__(self,c,font_path=B.FONT):
  super().__init__(c,font_path)
  self.plates=[]
  for k,q in enumerate(self.boxes):
   l,t,r,b=q['box'];w,h=r-l,b-t
   if self.style=='hatch':
    # Stationary fine diagonal pencil marks, fixed seed, not frame-random.
    xx,yy=np.meshgrid(np.arange(w),np.arange(h));rng=np.random.default_rng(7100+k)
    stripe=((xx+0.8*yy)%9)<2; grain=rng.random((h,w));a=np.where(stripe,220,146)+grain*12
    # soften the ends but retain adequate coverage under text
    edge=np.minimum(np.minimum(xx,w-1-xx),np.minimum(yy,h-1-yy));a*=np.clip(edge/2,0,1)
    self.plates.append(Image.fromarray(np.uint8(a*self.opacity/255)).filter(ImageFilter.GaussianBlur(.35)))
   else:self.plates.append(None)
 def marker(self,t):
  out=Image.new('RGBA',self.roi);coverage=Image.new('L',self.roi)
  for k,q in enumerate(self.boxes):
   l,y,r,b=q['box'];w,h=r-l,b-y; start=.64+k*min(.36,1.0/max(1,len(self.boxes)-1));p=B.ease(t,start,start+.82)
   if p<=0:continue
   # Draw at 2x for crisp vector edges. Coverage stays separate from decorations.
   S=2;m=Image.new('L',(w*S,h*S));d=ImageDraw.Draw(m)
   def rect(x0,y0,x1,y1,a=255):
    if x1>x0 and y1>y0:d.rectangle((round(x0*S),round(y0*S),round(x1*S)-1,round(y1*S)-1),fill=a)
   def line(pts,a=255,width=3):d.line([(round(x*S),round(yy*S)) for x,yy in pts],fill=a,width=max(1,round(width*S)),joint='curve')
   if self.style=='chisel':
    # Chisel tip reveals a fixed parallelogram, not a growing scaled picture.
    sl=min(16,w*.10);d.polygon([(round(x*S),round(yy*S)) for x,yy in [(sl,0),(w-1,0),(w-sl-1,h-1),(0,h-1)]],fill=self.opacity)
   elif self.style=='rise':
    q1=B.ease(t,start,start+.48);q2=B.ease(t,start+.49,start+1.05);height=5+(h-5)*q2;rect(0,h-height,w*q1,h,self.opacity)
   elif self.style=='frame':
    # Trace clockwise, then lightly tint the interior. Frame remains visible.
    inset=2.5;pts=[(inset,inset),(w-inset,inset),(w-inset,h-inset),(inset,h-inset),(inset,inset)]
    lens=[math.dist(a,b) for a,b in zip(pts,pts[1:])];rem=p*sum(lens)
    fill=B.ease(t,start+.52,start+1.04);rect(5,5,w-5,h-5,round(self.opacity*.13*fill))
    for a,z,ln in zip(pts,pts[1:],lens):
     f=min(1,max(0,rem/ln));
     if f>0:line([a,(a[0]+(z[0]-a[0])*f,a[1]+(z[1]-a[1])*f)],self.opacity,4)
     rem-=ln
   elif self.style=='swell':
    # Horizontal expansion from center, constant cap radius limited by width.
    width=w*p;left=(w-width)/2;right=(w+width)/2
    if width>1:d.rounded_rectangle((round(left*S),0,max(round(left*S),round(right*S)-1),h*S-1),radius=round(min(h*.22,width/2)*S),fill=self.opacity)
   elif self.style=='rails':
    # Paired rules slide apart, exposing a full dark plate; text follows coverage.
    half=h*.5*p;rect(0,h*.5-half,w,h*.5+half,self.opacity)
   if self.style=='hatch':m2=B.Renderer.reveal(self,self.plates[k],p,24)
   else:
    m2=m.resize((w,h),Image.Resampling.LANCZOS)
    if self.style=='chisel':m2=B.Renderer.reveal(self,m2,p,22)
   out.alpha_composite(B.layer(m2,self.color),(l,y))
   if self.style=='rise':
    accent=Image.new('L',(w,h));a=ImageDraw.Draw(accent);q1=B.ease(t,start,start+.48);end=round(w*q1)
    if end>0:a.rectangle((0,h-5,end-1,h-1),fill=self.opacity)
    out.alpha_composite(B.layer(accent,(54,111,86)),(l,y))
   if self.style=='rails':
    accent=Image.new('L',(w,h));a=ImageDraw.Draw(accent);half=h*.5*p;top=round(h*.5-half);bottom=round(h*.5+half)-1
    if bottom>=top:
     a.rectangle((0,top,w-1,min(h-1,top+2)),fill=255);a.rectangle((0,max(0,bottom-2),w-1,bottom),fill=255)
    out.alpha_composite(B.layer(accent,(143,206,197)),(l,y));coverage.paste(m2,(l,y))
  return out,coverage
 def frame(self,n):
  t=n/B.FPS;fade=B.ease(t,0,.32)*(1-B.ease(t,self.duration-.72,self.duration-.2));full=Image.new('RGBA',(B.W,B.H))
  if fade<=0:return full
  marker,cov=self.marker(t)
  if self.style=='rails':
   ink=Image.composite(Image.new('RGB',self.roi,self.active),Image.new('RGB',self.roi,self.ink),cov).convert('RGBA');ink.putalpha(self.tm)
  else:ink=self.base
  marker.alpha_composite(ink)
  if fade<1:marker.putalpha(marker.getchannel('A').point([round(i*fade) for i in range(256)]))
  full.paste(marker,(0,self.y0));return full
 def geometry(self):
  g=super().geometry();g.update({'mechanism':self.style,'animation':{'text_fade':[0,.32],'marker_start':.64,'marker_sweep':.82,'line_stagger':'min(.36,1/max(1,fragment_count-1))','rise_second_phase':[.49,1.05],'frame_tint':[.52,1.04],'hold':[3.4,self.duration-.72],'exit':[self.duration-.72,self.duration-.2]},'hatch_seed':7100});return g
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
