from pathlib import Path
import argparse, hashlib, json, math, os, subprocess, sys
from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont, ImageChops, features
import PIL, numpy as np, cv2
# Pixel coordinates on 1920x1080; time in seconds, frame n sampled at n/25.
ROOT=Path(__file__).resolve().parents[1]; S=json.loads((ROOT/'inputs/settings.json').read_text()); W,H,FPS=1920,1080,25
DURATION=6; ENTRY_END=2.2; EXIT_LENGTH=.6; ROI=(192,168,1728,912); RW,RH=ROI[2]-ROI[0],ROI[3]-ROI[1]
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
def validate_value(v):
 if isinstance(v,bool) or not isinstance(v,(int,float)) or not math.isfinite(v) or not 0<=v<=100:raise ValueError('value must be 0..100')
 return v

def frame(t, title=None, value=None, duration=DURATION):
 title=S['title'] if title is None else title; v=S.get('value',0) if value is None else value
 if duration<3:raise ValueError('duration must be at least 3s')
 im=Image.new('RGBA',(RW,RH)); k=S['kind']; meta={}; p=ease(t,0,.40); exit=1-ease(t,duration-EXIT_LENGTH,duration-1/FPS)
 if k=='bookend':
  lines=title.split('\n');
  if not 1<=len(lines)<=3 or any(not l.strip() for l in lines):raise ValueError('one to three nonempty lines')
  size=min(fitted(l,'serif',124,1120) for l in lines); ms=[mask(l,'serif',size) for l in lines]; gap=round(size*1.14); top=500-(len(lines)-1)*gap/2; left=960-max(m.width for m in ms)/2; right=1920-left
  # Quote ornaments move to measured outer bounds. Never overlap text: they finish before the line reveal.
  q=ease(t,.08,.72); opening=mask('“','serif',220); closing=mask('”','serif',220)
  for m,x,y,sgn in [(opening,left-90,top-83,-1),(closing,right+90,top+(len(lines)-1)*gap+38,1)]:
   put(im,m,x-m.width/2-sgn*45*(1-q),y-m.height/2+25*(1-q),ACC,q)
  for i,m in enumerate(ms):
   z=ease(t,.54+i*.19,1.34+i*.19); put(im,m,960-m.width/2,top+i*gap-m.height/2+25*(1-z),INK,z)
  y=top+(len(lines)-1)*gap+100; z=ease(t,1.53,2.1); line(im,[(902,y),(902+116*z,y)],ACC+(round(255*z),),3); center(im,S['secondary'],'small',27,960,y+43,ACC,z)
  meta={'font_size':size,'line_gap':gap,'line_centers':[top+i*gap for i in range(len(lines))],'quote_centers':[left-90,right+90]}
 elif k=='silk':
  size=fitted(title,'sans',170,1430); m=mask(title,'sans',size); a=np.asarray(m); pad=95; h=m.height+2*pad; canvas=np.pad(a,((pad,pad),(0,0))); yy,xx=np.mgrid[0:h,0:m.width].astype('float32'); u=xx/max(1,m.width-1)
  # One continuously travelling drape; displacement exactly zero at entrance end. No subdivision or glyph loss.
  q=ease(t,.12,1.86); phase=1.65*q-.32; env=math.sin(math.pi*q); dy=72*env*np.exp(-((u-phase)/.28)**2)*np.cos((u-phase)*math.pi*2.1); yy=yy-dy.astype('float32');
  warped=Image.fromarray(cv2.remap(canvas,xx,yy,cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT));put(im,warped,960-m.width/2,495-m.height/2-pad,INK,ease(t,.02,.48))
  z=ease(t,1.65,2.15); line(im,[(960-68*z,640),(960+68*z,640)],ACC+(round(z*255),),4);center(im,S['secondary'],'small',30,960,694,ACC,z)
  meta={'font_size':size,'ink_width':m.width,'displacement_amplitude_px':72}
 else:
  v=validate_value(v); q=ease(t,.22,1.95); live=v*q; cx,cy,r=960,482,244; d=ImageDraw.Draw(im); box=(cx-r-ROI[0],cy-r-ROI[1],cx+r-ROI[0],cy+r-ROI[1]); start=135; span=270
  d.arc(box,start,start+span,fill=(139,156,145,255),width=10)
  if live>0:d.arc(box,start,start+span*live/100,fill=ACC+(255,),width=18)
  # Arc endpoints/ticks fixed to angle. Integer display rounded half up; one decimal if requested.
  for a in [start,start+span]:
   x=cx+r*math.cos(math.radians(a));y=cy+r*math.sin(math.radians(a));d.ellipse((x-ROI[0]-5,y-ROI[1]-5,x-ROI[0]+5,y-ROI[1]+5),fill=INK+(255,))
  label=f'{math.floor(live+.5)}%' if float(v).is_integer() else f'{live:.1f}%';center(im,label,'sans',130,cx,cy-7,INK); sz=fitted(title,'small',40,400);center(im,title,'small',sz,cx,cy+96,INK)
  z=ease(t,1.65,2.15);center(im,S['secondary'],'small',24,cx,784,ACC,z);meta={'value':v,'display':label,'sweep_degrees':span*live/100,'radius':r,'center':[cx,cy],'title_font_size':sz}
 opacity=p*exit
 if opacity<1:im.putalpha(im.getchannel('A').point(lambda a:round(a*opacity)))
 full=Image.new('RGBA',(W,H));full.paste(im,ROI[:2]);return full,meta

def commands(out):
 bg='0x'+''.join(f'{c:02x}' for c in BG)
 return ['ffmpeg','-hide_banner','-loglevel','error','-y','-threads','1','-f','rawvideo','-pix_fmt','rgba','-s','1920x1080','-r','25','-i','-','-filter_complex_threads','1','-filter_complex',f'[0:v]split=2[a][b];color=c={bg}:s=1920x1080:r=25[bg];[bg][b]overlay=shortest=1:format=rgb,format=yuv420p[v]','-map','[v]','-an','-c:v','libx264','-preset','veryfast','-crf','17','-threads','2','-map_metadata','-1','-movflags','+faststart',str(out/'preview.mp4'),'-map','[a]','-an','-c:v','ffv1','-level','3','-threads','2','-pix_fmt','bgra','-map_metadata','-1',str(out/'alpha.mkv')]
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--out',type=Path,default=ROOT/'output');ap.add_argument('--duration',type=float,default=6);ap.add_argument('--title');ap.add_argument('--value',type=float);args=ap.parse_args();out=args.out;out.mkdir(parents=True,exist_ok=True);cmd=commands(out);proc=subprocess.Popen(cmd,stdin=subprocess.PIPE); hashes=[];hold=None;N=round(args.duration*FPS)
 for i in range(N):
  t=i/FPS
  if ENTRY_END<=t<args.duration-EXIT_LENGTH and hold is not None: data=hold
  else:
   im,geo=frame(t,args.title,args.value,args.duration);data=im.tobytes();
   if ENTRY_END<=t<args.duration-EXIT_LENGTH:hold=data
  hashes.append(SHA(data));proc.stdin.write(data)
 proc.stdin.close();assert proc.wait()==0
 (out/'source_rgba_sha256.txt').write_text('\n'.join(hashes)+'\n');(out/'encode_command.json').write_text(json.dumps(cmd));
 im,geo=frame(3,args.title,args.value,max(6,args.duration));(out/'geometry.json').write_text(json.dumps(geo,indent=2));
 ro='Ă Â Î Ș Ț\nă â î ș ț' if S['kind']=='bookend' else 'Ă Â Î Ș Ț · ă â î ș ț';ri,_=frame(3,ro,args.value,max(6,args.duration)); ri.save(out/'romanian.png');
 for name,col in [('on_dark',(16,22,29)),('on_light',(232,226,212))]:
  Image.alpha_composite(Image.new('RGBA',(W,H),col+(255,)),im).convert('RGB').save(out/(name+'.png'))
 (out/'environment.json').write_text(json.dumps(dict(python=sys.version,Pillow=PIL.__version__,numpy=np.__version__,opencv=cv2.__version__,raqm=features.version_feature('raqm'),ffmpeg=subprocess.check_output(['ffmpeg','-version'],text=True).splitlines()[0]),indent=2))
if __name__=='__main__':main()
