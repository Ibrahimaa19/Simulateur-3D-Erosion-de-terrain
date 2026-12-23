#version 330

// Compatible avec terrain.vs d’origine. Aucun attribut ou uniforme supplémentaire.
layout(location=0) out vec4 fragColor;
in vec2 texCoord;
in float Debris;
in vec3 WorldPos;
in vec3 WorldNormal;
in float HeightRatio;
uniform sampler2D terrainTexture0, terrainTexture1, terrainTexture2, terrainTexture3;
uniform sampler2D gChanges;
uniform bool gRelief, gSediment;
uniform vec3 gCameraPos, gLightDirection, gFogColor;
uniform float gFogStart, gFogEnd, gTintStrength, gExposure, gScale, gStride;

vec2 hash2(vec2 p)
{
    vec3 v = fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    v += dot(v,v.yzx+33.33);
    return fract((v.xx+v.yz)*v.zy);
}
float noise2(vec2 p)
{
    vec2 i=floor(p), f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash2(i).x,hash2(i+vec2(1,0)).x,f.x),
               mix(hash2(i+vec2(0,1)).x,hash2(i+1.).x,f.x),f.y);
}
// Distance à la graine et écart entre les deux plus proches, pour les joints.
vec2 cells(vec2 p)
{
    vec2 i=floor(p), f=fract(p);
    float a=9., b=9.;
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
    {
        vec2 j=vec2(x,y);
        vec2 d=j+.12+.76*hash2(i+j)-f;
        float z=dot(d,d);
        b=min(b,max(a,z)); a=min(a,z);
    }
    return vec2(sqrt(a),sqrt(b)-sqrt(a));
}
void main()
{
    vec3 n=normalize(WorldNormal);
    if(n.y<0.) n=-n;
    vec3 sun=normalize(-gLightDirection);
    vec3 view=normalize(gCameraPos-WorldPos);
    // Coordonnées du monde, indépendantes du zoom et de la grille de calcul.
    vec3 p=WorldPos;
    float slope=1.-clamp(n.y,0.,1.);
    vec3 rockWeight=n*n; rockWeight*=rockWeight;
    rockWeight/=max(.001,dot(rockWeight,vec3(1)));
    vec3 rockTex=texture(terrainTexture1,p.zy*.066).rgb*rockWeight.x+
                 texture(terrainTexture1,p.xz*.066).rgb*rockWeight.y+
                 texture(terrainTexture1,p.xy*.066).rgb*rockWeight.z;
    vec3 grassTex=texture(terrainTexture2,p.xz*.045).rgb;
    vec3 sandTex=texture(terrainTexture0,p.xz*.067).rgb;
    float field=.64*noise2(p.xz*.06)+.36*noise2(p.xz*.24);
    float alt=HeightRatio+.11*(field-.5);
    // Teinte progressive sur les grands dépôts, pour conserver des nuances sur les talus.
    float depth=max(0.,Debris);
    float gravel=gSediment ? depth/(1.85+depth) : 0.;
    // Le canal rouge mesure la variation d’altitude de la surface.
    // Les joints sont décoratifs. Une zone décapée les rend plus lisibles.
    float exposed=0.;
    if (gRelief && gSediment)
    {
        vec2 uv=(p.xz*gScale+.5)/(gStride*vec2(textureSize(gChanges,0)));
        float delta=textureLod(gChanges,uv,0.).r;
        exposed=smoothstep(.02,1.2,-delta);
    }
    float steep=smoothstep(.055,.43,slope+.14*(field-.5));
    float rock=max(.78*exposed,max(steep,smoothstep(.42,.84,alt)));
    float snow=smoothstep(.84,.99,alt)*(1.-smoothstep(.09,.43,slope));
    float grain=dot(rockTex,vec3(.299,.587,.114));
    vec2 st=vec2(dot(p,vec3(.81,.40,.44)),dot(p,vec3(-.32,.56,.73)));
    float fleck=.5*noise2(st*1.23)+.32*noise2(p.xz*.58)+.18*noise2(st*3.73);
    float band=sin(1.7*p.y+.20*p.x-.10*p.z+field*8.+fleck*2.);
    float pattern=.58*field+.42*fleck;
    vec3 stone=mix(vec3(.38,.34,.30),vec3(.65,.59,.49),field);
    stone*=max(.18,.09+.94*grain+1.15*(pattern-.25));
    vec3 grass=mix(vec3(.115,.19,.092),vec3(.39,.405,.165),field);
    grass*=.6+.95*grassTex.g;
    vec3 valley=texture(terrainTexture3,texCoord*.65).rgb;
    vec3 soil=mix(vec3(.115,.135,.10)+valley*.10,grass,smoothstep(.02,.24,alt));
    soil*=.75+.46*sandTex.g;
    vec3 color=mix(soil,stone,rock);
    color=mix(color,vec3(.89,.93,.96)*(.85+.24*grain),snow);
    vec3 earth=mix(vec3(.21,.158,.121),vec3(.62,.425,.25),pattern)*(.17+.85*grain+.81*fleck);
    color=mix(color,earth,gravel*.89);
    color=mix(color,mix(grassTex,rockTex,rock)*.6,.33*(1.-gTintStrength)*(1.-gravel)*(1.-snow));
    {
        // Fissures, strates et gravillons, atténués à distance.
        vec2 surface=p.xz+vec2(.31,-.23)*p.y;
        surface+=.37*vec2(noise2(st*.94),noise2(st*1.51));
        vec2 warp=vec2(field,noise2(surface*.49))-.5;
        vec2 q=surface*.23+warp*.85;
        vec2 joint=cells(q);
        float aa=max(.006,length(fwidth(q))*.32);
        float mask=rock*(1.-snow)*(1.-gravel);
        float crack=(1.-smoothstep(.008,.025+aa,joint.y))*(1.-smoothstep(.16,.42,aa));
        crack*=mask*(.55+.28*exposed)*smoothstep(.30,.73,noise2(q*.73));
        float rocks=1.-smoothstep(.03,.42,cells(surface*1.06).x);
        float fade=1.-smoothstep(.12,.5,length(fwidth(surface)));
        float grit=gravel*fade*rocks*(.32+.94*fleck);
        float layer=band*(1.-smoothstep(.5,2.,fwidth(p.y)*2.4))*mask;
        color*=1.-.72*crack+.055*layer+.21*grit;
        // Perturbation de la normale sans déplacer les sommets.
        float relief=.30*grain*rock+.37*fleck*(.24+.76*max(rock,gravel));
        float bump=relief+.10*gravel*rocks+.022*band*mask-.086*mask*(1.-smoothstep(.0,.065,joint.y));
        vec3 dx=dFdx(p),dy=dFdy(p);
        vec3 a=cross(dy,n),b=cross(n,dx);
        float det=dot(dx,a);
        vec3 grad=(a*dFdx(bump)+b*dFdy(bump))*sign(det)/max(abs(det),.00001);
        n=normalize(n-grad*min(1.,.62/max(.001,length(grad))));
    }

    float lit=max(dot(n,sun),0.);
    float sky=.52+.48*max(n.y,0.);
    vec3 radiation=vec3(1.16,1.015,.82)*lit+vec3(.155,.22,.33)*sky;
    color*=radiation;
    color+=vec3(.08,.084,.085)*pow(1.-clamp(dot(n,view),0.,1.),4.)*sky;
    float dist=length(gCameraPos-WorldPos);
    float fog=smoothstep(gFogStart,max(gFogStart+1.,gFogEnd),dist);
    fog=max(fog,.16*smoothstep(.08,1.1,dist/max(1.,gFogStart)));
    color=mix(color,pow(gFogColor,vec3(2.2)),fog);
    fragColor=vec4(pow(clamp(color*gExposure,0.,1.),vec3(1./2.2)),1.);
}
