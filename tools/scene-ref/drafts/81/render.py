"""Stage 81 historical algorithm recovery from original stage81_make.py and
stage81_finish.py chat commands. Not a byte-identical copy of lost script file.
Preserves observed bugs and defaults; do not silently fix the approved reference.
"""
import argparse, hashlib, json, math, subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
W,H,FPS,FRAMES=1920,1080,25,150
DEFAULTS={
 '81A':dict(title='A PLACE TO BEGIN',subtitle='NEW CHAPTER',bg=(245,241,232,255)),
 '81B':dict(title='MAKE IT CLEAR',subtitle='FOCUS ON THE MESSAGE',bg=(29,39,47,255)),
 '81C':dict(title='Completion',subtitle='PROJECT STATUS',value=72,bg=(235,236,232,255))}
FONT_NAMES={'sans':'InterDisplay-Bold.otf','regular':'InterDisplay-Regular.otf','serif':'DejaVuSerif.ttf','serif_bold':'DejaVuSerif-Bold.ttf'}
def lerp(a,b,t):return a+(b-a)*t
def clamp(x,a=0,b=1):return max(a,min(b,x))
def ease_out_cubic(t):t=clamp(t);return 1-(1-t)**3
def ease_in_out(t):t=clamp(t);return .5*(1-math.cos(math.pi*t))
def comp(im,bg):
    base=Image.new('RGBA',(W,H),bg);base.alpha_composite(im);return base.convert('RGB')
def fonts(paths):return {k:Path(paths)/v for k,v in FONT_NAMES.items()}
def f(paths,k,size):return ImageFont.truetype(str(paths[k]),size)
def slanted_mask(x,y,w,h,slant):return [(x+slant,y),(x+w+slant,y),(x+w-slant,y+h),(x-slant,y+h)]
def frame_a(i,c,paths):
    fm=f(paths,'serif_bold',106);fs=f(paths,'regular',32)
    img=Image.new('RGBA',(W,H),(0,0,0,0));d=ImageDraw.Draw(img)
    p=ease_out_cubic((i-8)/(36-8))
    title_alpha=int(255*ease_out_cubic((i-10)/18)*clamp((FRAMES-1-i)/12 if i>FRAMES-12 else 1))
    y_main=H//2-34+(1-ease_out_cubic((i-8)/20))*18;y_sub=H//2+70
    d.text((W//2,y_main),c['title'],font=fm,fill=(34,52,47,title_alpha),anchor='mm')
    sub_alpha=int(230*ease_out_cubic((i-18)/18)*clamp((FRAMES-1-i)/12 if i>FRAMES-12 else 1))
    d.text((W//2,y_sub),c['subtitle'],font=fs,fill=(144,119,74,sub_alpha),anchor='mm')
    rule_w=lerp(0,340,ease_out_cubic((i-22)/18))
    if rule_w>0:d.rounded_rectangle((W//2-rule_w/2,y_sub+32,W//2+rule_w/2,y_sub+36),radius=2,fill=(144,119,74,int(sub_alpha*.9)))
    gap=lerp(0,1260,p);panel_col=(63,92,86,255)
    d.rectangle((0,0,W//2-gap/2,H),fill=panel_col);d.rectangle((W//2+gap/2,0,W,H),fill=panel_col)
    edge_alpha=int(140*(1-p))
    d.rectangle((W//2-gap/2-4,0,W//2-gap/2,H),fill=(255,255,255,edge_alpha))
    d.rectangle((W//2+gap/2,0,W//2+gap/2+4,H),fill=(255,255,255,edge_alpha))
    return img

def frame_b(i,c,paths):
    fm=f(paths,'sans',122);fs=f(paths,'regular',30)
    tmp=Image.new('RGBA',(W,H),(0,0,0,0));dd=ImageDraw.Draw(tmp);title_pos=(W//2,H//2-28)
    dd.text(title_pos,c['title'],font=fm,fill=(248,245,238,255),anchor='mm');tb=dd.textbbox(title_pos,c['title'],font=fm,anchor='mm');sub_pos=(W//2,H//2+86)
    img=Image.new('RGBA',(W,H),(0,0,0,0));d=ImageDraw.Draw(img)
    ghost_alpha=int(70*clamp((i-5)/12)*clamp((FRAMES-1-i)/12 if i>FRAMES-12 else 1))
    d.text((title_pos[0],title_pos[1]+4),c['title'],font=fm,fill=(0,0,0,ghost_alpha),anchor='mm')
    p=ease_in_out((i-10)/(44-10));wipe_x=lerp(tb[0]-220,tb[2]+220,p)
    mask=Image.new('L',(W,H),0);md=ImageDraw.Draw(mask)
    poly=slanted_mask(tb[0]-60,tb[1]-40,(wipe_x-(tb[0]-60)),(tb[3]-tb[1])+80,85);md.polygon(poly,fill=255)
    title_layer=Image.new('RGBA',(W,H),(0,0,0,0));title_layer.alpha_composite(tmp)
    stripe_alpha=int(220*clamp((i-10)/8)*(1 if i<FRAMES-12 else clamp((FRAMES-1-i)/12)))
    if p>0:d.polygon(slanted_mask(wipe_x-18,tb[1]-35,30,(tb[3]-tb[1])+70,12),fill=(220,176,102,stripe_alpha))
    img=Image.composite(title_layer,img,mask)
    # Historical bug: d still addresses the old image, not the returned composite.
    bar_w=lerp(0,280,ease_out_cubic((i-28)/18))
    if bar_w>0:
        x0=W//2-bar_w/2;y0=sub_pos[1]+24
        d.polygon([(x0+20,y0),(x0+bar_w+20,y0),(x0+bar_w,y0+8),(x0,y0+8)],fill=(220,176,102,220))
    sub_alpha=int(230*ease_out_cubic((i-30)/16)*clamp((FRAMES-1-i)/12 if i>FRAMES-12 else 1))
    d.text(sub_pos,c['subtitle'],font=fs,fill=(220,176,102,sub_alpha),anchor='mm')
    return img

def frame_c(i,c,paths):
    fm_num=f(paths,'sans',138);fm_sub=f(paths,'serif',46);fs=f(paths,'regular',28)
    cx,cy=W//2,H//2-18;r=220;segs=24
    img=Image.new('RGBA',(W,H),(0,0,0,0));d=ImageDraw.Draw(img)
    p=ease_out_cubic((i-8)/40);current=c['value']*p;filled=current/100*segs
    for s in range(segs):
        a0=-90+s*(360/segs)+2;a1=a0+(360/segs)-4;col=(205,210,206,180)
        if s+1<=filled:
            col=(70,118,108,255);d.arc((cx-r,cy-r,cx+r,cy+r),start=a0,end=a1,fill=col,width=22)
        elif s<filled<s+1:
            frac=filled-s;part=a0+(a1-a0)*frac
            d.arc((cx-r,cy-r,cx+r,cy+r),start=a0,end=part,fill=(70,118,108,255),width=22)
            d.arc((cx-r,cy-r,cx+r,cy+r),start=part,end=a1,fill=col,width=22)
        else:d.arc((cx-r,cy-r,cx+r,cy+r),start=a0,end=a1,fill=col,width=22)
    alpha=int(255*max(0,min(1,(i-10)/16))*(1 if i<138 else max(0,(149-i)/11)))
    num=int(round(current));d.text((cx,cy),f'{num}%',font=fm_num,fill=(37,54,49,alpha),anchor='mm')
    d.text((cx,cy+110),c['title'],font=fm_sub,fill=(96,111,106,alpha),anchor='mm')
    d.text((cx,cy+160),c['subtitle'],font=fs,fill=(96,111,106,alpha),anchor='mm')
    return img
FRAMERS={'81A':frame_a,'81B':frame_b,'81C':frame_c}
def sha(b):return hashlib.sha256(b).hexdigest()
def main():
    p=argparse.ArgumentParser();p.add_argument('effect',choices=FRAMERS);p.add_argument('--fonts',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--title');p.add_argument('--subtitle');p.add_argument('--value',type=float);p.add_argument('--still',action='store_true');a=p.parse_args();paths=fonts(a.fonts);c=DEFAULTS[a.effect].copy();c.update({k:v for k,v in [('title',a.title),('subtitle',a.subtitle),('value',a.value)] if v is not None});o=a.out;o.mkdir(parents=True,exist_ok=True)
    if a.effect=='81C' and not 0<=c['value']<=100:raise ValueError('value must be 0..100')
    fn=FRAMERS[a.effect];comp(fn(75,c,paths),c['bg']).save(o/'hold.png')
    if a.still:return
    # Original RGB preview command reads numbered PNGs. For alpha, provide a new lossless FFV1 recovery output, NOT historical alpha evidence.
    rgb=o/'frames_rgb';rgba=o/'frames_rgba';rgb.mkdir(exist_ok=True);rgba.mkdir(exist_ok=True)
    hashes=[];bboxes=[]
    for i in range(FRAMES):
        im=fn(i,c,paths);hashes.append(sha(im.tobytes()));bboxes.append(im.getchannel('A').getbbox());im.save(rgba/f'{i:04d}.png');comp(im,c['bg']).save(rgb/f'{i:04d}.png',quality=95)
    cmd=['ffmpeg','-y','-framerate',str(FPS),'-i',str(rgb/'%04d.png'),'-c:v','libx264','-pix_fmt','yuv420p','-movflags','+faststart',str(o/'preview.mp4')]
    ac=['ffmpeg','-y','-framerate',str(FPS),'-i',str(rgba/'%04d.png'),'-c:v','ffv1','-pix_fmt','bgra',str(o/'alpha.mkv')]
    for k,v in [('mp4',cmd),('alpha',ac)]:
        with open(o/f'{k}.log','w') as log:subprocess.run(v,check=True,stdout=log,stderr=log)
    (o/'source_rgba_sha256.json').write_text(json.dumps(hashes));(o/'alpha_bboxes.json').write_text(json.dumps(bboxes));(o/'encoder.json').write_text(json.dumps({'preview':cmd,'alpha':ac},indent=2));(o/'settings.json').write_text(json.dumps(c,indent=2))
if __name__=='__main__':main()
