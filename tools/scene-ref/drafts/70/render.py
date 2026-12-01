#!/usr/bin/env python3
"""Deterministic smart text highlight reference renderer. No image assets."""
import argparse, hashlib, json, math, re, subprocess
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W,H,FPS=1920,1080,25
FONT=Path('/usr/share/fonts/opentype/inter/InterDisplay-Bold.otf')
FONT_SHA='d7a7394984bbb3bc3c3e507a6618d34e006c94f27c7105d0ef4376667aeaf4ee'
BG=(244,241,233); INK=(36,36,36); WHITE=(255,255,255); SEED=7032
STYLES={'natural':((240,220,80),231,17,13),'editorial':((180,220,206),255,16,14),'brush':((239,177,160),255,20,15),'kinetic':((36,39,36),255,15,14),'underline':((212,124,72),255,2,11),'double':((234,214,78),190,16,12)}
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def ease(t,a,b):
 x=max(0.,min(1.,(t-a)/(b-a)));return x*x*(3-2*x)
def layer(mask,color):
 im=Image.new('RGBA',mask.size,(*color,0));im.putalpha(mask);return im
def wrap(text,font,max_width):
 lines=[];offset=0
 for line in text.split('\n'):
  s=line;start=offset;offset+=len(line)+1
  while font.getlength(s)>max_width:
   cuts=[m.start() for m in re.finditer(r'\s+',s) if m.start()>0 and font.getlength(s[:m.start()])<=max_width]
   if not cuts:raise ValueError('An unbreakable word is too wide; reduce font size')
   cut=cuts[-1];lines.append((start,s[:cut]));n=cut
   while n<len(s) and s[n].isspace():n+=1
   s=s[n:];start+=n
  lines.append((start,s))
 return lines
class Renderer:
 def __init__(self,c,font_path=FONT):
  self.c=c;self.style=c['style'];self.text=c['text'];self.color,self.opacity,self.px,self.py=STYLES[self.style]
  a=c.get('appearance',{});self.color=tuple(a.get('color',self.color));self.opacity=a.get('opacity',self.opacity);self.px=a.get('pad_x',self.px);self.py=a.get('pad_y',self.py);self.ink=tuple(c.get('ink',INK));self.active=tuple(c.get('active_ink',WHITE));self.bg=tuple(c.get('background',BG));self.duration=c.get('duration',6);self.frames=round(self.duration*FPS)
  if not 4.8<=self.duration or abs(self.duration-self.frames/FPS)>1e-7:raise ValueError('Duration must be >=4.8s, aligned to 25fps')
  if sha(font_path)!=FONT_SHA and not c.get('allow_font_change'):raise ValueError('Unexpected font binary; opt in to a new variant explicitly')
  self.font=ImageFont.truetype(str(font_path),c.get('font_size',112),layout_engine=ImageFont.Layout.RAQM);size=self.font.size
  self.mode=c.get('selection_mode','all');
  if self.mode not in ('all','ranges'):raise ValueError('Unknown selection mode')
  self.spans=[(0,len(self.text))] if self.mode=='all' else sorted(tuple(s) for s in c['ranges']);
  if not self.spans or any(not 0<=a<b<=len(self.text) for a,b in self.spans) or any(b>c for (a,b),(c,d) in zip(self.spans,self.spans[1:])):raise ValueError('Invalid or overlapping selection')
  lines=wrap(self.text,self.font,c.get('max_width',1640));lh=round(size*1.48)
  if len(lines)>4:raise ValueError('At most 4 lines')
  bbs=[self.font.getbbox(s or 'Ag',anchor='ls') for _,s in lines];top=min(i*lh+b[1] for i,b in enumerate(bbs));bot=max(i*lh+b[3] for i,b in enumerate(bbs));base=round(H/2-(top+bot)/2);self.y0=max(0,base+top-110);self.roi=(W,min(H,base+bot+110)-self.y0)
  self.tm=Image.new('L',self.roi);d=ImageDraw.Draw(self.tm);self.boxes=[];self.lines=[]
  for i,(off,line) in enumerate(lines):
   if not line:continue
   x=round((W-self.font.getlength(line))/2);y=base+i*lh-self.y0;bb=bbs[i];d.text((x,y),line,anchor='ls',font=self.font,fill=255,direction='ltr');self.lines.append({'text':line,'offset':off,'baseline':[x,y+self.y0]})
   for rid,(a,b) in enumerate(self.spans):
    lo,hi=max(a,off),min(b,off+len(line))
    if hi<=lo:continue
    p,q=lo-off,hi-off;seg=line[p:q]
    if not seg.strip():continue
    left=x+self.font.getlength(line[:p]);right=x+self.font.getlength(line[:q]);sb=self.font.getbbox(seg,anchor='ls');l=round(left+min(0,sb[0])-self.px);r=round(max(right,left+sb[2])+self.px);t=y+bb[1]-self.py;bt=y+bb[3]+self.py
    if not 0<=l<r<=W or not 0<=t<bt<=self.roi[1]:raise ValueError('Selection outside canvas')
    self.boxes.append({'range':rid,'line':i,'text':seg,'start':lo,'end':hi,'box':[l,t,r,bt]})
  if not self.boxes:raise ValueError('No visible selection')
  if self.style=='kinetic' and self.mode=='ranges' and len(self.boxes)>3:raise ValueError('Kinetic v1 accepts at most 3 fragments')
  self.base=layer(self.tm,self.ink);self.templates=[self.template(q['box'],k) for k,q in enumerate(self.boxes)] if self.style not in ['kinetic','underline'] else []
 def template(self,box,k):
  l,t,r,b=box;w,h=r-l,b-t;rng=np.random.default_rng(SEED+k);xx,yy=np.meshgrid(np.linspace(0,1,w),np.linspace(0,1,h));x=xx[0];y=yy[:,0]
  if self.style=='editorial':return [Image.new('L',(w,h),self.opacity)]
  if self.style=='brush':
   center=.5+.025*np.sin(2*np.pi*xx+.8);half=.44-.035*np.cos(2*np.pi*xx);noise=np.interp(y,np.linspace(0,1,42),rng.uniform(-1,1,42))[:,None];body=(np.abs(yy-center)<=half)&(xx>=.005+.045*np.abs(noise))&(xx<=.994-.045*np.abs(np.roll(noise,5,axis=0)));strands=np.interp(y,np.linspace(0,1,64),rng.uniform(0,1,64))[:,None];edge=np.clip((np.abs(yy-center)-.23)/.22,0,1);ends=1-np.clip((xx-.01)/.14,0,1)*np.clip((.99-xx)/.14,0,1);strength=1-.52*edge*(strands>.55)-.35*ends*(strands>.48)-.09*strands
   return [Image.fromarray(np.uint8(np.clip(body*strength*self.opacity,0,255))).filter(ImageFilter.GaussianBlur(.55))]
  def organic(second=False):
   center=(.49 if self.style=='natural' else (.37 if not second else .64))-.035*xx+.02*np.sin(2*np.pi*xx+.4+k);half=(.43 if self.style=='natural' else .25)+.023*np.sin(2*np.pi*xx+1.8+int(second));half*=.72+.28*np.clip(np.minimum(xx,1-xx)/.035,0,1);wav=np.interp(x,np.linspace(0,1,25),rng.uniform(-.011,.011,25))[None,:];mask=(np.abs(yy-center-wav)<=half)&(xx>=.007+.012*(yy-.5))&(xx<=.993+.008*(yy-.5));fib=np.interp(y,np.linspace(0,1,38),rng.uniform(.93,1,38))[:,None];return Image.fromarray(np.uint8(mask*fib*self.opacity*(.78 if second else 1))).filter(ImageFilter.GaussianBlur(.65))
  return [organic(),organic(True)] if self.style=='double' else [organic()]
 def reveal(self,m,p,slant):
  if p<=0:return Image.new('L',m.size)
  if p>=1:return m
  w,h=m.size;x=np.arange(w)[None,:];y=np.arange(h)[:,None];front=p*(w+abs(slant))-abs(slant)/2+slant*(y/max(1,h-1)-.5);return Image.fromarray(np.uint8(np.rint(np.asarray(m)*np.clip(front-x+.5,0,1))))
 def marker(self,t):
  out=Image.new('RGBA',self.roi);cover=Image.new('L',self.roi)
  if self.style=='kinetic' and self.mode=='all':
   for k,q in enumerate(self.boxes):
    l,y,r,b=q['box'];p=ease(t,.65+k*.48,1.47+k*.48);r=round(l+(r-l)*p)
    if r<=l:continue
    w,h=r-l,b-y;tmp=Image.new('L',(w*2,h*2));ImageDraw.Draw(tmp).rounded_rectangle((0,0,w*2-1,h*2-1),radius=min(28,w,h),fill=self.opacity);tmp=tmp.resize((w,h),Image.Resampling.LANCZOS);cover.paste(tmp,(l,y));out.alpha_composite(layer(tmp,self.color),(l,y))
   return out,cover
  if self.style=='kinetic':
   l,y,r,b=self.boxes[0]['box'];p=ease(t,.65,1.12)
   for k,q in enumerate(self.boxes[1:]):
    z=ease(t,1.55+k*.65,2.05+k*.65);l,y,r,b=[round(v+(u-v)*z) for v,u in zip((l,y,r,b),q['box'])]
   r=round(l+(r-l)*p)
   if r>l:
    w,h=r-l,b-y;tmp=Image.new('L',(w*2,h*2));ImageDraw.Draw(tmp).rounded_rectangle((0,0,w*2-1,h*2-1),radius=min(14*2,w,h),fill=self.opacity);tmp=tmp.resize((w,h),Image.Resampling.LANCZOS);cover.paste(tmp,(l,y));out.alpha_composite(layer(tmp,self.color),(l,y))
   return out,cover
  for k,q in enumerate(self.boxes):
   l,y,r,b=q['box'];start=.65+(k*.48 if self.mode=='all' else min(k*.16,.8));p=ease(t,start,start+.82)
   if self.style=='underline':
    if p<=0:continue
    u=np.linspace(0,p,max(2,round((r-l)*p/2)));xs=l+(r-l-1)*u;ys=b+6+8*np.sin(np.pi*u)-3*u;d=ImageDraw.Draw(out);pts=list(zip(xs,ys))
    for j in range(len(pts)-1):
     rad=max(1.,6.1*(.45+.55*np.sin(np.pi*u[j])**.6));x0,y0=pts[j];d.line([pts[j],pts[j+1]],fill=(*self.color,self.opacity),width=round(rad*2));d.ellipse((x0-rad,y0-rad,x0+rad,y0+rad),fill=(*self.color,self.opacity))
    continue
   for j,m in enumerate(self.templates[k]):
    pp=p if j==0 else ease(t,start+.38,start+1.25);out.alpha_composite(layer(self.reveal(m,pp,18 if self.style!='editorial' else 0),self.color),(l,y))
  return out,cover
 def frame(self,n):
  t=n/FPS;fade=ease(t,0,.32)*(1-ease(t,self.duration-.72,self.duration-.2));full=Image.new('RGBA',(W,H))
  if fade<=0:return full
  marker,cov=self.marker(t)
  if self.style=='kinetic':
   ink=Image.composite(Image.new('RGB',self.roi,self.active),Image.new('RGB',self.roi,self.ink),cov).convert('RGBA');ink.putalpha(self.tm)
  else:ink=self.base
  marker.alpha_composite(ink)
  if fade<1:marker.putalpha(marker.getchannel('A').point([round(i*fade) for i in range(256)]))
  full.paste(marker,(0,self.y0));return full
 def geometry(self):return {'canvas':[W,H],'fps':FPS,'frames':self.frames,'config':self.c,'resolved_color':self.color,'resolved_opacity':self.opacity,'padding':[self.px,self.py],'lines':self.lines,'selections':[dict(q,box=[q['box'][0],q['box'][1]+self.y0,q['box'][2],q['box'][3]+self.y0]) for q in self.boxes],'seed':SEED,'hold':[3.4,self.duration-.72]}
 def render(self,out):
  out=Path(out);out.mkdir(parents=True,exist_ok=True);(out/'geometry.json').write_text(json.dumps(self.geometry(),ensure_ascii=False,indent=2));fc=f'[0:v]split=2[raw][ov];[raw]format=bgra[a];color=c=0x{bytes(self.bg).hex()}:s={W}x{H}:r={FPS}[bg];[bg][ov]overlay=shortest=1:format=rgb:alpha=straight,format=yuv420p[v]'
  cmd=['ffmpeg','-hide_banner','-loglevel','error','-y','-filter_complex_threads','1','-f','rawvideo','-pixel_format','rgba','-video_size',f'{W}x{H}','-framerate',str(FPS),'-i','pipe:0','-filter_complex',fc,'-map','[v]','-frames:v',str(self.frames),'-an','-c:v','libx264','-preset','veryfast','-crf','16','-threads','1','-pix_fmt','yuv420p','-movflags','+faststart','-map_metadata','-1',str(out/'preview.mp4'),'-map','[a]','-frames:v',str(self.frames),'-an','-c:v','ffv1','-level','3','-threads','1','-pix_fmt','bgra','-map_metadata','-1',str(out/'alpha.mkv')];(out/'encode_command.json').write_text(json.dumps(cmd,indent=2));hold=None
  with (out/'ffmpeg.log').open('wb') as log:
   proc=subprocess.Popen(cmd,stdin=subprocess.PIPE,stderr=log)
   try:
    for n in range(self.frames):
     if 3.4<=n/FPS<=self.duration-.72:
      if hold is None:hold=self.frame(n).tobytes()
      raw=hold
     else:raw=self.frame(n).tobytes()
     proc.stdin.write(raw)
    proc.stdin.close();rc=proc.wait()
    if rc:raise RuntimeError(f'ffmpeg exit {rc}')
   except BaseException:proc.kill();proc.wait();raise
  print(self.style,sha(out/'preview.mp4'),flush=True)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--config',type=Path,default=Path(__file__).resolve().parents[1]/'config.json');p.add_argument('--font',type=Path,default=FONT);p.add_argument('--out',type=Path,default=Path(__file__).resolve().parents[1]/'output');p.add_argument('--text');p.add_argument('--select',action='append');p.add_argument('--range',dest='ranges',action='append');p.add_argument('--color');p.add_argument('--duration',type=float);p.add_argument('--font-size',type=int);p.add_argument('--allow-font-change',action='store_true');p.add_argument('--still',type=Path);p.add_argument('--frame',type=int,default=100);a=p.parse_args();c=json.loads(a.config.read_text())
 if a.text is not None:c['text']=a.text
 if a.select:
  c['selection_mode']='ranges';c['ranges']=[]
  for s in a.select:
   i=c['text'].find(s)
   if i<0:raise ValueError(f'Selection not found: {s}')
   c['ranges'].append([i,i+len(s)])
 if a.ranges:c['selection_mode']='ranges';c['ranges']=[list(map(int,s.split(':'))) for s in a.ranges]
 if a.text is not None and not(a.select or a.ranges):c['selection_mode']='all';c.pop('ranges',None)
 if a.color:c.setdefault('appearance',{})['color']=list(bytes.fromhex(a.color.lstrip('#')))
 if a.duration is not None:c['duration']=a.duration
 if a.font_size:c['font_size']=a.font_size
 if a.allow_font_change:c['allow_font_change']=True
 r=Renderer(c,a.font)
 if a.still:
  im=Image.new('RGBA',(W,H),(*r.bg,255));im.alpha_composite(r.frame(a.frame));a.still.parent.mkdir(parents=True,exist_ok=True);im.convert('RGB').save(a.still)
 else:r.render(a.out)
