struct Material2dFrameUbo {
  float4x4 view_proj;
  float4 viewport_time;
};

struct TowerBgData {
  float4 sky_top;
  float4 sky_mid;
  float4 sky_bottom;
  float4 mist_color;
  float4 accent_cyan;
  float4 accent_warm;
  float4 params; // time, pollution, wave, chant_intensity
  float4 camera; // x, y, zoom, aspect
};

struct Material2dPush {
  Material2dFrameUbo* frame;
  TowerBgData* material;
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
  p = frac(p * float2(123.34, 456.21));
  p += dot(p, p + 45.32);
  return frac(p.x * p.y);
}

float value_noise(float2 p) {
  const float2 i = floor(p);
  const float2 f = frac(p);
  const float2 u = f * f * (3.0 - 2.0 * f);
  const float a = hash21(i);
  const float b = hash21(i + float2(1.0, 0.0));
  const float c = hash21(i + float2(0.0, 1.0));
  const float d = hash21(i + float2(1.0, 1.0));
  return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float fbm(float2 p) {
  float sum = 0.0;
  float amp = 0.5;
  for (int i = 0; i < 4; ++i) {
    sum += value_noise(p) * amp;
    p = p * 2.03 + float2(13.7, 7.1);
    amp *= 0.5;
  }
  return sum;
}

// Smooth anti-aliased monolith spire silhouette with stepped crown.
float spire_mask(float2 p, float center, float half_w, float base_y, float top_y, float spire_h) {
  const float aa = 0.0032;
  const float ax = abs(p.x - center);
  const float body_x = 1.0 - smoothstep(half_w - aa, half_w + aa, ax);
  const float body_y = smoothstep(base_y - aa, base_y + aa, p.y)
    * (1.0 - smoothstep(top_y - aa, top_y + aa, p.y));
  const float body = body_x * body_y;

  // Stepped cornice shoulder
  const float cornice_x = 1.0 - smoothstep(half_w * 1.16 - aa, half_w * 1.16 + aa, ax);
  const float cornice_y = smoothstep(top_y - 0.016, top_y - 0.012, p.y)
    * (1.0 - smoothstep(top_y - 0.002, top_y + 0.002, p.y));
  const float cornice = cornice_x * cornice_y;

  // Tapered gothic roof
  const float t = saturate((p.y - top_y) / max(spire_h, 0.001));
  const float roof_w = half_w * (1.0 - pow(t, 0.85));
  const float roof_x = 1.0 - smoothstep(roof_w - aa, roof_w + aa, ax);
  const float roof_y = smoothstep(top_y - aa, top_y + aa, p.y)
    * (1.0 - smoothstep(top_y + spire_h - aa, top_y + spire_h + aa, p.y));
  const float roof = roof_x * roof_y;

  return max(max(body, cornice), roof);
}

// Pointed gothic arch cutout (returns 1 inside stone, 0 inside arch opening).
float gothic_arcade(float2 p, float spacing, float arch_w, float arch_base, float arch_top) {
  const float cell_x = frac((p.x + spacing * 0.5) / spacing) * spacing - spacing * 0.5;
  const float ax = abs(cell_x);
  const float aa = 0.0035;

  // Below arch spring line: vertical pillar gap
  const float spring_y = arch_top - arch_w * 0.85;
  const float rect_open = (1.0 - smoothstep(arch_w - aa, arch_w + aa, ax))
    * smoothstep(arch_base - aa, arch_base + aa, p.y)
    * (1.0 - smoothstep(spring_y - aa, spring_y + aa, p.y));

  // Pointed ogive top using two offset circles
  const float r = arch_w * 1.42;
  const float offset = r - arch_w;
  const float2 center_l = float2(-offset, spring_y);
  const float2 center_r = float2(offset, spring_y);
  const float d_point = max(length(float2(cell_x, p.y) - center_l), length(float2(cell_x, p.y) - center_r)) - r;
  const float ogive_open = (1.0 - smoothstep(-aa, aa, d_point))
    * smoothstep(spring_y - aa, spring_y + aa, p.y);

  const float opening = max(rect_open, ogive_open);
  const float wall_band = smoothstep(arch_base - aa, arch_base + aa, p.y)
    * (1.0 - smoothstep(arch_top + 0.095 - aa, arch_top + 0.095 + aa, p.y));
  return saturate(wall_band * (1.0 - opening));
}

float chain_strand(float2 p, float x, float base_y, float top_y, float sway) {
  const float offset_x = sin(p.y * 5.0 + sway) * 0.0045;
  const float d = abs(p.x - (x + offset_x));
  const float link = 0.65 + 0.35 * sin(p.y * 190.0);
  return smoothstep(0.0022 * link, 0.0005, d)
    * smoothstep(base_y - 0.01, base_y + 0.01, p.y)
    * (1.0 - smoothstep(top_y - 0.01, top_y + 0.01, p.y));
}

float lit_slit_windows(float2 p, float2 origin, float2 spacing, float2 half_sz, float seed) {
  const float2 rel = (p - origin) / spacing;
  const float2 cell = floor(rel);
  const float2 f = frac(rel) - 0.5;
  const float lit = step(0.46, hash21(cell + seed));
  const float wx = 1.0 - smoothstep(half_sz.x - 0.04, half_sz.x + 0.04, abs(f.x));
  const float wy = 1.0 - smoothstep(half_sz.y - 0.04, half_sz.y + 0.04, abs(f.y));
  return wx * wy * lit * step(0.0, rel.y);
}

[shader("fragment")] float4 fragMain(VSOut input) : SV_Target {
  const TowerBgData mat = *push.material;
  const float time = mat.params.x;
  const float pollution = saturate(mat.params.y);
  const float chant = saturate(mat.params.w);
  const float aspect = max(mat.camera.w, 0.2);

  // uv.y = 1 at top, 0 at bottom; camera.y is Y-down so negate cam.y to match p.y (Y-up).
  const float2 uv = float2(input.uv.x, 1.0 - input.uv.y);
  const float2 p = (uv - 0.5) * float2(aspect, 1.0);
  const float2 cam = float2(mat.camera.x - 640.0, -(mat.camera.y - 360.0)) * 0.00055;

  // 1. Deep Rain World nocturnal atmospheric sky gradient
  float3 sky = lerp(mat.sky_bottom.rgb, mat.sky_mid.rgb, smoothstep(0.05, 0.55, uv.y));
  sky = lerp(sky, mat.sky_top.rgb, smoothstep(0.50, 1.0, uv.y));

  // Soft upper-left celestial moonlit bloom behind the fog
  const float2 moon_pos = float2(-0.32 - cam.x * 0.12, 0.30 - cam.y * 0.08);
  const float moon_dist = length(p - moon_pos);
  const float moon_halo = exp(-moon_dist * moon_dist * 5.2);
  const float moon_core = exp(-moon_dist * moon_dist * 85.0);
  const float3 moon_tint = lerp(mat.accent_cyan.rgb, float3(0.85, 0.22, 0.42), pollution * 0.65);
  sky += moon_tint * moon_halo * 0.24;
  sky += lerp(float3(0.75, 0.92, 1.0), float3(1.0, 0.45, 0.55), pollution * 0.6) * moon_core * 0.42;

  // Subtle layered atmospheric cloud / mist ribbons (ONI/Rain World clean layered bands)
  const float mist_n1 = fbm(float2(p.x * 2.2 + cam.x * 0.15 + time * 0.015, p.y * 3.4));
  const float mist_n2 = fbm(float2(p.x * 4.1 - cam.x * 0.22 - time * 0.022, p.y * 5.2 + 4.0));
  const float mist_band = smoothstep(0.10, 0.52, uv.y) * (1.0 - smoothstep(0.68, 0.98, uv.y));
  const float3 aurora_col = lerp(mat.mist_color.rgb, float3(0.24, 0.05, 0.16), pollution * 0.7);
  sky += aurora_col * smoothstep(0.32, 0.82, mist_n1) * mist_band * 0.48;
  sky += mat.accent_cyan.rgb * smoothstep(0.45, 0.88, mist_n2) * mist_band * (1.0 - pollution * 0.65) * 0.12;

  // Delicate starlight dust in upper vault
  const float2 star_grid = (p + cam * 0.08) * 115.0;
  const float2 star_cell = floor(star_grid);
  const float2 star_local = frac(star_grid) - 0.5;
  const float star_rnd = hash21(star_cell);
  const float star_dot = step(0.986, star_rnd)
    * smoothstep(0.18, 0.02, length(star_local))
    * (0.55 + 0.45 * sin(time * (1.2 + star_rnd * 2.5) + star_rnd * 40.0))
    * smoothstep(0.32, 0.78, uv.y);
  sky += lerp(float3(0.65, 0.88, 1.0), mat.accent_warm.rgb, step(0.993, star_rnd)) * star_dot * 0.55;

  // 2. Giant distant arcane astrolabe behind the towers (ultra-fine architectural rings)
  const float2 astro_p = p - float2(0.06 - cam.x * 0.14, 0.10 - cam.y * 0.10);
  const float ar = length(astro_p);
  const float aa = atan2(astro_p.y, astro_p.x);
  const float ring1 = smoothstep(0.0028, 0.0005, abs(ar - 0.34));
  const float ring2 = smoothstep(0.0020, 0.0004, abs(ar - 0.365));
  const float ring3 = smoothstep(0.0024, 0.0005, abs(ar - 0.24));
  const float ticks1 = smoothstep(0.82, 0.96, abs(cos(aa * 18.0 + time * 0.08)))
    * smoothstep(0.011, 0.002, abs(ar - 0.352));
  const float ticks2 = smoothstep(0.90, 0.99, abs(cos(aa * 6.0 - time * 0.05)))
    * smoothstep(0.055, 0.003, abs(ar - 0.295));
  const float astro_vis = (0.16 + chant * 0.28) * smoothstep(-0.35, 0.25, p.y);
  const float3 astro_col = lerp(mat.accent_cyan.rgb * 0.85, mat.accent_warm.rgb * 0.9, 0.35 + chant * 0.45);
  sky += astro_col * (ring1 * 0.65 + ring2 * 0.35 + ring3 * 0.45 + ticks1 * 0.5 + ticks2 * 0.35) * astro_vis;

  float3 color = sky;

  // 3. Far Parallax Layer: distant cathedral monoliths + faint amber window slits
  const float2 q_far = p + cam * 0.22;
  float far_sil = 0.0;
  far_sil = max(far_sil, spire_mask(q_far, -0.74, 0.068, -0.58, 0.14, 0.17));
  far_sil = max(far_sil, spire_mask(q_far, -0.46, 0.048, -0.58, 0.05, 0.13));
  far_sil = max(far_sil, spire_mask(q_far, -0.14, 0.056, -0.58, -0.02, 0.15));
  far_sil = max(far_sil, spire_mask(q_far,  0.26, 0.052, -0.58, 0.03, 0.14));
  far_sil = max(far_sil, spire_mask(q_far,  0.54, 0.064, -0.58, 0.11, 0.18));
  far_sil = max(far_sil, spire_mask(q_far,  0.80, 0.072, -0.58, 0.18, 0.19));
  // Distant elevated aqueduct bridge connecting far spires
  const float far_bridge = smoothstep(-0.18, -0.174, q_far.y)
    * (1.0 - smoothstep(-0.135, -0.129, q_far.y));
  far_sil = max(far_sil, far_bridge * 0.85);

  const float3 far_col = lerp(mat.sky_mid.rgb * 0.56, mat.mist_color.rgb * 0.38, smoothstep(-0.4, 0.35, uv.y));
  color = lerp(color, far_col, far_sil * 0.86);

  // Subtle warm slit windows on far monoliths
  const float far_win = lit_slit_windows(q_far, float2(-0.80, -0.25), float2(0.026, 0.044), float2(0.09, 0.22), 11.0);
  color += mat.accent_warm.rgb * far_win * far_sil * (0.20 + 0.06 * sin(time * 1.4 + q_far.x * 12.0));

  // Atmospheric mist separator between far and mid layers (Rain World signature depth)
  const float depth_fog_1 = (1.0 - smoothstep(0.05, 0.68, uv.y)) * (0.28 + 0.14 * mist_n1);
  color = lerp(color, aurora_col * 0.85 + moon_tint * 0.10, depth_fog_1 * 0.52);

  // 4. Midground Layer: pointed gothic arcade viaduct & hanging industrial chains
  const float2 q_mid = p + cam * 0.45;
  const float arcade = gothic_arcade(q_mid, 0.34, 0.115, -0.55, 0.22);
  float chains = 0.0;
  chains = max(chains, chain_strand(q_mid, -0.56, -0.50, 0.48, time * 0.55));
  chains = max(chains, chain_strand(q_mid, -0.19, -0.50, 0.48, time * 0.48 + 1.3));
  chains = max(chains, chain_strand(q_mid,  0.22, -0.50, 0.48, time * 0.62 + 2.7));
  chains = max(chains, chain_strand(q_mid,  0.61, -0.50, 0.48, time * 0.44 + 4.1));

  // Subtle left-side moonlight rim on arcade pillars
  const float arcade_rim = saturate(gothic_arcade(q_mid + float2(0.0055, -0.003), 0.34, 0.115, -0.55, 0.22) - arcade);
  const float3 mid_stone = lerp(float3(0.012, 0.018, 0.036), float3(0.024, 0.012, 0.028), pollution * 0.65);
  color = lerp(color, mid_stone, max(arcade * 0.88, chains * 0.72));
  color += moon_tint * arcade_rim * 0.16 * smoothstep(-0.35, 0.35, p.y);

  // 5. Diagonal volumetric shafts of light filtering through the upper arches
  const float ray_coord = p.x * 1.15 - p.y * 0.65 + cam.x * 0.28;
  const float ray_a = pow(saturate(sin(ray_coord * 6.5 + 0.8) * 0.5 + 0.5), 5.0);
  const float ray_b = pow(saturate(sin(ray_coord * 11.2 - 1.4 + time * 0.04) * 0.5 + 0.5), 7.0);
  const float ray_fade = smoothstep(-0.45, 0.45, p.y) * (1.0 - smoothstep(0.42, 0.55, abs(p.x - (-0.12))));
  const float god_ray = (ray_a * 0.65 + ray_b * 0.35) * ray_fade;
  color += lerp(mat.accent_cyan.rgb, mat.accent_warm.rgb, 0.22) * god_ray * (0.11 + chant * 0.05) * (1.0 - pollution * 0.45);

  // Soft abyssal mist rising from the bottom of the tower chasm
  const float chasm_mist = pow(1.0 - smoothstep(0.0, 0.38, uv.y), 1.8);
  const float chasm_wave = 0.75 + 0.25 * fbm(float2(p.x * 3.2 + time * 0.04, uv.y * 4.0));
  const float3 chasm_col = lerp(float3(0.022, 0.048, 0.088), float3(0.095, 0.016, 0.048), pollution * 0.75);
  color = lerp(color, chasm_col, chasm_mist * chasm_wave * 0.62);

  // Pollution subtle atmospheric darkening & crimson shadow shift
  color = lerp(color, color * float3(1.08, 0.74, 0.82) + float3(0.018, 0.002, 0.010), pollution * 0.45);

  color = max(color, float3(0.0, 0.0, 0.0));
  return float4(color, 1.0);
}
