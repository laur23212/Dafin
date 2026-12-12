CFG={'id': '98C_Margin_of_Meaning_v1', 'kind': 'quote', 'title': 'Not everything that disappears', 'secondary': 'is forgotten.', 'font': 'NotoSerifDisplay-Regular.ttf', 'font2': 'NotoSerifDisplay-Italic.ttf', 'size': 92, 'size2': 112, 'tracking': 0, 'color': [240, 235, 222], 'accent': [221, 182, 117], 'background': [20, 25, 32], 'entry': 1.9, 'exit': 0.84, 'font_hashes': {'NotoSerifDisplay-Regular.ttf': 'bcdc596729c24044e28c54815ecbe6004f83b10169a49a51160b22f59116249f', 'NotoSerifDisplay-Italic.ttf': '96ad3a5588b1d6e564589d236b8fa1839e8169a6b87a055340c36b87904e93e0'}}
import argparse, os, sys, pathlib, hashlib, subprocess, json, math, unicodedata
import numpy as np
import cv2
cv2.setNumThreads(1)
from PIL import Image, ImageDraw, ImageFont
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
        self.main=textmask(title,CFG['size'],CFG['font'],1180 if CFG['kind']=='quote' else 1480,CFG['tracking']);self.second=textmask(secondary,CFG['size2'],CFG['font2'],1180,0)
        if CFG['kind']=='etch':
            a=np.asarray(self.main); self.pad=10;self.a=np.pad(a,self.pad);binary=(self.a>=128).astype('uint8');inside=cv2.distanceTransform(binary,cv2.DIST_L2,cv2.DIST_MASK_PRECISE);outside=cv2.distanceTransform(1-binary,cv2.DIST_L2,cv2.DIST_MASK_PRECISE);self.sd=np.where(binary,inside-.5,-outside+.5);self.yy,self.xx=np.ogrid[:self.a.shape[0],:self.a.shape[1]]
        if CFG['kind']=='relief':
            self.a=np.pad(np.asarray(self.main),((12,96),(12,96)));self.edge=np.maximum(self.a.astype('float32')-shift(self.a,1.3,1.5).astype('float32'),0)
        if CFG['kind']=='quote':self.quote=textmask('“',135,CFG['font2'],180)
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0));q=phase(t,0,CFG['entry']);out=phase(t,duration-CFG['exit'],duration-.04);op=phase(t,0,.4)*(1-out)
        col=CFG['color'];accent=CFG['accent'];m=self.main;k=CFG['kind']
        if k=='etch':
            # Signed-distance contour centered on the glyph boundary; fill progresses diagonally.
            f=phase(t,.38,CFG['entry']);stroke=1.6-.55*f;cont=np.clip(stroke+.5-np.abs(self.sd),0,1);coord=self.xx+.82*self.yy;extent=self.a.shape[1]+.82*self.a.shape[0];boundary=-48+f*(extent+96);wet=np.clip((boundary-coord)/48,0,1)
            # At the settled state use the exact original AA glyph coverage, not thresholded SDF.
            if f==1 and out==0:center(im,m,960,540,col,1)
            else:
                outline=Image.fromarray(np.rint(cont*(1-wet)*255).astype('uint8'));fill=Image.fromarray(np.rint(self.a*wet).astype('uint8'))
                center(im,outline,960,540,accent,op);center(im,fill,960,540,col,op)
        elif k=='relief':
            # Constant light and depth from translated silhouettes, not a background rectangle.
            depth=14+47*(1-q)+22*out; a=self.a; n=max(1,math.ceil(depth)); x=960-m.width/2-12;y=540-m.height/2-12-52*(1-q)+25*out
            # Union of actual glyph slices approximates the projected extruded surface.
            union=np.zeros_like(a)
            for i in range(1,n+1):
                z=depth*i/n;np.maximum(union,shift(a,z*.76,z*.56),out=union)
            # Face covers the extrusion. A narrow edge highlight is confined to the glyph.
            place(im,Image.fromarray(union),x,y,accent,op)
            place(im,Image.fromarray(a),x,y,col,op)
            place(im,Image.fromarray(np.rint(self.edge*.70).astype('uint8')),x,y,(255,246,224),op)
        else:
            # Whole shaped lines move independently; trace anchored to second line's actual ink width.
            first,second=m,self.second;left=round((W-max(first.width,second.width))/2+35); top=390
            a=phase(t,.12,.95);b=phase(t,.57,1.4);c=phase(t,1.15,CFG['entry']); ex=1-out
            place(im,self.quote,left-self.quote.width-42,top-12-10*(1-a),accent,a*ex)
            place(im,first,left,top+22*(1-a)-18*out,col,a*ex)
            sy=top+first.height+38; place(im,second,left,sy+22*(1-b)-18*out,mix(col,accent,c),b*ex)
            if c>0 and second.getbbox():
                # Supersampled path with tapered endpoints; constant deterministic paper-ink geometry.
                width=second.width; length=max(1,round(width*c));s=3;line=Image.new('L',(width*s+8,15*s));dr=ImageDraw.Draw(line)
                points=[]
                for i in range(length+1):
                    u=i/max(1,width); yy=6+1.4*math.sin(math.pi*u)+.8*u; half=(1.6+1.1*math.sin(math.pi*u))*min(1.,(i+1)/9,(length-i+1)/9);points.append((i*s,(yy-half)*s))
                for i in range(length,-1,-1):
                    u=i/max(1,width); yy=6+1.4*math.sin(math.pi*u)+.8*u;half=(1.6+1.1*math.sin(math.pi*u))*min(1.,(i+1)/9,(length-i+1)/9);points.append((i*s,(yy+half)*s))
                dr.polygon(points,fill=255);line=line.resize((width+3,15),Image.Resampling.LANCZOS);place(im,line,left,sy+second.height+15-18*out,accent,ex)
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
