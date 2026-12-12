import argparse, os, math, hashlib, subprocess, json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
SETTINGS = {'kind': 'paschal', 'title': 'Hristos a', 'secondary': 'înviat!', 'font_sizes': [150, 209], 'width_caps': [940, 940], 'centers': [[1170, 447], [1170, 626]], 'text_colors': [[246, 235, 213], [231, 194, 125]], 'paper_seed': 930301, 'preview_background': [32, 29, 30], 'font_primary': 'NotoSerifDisplay-SemiBold.ttf', 'font_secondary': 'NotoSerifDisplay-Italic.ttf', 'font_hashes': ['74c84080364d7a2a313abb524b8601ba14fe719d6c5cb400599861c38578fa40', '96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0'], 'fps': 25, 'size': [1920, 1080], 'entry_end': 2.0, 'exit_length': 0.92}
ROOT=Path(__file__).resolve().parents[1]; W,H=SETTINGS['size']; FPS=SETTINGS['fps']; S=2; RES=Image.Resampling

def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def fontpath(i):
 name=SETTINGS[['font_primary','font_secondary'][i]];p=Path(os.environ.get(['DAFIN_FONT_PRIMARY','DAFIN_FONT_SECONDARY'][i],str(ROOT/'fonts'/name)))
 if not p.exists():p=Path(subprocess.check_output(['fc-match','-f','%{file}', ['Noto Serif Display:style=SemiBold','Noto Serif Display:style=Italic'][i]],text=True))
 if sha(p)!=SETTINGS['font_hashes'][i]:raise ValueError('Exact font required '+str(p))
 return p

def ease(t,a,b):
 x=max(0.,min(1.,(t-a)/(b-a)));return x*x*x*(x*(x*6-15)+10)
def clampcolor(c):return tuple(int(np.clip(x,0,255)) for x in c)
def tint(c,k):return clampcolor(np.array(c)*k)
def pts(seq):return [(round(x*S),round(y*S)) for x,y in seq]
def opaque(mask,c):
 im=Image.new('RGBA',mask.size,tuple(c)+(255,));im.putalpha(mask);return im
def alpha(im,v):
 if v>=1:return im
 im=im.copy();im.putalpha(im.getchannel('A').point([round(i*v) for i in range(256)]));return im

def shadow(im,offset=(5,8),blur=5,opacity=.55,color=(7,20,16)):
 m=Image.new('L',im.size);m.paste(im.getchannel('A'),tuple(round(x*S) for x in offset));m=m.filter(ImageFilter.GaussianBlur(blur*S));return opaque(m.point([round(i*opacity) for i in range(256)]),color)
def texture(im,seed,strength=3.0):
 # Paper pulp: fine stochastic grain plus a low-frequency fibre-like tonal field, alpha preserved.
 r=np.random.default_rng(seed);a=np.array(im);h,w=a.shape[:2]; coarse=Image.fromarray(np.uint8(r.uniform(0,255,(max(2,h//22),max(2,w//7))))).resize((w,h),RES.BICUBIC)
 g=(np.asarray(coarse,dtype=np.float32)-127)/48+r.normal(0,1,(h,w)).astype(np.float32)*.65
 a[:,:,:3]=np.clip(a[:,:,:3].astype(np.float32)+g[:,:,None]*strength,0,255).astype(np.uint8);return Image.fromarray(a)

def leaf_shape(base,tip,width,bend):
 # Tapered paper blade, two planes share a curved ridge; never a stroked line.
 a=np.array(base,dtype=float);b=np.array(tip,dtype=float);delta=b-a;L=np.linalg.norm(delta);n=np.array([-delta[1],delta[0]])/L
 u=np.linspace(0,1,13);ridge=[a+delta*t+n*bend*math.sin(math.pi*t) for t in u]
 widths=[width*(math.sin(math.pi*t)**.77)*(.92+.20*t) for t in u]
 left=[v+n*w*.53 for v,w in zip(ridge,widths)];right=[v-n*w*.47 for v,w in zip(ridge,widths)]
 return left,right,ridge

def draw_leaf(canvas,base,tip,width,bend,c,seed):
 left,right,ridge=leaf_shape(base,tip,width,bend);outline=left+right[::-1]
 # Crop per-piece shadow: avoid allocating a full sprig buffer for every blade.
 xy=np.array(outline);x0,y0=np.floor(xy.min(axis=0)-13).astype(int);x1,y1=np.ceil(xy.max(axis=0)+15).astype(int)
 if x1<=x0 or y1<=y0:return
 def lp(seq):return pts([(v[0]-x0,v[1]-y0) for v in seq])
 mask=Image.new('L',((x1-x0)*S,(y1-y0)*S));ImageDraw.Draw(mask).polygon(lp(outline),fill=255)
 shade=Image.new('L',mask.size);shade.paste(mask,(3*S,4*S));shade=shade.filter(ImageFilter.GaussianBlur(2.1*S)).point(lambda v:round(v*.56))
 canvas.alpha_composite(opaque(shade,(9,24,17)),(x0*S,y0*S))
 piece=Image.new('RGBA',mask.size);d=ImageDraw.Draw(piece);d.polygon(lp(outline),fill=tint(c,.73)+(255,))
 d.polygon(lp(left+ridge[::-1]),fill=tint(c,1.14)+(255,));d.polygon(lp(right+ridge[::-1]),fill=tint(c,.87)+(255,));d.line(lp(ridge),fill=tint(c,1.31)+(225,),width=1*S)
 # Fine exposed paper edge on one cut side, with a tiny highlight on the crease.
 d.line(lp(left[1:-1]),fill=tint(c,1.22)+(235,),width=1*S)
 piece.putalpha(mask);piece=texture(piece,seed,2.1);canvas.alpha_composite(piece,(x0*S,y0*S))

def place(im,asset,pivot,xy,angle=0,scale=1,opacity=1):
 if opacity<.001 or scale<.02:return
 # Single inverse affine, subpixel placement, fixed anchor. Bound the transformed sprite.
 w,h=asset.size;theta=math.radians(angle);c=math.cos(theta)*scale;s=math.sin(theta)*scale;x,y=xy;px,py=pivot
 corners=[(x+c*(u-px)-s*(v-py),y+s*(u-px)+c*(v-py)) for u,v in [(0,0),(w,0),(w,h),(0,h)]]
 l=math.floor(min(a[0] for a in corners))-2;r=math.ceil(max(a[0] for a in corners))+2;t=math.floor(min(a[1] for a in corners))-2;b=math.ceil(max(a[1] for a in corners))+2
 den=scale*scale;cs=c/den;sn=s/den;trans=(cs,sn,px+cs*(l-x)+sn*(t-y),-sn,cs,py-sn*(l-x)+cs*(t-y));piece=asset.transform((r-l,b-t),Image.Transform.AFFINE,trans,RES.BICUBIC);im.alpha_composite(alpha(piece,opacity),(l,t))


def paper(size,points,c,seed,depth=4):
 m=Image.new('L',(size[0]*S,size[1]*S));ImageDraw.Draw(m).polygon(pts(points),fill=255);return maskpaper(m,c,seed,depth)
def maskpaper(m,c,seed,depth=4):
 face=texture(opaque(m,c),seed,2.4);im=Image.new('RGBA',m.size);im.alpha_composite(shadow(face,(3,6),4,.55,(18,15,12)))
 for dx,dy in [(depth*.55,depth),(depth*.3,depth*.5)]:im.alpha_composite(opaque(m,tint(c,.57)),(round(dx*S),round(dy*S)))
 im.alpha_composite(face);return im

def paper_text(text,i):
 if not text.strip():return Image.new('RGBA',(1,1))
 f=ImageFont.truetype(str(fontpath(i)),SETTINGS['font_sizes'][i]*S);width=f.getlength(text);cap=SETTINGS['width_caps'][i]*S
 if width>cap:f=ImageFont.truetype(str(fontpath(i)),max(1,int(f.size*cap/width)))
 bb=f.getbbox(text);pad=25*S;sz=(bb[2]-bb[0]+2*pad,bb[3]-bb[1]+2*pad);m=Image.new('L',sz);ImageDraw.Draw(m).text((pad-bb[0],pad-bb[1]),text,font=f,fill=255)
 im=maskpaper(m,SETTINGS['text_colors'][i],SETTINGS['paper_seed']+i+23,4);return im.resize((round(sz[0]/S),round(sz[1]/S)),RES.LANCZOS)


def petal(canvas,center,ang,L,width,curve,seed,base_color):
 a=np.array(center,dtype=float);v=np.array([math.cos(ang),math.sin(ang)]);n=np.array([-v[1],v[0]])
 def point(u,q):
  ridge=a+v*L*u+n*(curve*math.sin(math.pi*u)+L*.07*u*u)
  w=width*(math.sin(math.pi*u)**.73)*(.58+.48*u)
  return ridge+n*q*w
 outline=[point(u,-1) for u in np.linspace(0,1,41)]+[point(u,1) for u in np.linspace(1,0,41)]
 xy=np.array(outline);x0,y0=np.floor(xy.min(axis=0)-18).astype(int);x1,y1=np.ceil(xy.max(axis=0)+20).astype(int)
 sz=((x1-x0)*S,(y1-y0)*S);offset=np.array([x0,y0]);pp=lambda z:pts([q-offset for q in z]);mask=Image.new('L',sz);ImageDraw.Draw(mask).polygon(pp(outline),fill=255)
 shade=Image.new('L',sz);shade.paste(mask,(4*S,6*S));shade=shade.filter(ImageFilter.GaussianBlur(4*S)).point(lambda x:round(x*.55));canvas.alpha_composite(opaque(shade,(25,20,13)),(x0*S,y0*S))
 face=Image.new('RGBA',sz);d=ImageDraw.Draw(face);us=np.linspace(0,1,33);qs=np.linspace(-1,1,25);base=np.array(base_color,float)
 for i in range(len(us)-1):
  u=(us[i]+us[i+1])/2
  for j in range(len(qs)-1):
   q=(qs[j]+qs[j+1])/2
   warm=np.array([-8,-20,-35])*math.exp(-u*5)
   sh=1+.055*math.exp(-((q+.35)/.48)**2)-.13*max(0,q)**1.2-.08*math.exp(-(q/.14)**2)-.07*u**4
   col=clampcolor(base*sh+warm)
   d.polygon(pp([point(us[i],qs[j]),point(us[i+1],qs[j]),point(us[i+1],qs[j+1]),point(us[i],qs[j+1])]),fill=col+(255,))
 d.line(pp([point(u,-.98) for u in np.linspace(.10,.97,40)]),fill=(255,249,230,255),width=S)
 face.putalpha(mask);face=texture(face,seed,1.65);canvas.alpha_composite(face,(x0*S,y0*S))

def lily(seed,tilt=0,ratio=1):
 size=(420,420);p=(210,210);im=Image.new('RGBA',(size[0]*S,size[1]*S));rng=np.random.default_rng(seed)
 for order,i in enumerate([0,2,4,1,3,5]):
  a=math.radians(tilt-90+i*60+rng.uniform(-7,7));L=rng.uniform(136,169)*(1 if i%2 else .93);w=rng.uniform(43,54)*ratio
  petal(im,p,a,L,w,rng.uniform(-14,14),seed+order*31,(237,232,210) if i%2==0 else (248,241,222))
 d=ImageDraw.Draw(im)
 for i in range(6):
  a=math.radians(tilt+15+i*60);v=np.array([math.cos(a),math.sin(a)]);n=np.array([-v[1],v[0]]);p0=np.array(p)+v*6;L=rng.uniform(39,59)
  line=[p0+v*L*u+n*7*math.sin(math.pi*u) for u in np.linspace(0,1,22)];d.line(pts(line),fill=(161,138,76,255),width=4*S);d.line(pts([x+np.array([-1,-1]) for x in line]),fill=(233,216,150,255),width=S)
  tip=line[-1];mask=Image.new('L',(26*S,15*S));ImageDraw.Draw(mask).ellipse((3*S,3*S,23*S,11*S),fill=255);an=maskpaper(mask,(170,116,46),seed+600+i,2).rotate(-math.degrees(a),RES.BICUBIC,expand=True);im.alpha_composite(an,(round(tip[0]*S-an.width/2),round(tip[1]*S-an.height/2)))
 d=ImageDraw.Draw(im);d.ellipse(pts([(205,205),(215,215)]),fill=(194,181,106,255));return im.resize(size,RES.LANCZOS),p

def foliage(seed):
 size=(660,710);p=(315,630);im=Image.new('RGBA',(size[0]*S,size[1]*S));rng=np.random.default_rng(seed)
 for j,(end,curve) in enumerate([((255,234),-40),((434,410),42),((133,425),-55)]):
  end=np.array(end);base=np.array(p);delta=end-base;nn=np.array([-delta[1],delta[0]])/np.linalg.norm(delta)
  stem=lambda u:base+delta*u+nn*curve*math.sin(math.pi*u)
  line=[stem(u) for u in np.linspace(0,1,90)];layer=Image.new('RGBA',im.size);d=ImageDraw.Draw(layer);d.line(pts(line),fill=(69,101,70,255),width=9*S);d.line(pts([v+np.array([-2,-1]) for v in line]),fill=(144,158,104,255),width=2*S);im.alpha_composite(shadow(layer,(4,6),4,.55));im.alpha_composite(texture(layer,seed+j,2))
  for i,u in enumerate([.10,.24,.38,.52,.65,.78,.87]):
   b=stem(u);dlt=stem(u+.015)-stem(u-.015);ang=math.atan2(dlt[1],dlt[0]);side=(-1 if (i+j)%2 else 1);a=ang+side*rng.uniform(.66,1.22);L=rng.uniform(130,210)*(1-.32*u);tip=b+np.array([math.cos(a),math.sin(a)])*L;draw_leaf(im,b,tip,rng.uniform(27,44),side*rng.uniform(8,28),[(61,106,74),(83,123,83),(111,137,86)][(i+j)%3],seed+j*100+i)
 return im.resize(size,RES.LANCZOS),p

def candle(seed):
 size=(150,510);p=(75,468);im=Image.new('RGBA',(size[0]*S,size[1]*S));m=Image.new('L',im.size);d=ImageDraw.Draw(m);d.polygon(pts([(52,111),(98,111),(105,465),(47,465)]),fill=255)
 im.alpha_composite(maskpaper(m,(217,186,121),seed,5));d=ImageDraw.Draw(im);d.polygon(pts([(53,119),(63,112),(61,462),(49,458)]),fill=(244,221,167,255));d.polygon(pts([(88,116),(98,122),(104,459),(92,464)]),fill=(174,130,67,255));d.ellipse(pts([(48,102),(103,120)]),fill=(247,226,179,255));d.line(pts([(75,109),(76,87)]),fill=(76,53,35,255),width=5*S)
 draw_leaf(im,(76,91),(87,14),25,-11,(218,137,53),seed+99);draw_leaf(im,(76,87),(80,43),13,4,(250,220,127),seed+100)
 return texture(im,seed+511,1.7).resize(size,RES.LANCZOS),p

class Actor:
 def __init__(self,title,secondary):
  self.text=[paper_text(title,0),paper_text(secondary,1)];seed=SETTINGS['paper_seed'];self.hold=None
  self.parts=[(*candle(seed+5),(485,643),0,1.0,.03,0),(*foliage(seed+1),(465,831),0,1.0,.10,-7),(*lily(seed+2,-17),(405,435),-12,.87,.27,-22),(*lily(seed+3,17),(283,626),9,.62,.44,18),(*lily(seed+4,42),(584,611),7,.67,.53,-18)]
 def frame(self,t,d):
  if 2.0<=t<=d-.92 and self.hold is not None:return self.hold
  im=Image.new('RGBA',(W,H));e=ease(t,d-.92,d-.04);tail=1-e
  if t<=0 or tail<=1e-8:return im
  for asset,pivot,(x,y),a,scale,delay,opening in self.parts:
   g=ease(t,delay,delay+1.35);o=ease(t,delay,delay+.62)*tail;place(im,asset,pivot,(x,y+28*(1-g)-14*e),a+opening*(1-g)-opening*.28*e,scale*(.86+.14*g)*(1-.06*e),o)
  for i,asset in enumerate(self.text):
   x,y=SETTINGS['centers'][i];start=.33+i*.26;g=ease(t,start,start+1.17);place(im,asset,(asset.width/2,asset.height/2),(x,y+26*(1-g)-13*e),0,.985+.015*g,ease(t,start,start+.74)*tail)
  if 2<=t<=d-.92:self.hold=im
  return im
def encode(title,secondary,d,out):
 out.mkdir(parents=True,exist_ok=True);n=round(d*FPS);d=n/FPS;actor=Actor(title,secondary)
 common=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgba','-s','1920x1080','-r','25','-i','-','-an'];preview=common+['-vf','format=yuv420p','-c:v','libx264','-preset','veryfast','-crf','15','-threads','2','-movflags','+faststart',str(out/'preview.mp4')];alph=common+['-c:v','ffv1','-level','3','-g','12','-pix_fmt','bgra','-threads','2',str(out/'alpha.mkv')]
 p=subprocess.Popen(preview,stdin=subprocess.PIPE);a=subprocess.Popen(alph,stdin=subprocess.PIPE);hashes=[];bounds=[];last=None
 for i in range(n):
  frame=actor.frame(i/FPS,d)
  if frame is not last:
   raw=frame.tobytes();digest=hashlib.sha256(raw).hexdigest();bound=frame.getchannel('A').getbbox();bg=Image.new('RGBA',(W,H),tuple(SETTINGS['preview_background'])+(255,));bg.alpha_composite(frame);braw=bg.tobytes();last=frame
  hashes.append(digest);bounds.append(bound);a.stdin.write(raw);p.stdin.write(braw)
 for proc in (p,a):proc.stdin.close();assert proc.wait()==0
 assert bounds[0] is None and bounds[-1] is None;hold=hashes[50:math.floor((d-.92)*FPS)+1];assert len(set(hold))==1
 (out/'source_frames.json').write_text(json.dumps({'rgba_sha256':hashes,'bounds':bounds,'static_hold_frames':len(hold)},indent=2));(out/'encode_commands.json').write_text(json.dumps({'preview':preview,'alpha':alph},indent=2))

def test(out):
 results=[]
 for title,sub in [(SETTINGS['title'],SETTINGS['secondary']),('Ă Â Î Ș Ț','ă â î ș ț'),('Sfântul Ierarh','Grigorie Teologul')]:
  a=Actor(title,sub)
  for d in [4.,6.,9.]:
   a.hold=None;h=a.frame(2.04,d);b=h.getchannel('A').getbbox();assert b and b[0]>0 and b[1]>0 and b[2]<W and b[3]<H,b
   assert a.frame(0,d).getchannel('A').getbbox() is None and a.frame(d-.04,d).getchannel('A').getbbox() is None;assert h.tobytes()==a.frame(d-1.0,d).tobytes();results.append({'title':title,'secondary':sub,'duration':d,'bounds':b})
   if title=='Ă Â Î Ș Ț' and d==6:h.save(out/'romanian_test.png')
 (out/'parameter_tests.json').write_text(json.dumps(results,ensure_ascii=False,indent=2))
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--title',default=SETTINGS['title']);p.add_argument('--secondary',default=SETTINGS['secondary']);p.add_argument('--duration',type=float,default=6.);p.add_argument('--output',type=Path,default=ROOT/'output');p.add_argument('--test',action='store_true');p.add_argument('--still',action='store_true');a=p.parse_args();assert a.duration>=4;a.output.mkdir(parents=True,exist_ok=True)
 if a.test:test(a.output)
 elif a.still:
  actor=Actor(a.title,a.secondary);im=Image.new('RGBA',(W,H),tuple(SETTINGS['preview_background'])+(255,));im.alpha_composite(actor.frame(3,6));im.save(a.output/'still.png')
 else:encode(a.title,a.secondary,a.duration,a.output)
