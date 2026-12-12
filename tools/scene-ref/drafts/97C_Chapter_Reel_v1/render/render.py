CFG={'id': '97C_Chapter_Reel_v1', 'kind': 'index', 'title': 'Beyond the frame', 'secondary': '03', 'font': 'NotoSerifDisplay-Medium.ttf', 'font2': 'NotoSansDisplay-ExtraCondensedBlack.ttf', 'size': 90, 'size2': 202, 'tracking': 0, 'color': [244, 238, 222], 'accent': [199, 160, 103], 'background': [20, 25, 30], 'entry': 1.52, 'exit': 0.8, 'description': 'Chapter index: previous digit rolls into its successor through independently clipped digit slots; title settles through its own vertical window. Numeral and text remain independent actors.', 'font_hashes': {'NotoSansDisplay-ExtraCondensedBlack.ttf': 'ed4127baab97bc1d3bca4656f9edeb097a7f6cc1b1bc37a031122b1c7e101006', 'NotoSerifDisplay-Medium.ttf': 'ae125c4ab952dd4e9c70beb9b4b7a268ed541b4d5f609935c00ace16e7409d19'}}

import argparse, os, sys, pathlib, hashlib, subprocess, json, math
import numpy as np
import cv2
cv2.setNumThreads(1)
from PIL import Image, ImageDraw, ImageFont, ImageFilter, features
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
def mask_text(s,size,name,tracking=0,cap=1500):
    # Full-string RAQM when tracking is zero; tracked uppercase text uses prefix advance positions.
    if not s: return Image.new('L',(1,1))
    while True:
        f=ImageFont.truetype(FONTS[name],size,layout_engine=ImageFont.Layout.RAQM)
        width=f.getlength(s)+max(0,len(s)-1)*tracking
        if width<=cap or size<=12:break
        size=max(12,int(size*cap/width))
    if width>cap+1:raise ValueError('Text too long')
    bbox=f.getbbox(s); pad=16; im=Image.new('L',(int(math.ceil(width))+2*pad+max(0,-bbox[0])+12,bbox[3]-bbox[1]+2*pad)); d=ImageDraw.Draw(im)
    if tracking==0:d.text((pad-bbox[0],pad-bbox[1]),s,font=f,fill=255)
    else:
        # preserve pair kerning via prefix cumulative advances; tracking limited to uppercase Latin.
        for i,c in enumerate(s):
            x=(f.getlength(s[:i+1])-f.getlength(c) if i else 0)+i*tracking
            d.text((pad+x-bbox[0],pad-bbox[1]),c,font=f,fill=255)
    box=im.getbbox()
    return im.crop(box) if box else Image.new('L',(1,1))
def tint(mask,color,opacity=1):
    m=np.asarray(mask,dtype=np.float32); a=Image.fromarray(np.rint(m*np.clip(opacity,0,1)).astype('uint8')); im=Image.new('RGBA',mask.size,tuple(color)+(0,));im.putalpha(a);return im
def centered(im,mask,x,y,col,op=1):im.alpha_composite(tint(mask,col,op),(round(x-mask.width/2),round(y-mask.height/2)))
def clipped(mask, progress, direction=1, slope=.29, feather=13):
    # In local glyph coordinates: boundary travels across x + slope*y; 13px soft optical edge.
    h,w=mask.height,mask.width; yy,xx=np.ogrid[:h,:w]; coord=(xx if direction==1 else w-1-xx)+slope*yy
    edge=-feather+progress*(w+slope*h+2*feather); p=np.clip((edge-coord)/feather,0,1)
    return Image.fromarray(np.rint(np.asarray(mask)*p).astype('uint8'))

def place(im,m,x,y,c,op=1):
    if op>0:im.alpha_composite(tint(m,c,op),(round(x),round(y)))

def scaled(m,k):
    return m.resize((max(1,round(m.width*k)),max(1,round(m.height*k))),Image.Resampling.LANCZOS)

class Scene:
    def __init__(self,title,secondary):
        self.title=title;self.secondary=secondary
        kind=CFG['kind']; self.main=mask_text(title,CFG['size'],CFG['font'],CFG['tracking'],1480 if kind!='index' else 960)
        if kind=='index':
            if not (len(secondary)==2 and secondary.isascii() and secondary.isdigit()):raise ValueError('Chapter index must be two ASCII digits')
            # Equal-width slots; consistent height and baseline across digit glyphs.
            f=ImageFont.truetype(FONTS[CFG['font2']],CFG['size2']); pad=4; self.cellw=math.ceil(max(f.getlength(str(d)) for d in range(10)))+pad*2; self.cellh=f.getbbox('0123456789')[3]-f.getbbox('0123456789')[1]+2*pad
            self.digits=[]
            for i in range(10):
                b=f.getbbox(str(i)); m=Image.new('L',(self.cellw,self.cellh)); ImageDraw.Draw(m).text(((self.cellw-f.getlength(str(i)))/2,pad-f.getbbox('0123456789')[1]),str(i),font=f,fill=255);self.digits.append(m)
            self.index=int(secondary)
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0)); e=CFG['entry']; ex=CFG['exit']; out=phase(t,duration-ex,duration-.04); q=phase(t,0,e); col=CFG['color']; kind=CFG['kind']
        if kind=='hinge':
            # Rigid plane rotated about vertical axis; project all 4 corners with pinhole camera.
            angle=math.radians(72*(1-q)-52*out); ca,sa=math.cos(angle),math.sin(angle); m=self.main; h,w=m.height,m.width
            pts=[]; focal=1700.; cx,cy=960.,540.
            for x,y in [(-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2)]:
                den=focal+x*sa; pts.append((cx+focal*x*ca/den,cy+focal*y/den))
            # Warp only local rectangle, padding to preserve antialiasing. Source is a glyph alpha mask, no plate.
            if q==1 and out==0: centered(im,m,cx,cy,col,1)
            else:
                x0=math.floor(min(p[0] for p in pts))-3; y0=math.floor(min(p[1] for p in pts))-3; x1=math.ceil(max(p[0] for p in pts))+3; y1=math.ceil(max(p[1] for p in pts))+3
                src=np.float32([[0,0],[w-1,0],[w-1,h-1],[0,h-1]]); dst=np.float32([(x-x0,y-y0) for x,y in pts]); M=cv2.getPerspectiveTransform(src,dst)
                warp=cv2.warpPerspective(np.asarray(m),M,(x1-x0,y1-y0),flags=cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)
                shade=.63+.37*max(0.,ca); c=[round(v*shade) for v in col]; place(im,Image.fromarray(warp),x0,y0,c,phase(t,0,.54)*(1-out))
        elif kind=='exposure':
            # Temporal supersampling over one-sided 1/18-second shutter; premultiplied alpha accumulation of actual translated samples.
            m=self.main; w,h=m.size; L=1800; loc=np.zeros((h,L),dtype=np.float32); start=(L-w)/2
            if q==1 and out==0:centered(im,m,960,540,col,1)
            else:
                for j in range(12):
                    st=max(0,t-(j+.5)/12*CFG['shutter']); a=phase(st,.03,e); b=phase(st,duration-ex,duration-.04); x=start-450*(1-a)+365*b; op=phase(st,0,.38)*(1-b)
                    M=np.float32([[1,0,x],[0,1,0]]); layer=cv2.warpAffine(np.asarray(m),M,(L,h),flags=cv2.INTER_LINEAR,borderMode=cv2.BORDER_CONSTANT)
                    loc+=layer.astype(np.float32)*op/12
                # Explicit zero at last frame and no residual shutter tail at exit endpoint.
                if out<1: place(im,Image.fromarray(np.rint(np.clip(loc,0,255)).astype('uint8')),60,540-h/2,col,1-out**8)
        else:
            # Chapter number rolls upward in its own local slot, from previous number to selected number. Title settles from below a fixed baseline window.
            cw,ch=self.cellw,self.cellh; g=8; nw=2*cw+g; gap=70; main=self.main; total=nw+gap+main.width; left=(W-total)/2; top=540-ch/2
            old=(self.index-1)%100; new=self.index; rr=phase(t,.08,.92); disp=round(rr*(ch+18)); alpha=phase(t,0,.38)*(1-out)
            for k,(a,b) in enumerate(zip(f'{old:02d}',f'{new:02d}')):
                slot=Image.new('L',(cw,ch));
                if a==b:slot.paste(self.digits[int(b)],(0,0))
                else:
                    slot.paste(self.digits[int(a)],(0,-disp));slot.paste(self.digits[int(b)],(0,ch+18-disp))
                place(im,slot,left+k*(cw+g),top-18*out,CFG['accent'],alpha)
            # A slim slash acts as a delimiter and shares the number's optical axis, not a carrier plate.
            dd=Image.new('RGBA',(38,ch+20),(0,0,0,0)); ImageDraw.Draw(dd).line((31,7,5,ch+11),fill=tuple(CFG['accent'])+(round(180*phase(t,.55,1.05)*(1-out)),),width=3)
            im.alpha_composite(dd,(round(left+nw+14),round(top-10-18*out)))
            p=phase(t,.48,e); th=main.height; window=Image.new('L',(main.width,th+16)); window.paste(main,(0,round(8+th*(1-p)+th*out)))
            place(im,window,left+nw+gap,540-th/2-8,col,p*(1-out))
        return im
def run(args):
    scene=Scene(args.title if args.title is not None else CFG['title'],args.secondary if args.secondary is not None else CFG['secondary']); out=ROOT/'output';out.mkdir(exist_ok=True)
    if args.still:
        a=scene.render(3,6); bg=Image.new('RGBA',(W,H),tuple(CFG['background'])+(255,));bg.alpha_composite(a);bg.convert('RGB').save(out/'still.png');return
    if args.tests:
        results=[]
        for t,s in [('Ă Â Î Ș Ț','12'),('A different title','07'),('A longer documentary title','99')]:
            sc=Scene(t,s);im=sc.render(3,6); b=im.getbbox();assert b and b[0]>=0 and b[1]>=0 and b[2]<=W and b[3]<=H; results.append({'title':t,'secondary':s,'bbox':b})
            if t.startswith('Ă'):im.save(out/'romanian_test.png')
        for dur in [4.5,6,9]:
            n=round(dur*FPS);d=n/FPS;sc=scene; a=sc.render(0,d);b=sc.render((n-1)/FPS,d);assert a.getbbox() is None and b.getbbox() is None
            mid=(CFG['entry']+d-CFG['exit'])/2;assert sc.render(mid,d).tobytes()==sc.render(mid+.04,d).tobytes();results.append({'duration':d,'endpoints_transparent':True,'hold_identical':True})
        (out/'parameter_tests.json').write_text(json.dumps(results,indent=2));return
    n=round(args.duration*FPS);duration=n/FPS
    if duration<CFG['entry']+CFG['exit']+.2:raise ValueError('Insufficient duration')
    common=['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-s',f'{W}x{H}','-r',str(FPS)]
    c1=common+['-pix_fmt','rgb24','-i','-','-an','-c:v','libx264','-threads','2','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'preview.mp4')]
    c2=common+['-pix_fmt','rgba','-i','-','-an','-c:v','ffv1','-threads','2','-level','3','-pix_fmt','bgra',str(out/'alpha.mkv')]
    (out/'encode_commands.json').write_text(json.dumps([c1,c2],indent=2))
    p1=subprocess.Popen(c1,stdin=subprocess.PIPE);p2=subprocess.Popen(c2,stdin=subprocess.PIPE) if not args.preview_only else None
    hashes=[]; cached=None;rgb=None;raw=None
    for i in range(n):
        t=i/FPS;hold=CFG['entry']<=t<=duration-CFG['exit']
        if not hold or cached is None:
            a=scene.render(t,duration);raw=a.tobytes();bg=Image.new('RGBA',(W,H),tuple(CFG['background'])+(255,));bg.alpha_composite(a);rgb=bg.convert('RGB').tobytes()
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
