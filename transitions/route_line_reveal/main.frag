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
float sat(float x){return clamp(x,0.,1.);}
vec2 mirrorUv(vec2 x){return 1.0-abs(mod(x,2.0)-1.0);}
vec4 fromAt(vec2 uv){return texture(u_fromTexture,mirrorUv(uv));}
vec4 toAt(vec2 uv){return texture(u_toTexture,mirrorUv(uv));}
vec4 blendOver(vec4 f,vec4 b){float a=f.a+b.a*(1.-f.a);return vec4((f.rgb*f.a+b.rgb*b.a*(1.-f.a))/max(a,.000001),a);}

uniform float amplitude;
uniform float lineWidth;
uniform float travel;

void dfnAnimate(){
float t=dfnTime();

vec2 uv=v_texCoord;float c=.5+sin(uv.x*9.0+1.5)*.13*amplitude+sin(uv.x*19.0)*.035*amplitude;float wave=uv.y-c;float shift=(.5-travel)*.2;float lim=mix(-.5-.13*amplitude-.9*lineWidth+shift,1.2+.115*amplitude+.9*lineWidth+shift,mix(t,smoothstep(0.,1.,t),.5));float thr=wave+uv.x*.7+(.5-travel)*.2;float reveal=1.-smoothstep(lim-lineWidth,lim+lineWidth,thr);vec4 a=fromAt(uv),b=toAt(uv);fragColor=mix(a,b,reveal);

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
