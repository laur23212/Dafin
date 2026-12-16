#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;
uniform sampler2D u_toTexture;
uniform float u_progress;
// Where the animation starts and ends is worked out from the settings (dfnAnimate), so it moves for
// the whole transition and neither holds still nor jumps at either end.
float dfnTime() { return clamp(u_progress, 0.0, 1.0); }
uniform vec2 u_resolution;
float hash21(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
vec2 mirrored(vec2 v){return 1.0-abs(mod(v,2.0)-1.0);}
vec4 overStraight(vec4 a,vec4 b){float outA=a.a+b.a*(1.0-a.a);return vec4((a.rgb*a.a+b.rgb*b.a*(1.0-a.a))/max(outA,0.00001),outA);}
vec4 alphaMix(vec4 a,vec4 b,float t){t=clamp(t,0.0,1.0);float outA=mix(a.a,b.a,t);return vec4((a.rgb*a.a*(1.0-t)+b.rgb*b.a*t)/max(outA,0.00001),outA);}
uniform float diagonal;
uniform float tapeWidth;
uniform float tapeShade;
void dfnAnimate(){
 vec2 uv=v_texCoord;
 vec4 a=texture(u_fromTexture,uv);
 vec4 b=texture(u_toTexture,uv);
float w=mix(.007,.035,tapeWidth);
 float lean=abs(diagonal-.5)*.34+2.*w+.008;
 float p=mix((.28-lean)/1.6,(1.28+lean)/1.6,dfnTime());
 float line=(p*1.6-.28)+(uv.y-.5)*(diagonal-.5)*.68;
 float reveal=1.-smoothstep(line-w,line+w,uv.x);
 vec4 result=alphaMix(a,b,reveal);
 // A strip of tape over the soft join. It starts and ends outside the picture, so it needs no fade.
 float px=1.5/max(u_resolution.x,1.);
 float seam=1.-smoothstep(w+.008-px,w+.008+px,abs(uv.x-line));
 vec3 seamInk=vec3(.64,.60,.51)*(1.-tapeShade*.38);
 result.rgb=mix(result.rgb,seamInk,seam*tapeShade);
 fragColor=result;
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
