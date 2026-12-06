struct Material2dFrameUbo {
  float4x4 view_proj;
  float4 viewport_time;
};

struct TowerBgData {
  float4 sky_top;
  float4 sky_mid;
  float4 sky_bottom;
  float4 aurora_rose;
  float4 aurora_cyan;
  float4 gold;
  float4 params; // time, pollution, wave, 0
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
  return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453);
}

float tower_body(float2 p, float center, float half_width, float base_y, float top_y) {
  const float ax = abs(p.x - center);
  const float body = step(ax, half_width) * step(base_y, p.y) * step(p.y, top_y);
  const float roof_height = half_width * 2.25;
  const float taper = half_width * (1.0 - saturate((p.y - top_y) / roof_height));
  const float roof =
    step(top_y, p.y) * step(p.y, top_y + roof_height) * step(ax, taper);
  return max(body, roof);
}

float windows(float2 p, float2 origin, float2 spacing, float2 size) {
  const float2 local = (p - origin) / spacing;
  const float2 cell = frac(local) - 0.5;
  const float inside = step(abs(cell.x), size.x) * step(abs(cell.y), size.y);
  return inside * step(0.0, local.x) * step(0.0, local.y);
}

[shader("fragment")] float4 fragMain(VSOut input) : SV_Target {
  const TowerBgData sky = *push.material;
  const float time = sky.params.x;
  const float pollution = saturate(sky.params.y);
  const float wave = max(sky.params.z, 1.0);
  const float aspect = max(sky.camera.w, 0.2);
  const float2 uv = float2(input.uv.x, 1.0 - input.uv.y);
  const float2 p = (uv - 0.5) * float2(aspect, 1.0);

  // Deep violet / twilight indigo sky with a hot rose descent near the horizon.
  const float horizon = smoothstep(0.08, 0.62, uv.y);
  float3 color = lerp(sky.sky_bottom.rgb, sky.sky_mid.rgb, smoothstep(0.0, 0.62, uv.y));
  color = lerp(color, sky.sky_top.rgb, smoothstep(0.55, 1.0, uv.y));

  // Layered aurora ribbons in rose, cyber-cyan and amber.
  const float band_a =
    sin(p.x * 5.8 + sin(p.y * 3.7 + time * 0.22) * 2.2 + time * 0.18);
  const float band_b =
    sin(p.x * 8.2 - p.y * 4.9 + sin(p.x * 2.1 - time * 0.15) * 1.6);
  const float aurora_mask = smoothstep(0.12, 0.42, uv.y) * (1.0 - smoothstep(0.72, 0.96, uv.y));
  const float aurora_a = smoothstep(0.62, 1.0, band_a) * aurora_mask;
  const float aurora_b = smoothstep(0.74, 1.0, band_b) * aurora_mask * 0.8;
  color += sky.aurora_rose.rgb * aurora_a * 0.12;
  color += sky.aurora_cyan.rgb * aurora_b * 0.09;
  const float amber_band = smoothstep(0.9, 1.0, sin(p.x * 3.1 + p.y * 2.4 + time * 0.11)) * aurora_mask;
  color += sky.gold.rgb * amber_band * 0.035;

  // Sparse single-pixel star dust. Step() on a whole cell would produce the
  // ugly square constellations that make the tower look like a debug grid.
  const float2 star_uv = uv * float2(210.0, 120.0);
  const float2 star_cell = floor(star_uv);
  const float2 star_local = frac(star_uv) - 0.5;
  const float star = step(0.986, hash21(star_cell))
    * smoothstep(0.16, 0.01, length(star_local))
    * (0.55 + 0.45 * sin(time * 1.7 + star_cell.x));
  color += sky.gold.rgb * star * 0.9;
  const float2 star_uv_b = uv * float2(83.0, 57.0);
  const float2 star_cell_b = floor(star_uv_b);
  const float2 star_local_b = frac(star_uv_b) - 0.5;
  const float star_b = step(0.991, hash21(star_cell_b + 17.0))
    * smoothstep(0.14, 0.01, length(star_local_b));
  color += sky.aurora_cyan.rgb * star_b * 0.7;

  // Massive gothic tower silhouettes. They are deliberately almost black so
  // the pixel arena and the bloomed magic stay dominant.
  float tower = 0.0;
  // p.y spans [-0.5, 0.5]; towers must live inside that range or the shader
  // ends up drawing only their invisible off-screen spires.
  tower = max(tower, tower_body(p, -0.68, 0.070, -0.58, 0.18));
  tower = max(tower, tower_body(p, -0.84, 0.050, -0.58, 0.08));
  tower = max(tower, tower_body(p, 0.68, 0.065, -0.58, 0.20));
  tower = max(tower, tower_body(p, 0.85, 0.048, -0.58, 0.12));
  tower = max(tower, tower_body(p, 0.0, 0.15, -0.58, 0.50));
  const float tower_shadow = tower * (0.55 + 0.45 * smoothstep(-0.3, 0.9, uv.y));
  color = lerp(color, float3(0.004, 0.002, 0.014), tower_shadow * 0.9);

  // Lit slit windows on the side towers visible around the arena.
  float tower_windows = 0.0;
  tower_windows += windows(p, float2(-0.70, -0.28), float2(0.010, 0.036), float2(0.08, 0.15));
  tower_windows += windows(p, float2(-0.85, -0.34), float2(0.008, 0.032), float2(0.08, 0.15));
  tower_windows += windows(p, float2(0.66, -0.25), float2(0.010, 0.036), float2(0.08, 0.15));
  tower_windows += windows(p, float2(0.84, -0.35), float2(0.008, 0.032), float2(0.08, 0.15));
  tower_windows += windows(p, float2(-0.12, -0.20), float2(0.012, 0.040), float2(0.08, 0.15));
  color += sky.gold.rgb * tower_windows * tower * 0.32;
  const float tower_rim =
    smoothstep(0.008, 0.0, abs(p.x + 0.68) - 0.070)
    + smoothstep(0.008, 0.0, abs(p.x - 0.68) - 0.065)
    + smoothstep(0.006, 0.0, abs(p.x + 0.84) - 0.050)
    + smoothstep(0.006, 0.0, abs(p.x - 0.85) - 0.048);
  color += sky.aurora_cyan.rgb * tower_rim * step(-0.45, p.y) * 0.16;

  // Giant rotating gold / cyan magic circles behind the arena.
  const float2 circle_p = p - float2(0.0, 0.08);
  const float radius = length(circle_p);
  const float angle = atan2(circle_p.y, circle_p.x);
  const float ring_a = smoothstep(0.008, 0.0, abs(radius - 0.29));
  const float ring_b = smoothstep(0.006, 0.0, abs(radius - 0.42));
  const float ring_c = smoothstep(0.006, 0.0, abs(radius - 0.56));
  const float runes_a = step(0.86, abs(cos(angle * 9.0 + time * 0.4))) * ring_a;
  const float runes_b = step(0.91, abs(sin(angle * 14.0 - time * 0.3))) * ring_b;
  color += sky.aurora_cyan.rgb * (ring_a * 0.34 + runes_a * 0.8);
  color += sky.gold.rgb * (ring_b * 0.30 + runes_b * 0.7);
  color += sky.aurora_rose.rgb * ring_c * 0.20;

  // Hexagram spokes.
  const float star_line = step(0.985, abs(cos(angle * 3.0 + 0.45 + sin(time * 0.15))));
  color += sky.gold.rgb * star_line * smoothstep(0.24, 0.0, abs(radius - 0.37)) * 0.24;

  // Chessboard motifs falling through the tower's gravity.
  for (int i = 0; i < 3; ++i) {
    const float fi = float(i);
    const float2 center = float2(
      sin(time * (0.11 + fi * 0.04) + fi * 2.1) * (0.42 + fi * 0.11),
      0.24 + fi * 0.22 + cos(time * (0.09 + fi * 0.03) + fi) * 0.06
    );
    const float2 local = p - center;
    const float diamond = abs(local.x) / (0.08 + fi * 0.012) + abs(local.y) / (0.04 + fi * 0.008);
    const float tile = step(diamond, 1.0) * frac(floor((local.x + local.y) * 130.0) * 0.5) * 2.0;
    color += sky.gold.rgb * tile * 0.035;
  }

  // Corruption pressure: wine red veils and black-gold cracks.
  const float vein = smoothstep(
    0.80,
    1.0,
    abs(sin(p.x * 17.0 + sin(p.y * 10.0 + time * 0.5) * 4.0 + time * 0.3))
  );
  const float vein_b = smoothstep(
    0.86,
    1.0,
    abs(sin(p.y * 21.0 - sin(p.x * 8.0 - time * 0.35) * 3.0))
  );
  const float3 deep_red = float3(0.42, 0.015, 0.12);
  color = lerp(color, color * 0.45 + deep_red * 0.6, pollution * 0.48);
  color += sky.aurora_rose.rgb * (vein * 0.16 + vein_b * 0.10) * pollution;
  color += sky.gold.rgb * vein_b * pollution * 0.035;

  // A slow breathing vignette keeps the edges of the tower alive.
  const float vignette = 1.0 - smoothstep(0.16, 0.75, length(p * float2(0.92, 1.05)));
  color *= 0.72 + vignette * 0.18;
  color += sky.aurora_rose.rgb * 0.006 * sin(time * 0.28 + uv.x * 3.0);
  color = max(color, float3(0.0, 0.0, 0.0));
  color *= 0.62;
  return float4(color, 1.0);
}
