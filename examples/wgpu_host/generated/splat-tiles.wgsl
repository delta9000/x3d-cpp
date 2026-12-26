struct Splat_std430_0
{
    @align(16) centre_0 : vec2<f32>,
    @align(8) depth_0 : f32,
    @align(4) radius_0 : f32,
    @align(16) conic_0 : vec3<f32>,
    @align(16) color_0 : vec4<f32>,
};

@binding(2) @group(0) var<storage, read> splats_0 : array<Splat_std430_0>;

struct _MatrixStorage_float4x4std140_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Frame_std140_0
{
    @align(16) view_0 : _MatrixStorage_float4x4std140_0,
    @align(16) proj_0 : _MatrixStorage_float4x4std140_0,
    @align(16) counts_0 : vec4<u32>,
    @align(16) viewport_0 : vec4<f32>,
};

@binding(0) @group(0) var<uniform> F_0 : Frame_std140_0;
@binding(6) @group(0) var<storage, read_write> grid_0 : array<atomic<u32>>;

@binding(3) @group(0) var<storage, read_write> src_0 : array<vec2<u32>>;

@binding(5) @group(0) var<storage, read_write> offsets_0 : array<u32>;

struct Params_std140_0
{
    @align(16) step_0 : u32,
};

@binding(1) @group(0) var<uniform> params_0 : Params_std140_0;
@binding(4) @group(0) var<storage, read_write> dst_0 : array<vec2<u32>>;

fn blocks_0( n_0 : u32) -> u32
{
    return (n_0 + u32(128) - u32(1)) / u32(128);
}

struct Box_0
{
     lo_0 : vec2<u32>,
     hi_0 : vec2<u32>,
};

fn Box_x24init_0( lo_1 : vec2<u32>,  hi_1 : vec2<u32>) -> Box_0
{
    var _S1 : Box_0;
    _S1.lo_0 = lo_1;
    _S1.hi_0 = hi_1;
    return _S1;
}

fn box_0( s_0 : ptr<function, Splat_std430_0>) -> Box_0
{
    var _S2 : vec2<f32> = vec2<f32>((*s_0).radius_0);
    var _S3 : vec2<f32> = vec2<f32>(0.0f);
    var _S4 : vec2<u32> = vec2<u32>(clamp((*s_0).centre_0 + _S2, _S3, F_0.viewport_0.xy - vec2<f32>(1.0f)));
    return Box_x24init_0(min(_S4, vec2<u32>(max(_S3, (*s_0).centre_0 - _S2))), _S4);
}

fn area_0( b_0 : Box_0,  shift_0 : u32) -> u32
{
    var _S5 : vec2<u32> = vec2<u32>(shift_0);
    var _S6 : vec2<u32> = (((b_0.hi_0) >> (_S5))) - (((b_0.lo_0) >> (_S5))) + vec2<u32>(u32(1));
    return _S6.x * _S6.y;
}

fn elements_0() -> u32
{
    var _S7 : vec2<u32> = vec2<u32>(arrayLength(&splats_0), 48);
    return _S7.x;
}

@compute
@workgroup_size(64, 1, 1)
fn measure(@builtin(global_invocation_id) gid_0 : vec3<u32>)
{
    var k_0 : u32;
    var _S8 : u32 = elements_0();
    var _S9 : u32 = gid_0.x;
    if((_S9 >= (blocks_0(_S8))))
    {
        return;
    }
    var sums_0 : array<u32, i32(12)>;
    sums_0[i32(0)] = u32(0);
    sums_0[i32(1)] = u32(0);
    sums_0[i32(2)] = u32(0);
    sums_0[i32(3)] = u32(0);
    sums_0[i32(4)] = u32(0);
    sums_0[i32(5)] = u32(0);
    sums_0[i32(6)] = u32(0);
    sums_0[i32(7)] = u32(0);
    sums_0[i32(8)] = u32(0);
    sums_0[i32(9)] = u32(0);
    sums_0[i32(10)] = u32(0);
    sums_0[i32(11)] = u32(0);
    var i_0 : u32 = _S9 * u32(128);
    loop
    {
        if((i_0 < (min(_S8, (_S9 + u32(1)) * u32(128)))))
        {
        }
        else
        {
            break;
        }
        if((splats_0[i_0].radius_0) == 0.0f)
        {
            i_0 = i_0 + u32(1);
            continue;
        }
        var _S10 : Splat_std430_0 = splats_0[i_0];
        var _S11 : Box_0 = box_0(&(_S10));
        k_0 = u32(0);
        loop
        {
            if((k_0 < u32(12)))
            {
            }
            else
            {
                break;
            }
            sums_0[k_0] = sums_0[k_0] + area_0(_S11, u32(4) + k_0);
            k_0 = k_0 + u32(1);
        }
        i_0 = i_0 + u32(1);
    }
    k_0 = u32(0);
    loop
    {
        if((k_0 < u32(12)))
        {
        }
        else
        {
            break;
        }
        var _S12 : u32 = u32(3) + u32(2) * k_0;
        var _S13 : u32 = k_0;
        var _S14 : u32 = atomicAdd(&(grid_0[_S12]), sums_0[_S13]);
        if((_S14 > (~sums_0[_S13])))
        {
            var _S15 : u32 = atomicAdd(&(grid_0[_S12 + u32(1)]), u32(1));
        }
        k_0 = k_0 + u32(1);
    }
    return;
}

fn elements_1() -> u32
{
    var _S16 : vec2<u32> = vec2<u32>(arrayLength(&src_0), 8);
    return _S16.x;
}

@compute
@workgroup_size(1, 1, 1)
fn choose()
{
    var k_1 : u32 = u32(0);
    loop
    {
        var _S17 : bool;
        if((k_1 < u32(11)))
        {
            var _S18 : u32 = u32(3) + u32(2) * k_1;
            var _S19 : u32 = atomicLoad(&(grid_0[_S18 + u32(1)]));
            if(_S19 != u32(0))
            {
                _S17 = true;
            }
            else
            {
                var _S20 : u32 = atomicLoad(&(grid_0[_S18]));
                var _S21 : u32 = elements_1();
                _S17 = (_S20 > _S21);
            }
        }
        else
        {
            _S17 = false;
        }
        if(_S17)
        {
        }
        else
        {
            break;
        }
        k_1 = k_1 + u32(1);
    }
    var _S22 : u32 = u32(4) + k_1;
    atomicStore(&(grid_0[u32(0)]), _S22);
    atomicStore(&(grid_0[u32(1)]), (((u32(F_0.viewport_0.x) - u32(1)) >> (_S22))) + u32(1));
    var _S23 : u32 = atomicLoad(&(grid_0[u32(3) + u32(2) * k_1]));
    atomicStore(&(grid_0[u32(2)]), _S23);
    return;
}

@compute
@workgroup_size(64, 1, 1)
fn count(@builtin(global_invocation_id) gid_1 : vec3<u32>)
{
    var _S24 : u32 = elements_0();
    var _S25 : u32 = gid_1.x;
    if((_S25 >= (blocks_0(_S24))))
    {
        return;
    }
    var i_1 : u32 = _S25 * u32(128);
    var sum_0 : u32 = u32(0);
    loop
    {
        if((i_1 < (min(_S24, (_S25 + u32(1)) * u32(128)))))
        {
        }
        else
        {
            break;
        }
        if(((splats_0[i_1].radius_0) > 0.0f))
        {
            var _S26 : Splat_std430_0 = splats_0[i_1];
            var _S27 : Box_0 = box_0(&(_S26));
            var _S28 : u32 = atomicLoad(&(grid_0[u32(0)]));
            sum_0 = sum_0 + area_0(_S27, _S28);
        }
        i_1 = i_1 + u32(1);
    }
    offsets_0[_S25] = sum_0;
    return;
}

var<workgroup> sums_1 : array<vec2<u32>, i32(256)>;

fn scan_0( lane_0 : u32,  value_0 : vec2<u32>) -> vec2<u32>
{
    var stride_0 : u32 = u32(1);
    var sum_1 : vec2<u32> = value_0;
    loop
    {
        if((stride_0 < u32(256)))
        {
        }
        else
        {
            break;
        }
        sums_1[lane_0] = sum_1;
        workgroupBarrier();
        if((lane_0 >= stride_0))
        {
            sum_1 = sum_1 + sums_1[lane_0 - stride_0];
        }
        workgroupBarrier();
        stride_0 = stride_0 * u32(2);
    }
    sums_1[lane_0] = sum_1;
    workgroupBarrier();
    return sum_1 - value_0;
}

@compute
@workgroup_size(256, 1, 1)
fn prefix(@builtin(local_invocation_index) lane_1 : u32)
{
    var _S29 : u32 = elements_0();
    var _S30 : u32 = blocks_0(_S29);
    var n_1 : u32;
    if(((params_0.step_0) > u32(0)))
    {
        var _S31 : u32 = atomicLoad(&(grid_0[u32(2)]));
        n_1 = u32(16) * blocks_0(_S31);
    }
    else
    {
        n_1 = _S30;
    }
    var _S32 : u32 = n_1 / u32(256);
    var _S33 : u32 = n_1 % u32(256);
    var _S34 : u32 = lane_1 * _S32 + min(lane_1, _S33);
    var _S35 : u32 = _S34 + _S32 + select(u32(0), u32(1), (lane_1 < _S33));
    var i_2 : u32 = _S34;
    var total_0 : u32 = u32(0);
    loop
    {
        if((i_2 < _S35))
        {
        }
        else
        {
            break;
        }
        var total_1 : u32 = total_0 + offsets_0[i_2];
        i_2 = i_2 + u32(1);
        total_0 = total_1;
    }
    var _S36 : vec2<u32> = scan_0(lane_1, vec2<u32>(total_0, u32(0)));
    var _S37 : u32 = _S36.x;
    i_2 = _S34;
    var pos_0 : u32 = _S37;
    loop
    {
        if((i_2 < _S35))
        {
        }
        else
        {
            break;
        }
        var _S38 : u32 = offsets_0[i_2];
        offsets_0[i_2] = pos_0;
        var pos_1 : u32 = pos_0 + _S38;
        i_2 = i_2 + u32(1);
        pos_0 = pos_1;
    }
    return;
}

@compute
@workgroup_size(64, 1, 1)
fn emit(@builtin(global_invocation_id) gid_2 : vec3<u32>)
{
    var _S39 : u32 = elements_0();
    var _S40 : u32 = gid_2.x;
    if((_S40 >= (blocks_0(_S39))))
    {
        return;
    }
    var i_3 : u32 = _S40 * u32(128);
    var pos_2 : u32 = offsets_0[_S40];
    loop
    {
        if((i_3 < (min(_S39, (_S40 + u32(1)) * u32(128)))))
        {
        }
        else
        {
            break;
        }
        var pos_3 : u32;
        if((splats_0[i_3].radius_0) == 0.0f)
        {
            pos_3 = pos_2;
            i_3 = i_3 + u32(1);
            pos_2 = pos_3;
            continue;
        }
        var _S41 : Splat_std430_0 = splats_0[i_3];
        var _S42 : Box_0 = box_0(&(_S41));
        var _S43 : u32 = atomicLoad(&(grid_0[u32(0)]));
        var _S44 : vec2<u32> = ((_S42.lo_0) >> (vec2<u32>(_S43)));
        var _S45 : u32 = atomicLoad(&(grid_0[u32(0)]));
        var _S46 : vec2<u32> = ((_S42.hi_0) >> (vec2<u32>(_S45)));
        var y_0 : u32 = _S44.y;
        pos_3 = pos_2;
        loop
        {
            if((y_0 <= (_S46.y)))
            {
            }
            else
            {
                break;
            }
            var x_0 : u32 = _S44.x;
            loop
            {
                if((x_0 <= (_S46.x)))
                {
                }
                else
                {
                    break;
                }
                var _S47 : u32 = pos_3;
                var _S48 : u32 = atomicLoad(&(grid_0[u32(1)]));
                src_0[_S47] = vec2<u32>(y_0 * _S48 + x_0, i_3);
                var _S49 : u32 = pos_3 + u32(1);
                x_0 = x_0 + u32(1);
                pos_3 = _S49;
            }
            y_0 = y_0 + u32(1);
        }
        i_3 = i_3 + u32(1);
        pos_2 = pos_3;
    }
    return;
}

fn digit_0( tile_0 : u32) -> u32
{
    return (((tile_0 >> ((u32(4) * (params_0.step_0 - u32(1)))))) & (u32(15)));
}

@compute
@workgroup_size(64, 1, 1)
fn histogram(@builtin(global_invocation_id) gid_3 : vec3<u32>)
{
    var _S50 : u32 = atomicLoad(&(grid_0[u32(2)]));
    var _S51 : u32 = blocks_0(_S50);
    var _S52 : u32 = gid_3.x;
    if((_S52 >= _S51))
    {
        return;
    }
    var counts_1 : array<u32, i32(16)>;
    counts_1[i32(0)] = u32(0);
    counts_1[i32(1)] = u32(0);
    counts_1[i32(2)] = u32(0);
    counts_1[i32(3)] = u32(0);
    counts_1[i32(4)] = u32(0);
    counts_1[i32(5)] = u32(0);
    counts_1[i32(6)] = u32(0);
    counts_1[i32(7)] = u32(0);
    counts_1[i32(8)] = u32(0);
    counts_1[i32(9)] = u32(0);
    counts_1[i32(10)] = u32(0);
    counts_1[i32(11)] = u32(0);
    counts_1[i32(12)] = u32(0);
    counts_1[i32(13)] = u32(0);
    counts_1[i32(14)] = u32(0);
    counts_1[i32(15)] = u32(0);
    var i_4 : u32 = _S52 * u32(128);
    loop
    {
        var _S53 : u32 = atomicLoad(&(grid_0[u32(2)]));
        if((i_4 < (min(_S53, (_S52 + u32(1)) * u32(128)))))
        {
        }
        else
        {
            break;
        }
        counts_1[digit_0(src_0[i_4].x)] = counts_1[digit_0(src_0[i_4].x)] + u32(1);
        i_4 = i_4 + u32(1);
    }
    var d_0 : u32 = u32(0);
    loop
    {
        if((d_0 < u32(16)))
        {
        }
        else
        {
            break;
        }
        offsets_0[d_0 * _S51 + _S52] = counts_1[d_0];
        d_0 = d_0 + u32(1);
    }
    return;
}

@compute
@workgroup_size(64, 1, 1)
fn scatter(@builtin(global_invocation_id) gid_4 : vec3<u32>)
{
    var _S54 : u32 = atomicLoad(&(grid_0[u32(2)]));
    var _S55 : u32 = blocks_0(_S54);
    var _S56 : u32 = gid_4.x;
    if((_S56 >= _S55))
    {
        return;
    }
    var pos_4 : array<u32, i32(16)>;
    pos_4[i32(0)] = u32(0);
    pos_4[i32(1)] = u32(0);
    pos_4[i32(2)] = u32(0);
    pos_4[i32(3)] = u32(0);
    pos_4[i32(4)] = u32(0);
    pos_4[i32(5)] = u32(0);
    pos_4[i32(6)] = u32(0);
    pos_4[i32(7)] = u32(0);
    pos_4[i32(8)] = u32(0);
    pos_4[i32(9)] = u32(0);
    pos_4[i32(10)] = u32(0);
    pos_4[i32(11)] = u32(0);
    pos_4[i32(12)] = u32(0);
    pos_4[i32(13)] = u32(0);
    pos_4[i32(14)] = u32(0);
    pos_4[i32(15)] = u32(0);
    var d_1 : u32 = u32(0);
    loop
    {
        if((d_1 < u32(16)))
        {
        }
        else
        {
            break;
        }
        pos_4[d_1] = offsets_0[d_1 * _S55 + _S56];
        d_1 = d_1 + u32(1);
    }
    var i_5 : u32 = _S56 * u32(128);
    loop
    {
        var _S57 : u32 = atomicLoad(&(grid_0[u32(2)]));
        if((i_5 < (min(_S57, (_S56 + u32(1)) * u32(128)))))
        {
        }
        else
        {
            break;
        }
        var _S58 : u32 = digit_0(src_0[i_5].x);
        dst_0[pos_4[_S58]] = src_0[i_5];
        pos_4[_S58] = pos_4[_S58] + u32(1);
        i_5 = i_5 + u32(1);
    }
    return;
}

@compute
@workgroup_size(64, 1, 1)
fn ranges(@builtin(global_invocation_id) gid_5 : vec3<u32>)
{
    var _S59 : u32 = atomicLoad(&(grid_0[u32(2)]));
    var _S60 : u32 = gid_5.x;
    var i_6 : u32 = _S60 * u32(128);
    loop
    {
        if((i_6 < (min(_S59, (_S60 + u32(1)) * u32(128)))))
        {
        }
        else
        {
            break;
        }
        var _S61 : u32 = src_0[i_6].x;
        var _S62 : bool;
        if(i_6 == u32(0))
        {
            _S62 = true;
        }
        else
        {
            _S62 = (src_0[i_6 - u32(1)].x) != _S61;
        }
        if(_S62)
        {
            atomicStore(&(grid_0[u32(28) + u32(2) * _S61]), i_6);
        }
        var _S63 : u32 = i_6 + u32(1);
        var _S64 : bool;
        if(_S63 == _S59)
        {
            _S64 = true;
        }
        else
        {
            _S64 = (src_0[_S63].x) != _S61;
        }
        if(_S64)
        {
            atomicStore(&(grid_0[u32(28) + u32(2) * _S61 + u32(1)]), _S63);
        }
        i_6 = _S63;
    }
    return;
}

