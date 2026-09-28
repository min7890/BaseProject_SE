#version 330
layout(location=0) in vec2 a_A;
layout(location=1) in vec2 a_B;
layout(location=2) in vec2 a_C;
layout(location=3) in vec2 a_D;
layout(location=4) in vec4 a_Color;
layout(location=5) in vec4 a_UV;
layout(location=6) in float a_Shape;
uniform vec2 u_Resolution;
uniform vec2 u_Offset;
out vec2 v_Local;
out vec2 v_UV;
flat out vec4 v_Color;
flat out int v_Shape;
void main()
{
    int indices[6] = int[6](0,1,2,0,2,3);
    vec2 corners[4] = vec2[4](a_A,a_B,a_C,a_D);
    vec2 uv[4] = vec2[4](vec2(0,0),vec2(0,1),vec2(1,1),vec2(1,0));
    int i = indices[gl_VertexID];
    v_Local = uv[i];
    v_UV = mix(a_UV.xy, a_UV.zw, v_Local);
    v_Color = a_Color;
    v_Shape = int(a_Shape + 0.5);
    gl_Position = vec4((corners[i] + u_Offset) * 2.0 / u_Resolution, 0, 1);
}
