#include "Pure/TestSupport.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

static bool IsFiniteMat(const glm::mat4& m) {
    for (int c=0;c<4;++c) for(int r=0;r<4;++r) if(!std::isfinite(m[c][r])) return false; return true; }
static float MaxAbsDiff(const glm::mat4& a, const glm::mat4& b) {
    float m=0; for(int c=0;c<4;++c) for(int r=0;r<4;++r) m=std::max(m,std::abs(a[c][r]-b[c][r])); return m; }
struct MatDiffInfo { float maxAbs=0; int worstCol=0; int worstRow=0; float actual=0; float expected=0; };
static MatDiffInfo DiffMat(const glm::mat4& got, const glm::mat4& expected) {
    MatDiffInfo info; for(int c=0;c<4;++c) for(int r=0;r<4;++r){ float d=std::abs(got[c][r]-expected[c][r]); if(d>info.maxAbs){info.maxAbs=d;info.worstCol=c;info.worstRow=r;info.actual=got[c][r];info.expected=expected[c][r];}} return info; }
static MatDiffInfo DiffToIdentity(const glm::mat4& m) { return DiffMat(m, glm::mat4(1.0f)); }
// Normalized skin-bind error: inv(meshOwnerGlobalBind) * (G_bone_bind * InvBind) should be Identity.
// This is scale-invariant and equals raw Identity comparison when meshOwnerGlobalBind == Identity.
static float SkinBindNormalizedError(const glm::mat4& skinBind, const glm::mat4& meshOwnerGlobalBind) {
    return DiffToIdentity(glm::inverse(meshOwnerGlobalBind) * skinBind).maxAbs;
}
static glm::mat4 ToGLM(const aiMatrix4x4& matrix) { return glm::transpose(glm::make_mat4(&matrix.a1)); }
static bool MatricesNearlyEqual(const glm::mat4& a, const glm::mat4& b, float eps) {
    for(int c=0;c<4;++c) for(int r=0;r<4;++r) if(std::fabs(a[c][r]-b[c][r])>eps) return false; return true; }

// -------------------- Assimp-based Yanagi audit (same flags/recipe as ModelImporter) --------------------
struct NodeInfo { std::string name; glm::mat4 localBind{1.0f}; std::size_t parentIndex=(std::size_t)-1; };
struct BoneInfo { std::string name; std::size_t modelNodeIndex=(std::size_t)-1; int parentBoneIndex=-1; glm::mat4 localBindTransform{1.0f}; };
struct BindingInfo { std::size_t meshIndex=0; std::size_t bindingIndex=0; std::size_t skeletonBoneIndex=0; glm::mat4 inverseBindMatrix{1.0f}; };
struct BuiltData {
    std::vector<NodeInfo> nodes;
    std::vector<glm::mat4> nodeGlobals;
    std::vector<BoneInfo> bones;
    std::vector<std::vector<BindingInfo>> meshBindings; // indexed by aiMesh
    std::unordered_map<std::string,std::size_t> boneNameToIndex;
    std::vector<std::size_t> meshOwnerNodeIndex; // per aiMesh (first owner found), (size_t)-1 if none
    std::size_t meshesWithSkin=0;
    bool ok=false;
};

static BuiltData BuildFromScene(const aiScene* scene)
{
    BuiltData d;
    if (!scene || !scene->mRootNode) return d;

    std::unordered_map<const aiNode*, std::size_t> aiNodeToModelIndex;
    std::function<void(const aiNode*, std::size_t)> buildNode = [&](const aiNode* node, std::size_t parentIndex) {
        if (!node) return;
        std::size_t myIndex = d.nodes.size();
        NodeInfo ni; ni.name = node->mName.length>0 ? node->mName.C_Str() : std::string(); ni.localBind = ToGLM(node->mTransformation); ni.parentIndex = parentIndex;
        d.nodes.push_back(ni);
        aiNodeToModelIndex[node] = myIndex;
        for (unsigned i=0;i<node->mNumChildren;++i) buildNode(node->mChildren[i], myIndex);
    };
    buildNode(scene->mRootNode, (std::size_t)-1);

    d.nodeGlobals.assign(d.nodes.size(), glm::mat4(1.0f));
    for (std::size_t i=0;i<d.nodes.size();++i) {
        const auto& n=d.nodes[i];
        d.nodeGlobals[i] = (n.parentIndex==(std::size_t)-1 || n.parentIndex>=d.nodeGlobals.size()) ? n.localBind : d.nodeGlobals[n.parentIndex]*n.localBind;
    }

    struct PendingBoneInfo { std::string name; glm::mat4 offsetMatrix{1.0f}; const aiNode* node=nullptr; std::size_t modelNodeIndex=(std::size_t)-1; };
    std::vector<PendingBoneInfo> pending; std::unordered_map<std::string,std::size_t> byName;
    for (unsigned mi=0; mi<scene->mNumMeshes; ++mi) {
        const aiMesh* m = scene->mMeshes[mi]; if(!m || m->mNumBones==0) continue; d.meshesWithSkin++;
        for (unsigned bi=0; bi<m->mNumBones; ++bi) {
            const aiBone* b = m->mBones[bi]; std::string bname = b->mName.C_Str()?b->mName.C_Str():std::string(); if(bname.empty()) continue;
            auto it = byName.find(bname);
            if (it==byName.end()) { PendingBoneInfo pb; pb.name=bname; pb.offsetMatrix=ToGLM(b->mOffsetMatrix); pb.node=b->mNode; byName[bname]=pending.size(); pending.push_back(pb); }
            else { if (pending[it->second].node==nullptr && b->mNode) pending[it->second].node=b->mNode; }
        }
    }
    for (auto& pb : pending) {
        pb.modelNodeIndex = (std::size_t)-1;
        if (pb.node) { auto it=aiNodeToModelIndex.find(pb.node); if(it!=aiNodeToModelIndex.end()) pb.modelNodeIndex=it->second; }
    }
    d.bones.resize(pending.size());
    for (size_t i=0;i<pending.size();++i) { d.bones[i].name=pending[i].name; d.bones[i].modelNodeIndex=pending[i].modelNodeIndex; d.bones[i].parentBoneIndex=-1; if(pending[i].node) d.bones[i].localBindTransform=ToGLM(pending[i].node->mTransformation); d.boneNameToIndex[pending[i].name]=i; }
    for (size_t i=0;i<pending.size();++i) {
        if (!pending[i].node) continue; const aiNode* parent = pending[i].node->mParent; int found=-1;
        while(parent){ std::string pname = parent->mName.C_Str()?parent->mName.C_Str():std::string(); auto bit=d.boneNameToIndex.find(pname); if(bit!=d.boneNameToIndex.end()){ found=(int)bit->second; break; } parent=parent->mParent; }
        d.bones[i].parentBoneIndex=found;
    }

    d.meshBindings.resize(scene->mNumMeshes);
    for (unsigned mi=0; mi<scene->mNumMeshes; ++mi) {
        const aiMesh* m = scene->mMeshes[mi]; if(!m || m->mNumBones==0) continue;
        for (unsigned bi=0; bi<m->mNumBones; ++bi) {
            const aiBone* ab = m->mBones[bi]; std::string bname = ab->mName.C_Str()?ab->mName.C_Str():std::string();
            auto bit=d.boneNameToIndex.find(bname); if(bit==d.boneNameToIndex.end()) continue;
            BindingInfo bb; bb.meshIndex=mi; bb.bindingIndex=d.meshBindings[mi].size(); bb.skeletonBoneIndex=bit->second; bb.inverseBindMatrix=ToGLM(ab->mOffsetMatrix);
            d.meshBindings[mi].push_back(bb);
        }
    }

    // Mesh owner node (first node that references the mesh)
    d.meshOwnerNodeIndex.assign(scene->mNumMeshes, (std::size_t)-1);
    std::function<void(const aiNode*)> mapOwners = [&](const aiNode* node){
        if(!node) return; auto it=aiNodeToModelIndex.find(node); if(it==aiNodeToModelIndex.end()) return; size_t ni=it->second;
        for(unsigned i=0;i<node->mNumMeshes;++i){ unsigned mm=node->mMeshes[i]; if(mm<d.meshOwnerNodeIndex.size() && d.meshOwnerNodeIndex[mm]==(std::size_t)-1) d.meshOwnerNodeIndex[mm]=ni; }
        for(unsigned i=0;i<node->mNumChildren;++i) mapOwners(node->mChildren[i]);
    };
    mapOwners(scene->mRootNode);

    d.ok=true; return d;
}

// -------------------- Synthetic helpers --------------------
struct SNode { std::string name; glm::mat4 local{1.0f}; std::vector<int> children; int parent=-1; std::vector<int> meshIndices; };
struct SMeshBinding { std::size_t skeletonBoneIndex=0; glm::mat4 inverseBind{1.0f}; };
struct SMesh { std::vector<SMeshBinding> bindings; int ownerNode=-1; };
struct SBone { std::string name; int nodeIndex=-1; };
struct SModel {
    std::vector<SNode> nodes;
    std::vector<SBone> bones;
    std::vector<SMesh> meshes;
    std::vector<glm::mat4> globals;
    void computeGlobals() {
        globals.assign(nodes.size(), glm::mat4(1.0f));
        std::function<void(int,const glm::mat4&)> dfs = [&](int ni, const glm::mat4& pg){
            if(ni<0 || (size_t)ni>=nodes.size()) return; globals[ni]=pg*nodes[ni].local; for(int c:nodes[ni].children) dfs(c, globals[ni]); };
        // roots
        for(size_t i=0;i<nodes.size();++i) if(nodes[i].parent==-1) dfs((int)i, glm::mat4(1.0f));
    }
    int addNode(const std::string& name, int parent, const glm::mat4& local){
        SNode n; n.name=name; n.local=local; n.parent=parent; int idx=(int)nodes.size(); nodes.push_back(n); if(parent>=0) nodes[parent].children.push_back(idx); return idx; }
    std::size_t addBone(const std::string& name, int nodeIndex){ SBone b; b.name=name; b.nodeIndex=nodeIndex; bones.push_back(b); return bones.size()-1; }
};

// -------------------- Main --------------------
int main()
{
    std::cout.setf(std::ios::unitbuf); std::cerr.setf(std::ios::unitbuf);
    PureTest::Checks c;
    constexpr float kTol = 1e-4f;

    // ============================================================
    // A. Yanagi (real asset) - 6300 bindings, per-mesh reference space
    // ============================================================
    c.Section("A - Yanagi bind-pose verification (6300 bindings, per-mesh owner global)");
    const std::string kPath = "Assets/Models/Yanagi/Yanagi.fbx";
    std::cout << "Asset: " << kPath << "\n";

    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(kPath,
        aiProcess_Triangulate | aiProcess_GenNormals | aiProcess_JoinIdenticalVertices |
        aiProcess_CalcTangentSpace | aiProcess_ValidateDataStructure | aiProcess_PopulateArmatureData);
    c.Check(scene != nullptr && scene->mRootNode != nullptr, "Assimp loaded Yanagi.fbx");
    if (!scene || !scene->mRootNode) { std::cout << importer.GetErrorString() << "\nPassed: "<<c.Passed<<"\nFailed: "<<c.Failed<<"\n"; return 1; }

    BuiltData d = BuildFromScene(scene);
    c.Check(d.ok, "data built");
    std::cout << "Nodes="<<d.nodes.size()<<" Bones="<<d.bones.size()<<" SkinnedMeshes="<<d.meshesWithSkin<<"\n";
    size_t totalBindings=0; for(auto& mb:d.meshBindings) totalBindings+=mb.size();
    std::cout << "Total bindings="<<totalBindings<<"\n";

    c.Check(d.bones.size()==225, "225 bones");
    c.Check(d.meshesWithSkin==28, "28 skinned meshes");
    c.Check(totalBindings==6300, "6300 bindings");

    // Snapshots (integrity)
    auto bonesBefore=d.bones; auto bindingsBefore=d.meshBindings; auto globalsBefore=d.nodeGlobals; auto nodesBefore=d.nodes;

    // Convention (audited): skinned renderer uses u_Model = rootTransform only (node hierarchy not applied).
    // Therefore skinMatrix must map mesh-local vertex into model space: skinMatrix_bind * v = MeshOwnerNodeGlobalBind * v.
    // Assimp offset matrix encodes inv(boneGlobalBind) * meshNodeGlobalBind => GB_bone_bind * InvBind = MeshOwnerNodeGlobalBind.
    // Primary metric: inv(MeshOwnerNodeGlobalBind) * (GB_bone_bind * InvBind) == Identity (scale-invariant, general).
    // Raw metric reported too (scale-dependent).

    std::size_t bindingsChecked=0, bindingsFail=0, bindingsNoOwner=0, bindingsBadNode=0;
    float worst=0; float worstRaw=0; std::string worstBone; size_t worstBoneIdx=0, worstMesh=0; int wC=0,wR=0; float wA=0,wE=0;
    for (size_t mi=0; mi<d.meshBindings.size(); ++mi) {
        if (d.meshBindings[mi].empty()) continue;
        size_t owner = (mi < d.meshOwnerNodeIndex.size()) ? d.meshOwnerNodeIndex[mi] : (size_t)-1;
        if (owner==(size_t)-1 || owner>=d.nodeGlobals.size()) { bindingsNoOwner += d.meshBindings[mi].size(); continue; }
        const glm::mat4& meshNodeGlobalBind = d.nodeGlobals[owner];
        const glm::mat4 invOwner = glm::inverse(meshNodeGlobalBind);
        for (const auto& bb : d.meshBindings[mi]) {
            if (bb.skeletonBoneIndex >= d.bones.size()) continue;
            const auto& bone = d.bones[bb.skeletonBoneIndex];
            if (bone.modelNodeIndex==(size_t)-1 || bone.modelNodeIndex>=d.nodeGlobals.size()) { bindingsBadNode++; continue; }
            glm::mat4 skinBind = d.nodeGlobals[bone.modelNodeIndex] * bb.inverseBindMatrix;
            // normalized (scale-invariant) error: does skinBind equal meshOwnerGlobal?
            MatDiffInfo diff = DiffToIdentity(invOwner * skinBind);
            float raw = MaxAbsDiff(skinBind, meshNodeGlobalBind);
            bindingsChecked++;
            if (diff.maxAbs > worst) { worst=diff.maxAbs; worstRaw=raw; worstBone=bone.name; worstBoneIdx=bb.skeletonBoneIndex; worstMesh=mi; wC=diff.worstCol; wR=diff.worstRow; wA=diff.actual; wE=diff.expected; }
            if (diff.maxAbs > kTol) {
                bindingsFail++;
                if (bindingsFail <= 10) std::cout << "  [FAIL] mesh="<<mi<<" bone["<<bb.skeletonBoneIndex<<"] '"<<bone.name<<"' normErr="<<diff.maxAbs<<" rawErr="<<raw<<" (col="<<diff.worstCol<<",row="<<diff.worstRow<<")\n";
            }
        }
    }
    std::cout << "Bindings checked="<<bindingsChecked<<" fail="<<bindingsFail<<" noOwner="<<bindingsNoOwner<<" badNode="<<bindingsBadNode<<"\n";
    std::cout << "Worst normalized maxAbs (inv(ownerGlobal)*GB*InvBind vs I) = " << std::setprecision(9) << worst << " (raw worst="<<worstRaw<<") bone='"<<worstBone<<"' idx="<<worstBoneIdx<<" mesh="<<worstMesh<<" (col="<<wC<<",row="<<wR<<" actual="<<wA<<" expected="<<wE<<")\n";
    // debug: per-mesh owner and error
    for(size_t mi=0; mi<d.meshBindings.size(); ++mi){
        if(d.meshBindings[mi].empty()) continue;
        size_t owner = d.meshOwnerNodeIndex[mi];
        std::string ownerName = (owner<d.nodes.size()?d.nodes[owner].name:"?");
        // compute worst for this mesh
        float mw=0; std::string mwBone; for(auto& bb:d.meshBindings[mi]){ const auto& bone=d.bones[bb.skeletonBoneIndex]; if(bone.modelNodeIndex>=d.nodeGlobals.size()||owner>=d.nodeGlobals.size()) continue; float e=MaxAbsDiff(d.nodeGlobals[bone.modelNodeIndex]*bb.inverseBindMatrix, d.nodeGlobals[owner]); if(e>mw){mw=e; mwBone=bone.name;} }
        std::cout << "  mesh "<<mi<<" owner="<<owner<<" '"<<ownerName<<"' bindings="<<d.meshBindings[mi].size()<<" worstErr="<<mw<<" worstBone="<<mwBone<<"\n";
    }

    c.Check(bindingsNoOwner==0, "all skinned mesh bindings have owner node");
    c.Check(bindingsBadNode==0, "all bindings reference valid bone node");
    c.Check(bindingsChecked==6300, "checked 6300 bindings");
    c.Check(bindingsFail==0, "ALL 6300 bindings: GB_bone_bind * InvBind == MeshOwnerNodeGlobalBind (<=1e-4)");
    c.Check(worst <= kTol, "worst error <= 1e-4");

    // ============================================================
    // B. Hierarchy composition / no double transform
    // ============================================================
    c.Section("B - Hierarchy composition (parent*local) and no double transform");
    {
        // Recompute globals manually from locals and compare to DFS result
        bool same=true; float maxD=0;
        for(size_t i=0;i<d.nodes.size();++i){
            glm::mat4 expected = (d.nodes[i].parentIndex==(size_t)-1 || d.nodes[i].parentIndex>=d.nodes.size()) ? d.nodes[i].localBind : d.nodeGlobals[d.nodes[i].parentIndex]*d.nodes[i].localBind;
            maxD = std::max(maxD, MaxAbsDiff(expected, d.nodeGlobals[i]));
            if (maxD>1e-6f) same=false;
        }
        c.Check(same, "node globals equal parentGlobal*local (hierarchy composition)");

        // Verify intermediate non-bone nodes exist in chain (root->...->bone has intermediate nodes)
        int intermediateCount=0;
        for (const auto& b : d.bones) {
            size_t cur=b.modelNodeIndex; int steps=0; while(cur!=(size_t)-1 && cur<d.nodes.size() && steps++<100){ cur=d.nodes[cur].parentIndex; intermediateCount++; }
        }
        c.Check(intermediateCount > (int)d.bones.size(), "bone chains include intermediate/non-root hierarchy nodes (composition not flattened)");

        // No double-transform: skinBind equals meshOwnerGlobal, NOT meshOwnerGlobal*meshOwnerGlobal etc.
        // (if doubled, error would be huge). Also check that applying owner global once more would be wrong.
        bool noDouble=true;
        for (size_t mi=0; mi<d.meshBindings.size() && noDouble; ++mi) {
            if (d.meshBindings[mi].empty()) continue; size_t owner=d.meshOwnerNodeIndex[mi]; if(owner>=(size_t)-1-0 || owner>=d.nodeGlobals.size()) continue;
            const auto& bb=d.meshBindings[mi][0]; const auto& bone=d.bones[bb.skeletonBoneIndex]; if(bone.modelNodeIndex>=d.nodeGlobals.size()) continue;
            glm::mat4 skinBind = d.nodeGlobals[bone.modelNodeIndex]*bb.inverseBindMatrix;
            glm::mat4 doubled = d.nodeGlobals[owner] * d.nodeGlobals[owner];
            // doubled should NOT equal skinBind (unless owner is identity, which it isn't for Yanagi)
            float errDouble = MaxAbsDiff(skinBind, doubled);
            float errCorrect = SkinBindNormalizedError(skinBind, d.nodeGlobals[owner]);
            if (errCorrect < 1e-3f && errDouble < 1e-3f) noDouble=false;
        }
        c.Check(noDouble, "no double-application of mesh node transform detected");
    }

    // ============================================================
    // C. Multiple meshes / per-mesh space
    // ============================================================
    c.Section("C - Multiple meshes: per-mesh reference, same-bone consistency");
    {
        // A bone may appear in multiple meshes; each binding must match THAT mesh owner global.
        std::unordered_map<size_t, std::vector<std::pair<size_t,size_t>>> boneToBindings; // bone -> (mesh,binding)
        for(size_t mi=0; mi<d.meshBindings.size(); ++mi)
            for(size_t bi=0; bi<d.meshBindings[mi].size(); ++bi)
                boneToBindings[d.meshBindings[mi][bi].skeletonBoneIndex].push_back({mi,bi});

        size_t bonesMulti=0; size_t multiFail=0;
        for (auto& kv : boneToBindings) {
            if (kv.second.size() < 2) continue;
            bonesMulti++;
            for (auto [mi,bi] : kv.second) {
                size_t owner=d.meshOwnerNodeIndex[mi]; if(owner==(size_t)-1||owner>=d.nodeGlobals.size()) { multiFail++; continue; }
                const auto& bb=d.meshBindings[mi][bi]; const auto& bone=d.bones[bb.skeletonBoneIndex];
                glm::mat4 skinBind = d.nodeGlobals[bone.modelNodeIndex]*bb.inverseBindMatrix;
                float err = SkinBindNormalizedError(skinBind, d.nodeGlobals[owner]);
                if (err > kTol) multiFail++;
            }
        }
        std::cout << "Bones appearing in multiple meshes: " << bonesMulti << "\n";
        c.Check(bonesMulti > 0, "some bones appear in multiple meshes (Yanagi)");
        c.Check(multiFail==0, "same bone in multiple meshes: each binding matches its own mesh owner global");

        // Also verify that all skinned meshes share the same owner in Yanagi (evidence) but logic is per-mesh.
        std::unordered_set<size_t> owners;
        for(size_t mi=0; mi<d.meshBindings.size(); ++mi) if(!d.meshBindings[mi].empty()) owners.insert(d.meshOwnerNodeIndex[mi]);
        std::cout << "Distinct skinned-mesh owner nodes in Yanagi: " << owners.size() << "\n";
        c.Check(owners.size() >= 1, "owner node(s) identified");
    }

    // ============================================================
    // D. Synthetic: shared root (mesh and skeleton same root) => identity
    // ============================================================
    c.Section("D - Synthetic shared root: GB*InvBind == Identity (mesh owner is root/identity chain)");
    {
        SModel m;
        int root = m.addNode("Root", -1, glm::mat4(1.0f));
        int hips = m.addNode("Hips", root, glm::translate(glm::mat4(1.0f), glm::vec3(0,1,0)));
        int spine = m.addNode("Spine", hips, glm::translate(glm::mat4(1.0f), glm::vec3(0,0.3f,0)));
        int arm = m.addNode("Arm", spine, glm::translate(glm::mat4(1.0f), glm::vec3(0.2f,0.2f,0)));
        m.computeGlobals();
        size_t bHips = m.addBone("Hips", hips);
        size_t bSpine = m.addBone("Spine", spine);
        size_t bArm = m.addBone("Arm", arm);
        // mesh attached to root (shared root) => mesh owner global is Identity
        // Inverse bind = inv(G_bone_bind) * G_meshOwnerBind = inv(G_bone_bind) * Identity
        SMesh mesh; mesh.ownerNode = root;
        mesh.bindings.push_back({bHips, glm::inverse(m.globals[hips])});
        mesh.bindings.push_back({bSpine, glm::inverse(m.globals[spine])});
        mesh.bindings.push_back({bArm, glm::inverse(m.globals[arm])});

        float maxErr=0;
        for (auto& bb : mesh.bindings) {
            glm::mat4 skinBind = m.globals[m.bones[bb.skeletonBoneIndex].nodeIndex] * bb.inverseBind;
            maxErr = std::max(maxErr, SkinBindNormalizedError(skinBind, m.globals[mesh.ownerNode])); // expected = mesh owner global = Identity
        }
        std::cout << "Shared-root maxErr=" << maxErr << "\n";
        c.Check(maxErr <= 1e-6f, "shared root: bind skin matrix == mesh owner global (Identity)");
        // also equals Identity explicitly
        float maxId=0; for(auto& bb:mesh.bindings){ maxId=std::max(maxId, DiffToIdentity(m.globals[m.bones[bb.skeletonBoneIndex].nodeIndex]*bb.inverseBind).maxAbs); }
        c.Check(maxId <= 1e-6f, "shared root: equals Identity as special case");
    }

    // ============================================================
    // E. Synthetic: separate roots / mesh node with transform (Yanagi-like)
    // ============================================================
    c.Section("E - Synthetic separate roots (mesh node has scale+axis conversion, skeleton elsewhere)");
    {
        SModel m;
        int root = m.addNode("Root", -1, glm::mat4(1.0f));
        // Mesh branch: mesh node carries scale+axis conversion (like FBX)
        glm::mat4 meshNodeLocal = glm::scale(glm::mat4(1.0f), glm::vec3(100.0f,100.0f,100.0f)) *
                                  glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1,0,0));
        int meshNode = m.addNode("MeshNode", root, meshNodeLocal);
        // Skeleton branch (separate)
        int skelRoot = m.addNode("SkelRoot", root, glm::translate(glm::mat4(1.0f), glm::vec3(0,0,0)));
        int hip = m.addNode("Hip", skelRoot, glm::translate(glm::mat4(1.0f), glm::vec3(0,0.96f,-0.01f)));
        int spine = m.addNode("Spine", hip, glm::translate(glm::mat4(1.0f), glm::vec3(0,0.1f,0)));
        int arm = m.addNode("Arm", spine, glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.2f,0.1f,0)), glm::radians(35.0f), glm::vec3(0,0,1)));
        m.computeGlobals();
        size_t bHip = m.addBone("Hip", hip);
        size_t bSpine = m.addBone("Spine", spine);
        size_t bArm = m.addBone("Arm", arm);

        // Correct Assimp-style inverse bind: inv(boneGlobalBind) * meshNodeGlobalBind
        SMesh mesh; mesh.ownerNode = meshNode;
        for (size_t bi : {bHip,bSpine,bArm}) {
            glm::mat4 invBind = glm::inverse(m.globals[m.bones[bi].nodeIndex]) * m.globals[meshNode];
            mesh.bindings.push_back({bi, invBind});
        }

        float maxErr=0;
        for (auto& bb : mesh.bindings) {
            glm::mat4 skinBind = m.globals[m.bones[bb.skeletonBoneIndex].nodeIndex] * bb.inverseBind;
            maxErr = std::max(maxErr, SkinBindNormalizedError(skinBind, m.globals[mesh.ownerNode]));
        }
        std::cout << "Separate-roots maxErr=" << maxErr << "\n";
        c.Check(maxErr <= 1e-5f, "separate roots: bind skin matrix == mesh owner global (not Identity)");

        // Show it is NOT identity (would be the wrong expectation)
        float errVsIdentity = DiffToIdentity(m.globals[m.bones[bHip].nodeIndex] * mesh.bindings[0].inverseBind).maxAbs;
        std::cout << "Same case vs Identity (wrong expectation) err=" << errVsIdentity << "\n";
        c.Check(errVsIdentity > 1.0f, "separate roots: identity is the WRONG reference (confirms convention)");

        // Also verify renderer convention consistency: static path would use root*meshOwnerGlobal*v.
        // Skinned path uses root*skinBind*v. So they must match.
        glm::mat4 rootTransform = glm::translate(glm::mat4(1.0f), glm::vec3(5,0,0)); // arbitrary
        glm::mat4 staticTotal = rootTransform * m.globals[meshNode];
        glm::mat4 skinnedTotal = rootTransform * (m.globals[m.bones[bArm].nodeIndex] * mesh.bindings[2].inverseBind);
        c.Check(MaxAbsDiff(staticTotal, skinnedTotal) <= 1e-5f, "skinned bind path == static node path (renderer convention consistent)");
    }

    // ============================================================
    // F. Transforms: translation/rotation/uniform/non-uniform scale/axis conversion/hierarchy
    // ============================================================
    c.Section("F - Transform combinations (TRS, non-uniform scale, axis conversion, deep hierarchy)");
    {
        SModel m;
        int root = m.addNode("Root", -1, glm::mat4(1.0f));
        // mesh node with axis conversion + non-uniform scale
        glm::mat4 meshLocal = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 1.0f, 0.5f)) *
                              glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0,1,0));
        int meshNode = m.addNode("Mesh", root, meshLocal);
        // deep skeleton branch
        int n0 = m.addNode("N0", root, glm::translate(glm::mat4(1.0f), glm::vec3(1,2,3)));
        int n1 = m.addNode("N1", n0, glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0,1,0)), glm::radians(45.0f), glm::vec3(1,0,0)));
        int n2 = m.addNode("N2", n1, glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0,0.5f,0)), glm::radians(-30.0f), glm::vec3(0,0,1)), glm::vec3(1.5f,1.0f,0.8f)));
        int n3 = m.addNode("N3", n2, glm::translate(glm::mat4(1.0f), glm::vec3(0.1f,0.2f,0.3f)));
        m.computeGlobals();
        size_t b0=m.addBone("N1",n1), b1=m.addBone("N2",n2), b2=m.addBone("N3",n3);
        SMesh mesh; mesh.ownerNode=meshNode;
        for(size_t bi: {b0,b1,b2}) mesh.bindings.push_back({bi, glm::inverse(m.globals[m.bones[bi].nodeIndex]) * m.globals[meshNode]});

        float maxErr=0; for(auto& bb:mesh.bindings){ maxErr=std::max(maxErr, SkinBindNormalizedError(m.globals[m.bones[bb.skeletonBoneIndex].nodeIndex]*bb.inverseBind, m.globals[mesh.ownerNode])); }
        std::cout << "Complex TRS/non-uniform/axis/deep hierarchy maxErr=" << maxErr << "\n";
        c.Check(maxErr <= 1e-4f, "complex transforms: bind skin matrix == mesh owner global");

        // Two meshes with DIFFERENT owner nodes (different reference spaces)
        int meshNode2 = m.addNode("Mesh2", root, glm::translate(glm::mat4(1.0f), glm::vec3(10,0,0)));
        m.computeGlobals(); // recompute (added node)
        // rebuild globals safe
        SMesh meshA; meshA.ownerNode=meshNode;
        SMesh meshB; meshB.ownerNode=meshNode2;
        for(size_t bi: {b0,b1,b2}) {
            meshA.bindings.push_back({bi, glm::inverse(m.globals[m.bones[bi].nodeIndex]) * m.globals[meshA.ownerNode]});
            meshB.bindings.push_back({bi, glm::inverse(m.globals[m.bones[bi].nodeIndex]) * m.globals[meshB.ownerNode]});
        }
        float maxA=0,maxB=0;
        for(auto& bb:meshA.bindings) maxA=std::max(maxA, SkinBindNormalizedError(m.globals[m.bones[bb.skeletonBoneIndex].nodeIndex]*bb.inverseBind, m.globals[meshA.ownerNode]));
        for(auto& bb:meshB.bindings) maxB=std::max(maxB, SkinBindNormalizedError(m.globals[m.bones[bb.skeletonBoneIndex].nodeIndex]*bb.inverseBind, m.globals[meshB.ownerNode]));
        c.Check(maxA <= 1e-4f && maxB <= 1e-4f, "two meshes with different owner nodes both resolve to their own mesh global");
        c.Check(MaxAbsDiff(m.globals[meshA.ownerNode], m.globals[meshB.ownerNode]) > 0.1f, "the two mesh owners are actually different spaces");
    }

    // ============================================================
    // G. Integrity (Yanagi data unchanged by diagnostic)
    // ============================================================
    c.Section("G - Integrity: original data unchanged");
    {
        bool bonesSame = (bonesBefore.size()==d.bones.size());
        for(size_t i=0;i<bonesBefore.size() && bonesSame;++i) bonesSame = bonesSame && bonesBefore[i].name==d.bones[i].name && bonesBefore[i].modelNodeIndex==d.bones[i].modelNodeIndex && bonesBefore[i].parentBoneIndex==d.bones[i].parentBoneIndex && MaxAbsDiff(bonesBefore[i].localBindTransform,d.bones[i].localBindTransform)==0.0f;
        c.Check(bonesSame, "bones unchanged (name/node/parent/localBind)");
        bool bindsSame = (bindingsBefore.size()==d.meshBindings.size());
        for(size_t mi=0; mi<bindingsBefore.size() && bindsSame; ++mi){ bindsSame = bindsSame && bindingsBefore[mi].size()==d.meshBindings[mi].size(); for(size_t bi=0; bi<bindingsBefore[mi].size() && bindsSame; ++bi) bindsSame = bindsSame && bindingsBefore[mi][bi].skeletonBoneIndex==d.meshBindings[mi][bi].skeletonBoneIndex && MaxAbsDiff(bindingsBefore[mi][bi].inverseBindMatrix,d.meshBindings[mi][bi].inverseBindMatrix)==0.0f; }
        c.Check(bindsSame, "bindings unchanged (index + inverse bind matrix)");
        bool globalsSame = (globalsBefore.size()==d.nodeGlobals.size()); float mg=0; for(size_t i=0;i<globalsBefore.size()&&globalsSame;++i) mg=std::max(mg, MaxAbsDiff(globalsBefore[i], d.nodeGlobals[i]));
        c.Check(globalsSame && mg==0.0f, "node globals unchanged");
        bool nodesSame = (nodesBefore.size()==d.nodes.size()); for(size_t i=0;i<nodesBefore.size()&&nodesSame;++i) nodesSame = nodesSame && nodesBefore[i].name==d.nodes[i].name && nodesBefore[i].parentIndex==d.nodes[i].parentIndex && MaxAbsDiff(nodesBefore[i].localBind,d.nodes[i].localBind)==0.0f;
        c.Check(nodesSame, "node hierarchy/locals unchanged");
    }

    // ============================================================
    // H. Negative test: corrupted inverse bind must be detected
    // ============================================================
    c.Section("H - Negative: corrupted inverse bind is detected, original not mutated");
    {
        bool tested=false;
        for (size_t mi=0; mi<d.meshBindings.size() && !tested; ++mi) {
            if (d.meshBindings[mi].empty()) continue;
            size_t owner = d.meshOwnerNodeIndex[mi]; if(owner==(size_t)-1) continue;
            const auto& bb = d.meshBindings[mi][0]; const auto& bone=d.bones[bb.skeletonBoneIndex];
            if (bone.modelNodeIndex>=d.nodeGlobals.size()) continue;
            glm::mat4 original = bb.inverseBindMatrix;
            glm::mat4 corrupted = original; corrupted[0][0] += 0.5f; corrupted[2][1] -= 0.25f;
            glm::mat4 skinBad = d.nodeGlobals[bone.modelNodeIndex] * corrupted;
            float errBad = SkinBindNormalizedError(skinBad, d.nodeGlobals[owner]);
            c.Check(errBad > kTol, "corrupted inverse bind detected (error exceeds tolerance)");
            c.Check(MaxAbsDiff(d.meshBindings[mi][0].inverseBindMatrix, original)==0.0f, "original binding not mutated");
            float errGood = SkinBindNormalizedError(d.nodeGlobals[bone.modelNodeIndex]*d.meshBindings[mi][0].inverseBindMatrix, d.nodeGlobals[owner]);
            c.Check(errGood <= kTol, "real binding still valid after synthetic corruption check");
            tested=true;
        }
        c.Check(tested, "negative test executed");
    }

    std::cout << "\n=== RESULT ===\n";
    std::cout << "Yanagi bones=225 meshes=28 bindings=6300\n";
    std::cout << "Checked="<<bindingsChecked<<" Failed="<<bindingsFail<<" Worst="<<std::setprecision(9)<<worst<<"\n";
    std::cout << "Convention: skinBind = G_bone_bind * InvBind == G_meshOwnerNode_bind (renderer uses rootTransform only for skinned meshes)\n";
    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
