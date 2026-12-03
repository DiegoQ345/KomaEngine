#include "Rig/BoneRef.hpp"
#include "Rig/SkeletonProfile.hpp"

int main()
{
    KomaEngine::Rig::SkeletonProfile profile("IsolationCheck");
    profile.Id = "isolation";
    profile.Version = {1, 0};
    profile.AddBoneRef(KomaEngine::Rig::BoneRef({"Root", "Hips"}, "Hips"));
    return profile.BoneRefs.size() == 1 && profile.BoneRefs[0].IsValid() ? 0 : 1;
}
