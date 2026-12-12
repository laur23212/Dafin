import argparse, os, math, hashlib, subprocess, json, sys, platform
from pathlib import Path
import numpy as np
import PIL
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ROOT=Path(__file__).resolve().parents[1]
W,H=1920,1080; FPS=25; S=2; RES=Image.Resampling
SETTINGS={'font_primary': 'NotoSerifDisplay-SemiBold.ttf', 'font_secondary': 'NotoSerifDisplay-Italic.ttf', 'font_hashes': ['74c84080364d7a2a313abb524b8601ba14fe719d6c5cb400599861c38578fa40', '96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0'], 'fps': 25, 'size': [1920, 1080], 'entry_end': 2.28, 'exit_length': 1.0, 'font_sizes': [143, 184], 'width_caps': [970, 970], 'paper_seed': 940301, 'text_colors': [[246, 237, 217], [230, 199, 139]], 'kind': 'lily', 'title': 'Buna', 'secondary': 'Vestire', 'centers': [[650, 462], [650, 625]], 'preview_background': [28, 43, 41]}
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



# New Stage94 original mechanisms. Shared paper helpers above from approved 93C (unchanged).
def crop_asset(im,p):
 bb=im.getbbox(); return im.crop(bb),(p[0]-bb[0],p[1]-bb[1])
def poly_piece(points,col,seed):
 xy=np.array(points);lo=np.floor(xy.min(axis=0)-18).astype(int);hi=np.ceil(xy.max(axis=0)+20).astype(int)
 im=paper(tuple(hi-lo),[tuple(x-lo) for x in xy],col,seed,3)
 return im.resize(tuple(hi-lo),RES.LANCZOS),tuple(-lo)
def rays():
 # Individual pleated cardstock wedges. Coordinates local to a shared fan pivot.
 parts=[]
 for i in range(13):
  a=math.radians(-156+i*13); v=np.array([math.cos(a),math.sin(a)]); n=np.array([-v[1],v[0]])
  L=260+75*math.sin(math.pi*i/12); w=16+9*math.sin(math.pi*i/12); inner=54
  ridge=[v*inner,v*(L-15),v*L]; left=[v*inner+n*4,v*(L-12)+n*w,v*L];right=[v*inner-n*4,v*(L-12)-n*w,v*L]
  # two paper planes and cut edge; per-ray shadow via paper()
  pts0=left+right[::-1];xy=np.array(pts0);lo=np.floor(xy.min(0)-15).astype(int);hi=np.ceil(xy.max(0)+18).astype(int);sz=tuple(hi-lo)
  im=paper(sz,[tuple(z-lo) for z in pts0],(172+int(35*math.sin(i/12*math.pi)),125+int(37*math.sin(i/12*math.pi)),62),SETTINGS['paper_seed']+i,3)
  d=ImageDraw.Draw(im);d.polygon(pts([z-lo for z in left+ridge[::-1]]),fill=(234,204,137,255));d.line(pts([z-lo for z in ridge]),fill=(249,224,164,255),width=2*S)
  im=texture(im,SETTINGS['paper_seed']+i+40,1.8).resize(sz,RES.LANCZOS);parts.append((im,tuple(-lo),a))
 return parts

def dawn_disk():
 # Relief disc with nested cut-paper arcs, no photographic input.
 size=(420,420);im=Image.new('RGBA',(840,840));p=(210,210)
 for i,(r,col) in enumerate([(146,(114,83,43)),(139,(196,147,70)),(125,(234,199,127)),(114,(242,218,162))]):
  m=Image.new('L',im.size);ImageDraw.Draw(m).ellipse(pts([(210-r,210-r),(210+r,210+r)]),fill=255)
  im.alpha_composite(maskpaper(m,col,SETTINGS['paper_seed']+100+i,3))
 # lower segment is a folded paper landscape, with 3 overlapping profiles
 for j,(coords,col) in enumerate([([(99,218),(150,190),(203,228),(262,185),(321,222),(306,271),(270,308),(210,324),(150,309),(111,272)],(111,137,143)), ([(101,241),(153,226),(211,261),(267,222),(319,243),(303,282),(268,309),(210,324),(153,309),(113,277)],(65,93,105)), ([(118,274),(170,257),(214,286),(264,258),(304,279),(266,310),(210,324),(153,308)],(37,61,75))]):
  im.alpha_composite(paper(size,coords,col,SETTINGS['paper_seed']+130+j,3))
 return im.resize(size,RES.LANCZOS),p

def censer():
 size=(440,660);im=Image.new('RGBA',(880,1320));p=(220,92);seed=SETTINGS['paper_seed'];d=ImageDraw.Draw(im)
 # three chains, linked ovals with alternation and highlights, not abstract lines
 for k,x in enumerate([108,220,332]):
  for i in range(23):
   u=i/22; xx=220+(x-220)*u;yy=86+u*345
   d.ellipse(pts([(xx-5.8,yy-9),(xx+5.8,yy+9)]),outline=(139,99,49,255),width=3*S)
   d.arc(pts([(xx-5.8,yy-9),(xx+5.8,yy+9)]),180,300,fill=(244,208,139,255),width=1*S)
 # bell-shaped upper dome and bowl drawn as curved sampled silhouette
 def profile(coords,col,idx):
  im.alpha_composite(paper(size,coords,col,seed+idx,4))
 xs=np.linspace(-125,125,65)
 top=[(220+x,421-98*math.sqrt(max(0,1-(x/125)**2))) for x in xs]
 profile(top+[(345,438),(95,438)],(191,139,67),10)
 d=ImageDraw.Draw(im)
 for x in [-82,-41,0,41,82]:
  y=421-98*math.sqrt(1-(x/125)**2)+27
  d.ellipse(pts([(220+x-6,y-9),(220+x+6,y+9)]),fill=(62,43,31,255));d.arc(pts([(220+x-8,y-11),(220+x+8,y+11)]),180,340,fill=(246,214,155,255),width=2*S)
 profile([(88,433),(352,433),(342,466),(318,497),(286,519),(240,536),(200,536),(154,519),(122,497),(98,466)],(155,102,49),11)
 profile([(94,438),(346,438),(335,456),(105,456)],(238,201,127),12)
 profile([(111,471),(329,471),(314,485),(126,485)],(211,166,91),13)
 profile([(183,526),(257,526),(250,550),(190,550)],(204,151,73),14)
 profile([(204,548),(236,548),(244,563),(220,580),(196,563)],(236,192,109),15)
 # incised curved gold band
 d=ImageDraw.Draw(im)
 for k in range(7):
  x=139+k*27; y=495+10*math.sin(k*math.pi/6);d.polygon(pts([(x,y-8),(x+8,y),(x,y+8),(x-8,y)]),outline=(247,214,145,255),width=2*S)
 return im.resize(size,RES.LANCZOS),p

def ribbon(t,phase,front):
 # Curved translucent vellum ribbon in reduced-size mask. Transverse opacity variation creates rolled-paper edge.
 # Position deforms in time, not translating a static smoke image.
 sz=(960,540);im=Image.new('RGBA',sz);d=ImageDraw.Draw(im); u=np.linspace(0,1,80); e=ease(t,0.12,2.1); exitp=0
 x=270+u*(110+350*(1-e))+48*np.sin(u*math.pi*2.35+phase+1.6*(1-e))*np.sin(math.pi*u)
 y=330-u*215+13*np.sin(phase+u*4);ww=(7+20*np.sin(math.pi*u)**1.2)*(1-.32*e)
 # fade into the ends of the plume via per-quad alpha; separate layers
 for k in range(len(u)-1):
  a=int((48 if front else 34)*math.sin(math.pi*(u[k]+u[k+1])/2)**.8);c=(239,220,188) if front else (184,161,146)
  for sign in [-1,1]:
   d.polygon([(x[k],y[k]),(x[k+1],y[k+1]),(x[k+1]+sign*ww[k+1],y[k+1]),(x[k]+sign*ww[k],y[k])],fill=c+(a if sign<0 else round(a*.54),))
  d.line([(x[k]-ww[k],y[k]),(x[k+1]-ww[k+1],y[k+1])],fill=(247,235,209,round(a*.85)),width=1)
 return im.resize((W,H),RES.BILINEAR)

def bloom():
 # Each individual petal has its own anchor and texture, each is independently articulated.
 parts=[];seed=SETTINGS['paper_seed'];rng=np.random.default_rng(seed)
 for order,i in enumerate([0,2,4,1,3,5]):
  ang=math.radians(-102+i*60);size=(460,460);p=(230,230);im=Image.new('RGBA',(920,920));petal(im,p,ang,174 if i%2 else 160,45+rng.uniform(-5,5),rng.uniform(-20,20),seed+i*31,(248,242,219) if i%2 else (231,229,204));im=im.resize(size,RES.LANCZOS);parts.append((im,p,ang))
 size=(180,180);p=(90,90);im=Image.new('RGBA',(360,360));d=ImageDraw.Draw(im)
 for i in range(6):
  a=math.radians(-80+i*60);v=np.array([math.cos(a),math.sin(a)]);n=np.array([-v[1],v[0]]);p0=np.array(p)+v*5;line=[p0+v*60*u+n*7*math.sin(math.pi*u) for u in np.linspace(0,1,30)];d.line(pts(line),fill=(176,155,88,255),width=4*S);tip=line[-1];d.ellipse(pts([tip-7,tip+7]),fill=(187,121,48,255));d.ellipse(pts([tip-4,tip+2]),fill=(230,170,76,255))
 return parts,(im.resize(size,RES.LANCZOS),p)

def stems():
 sz=(520,620);p=(245,552);im=Image.new('RGBA',(1040,1240));seed=SETTINGS['paper_seed'];d=ImageDraw.Draw(im)
 line=[(245-32*u+38*math.sin(u*math.pi),552-415*u) for u in np.linspace(0,1,100)];d.line(pts(line),fill=(87,119,81,255),width=10*S);d.line(pts([(x-2,y) for x,y in line]),fill=(159,171,109,255),width=2*S)
 for i,(b,tip,w,curve) in enumerate([((248,505),(75,338),42,35),((256,466),(429,315),38,-34),((252,386),(91,244),34,24),((244,310),(384,172),29,-23),((228,239),(133,122),24,21)]):draw_leaf(im,b,tip,w,curve,(81+7*i,121+4*i,84+2*i),seed+33+i)
 return im.resize(sz,RES.LANCZOS),p

def lit_text(asset,g):
 # soft moving illumination boundary across actual glyph alpha, brightness and opacity only
 if g>=1:return asset
 a=np.array(asset);w=asset.width;x=np.arange(w);z=np.clip((g*(w+150)-x+10)/130,0,1);z=z*z*(3-2*z);a[:,:,3]=(a[:,:,3].astype(float)*z[None,:]).astype('uint8');a[:,:,:3]=(a[:,:,:3].astype(float)*(.68+.32*z[None,:,None])).astype('uint8');return Image.fromarray(a)

def place_pet(im,asset,p,xy,ang,g,scale,op):
 # Affine foreshortening along local radial axis, separate from rotation.
 # u-axis aligned with petal ridge; inverse matrix applies to all textured pixels.
 f=.15+.85*g;ca,sa=math.cos(ang),math.sin(ang);R=np.array([[ca,-sa],[sa,ca]]);M=R@np.diag([f, .52+.48*g])@R.T;rot=math.radians((1-g)*36);Q=np.array([[math.cos(rot),-math.sin(rot)],[math.sin(rot),math.cos(rot)]]);M=scale*Q@M;inv=np.linalg.inv(M);w,h=asset.size;origin=np.array(xy);pivot=np.array(p);corners=np.array([origin+M@(np.array(c)-pivot) for c in [(0,0),(w,0),(w,h),(0,h)]]);lo=np.floor(corners.min(0)-2).astype(int);hi=np.ceil(corners.max(0)+2).astype(int);offset=pivot+inv@(lo-origin);v=asset.transform(tuple(hi-lo),Image.Transform.AFFINE,(inv[0,0],inv[0,1],offset[0],inv[1,0],inv[1,1],offset[1]),RES.BICUBIC);im.alpha_composite(alpha(v,op),tuple(lo))

class Actor:
 def __init__(self,title,secondary):
  self.text=[paper_text(title,0),paper_text(secondary,1)];self.hold=None;self.kind=SETTINGS['kind']
  if self.kind=='dawn':self.rays=rays();self.disk=dawn_disk()
  elif self.kind=='incense':self.censer=censer()
  else:self.stem=stems();self.petals,self.center=bloom()
 def frame(self,t,d):
  if 2.28<=t<=d-1 and self.hold is not None:return self.hold
  im=Image.new('RGBA',(W,H));e=ease(t,d-1,d-.04);tail=1-e
  if t<=0 or tail<=1e-8:return im
  if self.kind=='dawn':
   xy=(1390,642);g=ease(t,.04,1.64)
   for i,(a,p,ang) in enumerate(self.rays):
    z=ease(t,.06+i*.045,1.35+i*.045);target=math.degrees(ang);opening=(-90-target)*(1-z);place(im,a,p,xy,opening+(-90-target)*e,1.0,tail*ease(t,.04,.48))
   place(im,*self.disk,xy,0, .84+.16*g,tail*ease(t,.18,.85))
  elif self.kind=='incense':
   g=ease(t,.02,1.78);swing=19*(1-g)**2*math.cos(6.6*t)-12*e
   im.alpha_composite(alpha(ribbon(min(t,2.28),.3,False),tail*ease(t,.3,1.04)))
   place(im,*self.censer,(485,230),swing,.98,tail*ease(t,.02,.7))
  else:
   g=ease(t,.05,1.32);place(im,*self.stem,(1422,870),-7*(1-g)+5*e,1.1,tail*ease(t,.02,.67));xy=(1393,417)
   for i,(a,p,ang) in enumerate(self.petals):
    z=ease(t,.2+i*.13,1.24+i*.13)*(1-.83*e);place_pet(im,a,p,xy,ang,z,1.55,tail*ease(t,.15+i*.13,.54+i*.13))
   place(im,*self.center,xy,0,1.55,tail*ease(t,1.05,1.86))
  for i,a in enumerate(self.text):
   g=ease(t,.36+i*.21,1.92+i*.19);x,y=SETTINGS['centers'][i]
   if self.kind=='dawn':a=lit_text(a,g*(1-e));op=tail
   elif self.kind=='incense':op=tail*ease(t,.54+i*.2,1.65+i*.2)
   else:op=tail*ease(t,.55+i*.22,1.7+i*.22)
   place(im,a,(a.width/2,a.height/2),(x,y+9*(1-g)-7*e),0,1,op)
  if self.kind=='incense':im.alpha_composite(alpha(ribbon(min(t,2.28),1.9,True),tail*ease(t,.36,1.23)))
  if 2.28<=t<=d-1:self.hold=im
  return im

def encode(title,secondary,d,out,preview_only=False):
 out.mkdir(parents=True,exist_ok=True);n=round(d*FPS);d=n/FPS;actor=Actor(title,secondary)
 common=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgba','-s','1920x1080','-r','25','-i','-','-an'];preview=common+['-vf','format=yuv420p','-c:v','libx264','-preset','ultrafast','-crf','17','-threads','2','-movflags','+faststart',str(out/'preview.mp4')];alph=common+['-c:v','ffv1','-level','3','-g','12','-pix_fmt','bgra','-threads','2',str(out/'alpha.mkv')]
 p=subprocess.Popen(preview,stdin=subprocess.PIPE);a=None if preview_only else subprocess.Popen(alph,stdin=subprocess.PIPE);hashes=[];bg=Image.new('RGBA',(W,H),tuple(SETTINGS['preview_background'])+(255,));last=None;raw=vis=None
 for i in range(n):
  frame=actor.frame(i/FPS,d)
  if frame is not last:
   raw=frame.tobytes();vis=Image.alpha_composite(bg,frame).tobytes();hh=hashlib.sha256(raw).hexdigest();last=frame
  hashes.append(hh);p.stdin.write(vis)
  if a:a.stdin.write(raw)
 p.stdin.close();assert p.wait()==0
 if a:a.stdin.close();assert a.wait()==0
 (out/'source_frames.json').write_text(json.dumps(hashes));(out/'encode_commands.json').write_text(json.dumps({'preview':preview,'alpha':alph},indent=2));return hashes

def tests(out):
 records=[]
 for title,sub in [(SETTINGS['title'],SETTINGS['secondary']),('Ă Â Î Ș Ț','ă â î ș ț'),('Sărbătoarea','Bisericii')]:
  a=Actor(title,sub)
  for dur in [4.5,6,9]:
   # independent actor for each duration; hold cache valid within each time schedule
   a.hold=None;f0=a.frame(0,dur);f1=a.frame(2.4,dur);f2=a.frame(dur-1.08,dur);f3=a.frame(dur-.04,dur);bb=f1.getbbox();assert f0.getbbox() is None and f3.getbbox() is None and f1.tobytes()==f2.tobytes() and bb and bb[0]>0 and bb[1]>0 and bb[2]<W and bb[3]<H
   records.append(dict(title=title,secondary=sub,duration=dur,hold_bbox=bb,passed=True))
  if title.startswith('Ă'): f1.save(out/'romanian_test.png')
 (out/'parameter_tests.json').write_text(json.dumps(records,ensure_ascii=False,indent=2))
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--title',default=SETTINGS['title']);p.add_argument('--secondary',default=SETTINGS['secondary']);p.add_argument('--duration',type=float,default=6);p.add_argument('--out',type=Path,default=ROOT/'output');p.add_argument('--preview-only',action='store_true');p.add_argument('--still',action='store_true');p.add_argument('--tests',action='store_true');args=p.parse_args();args.out.mkdir(parents=True,exist_ok=True)
 if args.still:
  bg=Image.new('RGBA',(W,H),tuple(SETTINGS['preview_background'])+(255,));Image.alpha_composite(bg,Actor(args.title,args.secondary).frame(3,6)).resize((960,540),RES.LANCZOS).save(args.out/'still.png')
 elif args.tests:tests(args.out)
 else:encode(args.title,args.secondary,args.duration,args.out,args.preview_only)
