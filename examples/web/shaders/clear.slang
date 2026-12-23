import shared.fullscreen;
[shader("vertex")]
float4 vs(uint i : SV_VertexID) : SV_Position { return fullscreen(i); }
// Clears depth inside a layer's viewport (§35: each layer starts with an empty depth buffer).
[shader("fragment")]
float4 fs() : SV_Target { return float4(0.0); }
