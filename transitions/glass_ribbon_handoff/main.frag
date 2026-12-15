#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;
uniform sampler2D u_toTexture;
uniform float u_progress;
// Where the animation starts and ends is worked out from the settings (dfnAnimate), so it moves for
// the whole transition and neither holds still nor jumps at either end.
float dfnTime() { return clamp(u_progress, 0.0, 1.0); }
uniform float ribbonWidth;
uniform float refraction;
uniform float edgeContrast;
vec2 mirrorUV(vec2 p){return 1.0-abs(mod(p,2.0)-1.0);}
vec4 mixStraight(vec4 a,vec4 b,float w){float aa=mix(a.a,b.a,w);vec3 prem=mix(a.rgb*a.a,b.rgb*b.a,w);return vec4(aa>1e-6?prem/aa:vec3(0.0),aa);}
void dfnAnimate(){
 vec2 uv=clamp(v_texCoord,vec2(0.0),vec2(1.0));float p=dfnTime();
 vec4 a=texture(u_fromTexture,uv),b=texture(u_toTexture,uv);
 float t=mix(p,smoothstep(0.0,1.0,p),.5);
 float lead=mix(-.45*ribbonWidth,1.0+.5*ribbonWidth,t);
 float d=uv.x-lead;
 float center=smoothstep(-ribbonWidth*.5,ribbonWidth*.5,-d);
 // The ripple settles as the ribbon leaves the frame.
 float wave=(1.0-smoothstep(.75,1.0,p))*sin(uv.y*19.0)*refraction*exp(-abs(d)/max(ribbonWidth,.02));
 vec2 q=mirrorUV(uv+vec2(wave,0.0));
 vec4 displaced=texture(u_toTexture,clamp(q,vec2(0.0),vec2(1.0)));
 vec4 front=mixStraight(a,displaced,center);
 float glass=exp(-abs(d)*12.0/max(ribbonWidth,.02))*edgeContrast*center*(1.0-center);
 front.rgb=mix(front.rgb,clamp(front.rgb+vec3(.14,.18,.22),0.0,1.0),glass);
 fragColor=front;
}

vec4 dfnMix(vec4 a, vec4 b, float t) {
    float alpha = mix(a.a, b.a, t);
    vec3 premul = mix(a.rgb * a.a, b.rgb * b.a, t);
    return vec4(alpha > 1e-6 ? premul / alpha : vec3(0.0), alpha);
}

// The little that is left at either end fades in and out: the first and last frames are one clip.
void main() {
    dfnAnimate();
    float t = dfnTime();
    vec4 c = dfnMix(texture(u_fromTexture, v_texCoord), fragColor, smoothstep(0.0, 0.05, t));
    fragColor = dfnMix(c, texture(u_toTexture, v_texCoord), smoothstep(0.9, 1.0, t));
}
