module buffers;
// Sizes of bound resources.
public uint elements<T>(StructuredBuffer<T> buffer) { uint n; uint stride; buffer.GetDimensions(n, stride); return n; }
public uint elements<T>(RWStructuredBuffer<T> buffer) { uint n; uint stride; buffer.GetDimensions(n, stride); return n; }
public int2 size(Texture2D<float4> image) { uint w; uint h; image.GetDimensions(w, h); return int2(int(w), int(h)); }
public int3 size(Texture2DArray<float4> image) {
  uint w; uint h; uint layers; image.GetDimensions(w, h, layers); return int3(int(w), int(h), int(layers));
}
