CFG={'id': '99B_Focal_Planes_v1', 'kind': 'focus', 'title': 'Beyond the', 'secondary': 'known world', 'font': 'NotoSerifDisplay-Regular.ttf', 'font2': 'NotoSerifDisplay-Italic.ttf', 'size': 128, 'size2': 154, 'tracking': 0, 'color': [236, 229, 212], 'accent': [204, 181, 137], 'background': [26, 23, 22], 'entry': 1.84, 'exit': 0.92, 'description': 'Two independently editable serif text planes approach focus at different times, with optical blur and scale coupled to virtual depth.', 'font_hashes': {'NotoSerifDisplay-Italic.ttf': '96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0', 'NotoSerifDisplay-Regular.ttf': 'bcdc596729c24044e28c54815ecbe6004f83b10169a49a51160b22f59116249f'}}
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
        self.main=textmask(title,CFG['size'],CFG['font'],1360,0)
        self.second=textmask(secondary,CFG['size2'],CFG['font2'],1360,0)
        self.k=CFG['kind']
        if self.k=='prism':
            self.a=np.pad(np.asarray(self.main),((32,32),(64,64)))
            self.yy,self.xx=np.mgrid[:self.a.shape[0],:self.a.shape[1]].astype('float32')
        if self.k=='focus':
            self.layers=[self.main,self.second]
        if self.k=='ribbon':
            m,n=self.main,self.second; gap=18
            self.width=max(m.width,n.width)+144;self.height=m.height+n.height+gap+48
            self.ink=Image.new('L',(self.width,self.height)); self.ink.paste(m,(72,24)); self.ink.paste(n,(72,24+m.height+gap));self.a=np.asarray(self.ink)
            self.yy,self.xx=np.ogrid[:self.height,:self.width];self.xx=self.xx.astype('float32');self.yy=self.yy.astype('float32')
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0));q=phase(t,0,CFG['entry']);out=phase(t,duration-CFG['exit'],duration-.04);col=CFG['color'];accent=CFG['accent'];m=self.main;k=self.k
        if k=='prism':
            op=phase(t,0,.32)*(1-out)
            if op<=0:return im
            if t>=CFG['entry'] and out==0:center(im,m,960,540,col,1);return im
            # Localized optical displacement in an animated prism window. Channel alpha masks are sampled separately.
            a=self.a; yy,xx=self.yy,self.xx; width=a.shape[1];h=a.shape[0]
            sweep=phase(t,.08,CFG['entry']); cx=-260+sweep*(width+520)
            if out>0:cx=width+260-out*(width+520)
            u=(xx-cx+.22*(yy-h/2))/102.
            envelope=np.exp(-u*u*.5).astype('float32');strength=(1 if out==0 else .7)
            base=23*strength*envelope*np.tanh(u*1.6); vertical=5*strength*envelope*np.sin(yy/h*math.pi*2)
            chans=[]
            for dispersion in [-9.,0.,9.]:
                chans.append(cv2.remap(a,(xx-base-dispersion*strength*envelope).astype('float32'),(yy-vertical).astype('float32'),cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT).astype('float32')/255.)
            alpha=np.maximum.reduce(chans); # straight alpha from premultiplied channel coverage
            rgb=np.stack([np.clip(chans[i]*col[i]/np.maximum(alpha,1e-6),0,255) for i in range(3)],axis=-1)
            # Cool brightening inside the refracted glyphs; no full-frame light layer.
            rgb=np.clip(rgb+(12*envelope)[...,None],0,255)
            rgba=np.concatenate([np.rint(rgb).astype('uint8'),np.rint(alpha*op*255).astype('uint8')[...,None]],axis=-1);rgba[rgba[:,:,3]==0]=0
            actor=Image.fromarray(rgba,'RGBA');im.alpha_composite(actor,(round(960-actor.width/2),round(540-actor.height/2)))
        elif k=='focus':
            # Two depth planes: first line crosses focus earlier, second follows. Positive virtual z means further away.
            m,n=self.layers; gap=34; height=m.height+n.height+gap; y0=540-height/2
            for j,(mask,cy,delay,z0,c) in enumerate([(m,y0+m.height/2,.02,0.36,col),(n,y0+m.height+gap+n.height/2,.40,-.24,accent)]):
                a=phase(t,delay,CFG['entry']-(.28 if j==0 else 0)); fade=phase(t,delay,delay+.48)*(1-out);z=z0*(1-a)+(.20 if j==0 else -.26)*out
                if fade<=0:continue
                # Thin-lens-inspired circle of confusion, not a physical raytrace. Scale and blur share depth parameter.
                scale=1/(1+z*.70); radius=abs(z)*24; y=cy+(28 if j==0 else -26)*(1-a)-18*out
                if a==1 and out==0:center(im,mask,960,cy,c,1);continue
                w=max(1,round(mask.width*scale)); h=max(1,round(mask.height*scale));r=mask.resize((w,h),Image.Resampling.LANCZOS);pad=math.ceil(radius*4)+3
                b=Image.new('L',(w+pad*2,h+pad*2));b.paste(r,(pad,pad));b=b.filter(ImageFilter.GaussianBlur(radius));center(im,b,960,y,c,fade)
        else:
            if t==0 or out>=1:return im
            a=self.a;h,w=a.shape;yy=self.yy;xx=self.xx; left=960-w/2;top=540-h/2
            if q>=1 and out==0:place(im,self.ink,left,top,col,1);return im
            # Continuous curved cut with fixed thickness. Reveal derives from the trailing edge of the moving ribbon.
            p=q if out==0 else 1-out
            bend=43*np.sin((yy/h)*math.pi*1.65+.35)+.17*(yy-h/2)
            front=-155+p*(w+310)+bend; d=front-xx; band=38+7*np.sin(yy/h*math.pi)
            reveal=np.clip((d-band)/2+.5,0,1); gate=phase(t,0,.22)*(1-out)
            fill=Image.fromarray(np.rint(a*reveal).astype('uint8'));place(im,fill,left,top,col,gate)
            # Ribbon only over the local glyph layout, soft edge taper in y, with a folded-face highlight.
            body=np.clip(d+.5,0,1)*np.clip(band-d+.5,0,1); v=yy/max(1,h-1);taper=np.clip(v*14,0,1)*np.clip((1-v)*14,0,1)
            body*=taper; shade=.72+.27*np.exp(-((d/band-.24)/.20)**2)+.18*(d/band>.77);shade=np.clip(shade,0,1.15)
            rgb=np.stack([np.clip(shade*c,0,255) for c in accent],axis=-1);alpha=np.rint(body*gate*255).astype('uint8');rgba=np.concatenate([np.rint(rgb).astype('uint8'),alpha[...,None]],axis=-1);rgba[alpha==0]=0
            im.alpha_composite(Image.fromarray(rgba,'RGBA'),(round(left),round(top)))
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
