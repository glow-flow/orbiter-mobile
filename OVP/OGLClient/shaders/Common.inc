
#define LIGHT_POINT 0
#define LIGHT_SPOT  1
#define LIGHT_DIRECTIONAL 2
#define NR_LIGHTS 8

#define saturate(x) clamp(x, 0.0, 1.0)

#include Types.inc
#include Uniforms.inc

void CalcLight( out vec3 diffuse, out vec3 specular,
                in Light light, in vec3 normal, in vec3 fragPos, in vec3 viewDir, in float spec_power)
{
    if(light.enabled != 1) {
        diffuse=vec3(0.0);
        specular=vec3(0.0);
        return;
    }
    vec3 lightDir;
    if(light.dltType == LIGHT_DIRECTIONAL) {
        vec3 d = -light.dvDirection;
        float dLen = length(d);
        lightDir = (dLen > 1e-6) ? (d / dLen) : vec3(0.0, 1.0, 0.0);
    } else {
        vec3 d = light.dvPosition - fragPos;
        float dLen = length(d);
        lightDir = (dLen > 1e-6) ? (d / dLen) : vec3(0.0, 1.0, 0.0);
    }

    float spotfactor = 1.0;
    if(light.dltType == LIGHT_SPOT) {
        vec3 sd = -light.dvDirection;
        float sdLen = length(sd);
        vec3 spotDir = (sdLen > 1e-6) ? (sd / sdLen) : vec3(0.0, 1.0, 0.0);
        spotfactor = (dot(lightDir, spotDir) - light.dvPhi) * light.dvTheta;
        spotfactor = clamp(spotfactor, 0.0, 1.0);
    }

    // diffuse shading
    float diff = clamp(dot(normal, lightDir), 0.0, 1.0);
    // specular shading
    vec3 reflectDir = reflect(-lightDir, normal);
    float spec = 0.0;
    if (spec_power != 0.0 && diff > 0.0) {
        spec = pow(clamp(dot(viewDir, reflectDir), 0.0, 1.0), spec_power);
    }

    float attenuation = 1.0;
    if(light.dltType != LIGHT_DIRECTIONAL) {
        // attenuation (guarded against 0.0 denominator NaN/Inf on Mali)
        float distance    = length(light.dvPosition - fragPos);
        float denom = max(light.dvAttenuation0 + light.dvAttenuation1 * distance +
                    light.dvAttenuation2 * (distance * distance), 1e-6);
        attenuation = 1.0 / denom;
    }

    diff*=attenuation*spotfactor;
    spec*=attenuation*spotfactor;

    // combine results
    diffuse  = light.dcvDiffuse.rgb * diff;
    specular = light.dcvDiffuse.rgb * spec;
    //specular = light.dcvSpecular.rgb * spec;
} 

vec3 lumaBasedReinhardToneMapping(vec3 color)
{
	// Guard against negative channels and +Inf overflow on Mali FP16/FP32
	color = clamp(color, vec3(0.0), vec3(1e4));
	float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
	if (luma > 1e-5) {
		color *= 1.3 / (1.0 + luma);
	}
	return color;
}
