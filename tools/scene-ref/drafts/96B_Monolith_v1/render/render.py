import os, math, subprocess
from PIL import Image, ImageDraw, ImageFont, ImageFilter
W,H=1920,1080
FPS=25
FRAMES=150
fonts={"serif_bold":"/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf","sans_regular":"/usr/share/fonts/truetype/lato/Lato-Regular.ttf","sans_bold":"/usr/share/fonts/truetype/lato/Lato-Heavy.ttf","sans_black":"/usr/share/fonts/truetype/lato/Lato-Black.ttf"}
def clamp(x,a=0,b=1): return max(a,min(b,x))
def lerp(a,b,t): return a+(b-a)*t
def ease_out_cubic(t): return 1-(1-t)**3
def ease_out_back(t,s=1.7): return 1 + (s+1)*(t-1)**3 + s*(t-1)**2
def split_chars(text): return list(text)
def text_width(draw, chars, font, tracking=0):
    x=0
    for i,ch in enumerate(chars):
        bbox=draw.textbbox((0,0), ch, font=font); w=bbox[2]-bbox[0]; x += w + (tracking if i < len(chars)-1 else 0)
    return x
def draw_tracked_text(img, pos, text, font, fill, tracking=0, anchor="lt"):
    draw=ImageDraw.Draw(img); chars=split_chars(text); total=text_width(draw, chars, font, tracking); bbox=draw.textbbox((0,0), text, font=font); h=bbox[3]-bbox[1]; x,y=pos
    if anchor=="mm": x-=total/2; y-=h/2
    elif anchor=="mt": x-=total/2
    for i,ch in enumerate(chars): draw.text((x,y), ch, font=font, fill=fill); bbox=draw.textbbox((0,0), ch, font=font); x += (bbox[2]-bbox[0]) + (tracking if i < len(chars)-1 else 0)
def make_text_rgba(text,font,fill=(255,255,255,255),tracking=0):
    dummy=Image.new("RGBA",(10,10),(0,0,0,0)); d=ImageDraw.Draw(dummy); chars=split_chars(text); width=text_width(d, chars, font, tracking); bbox=d.textbbox((0,0), text, font=font); h=bbox[3]-bbox[1]
    img=Image.new("RGBA",(int(width+20), int(h+20)), (0,0,0,0)); draw_tracked_text(img,(10,10-bbox[1]), text, font, fill, tracking, anchor="lt"); return img
def paste_center(base_img, overlay, center, opacity=1.0):
    ov=overlay.copy()
    if opacity<1: a=ov.getchannel("A").point(lambda p:int(p*opacity)); ov.putalpha(a)
    x=int(center[0]-ov.width/2); y=int(center[1]-ov.height/2); base_img.alpha_composite(ov,(x,y))

def render_frame(i):
    t=i/(FRAMES-1)
    img=Image.new('RGBA',(W,H),(0,0,0,0)); d=ImageDraw.Draw(img)
    for y in range(H):
        val=int(8+18*(1-abs(y-H*0.52)/(H*0.6))); d.line((0,y,W,y), fill=(val,val,val,14))
    font_main=ImageFont.truetype(fonts['sans_black'],168); font_sub=ImageFont.truetype(fonts['sans_regular'],32)
    title=make_text_rgba('MONOLITH',font_main,fill=(247,247,245,255),tracking=2)
    e=ease_out_back(clamp(t/0.9)); y=lerp(H+140,H/2-15,e); scale=lerp(1.08,1.0,ease_out_cubic(clamp(t/0.8)))
    tw=max(1,int(title.width*scale)); th=max(1,int(title.height*scale)); title_s=title.resize((tw,th),Image.Resampling.LANCZOS)
    shadow=title_s.copy().filter(ImageFilter.GaussianBlur(18)); shadow.putalpha(shadow.getchannel('A').point(lambda p:int(p*0.4)))
    paste_center(img,shadow,(W/2+10,y+18)); paste_center(img,title_s,(W/2,y))
    sweep=clamp((t-0.16)/0.18)
    if sweep<1:
        x=lerp(-200,W+200,sweep); band=Image.new('RGBA',(W,H),(0,0,0,0)); bd=ImageDraw.Draw(band); bd.polygon([(x-120,0),(x+40,0),(x-200,H),(x-360,H)], fill=(255,255,255,28)); img=Image.alpha_composite(img,band)
    sub_op=clamp((t-0.55)/0.25); draw_tracked_text(img,(W/2,H/2+130),'TRAILER TITLE',font_sub,(184,184,184,int(255*sub_op)),tracking=10,anchor='mt')
    if t>0.93:
        p=clamp((t-0.93)/0.07); shifted=Image.new('RGBA',(W,H),(0,0,0,0)); shifted.alpha_composite(img,(0,int(lerp(0,70,p)))); img=shifted; img.putalpha(img.getchannel('A').point(lambda px:int(px*(1-p))))
    return img

out=os.path.join(os.path.dirname(__file__),'..','output'); frames=os.path.join(out,'frames'); alpha=os.path.join(out,'alpha_frames'); os.makedirs(frames,exist_ok=True); os.makedirs(alpha,exist_ok=True)
for i in range(FRAMES):
    rgba=render_frame(i); rgba.save(os.path.join(alpha,f'frame_{i:04d}.png')); bg=Image.new('RGBA',(W,H),(0,0,0,255)); bg.alpha_composite(rgba); bg.convert('RGB').save(os.path.join(frames,f'frame_{i:04d}.png'))
subprocess.run(['ffmpeg','-y','-framerate',str(FPS),'-i',os.path.join(frames,'frame_%04d.png'),'-c:v','libx264','-pix_fmt','yuv420p','-movflags','+faststart',os.path.join(out,'96B_Monolith_v1.mp4')],check=True)
subprocess.run(['ffmpeg','-y','-framerate',str(FPS),'-i',os.path.join(alpha,'frame_%04d.png'),'-c:v','qtrle','-pix_fmt','argb',os.path.join(out,'96B_Monolith_v1_alpha.mov')],check=True)
