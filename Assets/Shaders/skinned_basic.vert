#version 460 core

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec3 a_Normal;
layout(location = 3) in vec4 a_Tangent;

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
    uvec2 ranges[]; // x=offset, y=count
};

layout(std430, binding = 2) buffer SkinInfluencesBuf
{
    SkinInfluence influences[];
};

layout(std430, binding = 3) buffer SkinPaletteBuf
{
    mat4 skinMatrices[];
};

uniform mat4 u_ViewProjection;
uniform mat4 u_Model;
uniform mat4 u_LightSpaceMatrix;
uniform int u_SkinningEnabled;
uniform int u_DebugSkinWeightEnabled;
uniform int u_DebugSelectedPaletteIndex;

out vec2 v_UV;
out vec3 v_WorldPos;
out vec3 v_Normal;
out vec3 v_Tangent;
out vec3 v_Bitangent;
out vec4 v_PosLightSpace;
out float v_SkinWeightDebug;

void main()
{
    vec3 skinnedPos = a_Position;
    vec3 skinnedNrm = a_Normal;
    vec3 skinnedTgt = a_Tangent.xyz;
    float tgtW = a_Tangent.w;
    float debugSkinWeight = 0.0;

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
            if (u_DebugSkinWeightEnabled == 1 && int(inf.paletteIndex) == u_DebugSelectedPaletteIndex)
            {
                debugSkinWeight += inf.weight;
            }
        }
        if (wsum > 1e-6 && r.y > 0u)
        {
            skinnedPos = vec3(Mskin * vec4(a_Position, 1.0));
            mat3 L = mat3(Mskin);
            float detL = determinant(L);
            mat3 Nmat;
            if (abs(detL) > 1e-10)
                Nmat = transpose(inverse(L));
            else
                Nmat = L;
            skinnedNrm = normalize(Nmat * a_Normal);
            vec3 skT = L * a_Tangent.xyz;
            float skTlen = length(skT);
            if (skTlen > 1e-8)
                skT = skT / skTlen;
            else
                skT = a_Tangent.xyz;
            // ortogonalizar skT respecto a skinnedNrm
            skT = skT - skinnedNrm * dot(skinnedNrm, skT);
            float skTlen2 = length(skT);
            if (skTlen2 > 1e-8)
                skinnedTgt = skT / skTlen2;
            else
                skinnedTgt = normalize(cross(skinnedNrm, vec3(0.0, 1.0, 0.0)));
        }
        // if no influences, keep original
    }

    vec4 worldPosition = u_Model * vec4(skinnedPos, 1.0);
    v_WorldPos = worldPosition.xyz;
    v_UV = a_UV;

    mat3 model3 = mat3(u_Model);
    vec3 normal = normalize(transpose(inverse(model3)) * skinnedNrm);
    vec3 tangent = normalize(model3 * skinnedTgt);
    tangent = normalize(tangent - dot(tangent, normal) * normal);
    float determinantSign = sign(determinant(model3));
    vec3 bitangent = normalize(cross(normal, tangent) * tgtW * determinantSign);

    v_Normal = normal;
    v_Tangent = tangent;
    v_Bitangent = bitangent;
    v_PosLightSpace = u_LightSpaceMatrix * worldPosition;
    v_SkinWeightDebug = clamp(debugSkinWeight, 0.0, 1.0);
    gl_Position = u_ViewProjection * worldPosition;
}
