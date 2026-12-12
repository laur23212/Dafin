CFG={'id': '100C_Counterform_v1', 'kind': 'knockout', 'title': 'BEYOND', 'secondary': 'THE FRAME', 'font': 'NotoSansDisplay-CondensedBold.ttf', 'font2': 'NotoSansDisplay-CondensedBold.ttf', 'size': 172, 'size2': 96, 'color': [220, 193, 144], 'accent': [220, 193, 144], 'background': [26, 35, 42], 'entry': 1.52, 'exit': 0.84, 'description': 'A warm, asymmetrical editorial panel expands from a narrow central fold. The title is genuinely cut out of the panel so underlying footage remains visible through the letterforms.', 'font_hashes': {'NotoSansDisplay-CondensedBold.ttf': '1f07421ff2325605e4b2e50fe0735bc74db03595a4bc3acafa2ee89e598510ab'}}
import argparse, os, sys, pathlib, hashlib, subprocess, json, math, unicodedata
import numpy as np
import cv2
cv2.setNumThreads(1)
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ROOT=pathlib.Path(__file__).resolve().parents[1]
W,H=1920,1080; FPS=25
sha=lambda b:hashlib.sha256(b).hexdigest()
def fontfile(name):
    p=pathlib.Path(os.environ.get('DAFIN_FONT_DIR','/usr/share/fonts/truetype/noto'))/name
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
        self.main=textmask(title,CFG['size'],CFG['font'],1420,0)
        self.second=textmask(secondary,CFG['size2'],CFG['font2'],1200,0)
        self.k=CFG['kind'];m=self.main
        if self.k=='wave':
            self.a=np.pad(np.asarray(m),((110,110),(56,56)))
            self.yy,self.xx=np.mgrid[:self.a.shape[0],:self.a.shape[1]].astype('float32')
        elif self.k=='ink':
            self.a=np.pad(np.asarray(m),((2,2),(2,2)))
            solid=(self.a>100).astype('uint8'); dist=cv2.distanceTransform(solid,cv2.DIST_L2,5)
            # Per connected stroke component normalize distance by its maximum.
            n,labels,stats,cent=cv2.connectedComponentsWithStats(solid,8)
            depth=np.zeros_like(dist)
            for i in range(1,n):
                b=labels==i;peak=dist[b].max();depth[b]=dist[b]/max(peak,1.)
            # Propagate timing into antialiased edge pixels, which arrive last.
            yy,xx=np.mgrid[:self.a.shape[0],:self.a.shape[1]].astype('float32')
            self.arrival=np.clip(.14+.69*(1-depth)+.12*xx/max(1,self.a.shape[1]-1)+.035*np.sin(.18*xx+.11*yy)*np.cos(.10*yy),.04,.92)
        else:
            # Two separate shaped masks, left-aligned to each other; real alpha knockout.
            n=self.second;gap=24;padx=92;pady=66
            self.width=max(m.width,n.width)+2*padx; self.height=m.height+n.height+gap+2*pady
            holes=Image.new('L',(self.width,self.height));holes.paste(m,(padx,pady));holes.paste(n,(padx,pady+m.height+gap));self.holes=np.asarray(holes,dtype='float32')/255
            self.yy,self.xx=np.mgrid[:self.height,:self.width].astype('float32')
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0));q=phase(t,0,CFG['entry']);r=phase(t,duration-CFG['exit'],duration-.04);col=CFG['color'];m=self.main
        if t<=0 or r>=1:return im
        if self.k=='wave':
            if q>=1 and r==0:center(im,m,960,540,col,1);return im
            p=q if r==0 else 1-r;env=1-p;h,w=self.a.shape;xx=self.xx;yy=self.yy;u=xx/max(1,w-1)
            # Traveling wave displacement coupled to continuous phase; inverse mapping of entire shaped run.
            dy=env*(62*np.sin(2*math.pi*(u-.8*p)) + 21*np.sin(math.pi*(u+.3*p)))
            dx=env*17*np.sin(2*math.pi*(u-.5*p));a=cv2.remap(self.a,(xx-dx).astype('float32'),(yy-dy).astype('float32'),cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)
            center(im,Image.fromarray(a),960,540,col,phase(t,0,.36)*(1-r))
        elif self.k=='ink':
            if q>=1 and r==0:center(im,m,960,540,col,1);return im
            p=q if r==0 else 1-r; a=self.a.astype('float32')/255
            # Smooth front with narrow transition, continuously following stroke interiors.
            d=p-self.arrival;front=np.clip((d+.065)/.13,0,1);front=front*front*(3-2*front);alpha=a*front*phase(t,0,.2)*(1-r)
            edge=np.exp(-((d-.025)/.07)**2)*.78
            rgb=np.stack([col[i]+(CFG['accent'][i]-col[i])*edge for i in range(3)],axis=-1)
            rgba=np.concatenate([np.rint(rgb).astype('uint8'),np.rint(alpha*255).astype('uint8')[...,None]],axis=-1);rgba[rgba[:,:,3]==0]=0
            actor=Image.fromarray(rgba,'RGBA');im.alpha_composite(actor,(round(960-actor.width/2),round(540-actor.height/2)))
        else:
            p=q if r==0 else 1-r; h,w=self.holes.shape;xx=self.xx;yy=self.yy
            # Panel opens about a vertical hinge; a subtle traveling fold shadow, no baked background.
            # Stable rectangular panel at rest with asymmetric left/right expansion.
            pivot=w*.22; left=pivot*(1-p);right=pivot+(w-pivot)*p
            panel=np.clip(xx-left+.5,0,1)*np.clip(right-xx+.5,0,1)
            # Height expansion gives a physically motivated opening gesture, from 72% to full size.
            inset=h*.14*(1-p);panel*=np.clip(yy-inset+.5,0,1)*np.clip(h-1-inset-yy+.5,0,1)
            alpha=panel*(1-self.holes)*phase(t,0,.20)*(1-r)
            if p==1: shade=np.ones_like(xx)
            else:shade=1-.27*(1-p)*np.exp(-((xx-(right-18))/36)**2)-.12*(1-p)*np.exp(-((xx-pivot)/55)**2)
            rgb=np.stack([np.clip(c*shade,0,255) for c in col],axis=-1)
            rgba=np.concatenate([np.rint(rgb).astype('uint8'),np.rint(alpha*255).astype('uint8')[...,None]],axis=-1);rgba[rgba[:,:,3]==0]=0
            actor=Image.fromarray(rgba,'RGBA');im.alpha_composite(actor,(round(960-w/2),round(540-h/2)))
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
