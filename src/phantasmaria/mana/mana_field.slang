struct ManaFieldFrameUbo {
  float4x4 view_proj;
  float4 viewport_time;
};

struct GlowInstanceGpu {
  float4 pos_radius_falloff; // xy = world pos, z = radius, w = falloff power
  float4 color_core;         // rgb = additive linear HDR tint, w = core dot strength
};

struct ManaFieldPush {
  GlowInstanceGpu* instances;
  ManaFieldFrameUbo* frame;
};

[[vk::push_constant]]
ManaFieldPush push;

struct VSOut {
  float4 pos : SV_Position;
  float2 local_uv : TEXCOORD0;
  nointerpolation float4 color_core : TEXCOORD1;
  nointerpolation float falloff : TEXCOORD2;
};

[shader("vertex")] VSOut vertMain(uint vertex_id : SV_VertexID, uint instance_id : SV_InstanceID) {
  const GlowInstanceGpu inst = push.instances[instance_id];
  float2 local = float2(0.0, 0.0);
  const uint corner = vertex_id % 6u;
  if (corner == 1u) {
    local = float2(1.0, 0.0);
  } else if (corner == 2u || corner == 4u) {
    local = float2(1.0, 1.0);
  } else if (corner == 5u) {
    local = float2(0.0, 1.0);
  }

  const float radius = inst.pos_radius_falloff.z;
  const float2 world = inst.pos_radius_falloff.xy + (local - 0.5) * (radius * 2.0);

  VSOut output;
  output.pos = mul(push.frame->view_proj, float4(world, 0.0, 1.0));
  output.local_uv = local;
  output.color_core = inst.color_core;
  output.falloff = inst.pos_radius_falloff.w;
  return output;
}

[shader("fragment")] float4 fragMain(VSOut input) : SV_Target {
  const float2 delta = (input.local_uv - 0.5) * 2.0;
  const float r2 = dot(delta, delta);
  if (r2 >= 1.0) {
    discard;
  }
  const float r = sqrt(r2);
  const float falloff = max(input.falloff, 1.0);
  // Smooth radial gradient reaching exact 0 at r = 1 (zero quad boundary artifact).
  const float cloud = pow(saturate(1.0 - r), falloff);
  float3 rgb = input.color_core.rgb * cloud;

  // Delicate jewel-like center mote for mana particles (matches 30f40d2 fluid core).
  const float core_strength = input.color_core.w;
  if (core_strength > 0.001) {
    const float core = smoothstep(0.075, 0.022, r) * core_strength;
    rgb += (input.color_core.rgb * 12.0 + float3(0.04, 0.14, 0.28)) * core;
  }
  return float4(rgb, 1.0);
}
