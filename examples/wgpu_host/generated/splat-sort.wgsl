@binding(3) @group(0) var<storage, read_write> src_0 : array<vec2<u32>>;

@binding(2) @group(0) var<storage, read> centres_0 : array<vec4<f32>>;

@binding(1) @group(0) var<uniform> eye_0 : vec4<f32>;
struct Params_std140_0
{
    @align(16) step_0 : u32,
    @align(4) tiles_0 : u32,
    @align(8) capacity_0 : u32,
    @align(4) depth_0 : u32,
};

@binding(0) @group(0) var<uniform> params_0 : Params_std140_0;
@binding(5) @group(0) var<storage, read_write> offsets_0 : array<u32>;

@binding(4) @group(0) var<storage, read_write> dst_0 : array<vec2<u32>>;

@binding(7) @group(0) var<storage, read_write> jobs_0 : array<atomic<u32>>;

@binding(8) @group(0) var<storage, read_write> nextLevel_0 : array<atomic<u32>>;

struct Stops_std430_0
{
    @align(4) left_0 : u32,
    @align(4) right_0 : u32,
};

@binding(6) @group(0) var<storage, read_write> scratch_0 : array<Stops_std430_0>;

fn elements_0() -> u32
{
    var _S1 : vec2<u32> = vec2<u32>(arrayLength(&src_0), 8);
    return _S1.x;
}

@compute
@workgroup_size(256, 1, 1)
fn keys(@builtin(global_invocation_id) gid_0 : vec3<u32>)
{
    var _S2 : u32 = gid_0.x;
    var _S3 : u32 = elements_0();
    if((_S2 >= _S3))
    {
        return;
    }
    var _S4 : vec3<f32> = centres_0[_S2].xyz - eye_0.xyz;
    var _S5 : vec3<f32> = abs(_S4 * _S4);
    src_0[_S2] = vec2<u32>((bitcast<u32>((abs(_S5.x + _S5.y) + _S5.z))), _S2);
    return;
}

fn digit_0( key_0 : u32) -> u32
{
    return u32(15) - ((((key_0 >> ((u32(4) * params_0.step_0)))) & (u32(15))));
}

@compute
@workgroup_size(64, 1, 1)
fn histogram(@builtin(global_invocation_id) gid_1 : vec3<u32>)
{
    var _S6 : u32 = gid_1.x;
    if((_S6 >= (params_0.tiles_0)))
    {
        return;
    }
    var _S7 : u32 = (_S6 + u32(1)) * u32(128);
    var _S8 : u32 = elements_0();
    var _S9 : u32 = min(_S7, _S8);
    var counts_0 : array<u32, i32(16)>;
    counts_0[i32(0)] = u32(0);
    counts_0[i32(1)] = u32(0);
    counts_0[i32(2)] = u32(0);
    counts_0[i32(3)] = u32(0);
    counts_0[i32(4)] = u32(0);
    counts_0[i32(5)] = u32(0);
    counts_0[i32(6)] = u32(0);
    counts_0[i32(7)] = u32(0);
    counts_0[i32(8)] = u32(0);
    counts_0[i32(9)] = u32(0);
    counts_0[i32(10)] = u32(0);
    counts_0[i32(11)] = u32(0);
    counts_0[i32(12)] = u32(0);
    counts_0[i32(13)] = u32(0);
    counts_0[i32(14)] = u32(0);
    counts_0[i32(15)] = u32(0);
    var i_0 : u32 = _S6 * u32(128);
    loop
    {
        if((i_0 < _S9))
        {
        }
        else
        {
            break;
        }
        counts_0[digit_0(src_0[i_0].x)] = counts_0[digit_0(src_0[i_0].x)] + u32(1);
        i_0 = i_0 + u32(1);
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
        offsets_0[d_0 * params_0.tiles_0 + _S6] = counts_0[d_0];
        d_0 = d_0 + u32(1);
    }
    return;
}

var<workgroup> sums_0 : array<vec2<u32>, i32(256)>;

fn scan_0( lane_0 : u32,  value_0 : vec2<u32>) -> vec2<u32>
{
    var stride_0 : u32 = u32(1);
    var sum_0 : vec2<u32> = value_0;
    loop
    {
        if((stride_0 < u32(256)))
        {
        }
        else
        {
            break;
        }
        sums_0[lane_0] = sum_0;
        workgroupBarrier();
        if((lane_0 >= stride_0))
        {
            sum_0 = sum_0 + sums_0[lane_0 - stride_0];
        }
        workgroupBarrier();
        stride_0 = stride_0 * u32(2);
    }
    sums_0[lane_0] = sum_0;
    workgroupBarrier();
    return sum_0 - value_0;
}

@compute
@workgroup_size(256, 1, 1)
fn prefix(@builtin(local_invocation_index) lane_1 : u32)
{
    var _S10 : u32 = u32(16) * params_0.tiles_0;
    var _S11 : u32 = lane_1 * _S10 / u32(256);
    var _S12 : u32 = (lane_1 + u32(1)) * _S10 / u32(256);
    var i_1 : u32 = _S11;
    var total_0 : u32 = u32(0);
    loop
    {
        if((i_1 < _S12))
        {
        }
        else
        {
            break;
        }
        var total_1 : u32 = total_0 + offsets_0[i_1];
        i_1 = i_1 + u32(1);
        total_0 = total_1;
    }
    var _S13 : vec2<u32> = scan_0(lane_1, vec2<u32>(total_0, u32(0)));
    var _S14 : u32 = _S13.x;
    i_1 = _S11;
    var pos_0 : u32 = _S14;
    loop
    {
        if((i_1 < _S12))
        {
        }
        else
        {
            break;
        }
        var _S15 : u32 = offsets_0[i_1];
        offsets_0[i_1] = pos_0;
        var pos_1 : u32 = pos_0 + _S15;
        i_1 = i_1 + u32(1);
        pos_0 = pos_1;
    }
    return;
}

@compute
@workgroup_size(64, 1, 1)
fn scatter(@builtin(global_invocation_id) gid_2 : vec3<u32>)
{
    var _S16 : u32 = gid_2.x;
    if((_S16 >= (params_0.tiles_0)))
    {
        return;
    }
    var pos_2 : array<u32, i32(16)>;
    pos_2[i32(0)] = u32(0);
    pos_2[i32(1)] = u32(0);
    pos_2[i32(2)] = u32(0);
    pos_2[i32(3)] = u32(0);
    pos_2[i32(4)] = u32(0);
    pos_2[i32(5)] = u32(0);
    pos_2[i32(6)] = u32(0);
    pos_2[i32(7)] = u32(0);
    pos_2[i32(8)] = u32(0);
    pos_2[i32(9)] = u32(0);
    pos_2[i32(10)] = u32(0);
    pos_2[i32(11)] = u32(0);
    pos_2[i32(12)] = u32(0);
    pos_2[i32(13)] = u32(0);
    pos_2[i32(14)] = u32(0);
    pos_2[i32(15)] = u32(0);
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
        pos_2[d_1] = offsets_0[d_1 * params_0.tiles_0 + _S16];
        d_1 = d_1 + u32(1);
    }
    var _S17 : u32 = (_S16 + u32(1)) * u32(128);
    var _S18 : u32 = elements_0();
    var _S19 : u32 = min(_S17, _S18);
    var i_2 : u32 = _S16 * u32(128);
    loop
    {
        if((i_2 < _S19))
        {
        }
        else
        {
            break;
        }
        var _S20 : u32 = digit_0(src_0[i_2].x);
        dst_0[pos_2[_S20]] = src_0[i_2];
        pos_2[_S20] = pos_2[_S20] + u32(1);
        i_2 = i_2 + u32(1);
    }
    return;
}

fn enqueue_0( lo_0 : u32,  hi_0 : u32,  depth_1 : u32)
{
    var _S21 : bool;
    if(((hi_0 - lo_0) <= u32(1024)))
    {
        _S21 = true;
    }
    else
    {
        _S21 = depth_1 == (params_0.depth_0);
    }
    var slot_0 : u32;
    if(_S21)
    {
        var _S22 : u32 = u32(2) * params_0.capacity_0;
        var _S23 : u32 = atomicAdd(&(jobs_0[i32(0)]), u32(1));
        slot_0 = _S22 + _S23;
    }
    else
    {
        var _S24 : u32 = depth_1 % u32(2) * params_0.capacity_0;
        var _S25 : u32 = atomicAdd(&(nextLevel_0[u32(3) * depth_1]), u32(1));
        slot_0 = _S24 + _S25;
    }
    var _S26 : u32 = u32(4) + u32(4) * slot_0;
    atomicStore(&(jobs_0[_S26]), lo_0);
    atomicStore(&(jobs_0[_S26 + u32(1)]), hi_0);
    atomicStore(&(jobs_0[_S26 + u32(2)]), depth_1);
    return;
}

@compute
@workgroup_size(256, 1, 1)
fn ties(@builtin(global_invocation_id) gid_3 : vec3<u32>)
{
    var _S27 : u32 = gid_3.x;
    var _S28 : u32 = elements_0();
    if((_S27 >= _S28))
    {
        return;
    }
    var _S29 : vec2<u32> = src_0[_S27];
    var _S30 : bool;
    if((_S27 > u32(0)))
    {
        _S30 = (src_0[_S27 - u32(1)].x) == (_S29.x);
    }
    else
    {
        _S30 = false;
    }
    if(_S30)
    {
        _S30 = true;
    }
    else
    {
        var _S31 : u32 = _S27 + u32(1);
        if((_S31 < _S28))
        {
            _S30 = (src_0[_S31].x) == (_S29.x);
        }
        else
        {
            _S30 = false;
        }
    }
    var _S32 : u32 = _S29.y;
    dst_0[_S32] = vec2<u32>(_S29.x, (_S32 | (select(u32(0), u32(2147483648), _S30))));
    if(_S27 == u32(0))
    {
        enqueue_0(u32(0), _S28, u32(0));
    }
    return;
}

fn range_0( slot_1 : u32) -> vec3<u32>
{
    var _S33 : u32 = u32(4) + u32(4) * slot_1;
    var _S34 : u32 = atomicLoad(&(jobs_0[_S33]));
    var _S35 : u32 = atomicLoad(&(jobs_0[_S33 + u32(1)]));
    var _S36 : u32 = atomicLoad(&(jobs_0[_S33 + u32(2)]));
    return vec3<u32>(_S34, _S35, _S36);
}

fn exchange_0( i_3 : u32,  j_0 : u32)
{
    var _S37 : vec2<u32> = dst_0[i_3];
    dst_0[i_3] = dst_0[j_0];
    dst_0[j_0] = _S37;
    return;
}

fn movePivot_0( lo_1 : u32,  hi_1 : u32) -> u32
{
    var _S38 : u32 = lo_1 + u32(1);
    var _S39 : u32 = (lo_1 + hi_1) / u32(2);
    var _S40 : u32 = hi_1 - u32(1);
    var _S41 : u32 = dst_0[_S38].x;
    var _S42 : u32 = dst_0[_S39].x;
    var _S43 : u32 = dst_0[_S40].x;
    var p_0 : u32;
    if((_S41 > _S42))
    {
        if((_S42 <= _S43))
        {
            p_0 = select(_S38, _S40, (_S41 > _S43));
        }
        else
        {
            p_0 = _S39;
        }
    }
    else
    {
        if((_S41 > _S43))
        {
            p_0 = _S38;
        }
        else
        {
            if((_S42 > _S43))
            {
                p_0 = _S40;
            }
            else
            {
                p_0 = _S39;
            }
        }
    }
    exchange_0(lo_1, p_0);
    return dst_0[lo_1].x;
}

var<workgroup> pivot_0 : u32;

var<workgroup> cut_0 : atomic<u32>;

var<workgroup> marked_0 : atomic<u32>;

@compute
@workgroup_size(256, 1, 1)
fn partitionRange(@builtin(workgroup_id) group_0 : vec3<u32>, @builtin(local_invocation_index) lane_2 : u32)
{
    var _S44 : u32 = params_0.step_0;
    var _S45 : vec3<u32> = range_0(params_0.step_0 % u32(2) * params_0.capacity_0 + group_0.x);
    var _S46 : u32 = _S45.x;
    var _S47 : u32 = _S45.y;
    var _S48 : bool = lane_2 == u32(0);
    if(_S48)
    {
        var _S49 : u32 = movePivot_0(_S46, _S47);
        pivot_0 = _S49;
        atomicStore(&(cut_0), _S47);
    }
    storageBarrier(); textureBarrier(); workgroupBarrier();;
    var _S50 : u32 = (_S47 - _S46 - u32(1) + u32(255)) / u32(256);
    var _S51 : u32 = _S46 + u32(1) + lane_2 * _S50;
    var _S52 : u32 = min(_S47, _S51 + _S50);
    var _S53 : vec2<u32> = vec2<u32>(u32(0));
    var i_4 : u32 = _S51;
    var counts_1 : vec2<u32> = _S53;
    var flags_0 : u32 = u32(0);
    loop
    {
        if((i_4 < _S52))
        {
        }
        else
        {
            break;
        }
        var _S54 : u32 = dst_0[i_4].x;
        var counts_2 : vec2<u32> = counts_1 + vec2<u32>(select(u32(0), u32(1), (_S54 <= pivot_0)), select(u32(0), u32(1), (_S54 >= pivot_0)));
        var flags_1 : u32 = (flags_0 | ((dst_0[i_4].y)));
        i_4 = i_4 + u32(1);
        counts_1 = counts_2;
        flags_0 = flags_1;
    }
    if(_S48)
    {
        flags_0 = (flags_0 | ((dst_0[_S46].y)));
    }
    if(((flags_0 & (u32(2147483648)))) != u32(0))
    {
        var _S55 : u32 = atomicOr(&(marked_0), u32(1));
    }
    var _S56 : vec2<u32> = scan_0(lane_2, counts_1);
    var _S57 : vec2<u32> = sums_0[i32(255)];
    var _S58 : u32 = _S46 + _S56.x;
    var _S59 : u32 = sums_0[i32(255)].y;
    var _S60 : u32 = _S46 + _S59 - _S56.y;
    i_4 = _S51;
    var left_1 : u32 = _S58;
    var right_1 : u32 = _S60;
    loop
    {
        if((i_4 < _S52))
        {
        }
        else
        {
            break;
        }
        var _S61 : u32 = dst_0[i_4].x;
        if((_S61 <= pivot_0))
        {
            scratch_0[left_1].left_0 = i_4;
            left_1 = left_1 + u32(1);
        }
        if((_S61 >= pivot_0))
        {
            var right_2 : u32 = right_1 - u32(1);
            scratch_0[right_2].right_0 = i_4;
            right_1 = right_2;
        }
        i_4 = i_4 + u32(1);
    }
    storageBarrier(); textureBarrier(); workgroupBarrier();;
    var first_0 : u32 = _S47;
    var j_1 : u32 = lane_2;
    loop
    {
        if((j_1 < (_S57.x)))
        {
        }
        else
        {
            break;
        }
        var _S62 : u32 = _S46 + j_1;
        var _S63 : u32 = scratch_0[_S62].left_0;
        var b_0 : u32;
        if((j_1 < _S59))
        {
            b_0 = scratch_0[_S62].right_0;
        }
        else
        {
            b_0 = _S46;
        }
        if((_S63 < b_0))
        {
            exchange_0(_S63, b_0);
        }
        var _S64 : u32 = min(first_0, max(_S63, b_0));
        var j_2 : u32 = j_1 + u32(256);
        first_0 = _S64;
        j_1 = j_2;
    }
    var _S65 : u32 = atomicMin(&(cut_0), first_0);
    workgroupBarrier();
    var _S66 : bool;
    if(_S48)
    {
        var _S67 : u32 = atomicLoad(&(marked_0));
        _S66 = _S67 != u32(0);
    }
    else
    {
        _S66 = false;
    }
    if(_S66)
    {
        var _S68 : u32 = atomicLoad(&(cut_0));
        var _S69 : u32 = _S44 + u32(1);
        enqueue_0(_S46, _S68, _S69);
        enqueue_0(_S68, _S47, _S69);
    }
    return;
}

fn sift_0( lo_2 : u32,  top_0 : u32,  end_0 : u32)
{
    var i_5 : u32 = top_0;
    loop
    {
        var _S70 : u32 = u32(2) * i_5 + u32(1);
        if((_S70 < end_0))
        {
        }
        else
        {
            break;
        }
        var _S71 : u32 = _S70 + u32(1);
        var _S72 : bool;
        if((_S71 < end_0))
        {
            var _S73 : u32 = lo_2 + _S70;
            _S72 = ((dst_0[_S73 + u32(1)].x) <= (dst_0[_S73].x));
        }
        else
        {
            _S72 = false;
        }
        var c_0 : u32;
        if(_S72)
        {
            c_0 = _S71;
        }
        else
        {
            c_0 = _S70;
        }
        exchange_0(lo_2 + i_5, lo_2 + c_0);
        i_5 = c_0;
    }
    loop
    {
        if((i_5 > top_0))
        {
        }
        else
        {
            break;
        }
        var _S74 : u32 = (i_5 - u32(1)) / u32(2);
        var _S75 : u32 = lo_2 + _S74;
        var _S76 : u32 = lo_2 + i_5;
        if(((dst_0[_S75].x) <= (dst_0[_S76].x)))
        {
            break;
        }
        exchange_0(_S75, _S76);
        i_5 = _S74;
    }
    return;
}

@compute
@workgroup_size(64, 1, 1)
fn finishTies(@builtin(global_invocation_id) gid_4 : vec3<u32>)
{
    var _S77 : bool;
    var _S78 : u32 = gid_4.x;
    var _S79 : u32 = atomicLoad(&(jobs_0[i32(0)]));
    if((_S78 >= _S79))
    {
        return;
    }
    var _S80 : vec3<u32> = range_0(u32(2) * params_0.capacity_0 + _S78);
    var _S81 : vec3<u32> = vec3<u32>(u32(0));
    var stack_0 : array<vec3<u32>, i32(6)>;
    stack_0[i32(0)] = _S81;
    stack_0[i32(1)] = _S81;
    stack_0[i32(2)] = _S81;
    stack_0[i32(3)] = _S81;
    stack_0[i32(4)] = _S81;
    stack_0[i32(5)] = _S81;
    var current_0 : vec3<u32> = _S80;
    var size_0 : u32 = u32(0);
    loop
    {
        var _S82 : u32 = current_0.x;
        var _S83 : u32 = current_0.y;
        var _S84 : u32 = current_0.z;
        var i_6 : u32 = _S82;
        loop
        {
            var _S85 : bool = (i_6 < _S83);
            _S77 = _S85;
            var _S86 : bool;
            if(_S85)
            {
                _S86 = (((dst_0[i_6].y) & (u32(2147483648)))) == u32(0);
            }
            else
            {
                _S86 = false;
            }
            if(_S86)
            {
            }
            else
            {
                break;
            }
            i_6 = i_6 + u32(1);
        }
        if(_S77)
        {
            var _S87 : u32 = _S83 - _S82;
            var a_0 : u32;
            var b_1 : u32;
            var rank_0 : u32;
            if((_S87 <= u32(16)))
            {
                a_0 = i_6;
                loop
                {
                    if((a_0 < _S83))
                    {
                    }
                    else
                    {
                        break;
                    }
                    var _S88 : vec2<u32> = dst_0[a_0];
                    var _S89 : u32 = dst_0[a_0].y;
                    if(((_S89 & (u32(2147483648)))) == u32(0))
                    {
                        a_0 = a_0 + u32(1);
                        continue;
                    }
                    b_1 = _S82;
                    rank_0 = _S82;
                    loop
                    {
                        if((b_1 < _S83))
                        {
                        }
                        else
                        {
                            break;
                        }
                        var _S90 : u32 = dst_0[b_1].x;
                        var _S91 : u32 = _S88.x;
                        var _S92 : bool;
                        if((_S90 > _S91))
                        {
                            _S92 = true;
                        }
                        else
                        {
                            if(_S90 == _S91)
                            {
                                _S92 = (b_1 < a_0);
                            }
                            else
                            {
                                _S92 = false;
                            }
                        }
                        var rank_1 : u32 = rank_0 + select(u32(0), u32(1), _S92);
                        b_1 = b_1 + u32(1);
                        rank_0 = rank_1;
                    }
                    src_0[rank_0][i32(1)] = (_S89 & (u32(2147483647)));
                    a_0 = a_0 + u32(1);
                }
            }
            else
            {
                if(_S84 == (params_0.depth_0))
                {
                    a_0 = _S87 / u32(2);
                    loop
                    {
                        if((a_0 > u32(0)))
                        {
                        }
                        else
                        {
                            break;
                        }
                        var _S93 : u32 = a_0 - u32(1);
                        sift_0(_S82, _S93, _S87);
                        a_0 = _S93;
                    }
                    b_1 = _S87 - u32(1);
                    loop
                    {
                        if((b_1 > u32(0)))
                        {
                        }
                        else
                        {
                            break;
                        }
                        exchange_0(_S82, _S82 + b_1);
                        sift_0(_S82, u32(0), b_1);
                        b_1 = b_1 - u32(1);
                    }
                    rank_0 = _S82;
                    loop
                    {
                        if((rank_0 < _S83))
                        {
                        }
                        else
                        {
                            break;
                        }
                        src_0[rank_0][i32(1)] = ((dst_0[rank_0].y) & (u32(2147483647)));
                        rank_0 = rank_0 + u32(1);
                    }
                }
                else
                {
                    var _S94 : u32 = movePivot_0(_S82, _S83);
                    var _S95 : u32 = _S83 - u32(1);
                    a_0 = _S82 + u32(1);
                    b_1 = _S95;
                    loop
                    {
                        rank_0 = a_0;
                        loop
                        {
                            if(((dst_0[rank_0].x) > _S94))
                            {
                            }
                            else
                            {
                                break;
                            }
                            rank_0 = rank_0 + u32(1);
                        }
                        var b_2 : u32 = b_1;
                        loop
                        {
                            if(((dst_0[b_2].x) < _S94))
                            {
                            }
                            else
                            {
                                break;
                            }
                            b_2 = b_2 - u32(1);
                        }
                        if((rank_0 >= b_2))
                        {
                            break;
                        }
                        exchange_0(rank_0, b_2);
                        var _S96 : u32 = rank_0 + u32(1);
                        var _S97 : u32 = b_2 - u32(1);
                        a_0 = _S96;
                        b_1 = _S97;
                    }
                    var _S98 : u32 = _S84 + u32(1);
                    var _S99 : vec3<u32> = vec3<u32>(_S82, rank_0, _S98);
                    var _S100 : vec3<u32> = vec3<u32>(rank_0, _S83, _S98);
                    var _S101 : bool = ((rank_0 - _S82) < (_S83 - rank_0));
                    stack_0[size_0] = select(_S99, _S100, _S101);
                    var _S102 : u32 = size_0 + u32(1);
                    current_0 = select(_S100, _S99, _S101);
                    size_0 = _S102;
                    continue;
                }
            }
        }
        if(size_0 == u32(0))
        {
            break;
        }
        var size_1 : u32 = size_0 - u32(1);
        current_0 = stack_0[size_1];
        size_0 = size_1;
    }
    return;
}

