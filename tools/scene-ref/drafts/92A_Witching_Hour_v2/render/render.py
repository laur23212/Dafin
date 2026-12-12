import os, math, hashlib, subprocess, argparse, json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import numpy as np
SETTINGS = {'kind': 'halloween', 'text': 'WITCHING HOUR', 'font_file': 'NotoSerifDisplay-CondensedBlack.ttf', 'font_match': 'Noto Serif Display Condensed:style=Black', 'font_sha256': '0724766abdd17e54d8f8c02096594528528ac69854186380d7a4f6a5c23d24e9', 'font_size': 190, 'tracking': 4, 'width_cap': 1620, 'preview_background': [16, 12, 16]}
ROOT=Path(__file__).resolve().parents[1]; W,H,FPS=1920,1080,25
BOX=(80,170,1840,840); BW,BH=1760,670; S=3

def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def fontpath():
 p=Path(os.environ.get('DAFIN_FONT',str(ROOT/'fonts'/SETTINGS['font_file'])))
 if not p.exists():p=Path(subprocess.check_output(['fc-match','-f','%{file}',SETTINGS['font_match']],text=True))
 if sha(p)!=SETTINGS['font_sha256']:raise RuntimeError('Exact font required: '+str(p))
 return p

def ease(t,a,b):
 x=max(0.,min(1.,(t-a)/(b-a)));return x*x*x*(x*(x*6-15)+10)
def typeset(text,size,tracking,maxwidth):
 def layout(size,tr):
  f=ImageFont.truetype(str(fontpath()),round(size*S));x=0.;pos=[]
  for i,c in enumerate(text):
   if i:x+=f.getlength(text[i-1]+c)-f.getlength(text[i-1])-f.getlength(c)+tr*S
   pos.append(x);x+=f.getlength(c)
  return f,pos,x
 f,pos,adv=layout(size,tracking)
 if adv/S>maxwidth:
  sc=maxwidth/(adv/S);f,pos,adv=layout(size*sc,tracking*sc)
 m=Image.new('L',(math.ceil(adv)+180,math.ceil(f.size*2.1)));d=ImageDraw.Draw(m)
 for c,x in zip(text,pos):d.text((90+x,f.size*1.35),c,font=f,anchor='ls',fill=255)
 b=m.getbbox();m=m.crop(b);return m.resize((round(m.width/S),round(m.height/S)),Image.Resampling.LANCZOS)
def shifted(m,x,y):return m.transform((BW,BH),Image.Transform.AFFINE,(1,0,BOX[0]-x,0,1,BOX[1]-y),Image.Resampling.BICUBIC)
def opacity(m,v):return m.point([round(i*v) for i in range(256)])
def solid(m,c):
 im=Image.new('RGBA',(BW,BH),tuple(c)+(255,));im.putalpha(m);return im

from PIL import ImageFilter

def smooth(x):
 x=np.clip(x,0,1);return x*x*(3-2*x)

def pine(p):
 canvas=Image.new('RGBA',(BW*S,BH*S));d=ImageDraw.Draw(canvas)
 def pt(x,y):return ((x-BOX[0])*S,(y-BOX[1])*S)
 def line(points,col,width):d.line([pt(*a) for a in points],fill=col,width=round(width*S),joint='curve')
 for side in (-1,1):
  def tr(x,y):return (960+side*x,530+side*y)
  def stem(u):return tr(290+330*u,190-42*u+20*u*u)
  q=ease(p,0,.78);line([stem(q*i/60) for i in range(61)],(180,157,99,255),2.6)
  for i in range(34):
   u=.035+i*.028;x,y=stem(u);grow=ease(p,u*.65,min(1,u*.65+.32))
   if grow<=0:continue
   for sign in (-1,1):
    length=(68-45*u)*(0.88+0.12*math.sin(i*2.7))*grow;dx=side*(31+13*u)*grow;dy=side*sign*length
    line([(x,y),(x+dx*.32,y+dy*.64),(x+dx,y+dy)],[(117,159,122,255),(160,187,136,255),(70,117,91,255),(94,140,105,255)][i%4],1.8)
  for i,(u,dy) in enumerate(((.30,20),(.36,30),(.41,14))):
   x,y=stem(u);r=5.8*ease(p,.48+i*.09,.86+i*.05);x+=side*5;y+=side*dy
   if r>0:
    line([stem(u),(x,y)],(173,151,94,255),1.2)
    d.ellipse([pt(x-r,y-r),pt(x+r,y+r)],fill=(176,50,53,255));d.ellipse([pt(x-r*.43,y-r*.6),pt(x+r*.02,y-r*.14)],fill=(238,143,115,255))
 return canvas.resize((BW,BH),Image.Resampling.LANCZOS)

def moon_badge(p):
 m=Image.new('L',(220*S,155*S));d=ImageDraw.Draw(m)
 def xy(x,y):return (x*S,y*S)
 # True crescent: circular disk minus an offset circular disk.
 d.ellipse([xy(65,17),xy(155,107)],fill=255);d.ellipse([xy(91,5),xy(165,87)],fill=0)
 # Two original flying-bat silhouettes (scalloped wing edges), static at hold.
 for cx,cy,k in [(48,49,.62),(172,73,.49)]:
  pts=[(-36,-9),(-26,-13),(-17,-8),(-7,1),(-4,-7),(0,-3),(4,-7),(7,1),(17,-8),(26,-13),(36,-9),(30,-3),(21,-3),(14,2),(11,10),(4,7),(0,14),(-4,7),(-11,10),(-14,2),(-21,-3),(-30,-3)]
  d.polygon([xy(cx+x*k,cy+y*k) for x,y in pts],fill=255)
 return shifted(m.resize((220,155),Image.Resampling.LANCZOS),850,286+24*(1-p))

class Actor:
 def __init__(self,text):
  self.kind=SETTINGS['kind'];self.m=typeset(text,SETTINGS['font_size'],SETTINGS['tracking'],SETTINGS['width_cap']);self.x=960-self.m.width/2;self.y=530-self.m.height/2
  self.arr=np.asarray(shifted(self.m,self.x,self.y),dtype=np.float32)
  X=np.arange(BW,dtype=np.float32)[None,:]+BOX[0];Y=np.arange(BH,dtype=np.float32)[:,None]+BOX[1];self.hold=None
  if self.kind=='halloween':
   self.field=(X-960)+.34*(Y-530)+37*np.sin(X*.013+Y*.018)+17*np.sin(Y*.057-X*.011)+8*np.sin(X*.049+Y*.073)
   y=np.clip((Y-self.y)/self.m.height,0,1);self.rgb=np.empty((BH,BW,3),np.uint8)
   for k in range(3):self.rgb[:,:,k]=np.interp(y[:,0],[0,.25,.7,1],[(236,213,181)[k],(212,168,117)[k],(179,111,66)[k],(137,61,35)[k]])[:,None]
   ink=Image.fromarray(self.arr.astype(np.uint8));self.edge=np.maximum(0,self.arr-np.asarray(ink.filter(ImageFilter.MinFilter(5)),dtype=np.float32))/255
  else:self.sprig=pine(1)
 def frame(self,t,d):
  if 2<=t<=d-.8 and self.hold is not None:return self.hold
  im=Image.new('RGBA',(BW,BH));e=ease(t,d-.8,d-.04);tail=1-e
  if t<=0 or tail<=1e-8:return im
  if self.kind=='halloween':
   p=ease(t,.06,1.76);front=-1000+2000*p;delta=front-self.field
   reveal=smooth((delta+34)/68)*ease(t,.06,.36)
   heat=np.exp(-((delta-4)/28)**2)*self.edge*(1-ease(t,1.54,1.93));rgb=np.clip(self.rgb+(np.array([255,112,37],np.float32)-self.rgb)*heat[:,:,None],0,255).astype(np.uint8)
   exitmask=smooth((1000-2000*e-self.field+34)/68)
   a=np.rint(self.arr*reveal*exitmask*tail).astype(np.uint8)
   im.alpha_composite(Image.fromarray(np.dstack((rgb,a))))
   b=ease(t,.35,1.58);im.alpha_composite(solid(opacity(moon_badge(b),b*tail),(199,152,105)))
  else:
   p=ease(t,.16,1.48);q=ease(t,.12,1.86)
   branch=self.sprig if q==1 else pine(q);branch=branch.copy();branch.putalpha(opacity(branch.getchannel('A'),ease(t,.12,.43)*tail));im.alpha_composite(branch)
   mask=shifted(self.m,self.x,self.y+34*(1-p)-15*e);arr=np.asarray(mask,dtype=np.float32);y=np.arange(BH,dtype=np.float32)[:,None]+BOX[1]
   front=self.y+self.m.height+45-(self.m.height+110)*p
   a=np.rint(arr*smooth((y-front+38)/76)*ease(t,.16,.58)*tail).astype(np.uint8)
   im.alpha_composite(solid(Image.fromarray(a),(247,231,192)))
  if 2<=t<=d-.8:self.hold=im
  return im
def encode(text,d,out):
 out.mkdir(parents=True,exist_ok=True);n=round(d*FPS);d=n/FPS;actor=Actor(text)
 common=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgba','-s','1920x1080','-r','25','-i','-','-an']
 preview=common+['-vf','format=yuv420p','-c:v','libx264','-preset','veryfast','-crf','15','-threads','2','-movflags','+faststart',str(out/'preview.mp4')]
 alpha=common+['-c:v','ffv1','-level','3','-g','1','-pix_fmt','bgra','-threads','2',str(out/'alpha.mkv')]
 p=subprocess.Popen(preview,stdin=subprocess.PIPE);a=subprocess.Popen(alpha,stdin=subprocess.PIPE);hashes=[];bounds=[];last=None
 for i in range(n):
  layer=actor.frame(i/FPS,d)
  if layer is not last:
   frame=Image.new('RGBA',(W,H));frame.paste(layer,BOX[:2]);raw=frame.tobytes();digest=hashlib.sha256(raw).hexdigest();bound=frame.getchannel('A').getbbox();bg=Image.new('RGBA',(W,H),tuple(SETTINGS['preview_background'])+(255,));bg.alpha_composite(frame);braw=bg.tobytes();last=layer
  hashes.append(digest);bounds.append(bound);a.stdin.write(raw);p.stdin.write(braw)
 for proc in (p,a):proc.stdin.close();assert proc.wait()==0
 assert bounds[0] is None and bounds[-1] is None;hold=hashes[50:math.floor((d-.8)*FPS)];assert len(set(hold))==1
 (out/'source_frames.json').write_text(json.dumps({'rgba_sha256':hashes,'bounds':bounds,'static_hold_frames':len(hold)},indent=2));(out/'encode_commands.json').write_text(json.dumps({'preview':preview,'alpha':alpha},indent=2))
def test(out):
 result=[]
 for text in [SETTINGS['text'],'Ă Â Î Ș Ț','O noapte de neuitat' if SETTINGS['kind']=='halloween' else 'Sărbători binecuvântate']:
  for d in [4,6,9]:
   a=Actor(text);h=a.frame(2.1,d);b=h.getchannel('A').getbbox();assert b and b[0]>0 and b[1]>0 and b[2]<BW and b[3]<BH,(text,b)
   assert a.frame(0,d).getchannel('A').getbbox() is None and a.frame(d-.04,d).getchannel('A').getbbox() is None
   assert h.tobytes()==a.frame(d-.88,d).tobytes();result.append(dict(text=text,duration=d,bounds=b))
   if text=='Ă Â Î Ș Ț' and d==6:h.save(out/'romanian_test.png')
 (out/'parameter_tests.json').write_text(json.dumps(result,ensure_ascii=False,indent=2))
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--text',default=SETTINGS['text']);p.add_argument('--duration',type=float,default=6);p.add_argument('--output',type=Path,default=ROOT/'output');p.add_argument('--test',action='store_true');a=p.parse_args();assert a.duration>=4;a.output.mkdir(parents=True,exist_ok=True)
 if a.test:test(a.output)
 else:encode(a.text,a.duration,a.output)
