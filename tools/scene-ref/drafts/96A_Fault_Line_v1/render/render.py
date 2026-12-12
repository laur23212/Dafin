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
    t=i/(FRAMES-1); img=Image.new('RGBA',(W,H),(0,0,0,0)); bg=Image.new('RGBA',(W,H),(0,0,0,0)); d=ImageDraw.Draw(bg)
    for y in range(H):
        v=int(10+12*(1-abs(y-H/2)/(H/2))); d.line((0,y,W,y), fill=(v,v,v,18))
    img.alpha_composite(bg); font_main=ImageFont.truetype(fonts['serif_bold'],126); font_sub=ImageFont.truetype(fonts['sans_regular'],38)
    main=make_text_rgba('FAULT LINE', font_main, fill=(238,238,236,255), tracking=4); settle=clamp(t/1.2); resolve=ease_out_cubic(settle); mis=lerp(54,0,resolve); blur=lerp(3.2,0,resolve)
    top=main.crop((0,0,main.width,main.height//2)); bot=main.crop((0,main.height//2,main.width,main.height))
    if blur>0.1: top=top.filter(ImageFilter.GaussianBlur(radius=blur)); bot=bot.filter(ImageFilter.GaussianBlur(radius=blur))
    center=(W/2,H/2-20); d=ImageDraw.Draw(img); seam_alpha=int(180*(1-abs(clamp((t-0.55)/0.35,0,1)-0.5)*2)) if t<1.3 else 0; d.rectangle((280,H/2+8,W-280,H/2+10), fill=(220,220,220,max(0,seam_alpha//2)))
    x=int(center[0]-main.width/2); y=int(center[1]-main.height/2); img.alpha_composite(top,(x-int(mis), y-int(lerp(12,0,resolve)))); img.alpha_composite(bot,(x+int(mis), y+main.height//2+int(lerp(10,0,resolve))))
    sub_op=clamp((t-0.9)/0.35); sub_y=lerp(H/2+92,H/2+112,ease_out_cubic(clamp((t-0.85)/0.45))); draw_tracked_text(img,(W/2,sub_y),'DOCUMENTARY CHAPTER',font_sub,(185,185,185,int(255*sub_op)),tracking=8,anchor='mt')
    for yy in range(0,H,4):
        a=6 if yy%8==0 else 4; d.line((0,yy,W,yy), fill=(255,255,255,a))
    if t>0.92: fade=1-clamp((t-0.92)/0.08); a=img.getchannel('A').point(lambda p:int(p*fade)); img.putalpha(a)
    return img

out=os.path.join(os.path.dirname(__file__),'..','output'); frames=os.path.join(out,'frames'); alpha=os.path.join(out,'alpha_frames'); os.makedirs(frames,exist_ok=True); os.makedirs(alpha,exist_ok=True)
for i in range(FRAMES):
    rgba=render_frame(i); rgba.save(os.path.join(alpha,f'frame_{i:04d}.png')); bg=Image.new('RGBA',(W,H),(0,0,0,255)); bg.alpha_composite(rgba); bg.convert('RGB').save(os.path.join(frames,f'frame_{i:04d}.png'))
subprocess.run(['ffmpeg','-y','-framerate',str(FPS),'-i',os.path.join(frames,'frame_%04d.png'),'-c:v','libx264','-pix_fmt','yuv420p','-movflags','+faststart',os.path.join(out,'96A_Fault_Line_v1.mp4')],check=True)
subprocess.run(['ffmpeg','-y','-framerate',str(FPS),'-i',os.path.join(alpha,'frame_%04d.png'),'-c:v','qtrle','-pix_fmt','argb',os.path.join(out,'96A_Fault_Line_v1_alpha.mov')],check=True)
