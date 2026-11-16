#version 330

in vec2 v_UV;
layout(location = 0) out vec4 FragColor;

uniform sampler2D u_Scene;
uniform vec2 u_Resolution;
uniform float u_Time;
uniform vec3 u_Lights[16];

// Six rings extend the glow to 24 screen pixels without changing scene geometry.
const int BLOOM_STEPS = 6;
const int BLOOM_DIRECTIONS = 8;
const float BLOOM_RADIUS = 24.0;
const float BLOOM_STRENGTH = 0.42;

float randomNoise(vec2 value)
{
    return fract(sin(dot(value, vec2(12.9898, 78.233))) * 43758.5453);
}

vec3 sampleBloom(vec2 uv)
{
    vec3 bloom = vec3(0.0);
    float totalWeight = 0.0;
    for (int step = 1; step <= BLOOM_STEPS; ++step) {
        float ring = float(step) / float(BLOOM_STEPS);
        float weight = exp(-2.0 * ring * ring);
        for (int direction = 0; direction < BLOOM_DIRECTIONS; ++direction) {
            float angle = 6.2831853 * (float(direction) + 0.5 * float(step % 2)) /
                float(BLOOM_DIRECTIONS);
            vec2 offset = vec2(cos(angle), sin(angle)) * ring * BLOOM_RADIUS / u_Resolution;
            vec2 sampleUV = clamp(uv + offset, 0.5 / u_Resolution,
                vec2(1.0) - 0.5 / u_Resolution);
            vec3 source = texture(u_Scene, sampleUV).rgb;
            float brightness = max(source.r, max(source.g, source.b));
            // A soft threshold preserves warm flame highlights in the LDR scene texture.
            bloom += source * smoothstep(0.65, 0.95, brightness) * weight;
            totalWeight += weight;
        }
    }
    return bloom / totalWeight;
}

void main()
{
    vec2 centerOffset = v_UV - vec2(0.5);
    float edge = length(centerOffset);
    vec2 chroma = centerOffset * 0.5 / u_Resolution;

    float red = texture(u_Scene, v_UV + chroma).r;
    float green = texture(u_Scene, v_UV).g;
    float blue = texture(u_Scene, v_UV - chroma).b;
    vec3 color = vec3(red, green, blue);

    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luminance), color, 0.68);
    vec3 illumination = vec3(0.66, 0.73, 0.82);
    vec3 lightGlow = vec3(0.0);
    for (int i = 0; i < 16; ++i) {
        float radius = u_Lights[i].z;
        if (radius <= 0.0) continue;
        vec2 delta = v_UV * u_Resolution - u_Lights[i].xy;
        float distanceToLight = length(delta);
        float falloff = max(0.0, 1.0 - distanceToLight / radius);
        float halo = max(0.0, 1.0 - distanceToLight / (radius * 1.45));
        float flicker = 0.97 + 0.03 * sin(u_Time * 7.0 + float(i) * 2.1);
        illumination += vec3(2.10, 1.48, 0.90) * falloff * falloff * flicker;
        lightGlow += vec3(1.0, 0.76, 0.54) * halo * halo * 0.065 * flicker;
    }
    color *= illumination;
    color += sampleBloom(v_UV) * BLOOM_STRENGTH + lightGlow;
    color = color / (vec3(1.0) + color * 0.25);
    // A restrained cream lift softens shadows while retaining the world's detail.
    color = mix(color, vec3(0.86, 0.84, 0.80), 0.055);
    color += vec3(0.025, 0.020, 0.012) * smoothstep(0.35, 0.85, luminance);

    float fog = sin(v_UV.x * 9.0 + u_Time * 0.10) *
        sin(v_UV.y * 7.0 - u_Time * 0.07) * 0.5 + 0.5;
    color = mix(color, vec3(0.42, 0.48, 0.49), fog * 0.025);

    float vignette = 1.0 - smoothstep(0.25, 0.76, edge);
    color *= mix(0.88, 1.0, vignette);
    float grain = randomNoise(v_UV * u_Resolution + u_Time * 41.0) - 0.5;
    color += grain * 0.008;

    FragColor = vec4(color, 1.0);
}
