#version 330
in vec2 v_Local;
in vec2 v_UV;
flat in vec4 v_Color;
flat in int v_Shape;
uniform sampler2D u_Atlas;
uniform sampler2D u_Resources;
uniform float u_Time;
out vec4 FragColor;
void main()
{
    vec2 p = v_Local * 2.0 - 1.0;
    vec4 color = v_Color;
    if (v_Shape == 1 || v_Shape == 2)
    {
        float distance = v_Shape == 1 ? length(p) : abs(p.x) + abs(p.y);
        float aa = max(fwidth(distance), 0.0001);
        color.a *= 1.0 - smoothstep(1.0-aa,1.0,distance);
    }
    else if (v_Shape == 3)
    {
        float mask = 1.0-smoothstep(0.95,1.0,abs(p.x)+abs(p.y));
        float wave = sin(p.x*13.0+p.y*8.0+u_Time*2.0);
        float ripple = sin(length(p*vec2(1,1.6))*19.0-u_Time*3.0);
        color = vec4(vec3(0.055,0.20,0.27)+vec3(0.08,0.14,0.15)*
                     pow(max(0.0,wave*ripple),4.0),mask);
    }
    else if (v_Shape == 4)
    {
        float y = v_Local.y;
        float bend = sin(y*9.0-u_Time*6.0)*0.13*y;
        float width = max(0.015,(1.0-y)*0.60);
        float flame = (1.0-smoothstep(width*0.5,width,abs(p.x+bend)))*
            smoothstep(0.0,0.10,y)*(1.0-smoothstep(0.7,1.0,y));
        float core = 1.0-smoothstep(0.02,0.22,abs(p.x+bend));
        color = vec4(mix(vec3(1,0.19,0.025),vec3(1,0.92,0.42),core*(1.0-y)),flame);
    }
    else if (v_Shape == 5)
        color.a *= texture(u_Atlas, v_UV).r;
    else if (v_Shape == 6)
        color *= texture(u_Resources, v_UV);
    if (v_Shape == 7)
    {
        vec2 atlasSize = vec2(textureSize(u_Resources, 0));
        float cell = v_Color.r;
        vec2 nextOrigin = vec2(mod(cell, 24.0), floor(cell / 24.0)) * 192.0;
        vec2 nextUV = (nextOrigin + vec2(0.5) + v_Local * 191.0) / atlasSize;
        vec4 a = texture(u_Resources, v_UV);
        vec4 b = texture(u_Resources, nextUV);
        vec4 blended = mix(vec4(a.rgb * a.a, a.a), vec4(b.rgb * b.a, b.a), v_Color.g);
        color = vec4(blended.rgb / max(blended.a, 0.00001), blended.a * v_Color.a);
    }
    if (color.a <= 0.001) discard;
    FragColor = color;
}
