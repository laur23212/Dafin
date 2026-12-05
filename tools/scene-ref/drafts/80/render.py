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
 if k=='beacon':
  sz=fitted(title,'serif',164,1390);m=mask(title,'serif',sz);x=960-m.width/2;y=500-m.height/2; q=ease(t,.05,1.7);beam=-95+(m.width+190)*q; a=np.asarray(m).astype(np.float32); dx=np.arange(m.width)-beam; reveal=np.clip((35-dx)/70,0,1); glow=np.exp(-.5*(dx/42)**2)*(1-ease(t,1.45,1.95));
  rgb=np.clip(np.array(INK)[None,None,:]+glow[None,:,None]*np.array([24,13,-8])[None,None,:],0,255);rgb=np.broadcast_to(rgb,(m.height,m.width,3)).astype(np.uint8)
  im.alpha_composite(Image.fromarray(np.dstack((rgb,np.round(a*reveal).astype('uint8')))),(round(x-ROI[0]),round(y-ROI[1])))
  # Local Gaussian falloff with vertical taper; no background baked in.
  strength=ease(t,0,.25)*(1-ease(t,1.40,1.95));
  if strength>0:
   h=m.height+150; xx=np.arange(181)-90; yy=np.arange(h)-(h-1)/2; b=np.exp(-.5*(xx/15)**2)*.24+np.exp(-.5*(xx/1.6)**2)*.75; v=np.maximum(0,1-np.abs(yy)/(h/2))**.9; am=Image.fromarray(np.round(255*strength*v[:,None]*b[None,:]).astype('uint8'));put(im,am,x+beam-90,500-h/2,ACC)
  z=ease(t,.72,1.85);line(im,[(960-m.width*.5*z,611),(960+m.width*.5*z,611)],ACC+(round(190*z),),3);ss=caption(im,t,676);meta={'title_size':sz,'ink_box':[x,y,m.width,m.height],'rule_y':611,'subtitle_size':ss,'subtitle_y':676,'beam_relative_x':beam}
 elif k=='foldline':
  sz=fitted(title,'serif',172,1390);m=mask(title,'serif',sz);x=960-m.width/2;y=500-m.height/2;half=m.height//2;seam=round(y+half);q=ease(t,.08,1.75);angle=(1-q)*math.pi*.475;scale=math.cos(angle);a=ease(t,0,.36)
  # Two hinged halves of the same shaped text. Horizontal axis at measured ink midpoint.
  for i,(top,bot) in enumerate([(0,half),(half,m.height)]):
   mm=m.crop((0,top,m.width,bot));hh=max(1,round(mm.height*scale));mm=mm.resize((m.width,hh),Image.Resampling.BICUBIC);shade=(.50 if i==0 else -.20)*(1-q);col=tuple(round(c+(255-c)*shade) if shade>=0 else round(c*(1+shade)) for c in INK);put(im,mm,x,seam-hh if i==0 else seam,col,a)
  # Narrow crease only during unfolding; fades to leave clean text.
  crease=ease(t,.05,.35)*(1-ease(t,1.3,1.95));r=m.width/2+34;line(im,[(960-r, seam),(960+r,seam)],ACC+(round(145*crease),),2)
  ss=caption(im,t,664,1080); sw=mask(S['secondary'],'small',ss).width;z=ease(t,1.4,2.1)
  for sign in [-1,1]:line(im,[(960+sign*(sw/2+32),664),(960+sign*(sw/2+32+110*z),664)],ACC+(round(z*255),),2)
  meta={'title_size':sz,'ink_box':[x,y,m.width,m.height],'hinge_y':seam,'halves_scale':scale,'subtitle_size':ss,'subtitle_y':664}
 elif k=='stackmark':
  second=S['second'] if value is None else value
  if not isinstance(second,str) or not second.strip() or '\n' in second:raise ValueError('second line required')
  # Three separate fitted strips, each measured independently. Tabs are attached to the strip backs.
  a=fitted(title,'sans',154,1160);b=fitted(second,'sans',240,1100);c=fitted(S['secondary'],'small',38,1060)
  sizes=[a,b,c];texts=[title,second,S['secondary']];roles=['sans','sans','small'];ys=[379,566,733];pads=[50,62,34];hs=[166,210,76];starts=[.08,.44,1.07];ends=[.92,1.40,1.92];signs=[-1,1,-1];cols=[(245,242,231),(20,44,74),(245,242,231)]; inks=[(24,30,37),(251,248,238),(24,30,37)];meta={'strips':[]}
  # Derive strip sizes from all three shaped lines, then stack without text overlap.
  widths=[mask(texts[i],roles[i],sizes[i]).width+2*pads[i] for i in range(3)]; widths[1]=max(widths[1],.86*widths[0]); widths[2]=max(widths[2],.90*max(widths[0],widths[1])); heights=[max(hs[i],mask(texts[i],roles[i],sizes[i]).height+40) for i in range(3)]; total=sum(heights)+12; top_y=535-total/2; ys=[top_y+heights[0]/2,top_y+heights[0]-4+heights[1]/2,top_y+heights[0]+heights[1]+12+heights[2]/2]
  for i in [1,0,2]:
   m=mask(texts[i],roles[i],sizes[i]);h=heights[i];w=widths[i];q=ease(t,starts[i],ends[i]);cx=960+signs[i]*230*(1-q);cy=ys[i];x=cx-w/2;y=cy-h/2;alpha=ease(t,starts[i],starts[i]+.23)
   actor=Image.new('RGBA',(round(w+148),round(h+40))); d=ImageDraw.Draw(actor);left=74; top=12
   if i<2:
    side=-1 if i==0 else 1;tx=left-60 if side<0 else left+w-2;d.rectangle((round(tx),round(top+h*.32),round(tx+62),round(top+h*.78)),fill=ACC+(255,))
   shadow=Image.new('L',actor.size);ImageDraw.Draw(shadow).rectangle((left+3,top+7,round(left+w+3),round(top+h+7)),fill=115);shadow=shadow.filter(ImageFilter.GaussianBlur(6));actor.alpha_composite(rgba_layer(shadow,(10,20,30)));d=ImageDraw.Draw(actor);d.rectangle((left,top,round(left+w),round(top+h)),fill=cols[i]+(255,));actor.alpha_composite(rgba_layer(m,inks[i]),(round(left+(w-m.width)/2),round(top+(h-m.height)/2)))
   actor.putalpha(actor.getchannel('A').point(lambda a:round(a*alpha)));im.alpha_composite(actor,(round(x-left-ROI[0]),round(y-top-ROI[1])));meta['strips'].append({'actor':i,'text':texts[i],'font_size':sizes[i],'box':[x,y,w,h],'start':starts[i],'end':ends[i]})
 elif k=='orbit':
  sz=fitted(title,'regular',118,1430);m=mask(title,'regular',sz);x=960-m.width/2;y=505-m.height/2;ss=fitted(S['secondary'],'small',39,1200);sm=mask(S['secondary'],'small',ss);r=340;cx=960;cy=520; q=ease(t,.08,1.65); d=ImageDraw.Draw(im)
  # Circle breaks around text band, so no ring crosses the letterforms. Two directed arcs.
  bb=(cx-r-ROI[0],cy-r-ROI[1],cx+r-ROI[0],cy+r-ROI[1]); segments=[(205,335),(25,155)];
  if q>0:
   for aa,bb2 in segments:d.arc(bb,aa,aa+(bb2-aa)*q,fill=ACC+(round(220*ease(t,.08,.32)),),width=3)
   # Node follows exactly the active arc endpoint, then softens into a stationary small point.
   theta=math.radians(205+130*q);nx=cx+r*math.cos(theta);ny=cy+r*math.sin(theta);rr=5+4*(1-q);gm=Image.new('L',(61,61));ImageDraw.Draw(gm).ellipse((25,25,35,35),fill=220);gm=gm.filter(ImageFilter.GaussianBlur(5));put(im,gm,nx-30,ny-30,ACC,1-q*.65);d=ImageDraw.Draw(im);d.ellipse((round(nx-rr-ROI[0]),round(ny-rr-ROI[1]),round(nx+rr-ROI[0]),round(ny+rr-ROI[1])),fill=ACC+(255,))
  else:nx=ny=0
  z=ease(t,.58,1.64);put(im,m,x,y+18*(1-z),INK,z);caption(im,t,618);meta={'title_size':sz,'ink_box':[x,y,m.width,m.height],'radius':r,'center':[cx,cy],'node':[nx,ny],'subtitle_size':ss,'subtitle_y':618,'arc_degrees':segments}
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
