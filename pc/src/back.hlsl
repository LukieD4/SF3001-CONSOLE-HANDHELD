// the console's folds of light, worked out for every pixel of a PC screen. Same shapes and speeds as backdrop() in port/front/ui.h
cbuffer c : register(b0) { float2 size; float sec; float reach; float light; float3 pad; float4 ramp[4]; };
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
static const float4 A[4] = { float4(318, 46, 190, 23), float4(338, 38, 230, -17), float4(352, 54, 150, 13), float4(372, 30, 270, -29) };
static const float4 B[4] = { float4(16, 420, -31, 0), float4(22, 330, 27, 3), float4(12, 510, 37, 2), float4(18, 370, -11, 1) };      // last: +1 the narrow fold, +2 lit above its edge
float4 ps(float4 at : SV_Position) : SV_Target
{
    float x = at.x / size.x * 854, y = at.y / size.y * 480, v = 16 + 46 * y / 480 + 26 * (1 - abs(x * 64 / 854 - 40) / 40) * y / 480;
    float show = saturate((reach * 560 - abs(x - 427)) / 130); show = show * show * (3 - 2 * show) * .55;      // as calm as it is behind the console's menu
    [unroll] for (int k = 0; k < 4; k++)
    {
        float e = A[k].x + A[k].y * sin((x * A[k].z / 256 + sec * A[k].w) * 6.2831853 / 1024) + B[k].x * sin((x * B[k].y / 256 + sec * B[k].z) * 6.2831853 / 1024);
        bool narrow = fmod(B[k].w, 2) > .5, up = B[k].w > 1.5; float d = up ? e - y : y - e;
        if (d > 0 && d < 128) v += saturate(d / 1.6) * pow(max(1 - d / 128, 0), narrow ? 3.5 : 2.4) * (narrow ? 120 : 78) * show;
    }
    v = min(v, 255); float3 c = v < 90 ? lerp(ramp[0].rgb, ramp[1].rgb, v / 90) : v < 190 ? lerp(ramp[1].rgb, ramp[2].rgb, (v - 90) / 100) : lerp(ramp[2].rgb, ramp[3].rgb, (v - 190) / 65);
    float grain = frac(52.9829189 * frac(dot(floor(at.xy), float2(.06711056, .00583715)))) - .5;      // so the dark blues do not band
    return float4(c * light + grain / 255, 1);
}
