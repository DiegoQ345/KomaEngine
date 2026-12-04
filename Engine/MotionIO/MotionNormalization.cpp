#include "MotionNormalization.hpp"

#include "Animation/MotionValidation.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/mat4x4.hpp>

#include <cmath>
#include <sstream>

namespace KomaEngine::MotionIO
{
    using namespace KomaEngine::Animation;

    namespace
    {
        constexpr double kEps = 1e-6;
        constexpr float kEpsF = 1e-6f;

        bool IsKnownAxis(AxisDirection a) { return a != AxisDirection::Unknown; }

        int AxisIndex(AxisDirection a)
        {
            switch (a) {
            case AxisDirection::PositiveX: case AxisDirection::NegativeX: return 0;
            case AxisDirection::PositiveY: case AxisDirection::NegativeY: return 1;
            case AxisDirection::PositiveZ: case AxisDirection::NegativeZ: return 2;
            default: return -1;
            }
        }

        int AxisSign(AxisDirection a)
        {
            switch (a) {
            case AxisDirection::PositiveX: case AxisDirection::PositiveY: case AxisDirection::PositiveZ: return 1;
            case AxisDirection::NegativeX: case AxisDirection::NegativeY: case AxisDirection::NegativeZ: return -1;
            default: return 0;
            }
        }

        glm::vec3 AxisVec(AxisDirection a)
        {
            glm::vec3 v(0.0f);
            int idx = AxisIndex(a);
            int s = AxisSign(a);
            if (idx >= 0) v[idx] = static_cast<float>(s);
            return v;
        }

        bool IsOrthogonalUnitBasis(const glm::vec3& r, const glm::vec3& u, const glm::vec3& f)
        {
            auto okLen = [](const glm::vec3& v) { float l = glm::length(v); return std::isfinite(l) && std::abs(l - 1.0f) <= 1e-5f; };
            if (!okLen(r) || !okLen(u) || !okLen(f)) return false;
            if (std::abs(glm::dot(r,u)) > 1e-5f) return false;
            if (std::abs(glm::dot(r,f)) > 1e-5f) return false;
            if (std::abs(glm::dot(u,f)) > 1e-5f) return false;
            return true;
        }

        std::string AxisName(AxisDirection a)
        {
            switch (a) {
            case AxisDirection::PositiveX: return "+X";
            case AxisDirection::NegativeX: return "-X";
            case AxisDirection::PositiveY: return "+Y";
            case AxisDirection::NegativeY: return "-Y";
            case AxisDirection::PositiveZ: return "+Z";
            case AxisDirection::NegativeZ: return "-Z";
            default: return "Unknown";
            }
        }

        std::string HandName(Handedness h)
        {
            switch (h) {
            case Handedness::LeftHanded: return "LeftHanded";
            case Handedness::RightHanded: return "RightHanded";
            default: return "Unknown";
            }
        }

        MotionIOResult<glm::mat3> BuildBasis(const CoordinateMetadata& m, const char* label)
        {
            if (!IsKnownAxis(m.RightAxis) || !IsKnownAxis(m.UpAxis) || !IsKnownAxis(m.ForwardAxis))
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InvalidInput,
                    std::string(label) + " coordinate axes are incomplete/unknown; normalization requires explicit Up/Forward/Right axes");
            if (m.Hand == Handedness::Unknown)
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InvalidInput,
                    std::string(label) + " handedness is unknown; normalization requires explicit handedness");

            const int ri = AxisIndex(m.RightAxis), ui = AxisIndex(m.UpAxis), fi = AxisIndex(m.ForwardAxis);
            if (ri == ui || ri == fi || ui == fi)
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InvalidInput,
                    std::string(label) + " axes are not independent (Up/Forward/Right must map to distinct canonical axes)");

            glm::vec3 R = AxisVec(m.RightAxis);
            glm::vec3 U = AxisVec(m.UpAxis);
            glm::vec3 F = AxisVec(m.ForwardAxis);
            if (!IsOrthogonalUnitBasis(R,U,F))
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InvalidInput,
                    std::string(label) + " axes do not form an orthogonal unit basis");

            // Basis matrix: columns are Right, Up, Forward expressed in canonical XYZ.
            // CoordinateMetadata::ForwardAxis is the asset/character front direction (semantic forward).
            // Camera view forward is a separate semantic (Camera::GetForward() = -Z in engine world).
            glm::mat3 B(1.0f);
            B[0] = R; B[1] = U; B[2] = F;
            const float det = glm::determinant(B);
            if (!std::isfinite(det) || std::abs(std::abs(det) - 1.0f) > 1e-4f)
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InvalidInput,
                    std::string(label) + " basis determinant is invalid; expected orthonormal basis with |det|==1");

            // Forward must be the third orthogonal axis: either +cross(R,U) or -cross(R,U).
            // Both are valid depending on convention (e.g. glTF asset front is +Z = +cross(R,U) in RH Y-up X-right).
            // Handedness is declared metadata; we require it known but do not infer it from F sign.
            const glm::vec3 crossRU = glm::cross(R, U);
            const bool matchesPlus = glm::length(F - crossRU) <= 1e-4f;
            const bool matchesMinus = glm::length(F + crossRU) <= 1e-4f;
            if (!matchesPlus && !matchesMinus) {
                std::ostringstream ss;
                ss << label << " coordinate metadata inconsistent: Forward(" << AxisName(m.ForwardAxis)
                   << ") is not collinear with cross(Right,Up); expected third orthogonal axis";
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InvalidInput, ss.str());
            }
            return MotionIOResult<glm::mat3>::Success(B);
        }

        bool QuatEquivalent(const glm::quat& a, const glm::quat& b, float tol)
        {
            glm::quat na = glm::normalize(a);
            glm::quat nb = glm::normalize(b);
            float d = std::abs(glm::dot(na, nb));
            return d >= 1.0f - tol;
        }

        bool MetadataEqual(const CoordinateMetadata& a, const CoordinateMetadata& b)
        {
            return a.UpAxis==b.UpAxis && a.ForwardAxis==b.ForwardAxis && a.RightAxis==b.RightAxis && a.Hand==b.Hand && a.Space==b.Space;
        }
        bool UnitsEqual(const UnitMetadata& a, const UnitMetadata& b)
        {
            if (a.Unit != b.Unit) return false;
            if (a.MetersPerUnit.has_value() != b.MetersPerUnit.has_value()) return false;
            if (a.MetersPerUnit.has_value() && std::abs(*a.MetersPerUnit - *b.MetersPerUnit) > 1e-12) return false;
            return true;
        }
    }

    bool HasConvertibleCoordinateMetadata(const CoordinateMetadata& m)
    {
        if (!IsKnownAxis(m.RightAxis) || !IsKnownAxis(m.UpAxis) || !IsKnownAxis(m.ForwardAxis)) return false;
        if (m.Hand == Handedness::Unknown) return false;
        auto b = BuildBasis(m, "check");
        return b.Ok();
    }

    MotionIOResult<glm::mat3> BuildCoordinateConversionMatrix(
        const CoordinateMetadata& source,
        const CoordinateMetadata& target)
    {
        auto sB = BuildBasis(source, "Source");
        if (!sB.Ok()) return sB;
        auto tB = BuildBasis(target, "Target");
        if (!tB.Ok()) return tB;
        // C_local = B_t^-1 * B_s, maps source-local (R,U,F) coords to target-local (R,U,F) coords.
        // For orthonormal basis, inverse is transpose.
        glm::mat3 C = glm::transpose(tB.Value) * sB.Value;
        // Validate C is orthogonal
        glm::mat3 shouldBeI = glm::transpose(C) * C;
        for (int c=0;c<3;++c) for (int r=0;r<3;++r) {
            float expected = (c==r)?1.0f:0.0f;
            if (std::abs(shouldBeI[c][r] - expected) > 1e-4f)
                return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InternalError, "Coordinate conversion matrix is not orthogonal");
        }
        float detC = glm::determinant(C);
        if (!std::isfinite(detC) || std::abs(std::abs(detC)-1.0f) > 1e-4f)
            return MotionIOResult<glm::mat3>::Failure(MotionIOErrorCode::InternalError, "Coordinate conversion matrix determinant invalid");
        return MotionIOResult<glm::mat3>::Success(C);
    }

    MotionIOResult<MotionNormalizationResult> NormalizeMotionClip(
        const MotionClip& clip,
        const MotionNormalizationOptions& options)
    {
        MotionNormalizationResult out;
        out.Clip = clip;

        // Validate input clip first? We normalize data; validation may be done by caller. But be safe.
        if (options.NormalizeCoordinates)
        {
            const bool srcKnown = HasConvertibleCoordinateMetadata(clip.Coordinates);
            const bool tgtKnown = HasConvertibleCoordinateMetadata(options.TargetCoordinates);
            if (!srcKnown || !tgtKnown)
            {
                if (options.RequireKnownCoordinates) {
                    std::string reason;
                    if (!srcKnown) reason += "source coordinates unknown/incomplete/inconsistent";
                    if (!srcKnown && !tgtKnown) reason += "; ";
                    if (!tgtKnown) reason += "target coordinates unknown/incomplete/inconsistent";
                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput,
                        "Cannot normalize coordinates: " + reason + ". Provide explicit coordinate metadata or disable RequireKnownCoordinates.");
                }
                out.Warnings.push_back("Coordinate normalization skipped: source or target coordinates unknown/incomplete.");
            }
            else
            {
                bool already = MetadataEqual(clip.Coordinates, options.TargetCoordinates);
                if (already && options.RejectAlreadyNormalized) {
                    // Treat as no-op success with warning? Or reject? "Evitar conversiones dobles" - returning same clip is safer than error.
                    out.WasAlreadyNormalized = true;
                    out.Warnings.push_back("Clip coordinates already match target convention; coordinate normalization not applied.");
                }
                else if (!already)
                {
                    auto cR = BuildCoordinateConversionMatrix(clip.Coordinates, options.TargetCoordinates);
                    if (!cR.Ok()) return MotionIOResult<MotionNormalizationResult>::Failure(cR.Error.Code, cR.Error.Message, cR.Error.Context);
                    const glm::mat3 C = cR.Value;
                    const glm::mat3 Cinv = glm::transpose(C); // orthogonal
                    const float detC = glm::determinant(C);

                    for (auto& f : out.Clip.Frames)
                    {
                        if (f.Root.has_value())
                        {
                            if (f.Root->Position.has_value()) {
                                glm::vec3 p = C * (*f.Root->Position);
                                if (!IsFinite(p)) return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Non-finite root position after coordinate normalization");
                                f.Root->Position = p;
                            }
                            if (f.Root->Rotation.has_value()) {
                                glm::quat q = *f.Root->Rotation;
                                if (!IsValidQuaternion(q)) return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid root rotation before normalization");
                                glm::mat3 R = glm::mat3_cast(glm::normalize(q));
                                glm::mat3 Rt = C * R * Cinv;
                                // Rt should be proper rotation (det +1)
                                float detRt = glm::determinant(Rt);
                                if (!std::isfinite(detRt) || std::abs(detRt - 1.0f) > 1e-3f)
                                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InternalError, "Root rotation determinant not +1 after normalization");
                                // re-orthonormalize via quat
                                glm::quat qt = glm::quat_cast(Rt);
                                if (glm::length(qt) <= 1e-8f || !IsFinite(qt))
                                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InternalError, "Root rotation invalid after normalization");
                                f.Root->Rotation = glm::normalize(qt);
                            }
                        }
                        for (auto& j : f.Joints)
                        {
                            if (j.Position.has_value()) {
                                glm::vec3 p = C * (*j.Position);
                                if (!IsFinite(p)) return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Non-finite joint position after coordinate normalization");
                                j.Position = p;
                            }
                            if (j.Rotation.has_value()) {
                                glm::quat q = *j.Rotation;
                                if (!IsValidQuaternion(q)) return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid joint rotation before normalization");
                                glm::mat3 R = glm::mat3_cast(glm::normalize(q));
                                glm::mat3 Rt = C * R * Cinv;
                                float detRt = glm::determinant(Rt);
                                if (!std::isfinite(detRt) || std::abs(detRt - 1.0f) > 1e-3f)
                                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InternalError, "Joint rotation determinant not +1 after normalization");
                                glm::quat qt = glm::quat_cast(Rt);
                                if (glm::length(qt) <= 1e-8f || !IsFinite(qt))
                                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InternalError, "Joint rotation invalid after normalization");
                                j.Rotation = glm::normalize(qt);
                            }
                        }
                    }

                    out.Clip.Coordinates = options.TargetCoordinates;
                    out.Clip.Capabilities.HasCoordinateMetadata = true;
                    out.CoordinatesNormalized = true;
                    (void)detC;
                }
            }
        }

        if (options.NormalizeUnits)
        {
            const auto& srcU = clip.Units;
            const auto& tgtU = options.TargetUnits;
            bool srcKnown = srcU.MetersPerUnit.has_value() && std::isfinite(*srcU.MetersPerUnit) && *srcU.MetersPerUnit > 0.0;
            bool tgtKnown = tgtU.MetersPerUnit.has_value() && std::isfinite(*tgtU.MetersPerUnit) && *tgtU.MetersPerUnit > 0.0;
            if (!srcKnown || !tgtKnown)
            {
                if (options.RequireKnownUnits) {
                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput,
                        "Cannot normalize units: source or target MetersPerUnit unknown/invalid");
                }
                out.Warnings.push_back("Unit normalization skipped: source or target MetersPerUnit unknown/invalid.");
            }
            else
            {
                const double srcMPU = *srcU.MetersPerUnit;
                const double tgtMPU = *tgtU.MetersPerUnit;
                const double scale = srcMPU / tgtMPU; // value_in_target_units = value_in_source_units * scale
                if (!std::isfinite(scale) || scale <= 0.0)
                    return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid unit scale computed");
                bool already = UnitsEqual(out.Clip.Units, options.TargetUnits);
                if (already && options.RejectAlreadyNormalized) {
                    out.WasAlreadyNormalized = true;
                    out.Warnings.push_back("Clip units already match target; unit normalization not applied.");
                }
                else if (std::abs(scale - 1.0) > 1e-15)
                {
                    for (auto& f : out.Clip.Frames)
                    {
                        if (f.Root.has_value() && f.Root->Position.has_value()) {
                            glm::vec3 p = *f.Root->Position * static_cast<float>(scale);
                            if (!IsFinite(p)) return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Non-finite root position after unit normalization");
                            f.Root->Position = p;
                        }
                        for (auto& j : f.Joints) {
                            if (j.Position.has_value()) {
                                glm::vec3 p = *j.Position * static_cast<float>(scale);
                                if (!IsFinite(p)) return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput, "Non-finite joint position after unit normalization");
                                j.Position = p;
                            }
                        }
                    }
                    out.Clip.Units = options.TargetUnits;
                    out.Clip.Capabilities.HasUnitMetadata = true;
                    out.UnitsNormalized = true;
                }
                else
                {
                    out.Clip.Units = options.TargetUnits;
                    out.Clip.Capabilities.HasUnitMetadata = true;
                    out.Warnings.push_back("Unit scale is 1.0; units metadata normalized without position scaling.");
                }
            }
        }

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) {
            std::string msg = "Normalized MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return MotionIOResult<MotionNormalizationResult>::Failure(MotionIOErrorCode::InvalidMotionClip, msg, out.Clip.Name);
        }

        return MotionIOResult<MotionNormalizationResult>::Success(std::move(out));
    }
}
