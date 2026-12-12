CFG={'id': '95C_Field_Notes_v1', 'kind': 'locator', 'title': 'Transylvania', 'secondary': 'ROMANIA', 'font': 'NotoSerifDisplay-Medium.ttf', 'font2': 'NotoSansDisplay-Medium.ttf', 'size': 91, 'size2': 35, 'tracking': 0, 'color': [245, 240, 229], 'accent': [207, 171, 103], 'background': [29, 34, 37], 'entry': 1.32, 'exit': 0.88, 'description': 'Documentary location identifier: an anchored rule grows vertically, then its typography enters through a moving alpha aperture. A warm small-cap location label remains independently editable, and the clear left alignment works as a lower third without a permanent background plate.', 'font_hashes': {'NotoSansDisplay-Medium.ttf': '0d7de6c6a264dfa9b0e93efc1338414bff20f79aaf9ff85e3a9fc901bdf9dbea', 'NotoSerifDisplay-Medium.ttf': 'ae125c4ab952dd4e9c70beb9b4b7a268ed541b4d5f609935c00ace16e7409d19'}}

import argparse, os, sys, pathlib, hashlib, subprocess, json, math
import numpy as np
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
class Scene:
    def __init__(self,title,secondary):
        self.title=title;self.secondary=secondary
        self.main=mask_text(title,CFG['size'],CFG['font'],CFG['tracking'],1480 if CFG['kind']!='locator' else 1320)
        self.sub=mask_text(secondary,CFG['size2'],CFG['font2'],3 if CFG['kind']=='locator' else 0,1480)
    def render(self,t,duration):
        im=Image.new('RGBA',(W,H),(0,0,0,0)); en=CFG['entry']; ex=CFG['exit']; out=phase(t,duration-ex,duration-.04); enter=phase(t,0,en); color=CFG['color']; accent=CFG['accent']; kind=CFG['kind']
        if kind=='focus':
            q=enter; r=out; tracking=CFG['tracking']+12*(1-q)+7*r
            m= self.main if q==1 and r==0 else mask_text(self.title,CFG['size'],CFG['font'],tracking,1550)
            blur=10*(1-q)**1.5+5*r
            if blur>.01:
                pad=round(blur*3)+2; a=Image.new('L',(m.width+pad*2,m.height+pad*2));a.paste(m,(pad,pad));m=a.filter(ImageFilter.GaussianBlur(blur))
            centered(im,m,960,540+9*(1-q)-5*r,color,phase(t,.08,1.27)*(1-r))
        elif kind=='shutter':
            # Top/bottom row positions are independent; glyph masks fully revealed at hold.
            q1=phase(t,.04,.97);q2=phase(t,.26,en)
            m1=clipped(self.main,q1*(1-out),1,.40,18);m2=clipped(self.sub,q2*(1-out),-1,.40,18)
            # center typography block, align both rows to a common left margin derived from width.
            left=960-max(self.main.width,self.sub.width)/2
            im.alpha_composite(tint(m1,color),(round(left-55*(1-q1)+38*out),round(530-self.main.height-9)))
            im.alpha_composite(tint(m2,accent),(round(left+55*(1-q2)-38*out),550))
        else:
            x,y=150,755; q1=phase(t,.04,.66); q2=phase(t,.30,en); q3=phase(t,.48,en)
            h=154; length=round(h*q1*(1-out));
            if length:ImageDraw.Draw(im).rectangle((x,y+h-length,x+3,y+h),fill=tuple(accent)+(255,))
            # Main and small label independently clipped from anchored left edge, no text scales or jumps.
            m=clipped(self.main,q2*(1-out),1,0,16); s=clipped(self.sub,q3*(1-out),1,0,11)
            im.alpha_composite(tint(s,accent),(x+31,y+8))
            im.alpha_composite(tint(m,color),(x+31,y+55))
        return im

def run(args):
    scene=Scene(args.title if args.title is not None else CFG['title'],args.secondary if args.secondary is not None else CFG['secondary']); out=ROOT/'output';out.mkdir(exist_ok=True)
    if args.still:
        a=scene.render(3,6); bg=Image.new('RGBA',(W,H),tuple(CFG['background'])+(255,));bg.alpha_composite(a);bg.convert('RGB').save(out/'still.png');return
    if args.tests:
        results=[]
        for t,s in [('Ă Â Î Ș Ț','ROMÂNIA'),('A different title','LOC ÎN ROMÂNIA'),('A longer documentary title','CĂLĂTORIE')]:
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
