#version 330 core
in vec2 v_texCoord;out vec4 fragColor;
uniform sampler2D u_fromTexture;uniform sampler2D u_toTexture;
uniform vec2 u_resolution;uniform float u_progress;
// The animation below moves only while u_progress is between 0.00 and 0.85; stretch that span
// over the whole transition so it neither holds still at the start nor finishes early.
float dfnProgress() { return mix(0.00, 0.85, clamp(u_progress, 0.0, 1.0)); }
float sat(float x){return clamp(x,0.,1.);}
float hsh(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
vec2 mir(vec2 u){return 1.-abs(mod(u,2.)-1.);}
vec4 A(vec2 u){return texture(u_fromTexture,mir(u));}
vec4 B(vec2 u){return texture(u_toTexture,mir(u));}
vec4 mixPM(vec4 a,vec4 b,float t){t=sat(t);float alpha=mix(a.a,b.a,t);vec3 prem=a.rgb*a.a*(1.-t)+b.rgb*b.a*t;return vec4(alpha>1e-6?prem/alpha:vec3(0.),alpha);}
uniform float character;
void main(){
 vec2 uv=v_texCoord;float raw=clamp(dfnProgress(),0.,1.);
 if(raw<=0.0){fragColor=texture(u_fromTexture,uv);return;}
 if(raw>=.97){fragColor=texture(u_toTexture,uv);return;}
 float p=clamp(raw/.97,0.,1.);
 float hole=1.-smoothstep(.014,.035,length(vec2(fract(uv.y*12.)-.5,(uv.x-.11)*1.6)));float open=p*1.32-.12;float reveal=smoothstep(open-.045,open+.045,uv.x);float notch=hole*(1.-smoothstep(.15,.42,p));fragColor=mixPM(A(uv+vec2(.05*p,0.)),B(uv),max(1.-reveal,notch*.40*character));
 fragColor=mixPM(fragColor,B(uv),smoothstep(.83,.955,p));
}
