from pathlib import Path
import argparse, hashlib, json, math, os, subprocess, sys
from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont, ImageChops, ImageFilter, features
import PIL, numpy as np, cv2
# Pixel coordinates on 1920x1080; time in seconds, frame n sampled at n/25.
ROOT=Path(__file__).resolve().parents[1]; S=json.loads((ROOT/'inputs/settings.json').read_text()); W,H,FPS=1920,1080,25
DURATION=6; ENTRY_END=2.2; EXIT_LENGTH=.6; ROI=(160,100,1760,980); RW,RH=ROI[2]-ROI[0],ROI[3]-ROI[1]
INK=tuple(S['ink']); ACC=tuple(S['accent']); BG=tuple(S['background']); SHA=lambda b:hashlib.sha256(b).hexdigest()
def smooth(x): x=max(0.,min(1.,x)); return x*x*(3-2*x)
def ease(t,a,b):return smooth((t-a)/(b-a))
def path(role):
 m=S['fonts'][role]; candidates=[ROOT/'fonts'/m['file'],Path(os.environ.get('DAFIN_FONT_DIR','.'))/m['file'],Path('/usr/share/fonts/opentype/inter')/m['file'],Path('/usr/share/fonts/truetype/noto')/m['file']]
 for p in candidates:
  if p.is_file() and SHA(p.read_bytes())==m['sha256']: return str(p)
 raise RuntimeError('Exact font required '+m['file'])
@lru_cache(None)
def font(role,size):return ImageFont.truetype(path(role),size,layout_engine=ImageFont.Layout.RAQM)
@lru_cache(None)
def mask(text,role,size):
 f=font(role,size); l,t,r,b=f.getbbox(text,anchor='ls'); m=Image.new('L',(max(1,r-l),max(1,b-t)));ImageDraw.Draw(m).text((-l,-t),text,font=f,anchor='ls',fill=255);return m

def fitted(text,role,size,w):
 while mask(text,role,size).width>w and size>20:size-=1
 if mask(text,role,size).width>w:raise ValueError('text too long')
 return size

def put(im,m,x,y,c,a=1):
 if a<=0:return
 p=Image.new('RGBA',m.size,c+(255,));p.putalpha(m if a>=1 else m.point(lambda v:round(a*v))); im.alpha_composite(p,(round(x-ROI[0]),round(y-ROI[1])))
def center(im,text,role,size,x,y,c,a=1):
 m=mask(text,role,size);put(im,m,x-m.width/2,y-m.height/2,c,a)
def line(im,xy,c,width):ImageDraw.Draw(im).line([(round(x-ROI[0]),round(y-ROI[1])) for x,y in xy],fill=c,width=width)

def rgba_layer(mask, col, opacity=1):
 p=Image.new('RGBA',mask.size,col+(255,));p.putalpha(mask.point(lambda a:round(a*opacity)) if opacity<1 else mask);return p

def box(im,coords,color):
 ImageDraw.Draw(im).rectangle(tuple(round(v-(ROI[0] if j%2==0 else ROI[1])) for j,v in enumerate(coords)),fill=color)

def caption(im,t,cy=678,limit=1200):
 sz=fitted(S['secondary'],'small',39,limit); center(im,S['secondary'],'small',sz,960,cy,ACC,ease(t,1.30,2.1));return sz

def frame(t,title=None,value=None,duration=DURATION):
 title=S['title'] if title is None else title
 if not isinstance(title,str) or not title.strip() or '\n' in title:raise ValueError('single nonempty text line required')
 if not math.isfinite(duration) or duration<3:raise ValueError('duration must be at least 3s')
 im=Image.new('RGBA',(RW,RH)); k=S['kind']; meta={}; p=ease(t,0,.32); exit=1-ease(t,duration-EXIT_LENGTH,duration-1/FPS)
 if k!='foldline':raise ValueError('FOLDLINE v2 only')
 sz=fitted(title,'serif',196,1470);m=mask(title,'serif',sz);x=960-m.width/2;y=500-m.height/2; F=S['fold']; seam=round(y+F['seam_fraction']*m.height)
 # Screen-space continuous crease. No independent halves, no rotation or near-zero scale.
 # Fold front travels left to right; all glyph pixels use the same smooth mapping.
 depth=float(F['depth']); peak=float(F['peak_depth']); radius=float(F['radius_px']); shear=float(F['shear_px']); mag=float(F['ridge_magnification']);
 if not (0<=depth<=peak<.85 and radius>0 and abs(shear)<=24 and 0<=mag<=.04):raise ValueError('invalid crease geometry')
 q=ease(t,F['entry_start'],F['entry_end']);settle=ease(t,F['entry_end'],F['settle_end']); target=peak+(depth-peak)*settle
 # Local coordinate field over a single shaped mask, padded for crease-induced x motion.
 pad=64; ww=m.width+2*pad; hh=m.height+16; gy,gx=np.mgrid[0:hh,0:ww].astype(np.float32); xx=gx-pad; v=gy-8+y-seam
 front=-.30+1.60*q; local=np.clip((front-xx/max(1,m.width)+.10)/.20,0,1); local=local*local*(3-2*local); local=local*target
 # Invert the monotonic projection v_out=v_src-d*r*tanh(v_src/r).
 # derivative >=1-d: positive for every pixel, including crease; no seams or swaps.
 u=v.copy()
 for _ in range(12):
  th=np.tanh(u/radius);u-= (u-local*radius*th-v)/(1-local*(1-th*th))
 # Horizontal perspective expansion at the ridge and continuous asymmetric shear.
 ridge=np.exp(-.5*(u/(radius*1.35))**2); amount=local/max(peak,1e-6)
 shift=shear*amount*np.tanh(u/radius);scale=1+mag*amount*ridge
 sx=(xx-m.width/2-shift)/scale+m.width/2;sy=u+seam-y
 warped=cv2.remap(np.asarray(m),sx.astype(np.float32),sy.astype(np.float32),cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT,borderValue=0)
 # Smooth light on the upper plane and a narrow cast shadow below the crease.
 # Color is applied inside the warped glyph mask, not a separate rectangular text wipe.
 upper=(1-np.tanh(u/2.5))*.5; lip=np.exp(-.5*((u+5)/11)**2); shadow=np.exp(-np.maximum(u,0)/20)*(1-upper)
 ink=np.asarray(INK,dtype=np.float32); light=np.array([173,122,70],dtype=np.float32); dark=np.array([33,20,13],dtype=np.float32)
 lit=ink[None,None,:]+((.52*upper+.34*lip)*amount)[:,:,None]*(light-ink)[None,None,:]; lit+=(.60*shadow*amount)[:,:,None]*(dark-ink)[None,None,:];rgb=np.clip(np.round(lit),0,255).astype(np.uint8)
 # Optional translucent crease lighting actor, not a paper bitmap or opaque card.
 # Its horizontal envelope follows the text; separate from glyph layer for native controls.
 if F['crease_enabled'] and q>0:
  cw=min(RW, m.width+180); ch=100; cx=960-cw/2; cy=seam-34; yy=np.arange(ch)-34; ax=np.arange(cw)/(max(1,cw-1)); edge=np.clip(np.minimum(ax,1-ax)/.075,0,1); edge=edge*edge*(3-2*edge); fx=(np.arange(cw)+cx-x)/max(1,m.width); frontmask=np.clip((front-fx+.10)/.20,0,1);frontmask=frontmask*frontmask*(3-2*frontmask);strength=edge*frontmask*target/peak*float(F['crease_opacity']);
  highlight=np.exp(-.5*((yy+1.3)/1.8)**2)*.75 + np.exp(-.5*((yy+7)/8)**2)*.17
  cast=np.where(yy>=0,np.exp(-np.maximum(yy,0)/15)*.64,0)
  put(im,Image.fromarray(np.round(255*cast[:,None]*strength[None,:]).astype('uint8')),cx,cy,(108,65,33))
  put(im,Image.fromarray(np.round(255*np.clip(highlight[:,None]*strength[None,:],0,1)).astype('uint8')),cx,cy,(255,248,225))
 alpha=ease(t,0,.36);im.alpha_composite(Image.fromarray(np.dstack((rgb,np.round(warped.astype(np.float32)*alpha).astype(np.uint8)))),(round(x-pad-ROI[0]),round(y-8-ROI[1])))
 ss=caption(im,t,686,1080);sw=mask(S['secondary'],'small',ss).width;z=ease(t,1.4,2.1)
 for sign in [-1,1]:line(im,[(960+sign*(sw/2+32),686),(960+sign*(sw/2+32+110*z),686)],ACC+(round(z*255),),2)
 meta={'title_size':sz,'ink_box':[x,y,m.width,m.height],'crease_y':seam,'depth':target,'fold_front':front,'min_projection_derivative':1-target,'radius_px':radius,'shear_px':shear,'ridge_magnification':mag,'subtitle_size':ss,'subtitle_y':686,'crease_enabled':F['crease_enabled']}
 opacity=p*exit
 if opacity<1:im.putalpha(im.getchannel('A').point(lambda a:round(a*opacity)))
 full=Image.new('RGBA',(W,H));full.paste(im,ROI[:2]);return full,meta
def commands(out):
 bg='0x'+''.join(f'{c:02x}' for c in BG)
 return ['ffmpeg','-hide_banner','-loglevel','error','-y','-threads','1','-f','rawvideo','-pix_fmt','rgba','-s','1920x1080','-r','25','-i','-','-filter_complex_threads','1','-filter_complex',f'[0:v]split=2[a][b];color=c={bg}:s=1920x1080:r=25[bg];[bg][b]overlay=shortest=1:format=rgb,format=yuv420p[v]','-map','[v]','-an','-c:v','libx264','-preset','veryfast','-crf','17','-threads','2','-map_metadata','-1','-movflags','+faststart',str(out/'preview.mp4'),'-map','[a]','-an','-c:v','ffv1','-level','3','-threads','2','-pix_fmt','bgra','-map_metadata','-1',str(out/'alpha.mkv')]
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--out',type=Path,default=ROOT/'output');ap.add_argument('--duration',type=float,default=6);ap.add_argument('--title');ap.add_argument('--second');ap.add_argument('--subtitle');args=ap.parse_args();
 if args.subtitle is not None:S['secondary']=args.subtitle
 out=args.out;out.mkdir(parents=True,exist_ok=True);cmd=commands(out);proc=subprocess.Popen(cmd,stdin=subprocess.PIPE); hashes=[];hold=None;N=round(args.duration*FPS)
 for i in range(N):
  t=i/FPS
  if ENTRY_END<=t<args.duration-EXIT_LENGTH and hold is not None: data=hold
  else:
   im,geo=frame(t,args.title,args.second,args.duration);data=im.tobytes();
   if ENTRY_END<=t<args.duration-EXIT_LENGTH:hold=data
  hashes.append(SHA(data));proc.stdin.write(data)
 proc.stdin.close();assert proc.wait()==0
 (out/'source_rgba_sha256.txt').write_text('\n'.join(hashes)+'\n');(out/'encode_command.json').write_text(json.dumps(cmd));
 im,geo=frame(3,args.title,args.second,max(6,args.duration));(out/'geometry.json').write_text(json.dumps(geo,indent=2));
 ro='Ă Â Î Ș Ț\nă â î ș ț' if False else 'Ă Â Î Ș Ț · ă â î ș ț';ri,_=frame(3,ro,args.second,max(6,args.duration)); ri.save(out/'romanian.png');
 for name,col in [('on_dark',(16,22,29)),('on_light',(232,226,212))]:
  Image.alpha_composite(Image.new('RGBA',(W,H),col+(255,)),im).convert('RGB').save(out/(name+'.png'))
 (out/'environment.json').write_text(json.dumps(dict(python=sys.version,Pillow=PIL.__version__,numpy=np.__version__,opencv=cv2.__version__,raqm=features.version_feature('raqm'),ffmpeg=subprocess.check_output(['ffmpeg','-version'],text=True).splitlines()[0]),indent=2))
if __name__=='__main__':main()
