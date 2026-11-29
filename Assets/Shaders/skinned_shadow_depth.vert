#version 460 core

layout(location = 0) in vec3 a_Position;

struct SkinRange
{
    uint off;
    uint cnt;
};

struct SkinInfluence
{
    uint paletteIndex;
    float weight;
};

layout(std430, binding = 1) buffer SkinRangesBuf
{
    uvec2 ranges[];
};

layout(std430, binding = 2) buffer SkinInfluencesBuf
{
    SkinInfluence influences[];
};

layout(std430, binding = 3) buffer SkinPaletteBuf
{
    mat4 skinMatrices[];
};

uniform mat4 u_LightViewProjection;
uniform mat4 u_Model;
uniform int u_SkinningEnabled;

void main()
{
    vec3 skinnedPos = a_Position;
    if (u_SkinningEnabled == 1)
    {
        uint vid = uint(gl_VertexID);
        uvec2 r = ranges[vid];
        mat4 Mskin = mat4(0.0);
        float wsum = 0.0;
        for (uint i = 0u; i < r.y; ++i)
        {
            SkinInfluence inf = influences[r.x + i];
            Mskin += inf.weight * skinMatrices[inf.paletteIndex];
            wsum += inf.weight;
        }
        if (wsum > 1e-6 && r.y > 0u)
        {
            skinnedPos = vec3(Mskin * vec4(a_Position, 1.0));
        }
    }
    gl_Position = u_LightViewProjection * u_Model * vec4(skinnedPos, 1.0);
}
