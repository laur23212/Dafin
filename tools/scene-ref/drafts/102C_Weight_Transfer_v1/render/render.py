CFG={'id': '102C_Weight_Transfer_v1', 'kind': 'weight', 'title': 'STILL', 'secondary': 'MOVING', 'font': 'Cantarell-VF.otf', 'font2': 'Cantarell-VF.otf', 'font_dir': '/usr/share/fonts/opentype/cantarell', 'size': 172, 'size2': 172, 'color': [231, 228, 217], 'accent': [238, 186, 118], 'background': [25, 30, 35], 'entry': 1.68, 'exit': 0.92, 'description': 'Variable font weight transfer across two separately editable words, aligned to a common baseline.', 'font_hashes': {'Cantarell-VF.otf': '2b77edbd4fef6bb2683dd25dba4c7ba285ad07d6566291623a4225af789a3aaf'}}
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

def varmask(s,size,weight):
    f=ImageFont.truetype(FONTS[CFG['font']],size,layout_engine=ImageFont.Layout.RAQM)
    f.set_variation_by_axes([round(weight)])
    b=f.getbbox(s,anchor='ls'); pad=4
    m=Image.new('L',(max(1,b[2]-b[0]+pad*2),max(1,b[3]-b[1]+pad*2)));ImageDraw.Draw(m).text((pad-b[0],pad-b[1]),s,anchor='ls',font=f,fill=255)
    return m,b[1]-pad
class Scene:
    def __init__(self,title,secondary):
        self.k=CFG['kind'];self.title=unicodedata.normalize('NFC',title);self.second=unicodedata.normalize('NFC',secondary)
        self.main=textmask(self.title,CFG['size'],CFG['font'],1380)
        self.sub=textmask(self.second,CFG['size2'],CFG['font2'],1380)
        if self.k=='weight':
            # Allocate enough width for both words at maximum actual font weight.
            self.size=CFG['size']
            while True:
                a,_=varmask(self.title,self.size,800);b,_=varmask(self.second,self.size,800)
                if a.width+b.width+72<=1500 and max(a.width,b.width)<=820:break
                self.size=max(12,int(self.size*min(1450/(a.width+b.width+72),800/max(a.width,b.width))))
                if self.size<=12:break
            la,_=varmask(self.title,self.size,360);lb,_=varmask(self.second,self.size,800);self.sep=960+(la.width-lb.width)/2
        if self.k=='redact':
            self.left=230;self.y1=390;self.y2=self.y1+self.main.height+26
            if self.y2+self.sub.height>880:self.y2=880-self.sub.height
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0));q=phase(t,0,CFG['entry']);r=phase(t,duration-CFG['exit'],duration-.04)
        if t<=0 or r>=1:return im
        col=CFG['color'];m=self.main;p=q if r==0 else 1-r
        if self.k=='shadow':
            # Directional ground-plane projection: glyph bottom touches baseline, top projects downwards.
            x=round(960-m.width/2);base=545; y=base-m.height
            a=np.asarray(m); sx=-1.60+1.02*p;sy=.84-.44*p
            # affine projected ground shadow, preserve enough padding for entire projected bounds.
            pad=math.ceil(1.7*m.height+24);h=math.ceil(m.height*.9+48);w=m.width+pad*2
            M=np.float32([[1,-sx,pad+sx*(m.height-1)],[0,-sy,12+sy*(m.height-1)]])
            sh=cv2.warpAffine(a,M,(w,h),flags=cv2.INTER_LINEAR);sh=cv2.GaussianBlur(sh,(0,0),1.2+3.1*(1-p))
            fade=phase(t,0,.42)*(1-r)
            place(im,Image.fromarray(sh),x-pad,base-12,CFG['accent'],.30*fade)
            place(im,m,x,y,col,fade)
        elif self.k=='redact':
            # Paired solid redaction bars: reveal words/lines using the identical moving bar boundary.
            # Bars are independent actors; no accidental text underneath opaque overlay.
            d=ImageDraw.Draw(im)
            for i,(mask,y) in enumerate([(self.main,self.y1),(self.sub,self.y2)]):
                if not mask.getbbox():continue
                start=.08+.21*i;travel=phase(t,start+.23,start+1.03);arrive=phase(t,start,start+.24)
                if r>0:travel=1-phase(t,duration-CFG['exit']+.08*i,duration-.04);arrive=1-r
                ww=mask.width+24;hh=mask.height+16;x=self.left
                edge=round(ww*travel); visible=max(0,min(mask.width,edge-12))
                if visible>0:place(im,mask.crop((0,0,visible,mask.height)),x+12,y,col,1-r)
                if edge<ww and arrive>0:
                    # Rectangle occupies unrevealed right side, height scaled from its center.
                    cy=y+mask.height/2;bh=hh*arrive/2
                    if bh>=.5:d.rectangle((x+edge,round(cy-bh),x+ww-1,round(cy+bh)),fill=tuple(CFG['accent'])+(round(255*arrive*(1-r)),))
        else:
            # Real variable font axis interpolation; no synthetic stroke or geometric scale.
            aweight=760-400*p;bweight=280+520*p
            a,ay=varmask(self.title,self.size,aweight);b,by=varmask(self.second,self.size,bweight)
            gap=64;sep=self.sep; baseline=575
            opacity=phase(t,0,.36)*(1-r)
            place(im,a,sep-gap/2-a.width,baseline+ay,CFG['color'],opacity)
            place(im,b,sep+gap/2,baseline+by,mix(CFG['color'],CFG['accent'],p),opacity)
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
        if not hold or cached is None:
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
