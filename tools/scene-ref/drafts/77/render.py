#!/usr/bin/env python3
"""Independent original title renderer; no original clip imagery, audio or font binaries."""
import argparse,json,math,hashlib,subprocess,pathlib
import numpy as np
from PIL import Image,ImageDraw,ImageFont,ImageColor
import regex
ROOT=pathlib.Path(__file__).resolve().parents[1]
W,H=1920,1080; S=2; PW,PH=650,340
FONTS={'regular':'Inter-Regular.otf','medium':'Inter-Medium.otf'}
def sha(p):return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
def clamp(x):return max(0,min(1,x))
def smooth(x):x=clamp(x);return x*x*(3-2*x)
def rgb(c):return ImageColor.getrgb(c)
def validate(c):
 for k in ('song','artist'):
  if not isinstance(c[k],str) or not c[k].strip() or '\n' in c[k] or '\r' in c[k] or len(c[k])>512:raise ValueError(k)
 for k in ('duration','start_offset','marquee_speed','marquee_delay','marquee_gap','scale','rail_opacity','clip_seconds','fade_in','fade_out'):
  if isinstance(c[k],bool) or not isinstance(c[k],(int,float)) or not math.isfinite(c[k]):raise ValueError(k)
 if not 0<c['duration']<=86400 or not 0<=c['start_offset']<=c['duration']:raise ValueError('track time')
 if not 0<=c['marquee_speed']<=500 or c['marquee_delay']<0 or not 0<=c['marquee_gap']<=500:raise ValueError('marquee')
 if not .25<=c['scale']<=2 or not 0<=c['rail_opacity']<=1:raise ValueError('scale/opacity')
 if c['fps'] not in (25,30,60) or not 1<=c['clip_seconds']<=300 or abs(c['clip_seconds']*c['fps']-round(c['clip_seconds']*c['fps']))>1e-8:raise ValueError('frame rate or duration')
 if c['fade_in']<0 or c['fade_out']<0 or c['fade_in']+c['fade_out']>=c['clip_seconds']:raise ValueError('fade duration')
 for k in ('playing','favorite','show_menu','show_times','show_controls'):
  if type(c[k]) is not bool:raise ValueError(k)
 for k in ('text_color','artist_color','progress_color','rail_color'):
  if len(rgb(c[k]))!=3:raise ValueError(k)
 x,y=c['position'];w,h=round(PW*c['scale']),round(PH*c['scale'])
 if not all(type(v) is int for v in (x,y)) or x<0 or y<0 or x+w>W or y+h>H:raise ValueError('position')
 return c
def playback(c,t):
 elapsed=min(c['duration'],c['start_offset']+max(0,t)*int(c['playing']));return elapsed,elapsed/c['duration'],c['playing'] and elapsed<c['duration']
def timecode(t):
 n=int(max(0,t));return f'{n//3600}:{n//60%60:02}:{n%60:02}' if n>=3600 else f'{n//60}:{n%60:02}'
def star(cx,cy,r):return [(cx+math.sin(i*math.pi/5)*r*(1 if i%2==0 else .44),cy-math.cos(i*math.pi/5)*r*(1 if i%2==0 else .44)) for i in range(10)]
def make_plate():
 y,x=np.ogrid[0:H,0:W];a=np.exp(-((x-1440)/950)**2-((y-450)/670)**2);b=np.exp(-((x-310)/900)**2-((y-700)/820)**2)
 return Image.fromarray(np.stack([20+31*a+5*b,30+23*a+8*b,35+13*a+10*b],2).astype('uint8'),'RGB')
class Renderer:
 def __init__(self,c,fontdir):
  self.c=validate(c);self.fontdir=pathlib.Path(fontdir)
  self.f={name:ImageFont.truetype(str(self.fontdir/FONTS[face]),size*S) for name,face,size in [('song','medium',36),('artist','regular',30),('time','regular',20)]}
  self.text=rgb(c['text_color']);self.artist=rgb(c['artist_color']);self.fill=rgb(c['progress_color']);self.rail=rgb(c['rail_color']);self.size=(round(PW*c['scale']),round(PH*c['scale']));self.window=484 if c['show_menu'] else 544
  f=self.f['song'];b=f.getbbox(c['song'],anchor='lt');self.text_w=math.ceil(max(f.getlength(c['song']),b[2])-min(0,b[0]))+4*S
  self.strip=Image.new('RGBA',(self.text_w,54*S));ImageDraw.Draw(self.strip).text((2*S-min(0,b[0]),2*S),c['song'],font=f,fill=self.text+(255,),anchor='lt');self.overflow=self.text_w>self.window*S
  a=c['artist'];clusters=regex.findall(r'\X',a)
  while self.f['artist'].getlength(a)>self.window*S and clusters:clusters.pop();a=''.join(clusters)+'…'
  self.artist_text=a
 def marquee(self,t):
  c=self.c;im=Image.new('RGBA',(self.window*S,54*S));off=0
  if self.overflow:
   period=self.text_w+round(c['marquee_gap']*S);off=round(max(0,t-c['marquee_delay'])*c['marquee_speed']*S)%period
   im.alpha_composite(self.strip,(-off,0));im.alpha_composite(self.strip,(period-off,0));a=np.asarray(im.getchannel('A')).copy();ramp=np.linspace(0,1,16*S)
   if off>0:a[:,:len(ramp)]=(a[:,:len(ramp)]*ramp).astype('uint8')
   a[:,-len(ramp):]=(a[:,-len(ramp):]*ramp[::-1]).astype('uint8');im.putalpha(Image.fromarray(a))
  else:im.alpha_composite(self.strip,(0,0))
  return im,off
 def panel(self,t,opacity=True):
  c=self.c;im=Image.new('RGBA',(PW*S,PH*S));d=ImageDraw.Draw(im);pt=lambda p:tuple(round(a*S) for a in p)
  def poly(p,fill):d.polygon([pt(x) for x in p],fill=fill)
  white=self.text+(255,);title,_=self.marquee(t);im.alpha_composite(title,pt((12,8)));d.text(pt((14,64)),self.artist_text,font=self.f['artist'],fill=self.artist+(235,),anchor='lt')
  st=star(548 if c['show_menu'] else 610,30,16)
  if c['favorite']:poly(st,white)
  else:d.line([pt(x) for x in st+[st[0]]],fill=white,width=round(2.6*S),joint='curve')
  if c['show_menu']:
   for x in (600,612,624):d.ellipse(pt((x-2.7,27.3,x+2.7,32.7)),fill=white)
  elapsed,frac,playing=playback(c,t);x,y,bw,bh=14,136,622,7
  d.rounded_rectangle(pt((x,y,x+bw,y+bh)),radius=round(bh*S/2),fill=self.rail+(round(255*c['rail_opacity']),))
  if frac>0:
   mask=Image.new('L',(round(bw*S)+1,round(bh*S)+1));ImageDraw.Draw(mask).rounded_rectangle((0,0,round(bw*S),round(bh*S)),radius=round(bh*S/2),fill=255)
   n=min(mask.width,round(bw*S*frac));mask.paste(0,(n,0,mask.width,mask.height));fg=Image.new('RGBA',mask.size,self.fill+(255,));fg.putalpha(mask);im.alpha_composite(fg,pt((x,y)))
  if c['show_times']:
   d.text(pt((14,157)),timecode(elapsed),font=self.f['time'],fill=self.artist+(255,),anchor='lt');d.text(pt((636,157)),timecode(c['duration']),font=self.f['time'],fill=self.artist+(255,),anchor='rt')
  if c['show_controls']:
   cy=247
   for cx,direction in [(119,-1),(531,1)]:
    for shift in (-15,15):
     cc=cx+shift;poly([(cc+direction*15,cy),(cc-direction*13,cy-20),(cc-direction*13,cy+20)],white)
   if playing:
    for cx in (310,340):d.rounded_rectangle(pt((cx-9,cy-30,cx+9,cy+30)),radius=4*S,fill=white)
   else:poly([(307,cy-30),(307,cy+30),(355,cy)],white)
  im=im.resize(self.size,Image.Resampling.LANCZOS)
  if opacity:
   end=c['clip_seconds']-1/c['fps'];a=min(smooth(t/c['fade_in']) if c['fade_in'] else 1,smooth((end-t)/c['fade_out']) if c['fade_out'] else 1)
   if a<1:im.putalpha(im.getchannel('A').point(lambda k:round(k*a)))
  return im
 def frame(self,t):
  im=Image.new('RGBA',(W,H));im.alpha_composite(self.panel(t),tuple(self.c['position']));return im
 def geometry(self):return {'panel_px':[PW,PH],'position':self.c['position'],'scale':self.c['scale'],'song_viewport_width_px':self.window,'song_ink_advance_width_px':self.text_w/S,'overflow':self.overflow,'artist_display':self.artist_text,'rail':[14,136,622,7],'control_centers':[[119,247],[325,247],[531,247]],'font_sizes':[36,30,20],'marquee_period_px':self.text_w/S+self.c['marquee_gap']}
def render(c,out,fontdir):
 r=Renderer(c,fontdir);out=pathlib.Path(out);out.mkdir(parents=True,exist_ok=True);plate=make_plate();plate.save(out/'clean_plate.png');rgba=plate.convert('RGBA');fps=c['fps'];n=round(c['clip_seconds']*fps)
 common=['ffmpeg','-hide_banner','-loglevel','error','-y','-threads','2','-f','rawvideo','-video_size',f'{W}x{H}','-framerate',str(fps)]
 p_cmd=common+['-pixel_format','rgb24','-i','-','-an','-c:v','libx264','-threads','2','-preset','veryfast','-crf','16','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'preview.mp4')]
 a_cmd=common+['-pixel_format','rgba','-i','-','-an','-c:v','ffv1','-level','3','-threads','2','-pix_fmt','bgra',str(out/'alpha.mkv')]
 p=subprocess.Popen(p_cmd,stdin=subprocess.PIPE);a=subprocess.Popen(a_cmd,stdin=subprocess.PIPE);hashes=[]
 try:
  for i in range(n):
   fr=r.frame(i/fps);raw=fr.tobytes();hashes.append(hashlib.sha256(raw).hexdigest());a.stdin.write(raw);p.stdin.write(Image.alpha_composite(rgba,fr).convert('RGB').tobytes())
 finally:
  for q in (p,a):q.stdin.close()
  for q in (p,a):
   if q.wait()!=0:raise RuntimeError('encode failed')
 (out/'source_rgba_sha256.txt').write_text('\n'.join(hashes)+'\n');(out/'geometry.json').write_text(json.dumps(r.geometry(),indent=2));(out/'encode_commands.json').write_text(json.dumps([p_cmd,a_cmd],indent=2));
 still=r.frame(3.0);Image.alpha_composite(rgba,still).save(out/'hold.png')
 for col,name in [('#121819','on_dark'),('#D9D4C8','on_light')]:Image.alpha_composite(Image.new('RGBA',(W,H),col),still).save(out/(name+'.png'))
 ro=dict(c,song='Călătorie — Ă Â Î Ș Ț',artist='Ștefan și Ancuța',show_times=True);Image.alpha_composite(rgba,Renderer(ro,fontdir).frame(.5)).save(out/'romanian.png');print('Rendered',n,'frames',sha(out/'preview.mp4'),flush=True)
if __name__=='__main__':
 ap=argparse.ArgumentParser();ap.add_argument('--settings',type=pathlib.Path,default=ROOT/'inputs/settings.json');ap.add_argument('--out',type=pathlib.Path,default=ROOT/'output');ap.add_argument('--font-dir',default='/usr/share/fonts/opentype/inter');args=ap.parse_args();render(json.loads(args.settings.read_text()),args.out,args.font_dir)
