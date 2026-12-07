struct Material2dFrameUbo {
  float4x4 view_proj;
  float4 viewport_time;
};

struct AtmosphereFgData {
  float4 light_color;
  float4 mist_color;
  float4 params; // time, pollution, chant_intensity, flash_intensity
  float4 camera; // x, y, zoom, aspect
};

struct Material2dPush {
  Material2dFrameUbo* frame;
  AtmosphereFgData* material;
  float4 params;
  float2 size;
  float2 pad;
};

[[vk::push_constant]]
Material2dPush push;

struct VSOut {
  float4 pos : SV_Position;
  float2 uv : TEXCOORD0;
};

[shader("vertex")] VSOut vertMain(uint vertex_id : SV_VertexID) {
  const uint corner = vertex_id % 6u;
  float2 local = float2(0.0, 0.0);
  if (corner == 1u) {
    local = float2(1.0, 0.0);
  } else if (corner == 2u || corner == 4u) {
    local = float2(1.0, 1.0);
  } else if (corner == 5u) {
    local = float2(0.0, 1.0);
  }
  VSOut output;
  if (push.params.w > 0.5) {
    output.pos = float4(local * 2.0 - 1.0, 0.0, 1.0);
  } else {
    const float2 world = push.params.xy + (local - 0.5) * push.size;
    output.pos = mul(push.frame->view_proj, float4(world, 0.0, 1.0));
  }
  output.uv = local;
  return output;
}

float hash21(float2 p) {
  p = frac(p * float2(234.34, 435.345));
  p += dot(p, p + 34.23);
  return frac(p.x * p.y);
}

// Rain World-inspired foreground atmospheric veil:
// soft volumetric shafts, bottom abyssal mist, drifting luminous rain-spores,
// and dynamic chant/pollution focus framing.
[shader("fragment")] float4 fragMain(VSOut input) : SV_Target {
  const AtmosphereFgData mat = *push.material;
  const float time = mat.params.x;
  const float pollution = saturate(mat.params.y);
  const float chant = saturate(mat.params.z);
  const float aspect = max(mat.camera.w, 0.2);

  const float2 uv = float2(input.uv.x, 1.0 - input.uv.y);
  const float2 p = (uv - 0.5) * float2(aspect, 1.0);
  const float2 cam = float2(mat.camera.x - 640.0, -(mat.camera.y - 360.0)) * 0.0012;

  // 1. Subtle diagonal foreground light shafts catching the humid tower air
  const float shaft_x = p.x * 1.15 - p.y * 0.55 + cam.x * 0.55;
  const float shaft = pow(saturate(sin(shaft_x * 5.2 + 0.5) * 0.5 + 0.5), 6.0)
    * smoothstep(-0.45, 0.42, p.y);
  const float shaft_alpha = shaft * 0.045 * (1.0 - pollution * 0.4);

  // 2. Drifting atmospheric spores / fine rain-light flecks
  float spore_glow = 0.0;
  for (int layer = 0; layer < 2; ++layer) {
    const float fl = float(layer);
    const float scale = layer == 0 ? 18.0 : 30.0;
    const float2 drift = float2(-0.08 - fl * 0.04, -0.22 - fl * 0.14) * time;
    const float2 sp = (p + cam * (0.7 + fl * 0.4) + drift) * scale;
    const float2 cell = floor(sp);
    const float2 f = frac(sp) - 0.5;
    const float r = hash21(cell + fl * 37.0);
    if (r > 0.88) {
      const float2 jitter = float2(hash21(cell + 19.0) - 0.5, hash21(cell + 73.0) - 0.5) * 0.55;
      const float2 d = f - jitter;
      // Slightly elongated along diagonal fall direction for subtle Rain World drizzle feel
      const float2 rot = float2(d.x * 0.94 - d.y * 0.34, d.x * 0.34 + d.y * 0.94);
      const float dist = length(float2(rot.x * 1.8, rot.y * 0.72));
      const float pulse = 0.65 + 0.35 * sin(time * 2.4 + r * 31.0);
      spore_glow += smoothstep(0.11, 0.015, dist) * pulse * (layer == 0 ? 0.36 : 0.22);
    }
  }

  // 3. Soft low-lying cavern mist along the very bottom border
  const float bottom_mist = pow(1.0 - smoothstep(0.0, 0.22, uv.y), 2.2) * 0.28;

  // 4. Dynamic focus framing during chant mode or high corruption
  const float edge = smoothstep(0.36, 0.96, length(p * float2(0.86, 1.05)));
  const float focus_alpha = edge * (0.14 + chant * 0.28 + pollution * 0.16);

  float3 out_col = float3(0.0, 0.0, 0.0);
  float out_alpha = 0.0;

  // Blend dark focus veil first
  const float3 veil_col = lerp(float3(0.008, 0.014, 0.032), float3(0.075, 0.008, 0.032), pollution * 0.8);
  out_col = veil_col;
  out_alpha = focus_alpha;

  // Blend bottom mist
  const float3 mist_col = lerp(mat.mist_color.rgb, float3(0.12, 0.025, 0.065), pollution * 0.75);
  out_col = lerp(out_col, mist_col, saturate(bottom_mist / max(out_alpha + bottom_mist, 0.001)));
  out_alpha = saturate(out_alpha + bottom_mist * (1.0 - out_alpha));

  // Blend light shaft & floating spores
  const float3 light_col = lerp(mat.light_color.rgb, float3(1.1, 0.35, 0.55), pollution * 0.6);
  const float light_a = saturate(shaft_alpha + spore_glow * 0.45);
  out_col = lerp(out_col, light_col * (1.0 + spore_glow * 1.2), saturate(light_a / max(out_alpha + light_a, 0.001)));
  out_alpha = saturate(out_alpha + light_a * (1.0 - out_alpha));

  return float4(out_col, out_alpha);
}
