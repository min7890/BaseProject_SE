#version 330
in vec3 a_Position;
out vec2 v_UV;
uniform vec2 u_Position;
uniform vec2 u_Size;
void main()
{
    v_UV = a_Position.xy + 0.5;
    gl_Position = vec4(a_Position.xy * u_Size + u_Position, 0.0, 1.0);
}
