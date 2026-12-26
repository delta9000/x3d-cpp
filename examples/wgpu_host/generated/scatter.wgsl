struct _MatrixStorage_float4x4std430_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Transform_std430_0
{
    @align(16) model_0 : _MatrixStorage_float4x4std430_0,
    @align(16) normalModel_0 : _MatrixStorage_float4x4std430_0,
};

struct Update_std430_0
{
    @align(16) transform_0 : Transform_std430_0,
    @align(16) slot_0 : u32,
    @align(4) count_0 : u32,
};

@binding(0) @group(0) var<storage, read> updates_0 : array<Update_std430_0>;

@binding(1) @group(0) var<storage, read_write> transforms_0 : array<Transform_std430_0>;

@compute
@workgroup_size(64, 1, 1)
fn scatter(@builtin(global_invocation_id) id_0 : vec3<u32>)
{
    var _S1 : u32 = id_0.x;
    if((_S1 < (updates_0[i32(0)].count_0)))
    {
        transforms_0[updates_0[_S1].slot_0] = updates_0[_S1].transform_0;
    }
    return;
}

