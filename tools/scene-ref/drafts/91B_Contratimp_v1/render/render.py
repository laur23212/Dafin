import os, math, hashlib, subprocess, argparse, json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import numpy as np
SETTINGS = {'kind': 'counterweight', 'text': 'ÎN CONTRATIMP', 'font_file': 'NotoSansDisplay-CondensedBlack.ttf', 'font_match': 'Noto Sans Display Condensed:style=Black', 'font_sha256': '62fd7c1bd61bbb211c6d6b9bd065044043319bdcd318aea93867265da08027b2', 'font_size': 230, 'tracking': 1, 'preview_background': [18, 19, 21]}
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
# Original mirrored calligraphic stem/leaf geometry; cubic control points, coordinates relative to center.
CURVES=[[(0,0),(45,-30),(105,-26),(150,-8)],[(150,-8),(205,15),(245,6),(275,-25)],[(275,-25),(291,-42),(315,-38),(320,-20)],[(320,-20),(325,4),(288,10),(290,-7)],[(103,-18),(130,-52),(171,-55),(185,-31)],[(180,-1),(208,35),(244,32),(254,17)]]
def cubic(c,t):return tuple(sum(a*b for a,b in zip([(1-t)**3,3*(1-t)**2*t,3*(1-t)*t*t,t**3],[p[i] for p in c])) for i in (0,1))
def ornament(p,alpha):
 m=Image.new('L',(680*S,110*S));d=ImageDraw.Draw(m)
 for sign in (-1,1):
  for j,c in enumerate(CURVES):
   q=ease(p,j*.09,min(1,j*.09+.55))
   if q<=0:continue
   n=max(1,math.ceil(80*q));pts=[cubic(c,q*i/n) for i in range(n+1)]
   d.line([((340+sign*x)*S,(65+y)*S) for x,y in pts],fill=round(255*alpha),width=round((2.3 if j<4 else 1.65)*S),joint='curve')
 q=ease(p,.12,.55);r=8*q;d.polygon([((340+x)*S,(65+y)*S) for x,y in [(0,-r),(r,0),(0,r),(-r,0)]],fill=round(255*alpha*q))
 return shifted(m.resize((680,110),Image.Resampling.LANCZOS),620,595)
class Actor:
 def __init__(self,text):
  self.kind=SETTINGS['kind']
  if self.kind=='illumination':
   self.m=typeset(text,SETTINGS['font_size'],SETTINGS['tracking'],1500);self.x=960-self.m.width/2;self.y=520-self.m.height/2
   self.arr=np.asarray(shifted(self.m,self.x,self.y),dtype=np.float32);self.dist=np.abs(np.arange(BW,dtype=np.float32)[None,:]+80-960)
   y=np.clip((np.arange(BH,dtype=np.float32)+170-self.y)/self.m.height,0,1);self.rgb=np.empty((BH,BW,3),np.uint8)
   for k in range(3):self.rgb[:,:,k]=np.interp(y,[0,.35,.63,1],[(246,224,174)[k],(215,174,103)[k],(248,226,180)[k],(163,115,58)[k]])[:,None]
   self.orn=ornament(1,1)
  else:
   p,_,m=text.partition(' ');m=m or p
   self.p=typeset(p,100,5,500);self.m=typeset(m,230,1,1400);self.x=960-self.m.width/2;self.y=565-self.m.height/2;self.px=self.x+2;self.py=self.y-self.p.height-26
  self.hold=None
 def frame(self,t,d):
  if 2<=t<=d-.8 and self.hold is not None:return self.hold
  im=Image.new('RGBA',(BW,BH));tail=1-ease(t,d-.8,d-.04)
  if t<=0 or tail<=1e-8:return im
  if self.kind=='illumination':
   p=ease(t,.12,1.58);front=-100+p*(self.m.width/2+270);r=np.clip((front-self.dist)/120+.5,0,1);r=r*r*(3-2*r)
   beam=np.exp(-((self.dist-front+55)/80)**2)*.22*(1-ease(t,1.3,1.8))
   rgb=np.clip(self.rgb.astype(np.float32)+(255-self.rgb)*beam[:,:,None],0,255).astype(np.uint8)
   a=np.rint(self.arr*r*ease(t,.12,.55)*tail).astype(np.uint8);im.alpha_composite(Image.fromarray(np.dstack((rgb,a))))
   q=ease(t,.46,1.93);im.alpha_composite(solid(opacity(self.orn,tail) if q==1 else ornament(q,tail),(187,143,80)))
  else:
   p=ease(t,.06,1.12);q=ease(t,.20,1.38);e=ease(t,d-.8,d-.04)
   im.alpha_composite(solid(opacity(shifted(self.p,self.px-125*(1-p)+35*e,self.py),ease(t,.06,.52)*tail),(238,139,84)))
   im.alpha_composite(solid(opacity(shifted(self.m,self.x+145*(1-q)-52*e,self.y),ease(t,.20,.74)*tail),(245,241,231)))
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
 for text in [SETTINGS['text'],'Ă Â Î Ș Ț','O mărturie despre răbdare' if SETTINGS['kind']=='illumination' else 'ÎN ÎMPREJURĂRI NEAȘTEPTATE']:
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
