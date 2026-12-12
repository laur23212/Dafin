CFG={'id': '101C_Hinge_Sequence_v1', 'kind': 'hinge', 'title': 'THE OTHER SIDE', 'secondary': '', 'font': 'NotoSerifDisplay-Medium.ttf', 'font2': 'NotoSerifDisplay-Medium.ttf', 'size': 138, 'size2': 48, 'color': [240, 228, 209], 'accent': [192, 160, 119], 'background': [30, 25, 25], 'entry': 1.68, 'exit': 0.92, 'description': 'Independently projected glyphs rotate about vertical centers with a staggered sequence and stable baseline.', 'font_hashes': {'NotoSerifDisplay-Medium.ttf': 'ae125c4ab952dd4e9c70beb9b4b7a268ed541b4d5f609935c00ace16e7409d19'}}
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
        self.k=CFG['kind']; self.main=textmask(title,CFG['size'],CFG['font'],1420,0)
        self.title=unicodedata.normalize('NFC',title); m=self.main
        if self.k=='light':
            self.a=np.pad(np.asarray(m),4).astype('float32')/255
            d=cv2.distanceTransform((self.a>.5).astype('uint8'),cv2.DIST_L2,5)
            z=np.minimum(d,3.8); z=cv2.GaussianBlur(z,(0,0),.9)
            dx=cv2.Sobel(z,cv2.CV_32F,1,0,ksize=3)/8;dy=cv2.Sobel(z,cv2.CV_32F,0,1,ksize=3)/8
            inv=1/np.sqrt(1+dx*dx+dy*dy);self.nx=-dx*inv;self.ny=-dy*inv;self.nz=inv
            self.xx=np.linspace(0,1,self.a.shape[1],dtype='float32')[None,:]
        elif self.k=='echo':
            a=np.pad(np.asarray(m),3); self.outline=Image.fromarray(cv2.subtract(cv2.dilate(a,cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(5,5))),a))
        else:
            # Latin glyph pivots: advance placement with pair kerning via prefix advances.
            # Do not silently break complex scripts: fall back to shaped run pivot.
            s=self.title;size=CFG['size']; f=ImageFont.truetype(FONTS[CFG['font']],size,layout_engine=ImageFont.Layout.RAQM)
            while f.getlength(s)>1400 and size>12:
                size=max(12,int(size*1400/f.getlength(s)));f=ImageFont.truetype(FONTS[CFG['font']],size,layout_engine=ImageFont.Layout.RAQM)
            if any(not (c.isascii() or '\u0100'<=c<='\u024f') for c in s):s=self.title;self.glyphs=[(m,960-m.width/2,540-m.height/2)];return
            bbox=f.getbbox(s);left=960-(bbox[2]-bbox[0])/2-bbox[0];top=540-(bbox[3]-bbox[1])/2-bbox[1];self.glyphs=[]
            for i,c in enumerate(s):
                b=f.getbbox(c);g=Image.new('L',(max(1,b[2]-b[0]+4),max(1,b[3]-b[1]+4)));ImageDraw.Draw(g).text((2-b[0],2-b[1]),c,font=f,fill=255)
                if not g.getbbox():continue
                x=left+f.getlength(s[:i+1])-f.getlength(c)+b[0]-2;y=top+b[1]-2;self.glyphs.append((g,x,y))
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0));q=phase(t,0,CFG['entry']);r=phase(t,duration-CFG['exit'],duration-.04);p=q if r==0 else 1-r;m=self.main;col=CFG['color']
        if t<=0 or r>=1:return im
        if self.k=='light':
            # Relief normals from capped glyph interior distance; moving directional light and spatial falloff.
            angle=-.8+1.6*p;Lx=.68*math.cos(angle);Ly=-.68*math.sin(angle)-.35;Lz=.76;norm=math.sqrt(Lx*Lx+Ly*Ly+Lz*Lz)
            lam=np.maximum(0,(self.nx*Lx+self.ny*Ly+self.nz*Lz)/norm)
            # Sweep across the metal, converging to steady warm studio light.
            spot=np.exp(-((self.xx-(-.25+1.5*p))/.21)**2);gain=.56+.47*lam+.38*spot*(1-p)
            if p==1:gain=.57+.48*lam
            alpha=self.a*phase(t,0,.4)*(1-r)
            rgb=np.stack([np.clip(c*gain,0,255) for c in col],axis=-1)
            a=np.concatenate([np.rint(rgb).astype('uint8'),np.rint(alpha*255).astype('uint8')[...,None]],axis=-1);a[a[:,:,3]==0]=0
            actor=Image.fromarray(a,'RGBA');im.alpha_composite(actor,(round(960-actor.width/2),round(540-actor.height/2)))
        elif self.k=='echo':
            # Three paired contour impressions converge to central shaped title. No blur / full-screen effects.
            for j in (3,2,1):
                travel=(1-p)**1.15;opacity=.30*phase(t,0,.18)*(1-p)*(1-r)*(1-.13*j)
                for sign in (-1,1):center(im,self.outline,960+sign*j*58*travel,540+sign*j*34*travel,CFG['accent'],opacity)
            center(im,m,960,540,col,phase(p,.18,.85)*(1-r))
        else:
            count=max(1,len(self.glyphs)); exitprogress=r
            if q>=1 and r==0:
                # Use same per-glyph layout as last moving frame; no final shaping switch.
                for g,x,y in self.glyphs:place(im,g,x,y,col,1)
                return im
            for i,(g,x,y) in enumerate(self.glyphs):
                u=i/max(1,count-1); local=phase(t,.08+.55*u,1.08+.55*u) if r==0 else 1-phase(t,duration-CFG['exit']+.18*(1-u),duration-.04)
                angle=(1-local)*math.pi*.48; w,h=g.size; cx=w/2;cy=h/2
                # Pinhole projection of glyph rotating about its own vertical center, with 900px focal length.
                src=np.float32([[0,0],[w-1,0],[w-1,h-1],[0,h-1]]);dst=[]
                for xx,yy in src:
                    dx=xx-cx;z=dx*math.sin(angle);s=900/(900+z);dst.append([cx+dx*math.cos(angle)*s,cy+(yy-cy)*s])
                if local>=1:a=np.asarray(g)
                else:
                    M=cv2.getPerspectiveTransform(src,np.float32(dst));a=cv2.warpPerspective(np.asarray(g),M,(w,h),flags=cv2.INTER_LINEAR)
                c=tuple(round(v*(.68+.32*local)) for v in col);place(im,Image.fromarray(a),x,y,c,min(1,local*2.7)*(1-r))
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
