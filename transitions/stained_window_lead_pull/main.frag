#version 330 core
in vec2 v_texCoord;out vec4 fragColor;
uniform sampler2D u_fromTexture;uniform sampler2D u_toTexture;
uniform vec2 u_resolution;uniform float u_progress;
// Where the animation starts and ends is worked out from the settings (dfnAnimate), so it moves for
// the whole transition and neither holds still nor jumps at either end.
float dfnTime() { return clamp(u_progress, 0.0, 1.0); }
float sat(float x){return clamp(x,0.,1.);}
float hsh(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
vec2 mir(vec2 u){return 1.-abs(mod(u,2.)-1.);}
vec4 A(vec2 u){return texture(u_fromTexture,mir(u));}
vec4 B(vec2 u){return texture(u_toTexture,mir(u));}
vec4 mixPM(vec4 a,vec4 b,float t){t=sat(t);float alpha=mix(a.a,b.a,t);vec3 prem=a.rgb*a.a*(1.-t)+b.rgb*b.a*t;return vec4(alpha>1e-6?prem/alpha:vec3(0.),alpha);}
uniform float character;
void dfnAnimate(){
 vec2 uv=v_texCoord;
 float p=mix(.05,(.17+.64*character)/.98,dfnTime());
 vec2 g=uv*vec2(6.,4.);vec2 id=floor(g);vec2 off=fract(g)-.5;float jitter=hsh(id);float opening=p*.98-.12-jitter*.64*character+length(off)*.08;float r=smoothstep(-.02,.06,opening);fragColor=mixPM(A(uv+off*.015*(1.-r)*smoothstep(0.,.2,dfnTime())),B(uv),r);
 fragColor=mixPM(fragColor,B(uv),smoothstep(.83,.955,p));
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
