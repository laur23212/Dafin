import argparse, os, math, hashlib, subprocess, json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
SETTINGS = {
 'title':'Crăciun','secondary':'fericit','font_primary':'NotoSerifDisplay-SemiBold.ttf','font_secondary':'NotoSerifDisplay-Italic.ttf',
 'font_hashes':['74c84080364d7a2a313abb524b8601ba14fe719d6c5cb400599861c38578fa40','96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0'],
 'primary_size':174,'secondary_size':140,'width_cap':690,'primary_center':[960,466],'secondary_center':[960,645],
 'paper_seed':921303,'preview_background':[33,29,30],'cream':[246,229,193],'gold':[207,160,91],
 'green_palette':[[38,85,72],[46,103,84],[71,122,91],[94,142,104],[115,153,108]],
 # anchor x,y, angle degrees clockwise, length, seed offset, delay seconds, opening angle offset
 'sprigs':[[565,687,199,398,1,.05,-32],[552,695,240,335,2,.19,32],[562,694,151,350,3,.32,-34],[582,708,113,265,4,.46,-30],
           [1380,390,-18,408,5,.10,34],[1403,402,26,330,6,.22,-30],[1388,395,-63,308,7,.38,26],[1376,396,76,275,8,.50,30]],
 'entry_end':2.0,'exit_length':.92,'fps':25,'size':[1920,1080]}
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

def sprig(length,seed):
 r=np.random.default_rng(seed);pad=150; size=(round(length+2*pad),2*pad+30);pivot=(pad,pad+15);im=Image.new('RGBA',(size[0]*S,size[1]*S));palette=SETTINGS['green_palette']
 def stem(u):return np.array([pivot[0]+length*u,pivot[1]+17*math.sin(u*math.pi)-17*u])
 # A cut paper stem with exposed edge and tapered shape.
 spine=[stem(u) for u in np.linspace(0,1,25)];draw=ImageDraw.Draw(im);draw.line(pts(spine),fill=(34,55,36,255),width=8*S);draw.line(pts([v+np.array([0,-1.7]) for v in spine]),fill=(121,130,76,255),width=3*S)
 # Individually cut, overlapping needles. Two depth rows, irregular spacing, length and curvature.
 n=round(length/13)
 for row in [0,1]:
  for i in reversed(range(n)):
   u=.055+i*(.89/max(1,n-1));x,y=stem(u);factor=(1-u)**.68
   for side in (-1,1):
    L=(44+70*factor)*r.uniform(.82,1.12)*(1 if row==0 else .65)
    a=side*r.uniform(.67,1.17) if row==0 else side*r.uniform(.34,.69)
    b=(x+r.uniform(-4,4)+row*8,y+r.uniform(-3,3));tip=(b[0]+math.cos(a)*L,b[1]+math.sin(a)*L)
    w=(8.5+7*factor)*r.uniform(.77,1.22)*(1 if row==0 else .82);c=palette[int(r.integers(0,len(palette)))];c=tint(c,1 if row else .87)
    draw_leaf(im,b,tip,w,side*r.uniform(-5,7),c,int(r.integers(1,2**30)))
 # Final terminal folded blade.
 draw_leaf(im,stem(.91),stem(1)+np.array([20,-5]),13,3,palette[3],seed+3)
 out=Image.new('RGBA',im.size);out.alpha_composite(shadow(im,(4,8),5,.45));out.alpha_composite(im);return out.resize(size,RES.LANCZOS),pivot

def holly(seed):
 # Two scalloped holly leaves with central folds; cut paper berries in a three-disc cluster.
 size=(240,220);p=(120,110);im=Image.new('RGBA',(size[0]*S,size[1]*S));r=np.random.default_rng(seed)
 for deg,L,w,c in [(-145,89,44,(70,117,73)),(-33,100,47,(79,132,83)),(73,78,37,(46,91,67))]:
  a=math.radians(deg);v=np.array([math.cos(a),math.sin(a)]);n=np.array([-v[1],v[0]]);root=np.array(p);ridge=[root+v*L*t+n*(5*math.sin(t*math.pi)) for t in np.linspace(0,1,19)]
  widths=[w*.5*math.sin(t*math.pi)**.72*(1 if i%3==0 else .68) for i,t in enumerate(np.linspace(0,1,19))];left=[z+n*x for z,x in zip(ridge,widths)];right=[z-n*x for z,x in zip(ridge,widths)]
  lay=Image.new('RGBA',im.size);d=ImageDraw.Draw(lay);d.polygon(pts(left+right[::-1]),fill=tint(c,.78)+(255,));d.polygon(pts(left+ridge[::-1]),fill=tint(c,1.22)+(255,));d.line(pts(ridge),fill=tint(c,1.5)+(255,),width=2*S);d.line(pts(left),fill=tint(c,1.30)+(255,),width=S)
  for i in [3,6,9,12,15]:d.line(pts([ridge[i],left[i]]),fill=tint(c,1.09)+(255,),width=S)
  im.alpha_composite(shadow(lay,(4,5),3,.55));im.alpha_composite(texture(lay,seed+deg,2))
 for i,(x,y,rad) in enumerate([(115,105,19),(142,116,17),(122,138,20)]):
  lay=Image.new('RGBA',im.size);d=ImageDraw.Draw(lay);d.ellipse(pts([(x-rad,y-rad),(x+rad,y+rad)]),fill=(116,39,43,255));d.ellipse(pts([(x-rad,y-rad-3),(x+rad-2,y+rad-3)]),fill=(172+8*i,59+5*i,58,255));d.arc(pts([(x-rad+3,y-rad),(x+rad-5,y+rad-5)]),190,285,fill=(222,119,99,255),width=2*S);d.ellipse(pts([(x-3,y-2),(x+2,y+3)]),fill=(109,43,40,255));im.alpha_composite(shadow(lay,(3,6),3,.60));im.alpha_composite(texture(lay,seed+i,2.9))
 return im.resize(size,RES.LANCZOS),p

def cone(seed):
 # Layered folded kraft-paper scales: lower row behind upper row, no gradient-only cone.
 sz=(170,230);p=(85,70);im=Image.new('RGBA',(sz[0]*S,sz[1]*S));r=np.random.default_rng(seed)
 for j in reversed(range(8)):
  y=46+j*17;half=47*math.sin(math.pi*(j+1)/10)**.7;count=3 if half>35 else 2
  for x in np.linspace(85-half*.63,85+half*.63,count):
   x+=r.uniform(-3,3);w=25+r.uniform(-3,4);h=29;outline=[(x-w,y),(x-w*.65,y+12),(x,y+h),(x+w*.65,y+12),(x+w,y),(x,y-8)];lay=Image.new('RGBA',im.size);d=ImageDraw.Draw(lay);c=(147+int(r.integers(-15,16)),91+int(r.integers(-10,10)),49)
   d.polygon(pts(outline),fill=tint(c,.72)+(255,));d.polygon(pts([outline[0],outline[1],outline[2],(x,y+1),outline[5]]),fill=tint(c,1.23)+(255,));d.line(pts([outline[0],outline[5],outline[4]]),fill=tint(c,1.43)+(255,),width=S);im.alpha_composite(shadow(lay,(2,4),2,.5));im.alpha_composite(texture(lay,int(r.integers(100000)),2.5))
 return im.resize(sz,RES.LANCZOS),p

def typepaper(text,i):
 if not text.strip():return Image.new('RGBA',(1,1))
 f=ImageFont.truetype(str(fontpath(i)),SETTINGS[['primary_size','secondary_size'][i]]*S);adv=f.getlength(text)
 if adv>SETTINGS['width_cap']*S:f=ImageFont.truetype(str(fontpath(i)),max(1,int(f.size*SETTINGS['width_cap']*S/adv)))
 bb=f.getbbox(text);pad=26*S;size=(bb[2]-bb[0]+2*pad,bb[3]-bb[1]+2*pad);m=Image.new('L',size);ImageDraw.Draw(m).text((pad-bb[0],pad-bb[1]),text,font=f,fill=255)
 face=opaque(m,SETTINGS['cream'] if i==0 else [225,185,118]);im=Image.new('RGBA',size);im.alpha_composite(shadow(face,(5,9),6,.57,(10,12,10)))
 for dx,dy in [(3,6),(2,4),(1,2)]:im.alpha_composite(opaque(m,(144,106,62) if i==0 else (113,76,37)),(dx*S,dy*S))
 im.alpha_composite(texture(face,SETTINGS['paper_seed']+i+234,2.8));return im.resize((round(size[0]/S),round(size[1]/S)),RES.LANCZOS)

def place(im,asset,pivot,xy,angle=0,scale=1,opacity=1):
 if opacity<.001 or scale<.02:return
 # Single inverse affine, subpixel placement, fixed anchor. Bound the transformed sprite.
 w,h=asset.size;theta=math.radians(angle);c=math.cos(theta)*scale;s=math.sin(theta)*scale;x,y=xy;px,py=pivot
 corners=[(x+c*(u-px)-s*(v-py),y+s*(u-px)+c*(v-py)) for u,v in [(0,0),(w,0),(w,h),(0,h)]]
 l=math.floor(min(a[0] for a in corners))-2;r=math.ceil(max(a[0] for a in corners))+2;t=math.floor(min(a[1] for a in corners))-2;b=math.ceil(max(a[1] for a in corners))+2
 den=scale*scale;cs=c/den;sn=s/den;trans=(cs,sn,px+cs*(l-x)+sn*(t-y),-sn,cs,py-sn*(l-x)+cs*(t-y));piece=asset.transform((r-l,b-t),Image.Transform.AFFINE,trans,RES.BICUBIC);im.alpha_composite(alpha(piece,opacity),(l,t))

class Actor:
 def __init__(self,title,secondary):
  self.sprigs=[sprig(L,SETTINGS['paper_seed']+seed) for x,y,a,L,seed,delay,opening in SETTINGS['sprigs']];self.holly=[holly(SETTINGS['paper_seed']+60+i) for i in range(2)];self.cones=[cone(SETTINGS['paper_seed']+90+i) for i in range(2)];self.text=[typepaper(title,0),typepaper(secondary,1)];self.hold=None
 def frame(self,t,d):
  if 2.0<=t<=d-SETTINGS['exit_length'] and self.hold is not None:return self.hold
  im=Image.new('RGBA',(W,H));e=ease(t,d-.92,d-.04);tail=1-e
  if t<=0 or tail<=1e-8:return im
  for k,((x,y,a,L,seed,delay,opening),(asset,pivot)) in enumerate(zip(SETTINGS['sprigs'],self.sprigs)):
   g=ease(t,delay,delay+1.23);o=ease(t,delay,delay+.50)*tail;dx=(1-g)*(35 if x<960 else -35);dy=(1-g)*(-18 if y>540 else 18)
   place(im,asset,pivot,(x+dx,y+dy),a+opening*(1-g)-opening*.5*e,(.63+.37*g)*(1-.18*e),o)
  for i,((asset,pivot),(x,y,a)) in enumerate(zip(self.cones,[(541,719,-23),(1416,385,141)])):
   g=ease(t,.46+i*.1,1.55+i*.1);place(im,asset,pivot,(x,y-14*(1-g)),a+20*(1-g),.65*(.72+.28*g),g*tail)
  for i,((asset,pivot),(x,y,a)) in enumerate(zip(self.holly,[(567,683,-18),(1385,411,159)])):
   g=ease(t,.67+i*.13,1.79+i*.09);place(im,asset,pivot,(x,y),a+18*(1-g),.94*(.68+.32*g),g*tail)
  for i,asset in enumerate(self.text):
   x,y=SETTINGS[['primary_center','secondary_center'][i]];g=ease(t,.27+i*.21,1.54+i*.2);place(im,asset,(asset.width/2,asset.height/2),(x,y+28*(1-g)-14*e),0,.96+.04*g,ease(t,.27+i*.21,.92+i*.21)*tail)
  if 2<=t<=d-.92:self.hold=im
  return im

def encode(title,secondary,d,out):
 out.mkdir(parents=True,exist_ok=True);n=round(d*FPS);d=n/FPS;actor=Actor(title,secondary)
 common=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgba','-s','1920x1080','-r','25','-i','-','-an'];preview=common+['-vf','format=yuv420p','-c:v','libx264','-preset','veryfast','-crf','15','-threads','2','-movflags','+faststart',str(out/'preview.mp4')];alph=common+['-c:v','ffv1','-level','3','-g','1','-pix_fmt','bgra','-threads','2',str(out/'alpha.mkv')]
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
 for title,sub in [('Crăciun','fericit'),('Ă Â Î Ș Ț','ă â î ș ț'),('Sărbători','binecuvântate')]:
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
