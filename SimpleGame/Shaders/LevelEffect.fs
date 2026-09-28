#version 330
in vec2 v_UV;
out vec4 FragColor;
uniform int u_Kind;
uniform float u_Time;
void main()
{
    vec2 p = v_UV * 2.0 - 1.0;
    if (u_Kind == 0)
    {
        // Rhombus mask exactly matches the isometric tile footprint.
        float mask = 1.0 - smoothstep(0.95, 1.0, abs(p.x) + abs(p.y));
        float wave = sin(p.x * 13.0 + p.y * 8.0 + u_Time * 2.0);
        float ripple = sin(length(p * vec2(1.0, 1.6)) * 19.0 - u_Time * 3.0);
        vec3 water = vec3(0.055, 0.20, 0.27) + vec3(0.08,0.14,0.15) *
            pow(max(0.0, wave * ripple), 4.0);
        FragColor = vec4(water, mask);
    }
    else
    {
        float y = v_UV.y;
        float bend = sin(y * 9.0 - u_Time * 6.0) * 0.13 * y;
        float width = max(0.015, (1.0-y) * 0.60);
        float flame = 1.0 - smoothstep(width * 0.5, width, abs(p.x + bend));
        flame *= smoothstep(0.0, 0.10, y) * (1.0-smoothstep(0.7,1.0,y));
        float core = 1.0-smoothstep(0.02,0.22,abs(p.x+bend));
        FragColor = vec4(mix(vec3(1.0,0.19,0.025),vec3(1.0,0.92,0.42),core*(1.0-y)), flame);
    }
}
