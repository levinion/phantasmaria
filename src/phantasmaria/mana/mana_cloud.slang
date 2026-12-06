struct Vertex {
  float pos[3];
  float color[3];
  float uv[2];
  float normal[3];
  float tangent[4];
};

struct CustomMaterialFrameUbo {
  float4x4 view;
  float4x4 proj;
  float4 camera_pos;
};

struct ManaCloudData {
  float4 tint;
  float4 params;
};

struct CustomMaterialPush {
  float4x4 model;
  CustomMaterialFrameUbo* frame_ubo;
  ManaCloudData* material_ubo;
};

struct CustomMaterialDrawPush {
  CustomMaterialPush material;
  Vertex* vertices;
  uint* indices;
};

[[vk::push_constant]]
CustomMaterialDrawPush push;

struct VSOutput {
  float4 pos : SV_Position;
  float2 uv : TEXCOORD0;
  float3 world_pos : TEXCOORD1;
};

[shader("vertex")] VSOutput vertMain(uint vertex_id : SV_VertexID) {
  const Vertex vertex = push.vertices[push.indices[vertex_id]];
  const CustomMaterialFrameUbo frame = *push.material.frame_ubo;
  const float4 world =
    mul(push.material.model, float4(vertex.pos[0], vertex.pos[1], vertex.pos[2], 1.0));
  VSOutput output;
  output.pos = mul(frame.proj, mul(frame.view, world));
  output.uv = float2(vertex.uv[0], vertex.uv[1]);
  output.world_pos = world.xyz;
  return output;
}

[shader("fragment")] float4 fragMain(VSOutput input) : SV_Target {
  const ManaCloudData material = *push.material.material_ubo;
  const CustomMaterialFrameUbo frame = *push.material.frame_ubo;
  const float2 centered = input.uv * 2.0 - 1.0;
  const float radius_sq = dot(centered, centered);
  const float softness = clamp(material.params.y, 0.5, 1.5);
  const float halo = exp(-radius_sq * (2.55 + softness * 1.25));
  const float core = exp(-radius_sq * (8.0 + softness * 1.4));
  const float shimmer =
    0.86 + 0.14 * sin(frame.camera_pos.w * 2.3 + input.world_pos.x * 1.7 + input.world_pos.z * 1.3);
  const float ripple =
    0.94
    + 0.06 * sin(input.world_pos.x * 9.1 + frame.camera_pos.w * 2.7)
      * sin(input.world_pos.z * 7.7 - frame.camera_pos.w * 3.3);
  const float3 color =
    material.tint.rgb * (halo * 0.65 + core * 0.78) * material.params.x * shimmer * ripple;
  return float4(color, 0.0);
}
