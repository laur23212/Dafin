#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;
uniform sampler2D u_toTexture;
uniform vec2 u_resolution;
uniform float u_progress;
// The animation below moves only while u_progress is between 0.20 and 0.74; stretch that span
// over the whole transition so it neither holds still at the start nor finishes early.
float dfnProgress() { return mix(0.20, 0.74, clamp(u_progress, 0.0, 1.0)); }
float satf(float x){return clamp(x,0.0,1.0);}
float rnd(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
vec2 mir(vec2 x){return 1.0-abs(mod(x,2.0)-1.0);}
vec4 amix(vec4 a,vec4 b,float t){t=clamp(t,0.0,1.0);float al=mix(a.a,b.a,t);return vec4((a.rgb*a.a*(1.-t)+b.rgb*b.a*t)/max(al,0.00001),al);}
uniform float spread;
uniform float delay;
void main(){vec2 uv=v_texCoord;vec4 a=texture(u_fromTexture,uv);vec4 b=texture(u_toTexture,uv);
if(dfnProgress()<=0.0){fragColor=a;return;}
if(dfnProgress()>=0.955){fragColor=b;return;}
float t=clamp(dfnProgress()/0.955,0.0,1.0);
float band=floor(uv.x*3.);float p=satf((t-band*delay*.16)/(1.-band*delay*.16));float k=smoothstep(.18,.78,p+(uv.y-.5)*spread*.14);fragColor=amix(a,b,k);
}
