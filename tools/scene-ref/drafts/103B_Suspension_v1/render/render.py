CFG={'id': '103B_Suspension_v1', 'kind': 'suspension', 'title': 'BEYOND THE EDGE', 'secondary': '', 'font': 'NotoSansDisplay-CondensedBlack.ttf', 'size': 164, 'color': [33, 36, 39], 'accent': [125, 64, 43], 'background': [230, 222, 207], 'entry': 1.64, 'exit': 0.84, 'description': 'Independently shaped word blocks fall with damped rebound, settling to one real baseline.', 'font2': 'NotoSansDisplay-CondensedBlack.ttf', 'size2': 39, 'font_dir': '/usr/share/fonts/truetype/noto', 'font_hashes': {'NotoSansDisplay-CondensedBlack.ttf': '62fd7c1bd61bbb211c6d6b9bd065044043319bdcd318aea93867265da08027b2'}}
import argparse, os, sys, pathlib, hashlib, subprocess, json, math, unicodedata
import numpy as np
import cv2
cv2.setNumThreads(1)
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ROOT=pathlib.Path(__file__).resolve().parents[1]
W,H=1920,1080; FPS=25
sha=lambda b:hashlib.sha256(b).hexdigest()
def fontfile(name):
    p=pathlib.Path(os.environ.get('DAFIN_FONT_DIR', CFG['font_dir']))/name
    if not p.is_file() and 'DAFIN_FONT_DIR' not in os.environ: p=pathlib.Path('/usr/share/fonts/truetype/lato')/name
    if not p.is_file(): raise FileNotFoundError(p)
    if sha(p.read_bytes())!=CFG['font_hashes'][name]:raise ValueError('Font hash mismatch '+name)
    return str(p)
FONTS={k:fontfile(k) for k in set([CFG['font'],CFG['font2']])}
def smooth(x):
    x=max(0.,min(1.,x));return x*x*x*(x*(x*6-15)+10)
def phase(t,a,b):return smooth((t-a)/(b-a))
def mix(a,b,x):return tuple(round(i+(j-i)*x) for i,j in zip(a,b))
def textmask(s,size,name,cap=1500,tracking=0):
    s=unicodedata.normalize('NFC',s)
    if not s:return Image.new('L',(1,1))
    # Full run shaping, except optional tracked uppercase Latin using prefix advances.
    if tracking and (not all(c.isascii() or '\u0100'<=c<='\u024f' for c in s)): tracking=0
    while True:
        f=ImageFont.truetype(FONTS[name],size,layout_engine=ImageFont.Layout.RAQM)
        width=f.getlength(s)+max(0,len(s)-1)*tracking
        if width<=cap or size<=12:break
        size=max(12,int(size*cap/width))
    if width>cap+1:raise ValueError('Text too long')
    b=f.getbbox(s);pad=20
    im=Image.new('L',(math.ceil(width)+2*pad+max(0,-b[0])+20,b[3]-b[1]+2*pad));d=ImageDraw.Draw(im)
    if not tracking:d.text((pad-b[0],pad-b[1]),s,font=f,fill=255)
    else:
        for i,c in enumerate(s):
            x=(f.getlength(s[:i+1])-f.getlength(c) if i else 0)+i*tracking
            d.text((pad+x-b[0],pad-b[1]),c,font=f,fill=255)
    return im.crop(im.getbbox()) if im.getbbox() else Image.new('L',(1,1))
def place(im,m,x,y,color,opacity=1):
    if opacity<=0:return
    a=np.rint(np.asarray(m,dtype=np.float32)*min(1.,opacity)).astype('uint8')
    actor=Image.new('RGBA',m.size,tuple(color)+(0,));actor.putalpha(Image.fromarray(a));im.alpha_composite(actor,(round(x),round(y)))
def center(im,m,x,y,col,op=1):place(im,m,x-m.width/2,y-m.height/2,col,op)
def shift(a,x,y):return cv2.warpAffine(a,np.float32([[1,0,x],[0,1,y]]),(a.shape[1],a.shape[0]),flags=cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)


class Scene:
    def __init__(self,title,secondary):
        self.k=CFG['kind']; self.title=unicodedata.normalize('NFC',title);self.second=unicodedata.normalize('NFC',secondary)
        self.main=textmask(self.title,CFG['size'],CFG['font'],1440)
        self.sub=textmask(self.second,CFG['size2'],CFG['font2'],1350)
        if self.k=='suspension':
            # Shape each full word, preserving internal kerning. Use shared baseline and fitted total advance.
            self.words=self.title.split() or ['']; self.fs=CFG['size']
            while True:
                f=ImageFont.truetype(FONTS[CFG['font']],self.fs,layout_engine=ImageFont.Layout.RAQM)
                self.adv=[f.getlength(w) for w in self.words];self.gap=f.getlength(' ')*1.15
                total=sum(self.adv)+self.gap*(len(self.words)-1)
                if total<=1440 or self.fs<=12:break
                self.fs=max(12,int(self.fs*1420/total))
            self.parts=[]; x=960-total/2
            for word,adv in zip(self.words,self.adv):
                b=f.getbbox(word,anchor='ls'); pad=6
                a=Image.new('L',(max(1,b[2]-b[0]+2*pad),max(1,b[3]-b[1]+2*pad)))
                ImageDraw.Draw(a).text((pad-b[0],pad-b[1]),word,font=f,anchor='ls',fill=255)
                self.parts.append((a,x+b[0]-pad,570+b[1]-pad)); x+=adv+self.gap
        if self.k=='tessera':
            a=self.main; self.tiles=[]
            for j in range(3):
                for i in range(7):
                    x0=round(i*a.width/7); x1=round((i+1)*a.width/7);y0=round(j*a.height/3);y1=round((j+1)*a.height/3)
                    if x1<=x0 or y1<=y0:continue
                    m=a.crop((x0,y0,x1,y1))
                    if not m.getbbox():continue
                    # tiles are disjoint regions of one fully shaped text mask, not individual glyph guesses.
                    self.tiles.append((m,x0,y0,i,j))
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0)); e=CFG['entry']; ex=CFG['exit']; r=phase(t,duration-ex,duration-.04)
        if t<=0 or r>=1:return im
        m=self.main; col=CFG['color']; accent=CFG['accent']; x=960-m.width/2; y=540-m.height/2
        # All poses explicitly constant after entrance, before exit.
        if self.k=='iris':
            q=phase(t,0.06,e); p=q if r==0 else 1-r
            if p>=1:
                center(im,m,960,540,col)
            elif p>0:
                # Rotating eight-sided aperture defined in text-local coordinates. Circumradius
                # sufficient for the entire glyph rectangle (with octagon inradius correction).
                h,w=m.height,m.width; rad=math.hypot(w/2,h/2)/math.cos(math.pi/8)+12
                R=rad*p; theta=math.pi/8 + .46*(1-p)
                poly=[(w/2+R*math.cos(theta+j*math.pi/4),h/2+R*math.sin(theta+j*math.pi/4)) for j in range(8)]
                gate=Image.new('L',m.size);ImageDraw.Draw(gate).polygon(poly,fill=255)
                # One-pixel soft edge only; retain genuine zero alpha outside the aperture.
                gate=gate.filter(ImageFilter.GaussianBlur(.65)); a=np.asarray(m,dtype=np.float32)*np.asarray(gate,dtype=np.float32)/255
                # A warm, thin moving edge confined to the actual letters (no full-screen flash).
                g=np.asarray(gate); er=cv2.erode(g,np.ones((3,3),np.uint8));rim=np.maximum(g.astype(np.int16)-er.astype(np.int16),0)/255.
                place(im,Image.fromarray(np.rint(a).astype('uint8')),x,y,col,phase(t,0,.18)*(1-r))
                place(im,Image.fromarray(np.rint(np.asarray(m)*rim).astype('uint8')),x,y,accent,.85*(1-r))
        elif self.k=='suspension':
            for i,(a,px,py) in enumerate(self.parts):
                # normalized entry for arbitrarily many words: fixed total entrance budget.
                delay=.08+.30*i/max(1,len(self.parts)-1); z=max(0.,min(1.,(t-delay)/(e-delay)))
                if z<=0:continue
                # Damped, single overshoot, multiplied by a smooth finite support envelope.
                # From y=-168 to shared baseline, with a small downward rebound.
                f=(1-z)**3;dy=-168*f*math.cos(1.42*math.pi*z)
                ang=5.5*((-1)**i)*f*math.cos(math.pi*z)
                if r>0:dy=48*r;ang=0
                rot=a.rotate(ang,resample=Image.Resampling.BICUBIC,expand=True) if abs(ang)>1e-8 else a
                place(im,rot,px+(a.width-rot.width)/2,py+(a.height-rot.height)/2+dy,col,phase(z,0,.25)*(1-r))
        elif self.k=='tessera':
            if t>=e and r==0:
                center(im,m,960,540,col)
            else:
                for a,dx,dy,i,j in self.tiles:
                    delay=.06+.44*(abs(i-3)/3*.70+abs(j-1)*.30)
                    z=phase(t,delay,e-.04); p=z if r==0 else 1-r
                    # Each tile follows a radial approach with a row-dependent vertical offset.
                    ox=(i-3)*34*(1-p);oy=(j-1)*90*(1-p)+(1 if i%2 else -1)*22*(1-p)
                    color=mix(accent,col,p)
                    place(im,a,x+dx+ox,y+dy+oy,color,phase(z,0,.32)*(1-r))
        if self.second:
            op=phase(t,e-.42,e)*(1-r);center(im,self.sub,960,665,col,op)
        return im
def run(args):
    scene=Scene(args.title if args.title is not None else CFG['title'],args.secondary if args.secondary is not None else CFG['secondary']);out=ROOT/'output';out.mkdir(exist_ok=True)
    def composite(a):
        bg=Image.new('RGBA',(W,H),tuple(CFG['background'])+(255,));bg.alpha_composite(a);return bg.convert('RGB')
    if args.still:composite(scene.render(3,6)).save(out/'still.png');return
    if args.tests:
        results=[]
        for title,second in [('Ă Â Î Ș Ț','Și țară'),('A different title','A new emphasis.'),('A longer documentary title','Another line of text.')]:
            sc=Scene(title,second);im=sc.render(3,6);b=im.getbbox();assert b and b[0]>=50 and b[1]>=50 and b[2]<=W-50 and b[3]<=H-50,(title,b);results.append({'title':title,'secondary':second,'bbox':b})
            assert im.tobytes()!=scene.render(3,6).tobytes()
            if title.startswith('Ă'):composite(im).save(out/'romanian_test.png')
        for dur in [4.5,6,9]:
            n=round(dur*FPS);d=n/FPS;assert scene.render(0,d).getbbox() is None and scene.render((n-1)/FPS,d).getbbox() is None;mid=(CFG['entry']+d-CFG['exit'])/2;assert scene.render(mid,d).tobytes()==scene.render(mid+.04,d).tobytes();results.append({'duration':d,'endpoints_transparent':True,'hold_identical':True})
        (out/'parameter_tests.json').write_text(json.dumps(results,indent=2));return
    n=round(args.duration*FPS);duration=n/FPS
    if duration<CFG['entry']+CFG['exit']+.2:raise ValueError('Insufficient duration')
    common=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-s',f'{W}x{H}','-r',str(FPS)]
    c1=common+['-pix_fmt','rgb24','-i','-','-an','-c:v','libx264','-threads','2','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'preview.mp4')]
    c2=common+['-pix_fmt','rgba','-i','-','-an','-c:v','ffv1','-threads','2','-level','3','-pix_fmt','bgra',str(out/'alpha.mkv')]
    (out/'encode_commands.json').write_text(json.dumps([c1,c2],indent=2));p1=subprocess.Popen(c1,stdin=subprocess.PIPE);p2=subprocess.Popen(c2,stdin=subprocess.PIPE) if not args.preview_only else None
    hashes=[];cached=None
    for i in range(n):
        t=i/FPS;hold=CFG['entry']<=t<=duration-CFG['exit']
        if True:
            a=scene.render(t,duration);raw=a.tobytes();rgb=composite(a).tobytes()
            if hold:cached=(raw,rgb)
        else:raw,rgb=cached
        p1.stdin.write(rgb)
        if p2:p2.stdin.write(raw)
        hashes.append(sha(raw))
    for p in (p1,p2):
        if p:p.stdin.close();assert p.wait()==0
    (out/'source_frames.json').write_text(json.dumps(hashes))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--title');p.add_argument('--secondary');p.add_argument('--duration',type=float,default=6);p.add_argument('--still',action='store_true');p.add_argument('--tests',action='store_true');p.add_argument('--preview-only',action='store_true');run(p.parse_args())
