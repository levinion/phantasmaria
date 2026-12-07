#include "bindless.slang"

struct Post2dPush {
  uint src_tex;
  uint src_samp;
  uint bloom_tex;
  uint bloom_samp;
  uint mode;
  uint enabled;
  uint bloom_enabled;
  uint pad0;
  float inv_width;
  float inv_height;
  float threshold;
  float intensity;
  float exposure;
  float pad1;
};

[[vk::push_constant]]
Post2dPush push;

struct VSOut {
  float4 pos : SV_Position;
  float2 uv : TEXCOORD0;
};

[shader("vertex")] VSOut vertMain(uint vid : SV_VertexID) {
  const float2 uv = float2((vid << 1) & 2, vid & 2);
  VSOut output;
  output.pos = float4(uv * 2.0 - 1.0, 0.0, 1.0);
  output.uv = uv;
  return output;
}

float3 sample_source(float2 uv, uint tex, uint sampler_index) {
  return hierro_texture(tex).Sample(hierro_sampler(sampler_index), uv).rgb;
}

float hash12(float2 p) {
  float3 p3 = frac(float3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return frac((p3.x + p3.y) * p3.z);
}

// Filmic tone curve tuned for Rain World + ONI:
// keeps deep atmospheric indigo shadows rich while preserving crisp luminous
// cyan/gold/rose accents without washing them to flat white.
float3 filmic_grade(float3 x) {
  const float a = 2.42;
  const float b = 0.032;
  const float c = 2.38;
  const float d = 0.56;
  const float e = 0.135;
  return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

[shader("fragment")] float4 fragMain(VSOut input) : SV_Target {
  const float2 texel = float2(push.inv_width, push.inv_height);

  if (push.mode == 0u) {
    // Soft-knee bright-pass prefilter at half resolution with wide cross kernel
    const float2 offsets[5] = {
      float2(-1.25, -1.25),
      float2( 1.25, -1.25),
      float2(-1.25,  1.25),
      float2( 1.25,  1.25),
      float2( 0.0,   0.0),
    };
    float3 sum = float3(0.0, 0.0, 0.0);
    for (int i = 0; i < 5; ++i) {
      sum += max(sample_source(input.uv + offsets[i] * texel, push.src_tex, push.src_samp), 0.0);
    }
    const float3 color = sum / 5.0;
    const float brightness = max(color.r, max(color.g, color.b));
    const float knee = max(push.threshold * 0.55, 1e-4);
    const float soft = clamp(brightness - push.threshold + knee, 0.0, 2.0 * knee);
    const float contribution =
      max((soft * soft) / (4.0 * knee + 1e-4), brightness - push.threshold);
    // Clamp extreme spikes slightly so bloom stays silky rather than blowing out
    const float weight = min(contribution / max(brightness, 1e-4), 2.5);
    return float4(color * max(weight, 0.0), 1.0);
  }

  if (push.mode == 1u || push.mode == 2u) {
    // Wide silky 13-tap separable Gaussian blur for lush Rain World halation
    const float2 axis = push.mode == 1u ? float2(1.0, 0.0) : float2(0.0, 1.0);
    float3 sum = float3(0.0, 0.0, 0.0);
    float weight_sum = 0.0;
    for (int i = -6; i <= 6; ++i) {
      const float fi = float(i);
      const float weight = exp(-0.5 * (fi * fi) / 7.5);
      sum += sample_source(input.uv + axis * texel * (fi * 1.45), push.src_tex, push.src_samp) * weight;
      weight_sum += weight;
    }
    return float4(sum / max(weight_sum, 1e-5), 1.0);
  }

  // Mode 3: Final Rain World stylized composite
  const float2 centered = input.uv - 0.5;
  const float r2 = dot(centered, centered);

  // Ultra-restrained optical chromatic aberration only near screen corners
  const float2 ca_shift = centered * r2 * 0.0026;
  float3 scene;
  scene.r = sample_source(saturate(input.uv + ca_shift), push.src_tex, push.src_samp).r;
  scene.g = sample_source(input.uv, push.src_tex, push.src_samp).g;
  scene.b = sample_source(saturate(input.uv - ca_shift), push.src_tex, push.src_samp).b;

  if (push.enabled == 0u) {
    return float4(saturate(scene), 1.0);
  }

  float3 hdr = scene * push.exposure;

  if (push.bloom_enabled != 0u) {
    const float3 bloom = sample_source(input.uv, push.bloom_tex, push.bloom_samp);
    // Slight cool-teal atmospheric halation bias in the outer glow
    const float3 tinted_bloom = bloom * float3(0.96, 1.01, 1.06);
    hdr += tinted_bloom * push.intensity;
  }

  // Filmic tone mapping
  float3 graded = filmic_grade(hdr);

  // Rain World stylized color grading:
  // Lift deepest shadows into cool slate-indigo, keep midtones clean & punchy,
  // give bright highlights a subtle crispness.
  const float luma = dot(graded, float3(0.2126, 0.7152, 0.0722));
  const float shadow_mask = pow(1.0 - saturate(luma * 2.2), 1.8);
  const float highlight_mask = smoothstep(0.55, 1.0, luma);
  graded += float3(-0.004, 0.005, 0.016) * shadow_mask;
  graded = lerp(graded, graded * float3(1.02, 1.01, 0.99), highlight_mask * 0.35);

  // Clean modern saturation boost (Oxygen Not Included vibrancy without neon mud)
  const float3 luma_vec = float3(luma, luma, luma);
  graded = lerp(luma_vec, graded, 1.12);

  // Gentle Rain World atmospheric vignette
  const float vignette = 1.0 - smoothstep(0.24, 0.92, length(centered * float2(1.18, 1.32)));
  graded *= lerp(0.76, 1.02, vignette);

  // Ultra-fine painterly film grain / anti-banding dither
  const float grain = (hash12(input.pos.xy) - 0.5) * 0.014;
  graded += float3(grain, grain, grain);

  return float4(saturate(graded), 1.0);
}
