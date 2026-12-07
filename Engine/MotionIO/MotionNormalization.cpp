#include "MotionNormalization.hpp"

#include "Animation/MotionValidation.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <sstream>
#include <utility>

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
                    out.Clip.Units.NormalizedToMeters = (options.TargetUnits.Unit == DistanceUnit::Meters);
                    out.Clip.Capabilities.HasUnitMetadata = true;
                    out.UnitsNormalized = true;
                }
                else
                {
                    out.Clip.Units = options.TargetUnits;
                    out.Clip.Units.NormalizedToMeters = (options.TargetUnits.Unit == DistanceUnit::Meters);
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

    namespace
    {
        bool IsKnownUnit(DistanceUnit u)
        {
            return u == DistanceUnit::Meters || u == DistanceUnit::Centimeters || u == DistanceUnit::Millimeters;
        }

        double KnownUnitToMeters(DistanceUnit u)
        {
            switch (u) {
            case DistanceUnit::Meters: return 1.0;
            case DistanceUnit::Centimeters: return 0.01;
            case DistanceUnit::Millimeters: return 0.001;
            default: return 0.0;
            }
        }

        MotionIOResult<double> ResolveSourceToTargetUnitScale(const UnitMetadata& src, DistanceUnit targetUnit, double targetMetersPerUnit)
        {
            if (!(targetMetersPerUnit > 0.0) || !std::isfinite(targetMetersPerUnit))
                return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Target MetersPerUnit must be finite and > 0");
            if (targetUnit == DistanceUnit::Unknown)
                return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Target unit must be known");

            double srcMPU = 0.0;
            if (src.MetersPerUnit.has_value())
            {
                srcMPU = *src.MetersPerUnit;
                if (!(srcMPU > 0.0) || !std::isfinite(srcMPU))
                    return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Source MetersPerUnit must be finite and > 0");
            }
            else if (IsKnownUnit(src.Unit))
            {
                srcMPU = KnownUnitToMeters(src.Unit);
            }
            else
            {
                return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Source unit metadata unknown; cannot convert units without explicit MetersPerUnit or supported unit");
            }

            // If MetersPerUnit is present, trust it as explicit conversion factor; if unit also known, it must be coherent.
            if (src.MetersPerUnit.has_value() && IsKnownUnit(src.Unit))
            {
                double expected = KnownUnitToMeters(src.Unit);
                if (std::abs(srcMPU - expected) > 1e-9)
                    return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Source Unit/MetersPerUnit metadata is inconsistent");
            }
            if (!IsKnownUnit(src.Unit) && !src.MetersPerUnit.has_value())
                return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Unsupported/unknown source unit");

            double scale = srcMPU / targetMetersPerUnit;
            if (!(scale > 0.0) || !std::isfinite(scale))
                return MotionIOResult<double>::Failure(MotionIOErrorCode::InvalidInput, "Computed unit scale is invalid");
            return MotionIOResult<double>::Success(scale);
        }

        void ScaleClipPositions(MotionClip& clip, double scale)
        {
            const float s = static_cast<float>(scale);
            for (auto& f : clip.Frames)
            {
                if (f.Root.has_value() && f.Root->Position.has_value())
                    f.Root->Position = *f.Root->Position * s;
                for (auto& j : f.Joints)
                    if (j.Position.has_value()) j.Position = *j.Position * s;
            }
        }
    }

    MotionIOResult<MotionUnitNormalizationResult> NormalizeMotionUnits(
        const MotionClip& clip,
        const MotionUnitNormalizationOptions& options)
    {
        MotionUnitNormalizationResult out;
        out.Clip = clip;

        if (options.TargetUnit != DistanceUnit::Meters || std::abs(options.TargetMetersPerUnit - 1.0) > 1e-12)
        {
            // 08-146 target is meters; keep API explicit but enforce supported target to avoid ambiguity.
            return MotionIOResult<MotionUnitNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput,
                "NormalizeMotionUnits currently supports target meters with MetersPerUnit=1.0");
        }

        const bool alreadyMeters = clip.Units.Unit == DistanceUnit::Meters
            && clip.Units.MetersPerUnit.has_value()
            && std::abs(*clip.Units.MetersPerUnit - 1.0) <= 1e-12;
        if (alreadyMeters && clip.Units.NormalizedToMeters)
        {
            if (options.RejectAlreadyNormalized)
            {
                out.WasAlreadyNormalized = true;
                out.Warnings.push_back("Clip units already normalized to meters; conversion not applied.");
                return MotionIOResult<MotionUnitNormalizationResult>::Success(std::move(out));
            }
        }

        if (!IsKnownUnit(clip.Units.Unit) && !clip.Units.MetersPerUnit.has_value())
        {
            if (options.RequireKnownUnits)
                return MotionIOResult<MotionUnitNormalizationResult>::Failure(MotionIOErrorCode::InvalidInput,
                    "Cannot normalize units: source unit unknown and MetersPerUnit missing");
            out.Warnings.push_back("Unit normalization skipped: source unit unknown.");
            return MotionIOResult<MotionUnitNormalizationResult>::Success(std::move(out));
        }

        auto scaleR = ResolveSourceToTargetUnitScale(clip.Units, options.TargetUnit, options.TargetMetersPerUnit);
        if (!scaleR.Ok())
        {
            if (options.RequireKnownUnits)
                return MotionIOResult<MotionUnitNormalizationResult>::Failure(scaleR.Error.Code, scaleR.Error.Message, scaleR.Error.Context);
            out.Warnings.push_back("Unit normalization skipped: " + scaleR.Error.Message);
            return MotionIOResult<MotionUnitNormalizationResult>::Success(std::move(out));
        }

        const double scale = scaleR.Value;
        out.AppliedScale = scale;
        if (std::abs(scale - 1.0) > 1e-15)
        {
            ScaleClipPositions(out.Clip, scale);
            out.UnitsNormalized = true;
        }
        else
        {
            out.Warnings.push_back("Unit scale is 1.0; metadata normalized without position scaling.");
        }

        out.Clip.Units.Unit = DistanceUnit::Meters;
        out.Clip.Units.MetersPerUnit = 1.0;
        out.Clip.Units.UnitProvenance = clip.Units.UnitProvenance == MetadataProvenance::Unknown ? MetadataProvenance::ExplicitUser : clip.Units.UnitProvenance;
        out.Clip.Units.ScaleProvenance = MetadataProvenance::ExplicitUser;
        out.Clip.Units.NormalizedToMeters = true;
        out.Clip.Capabilities.HasUnitMetadata = true;

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors())
        {
            std::string msg = "Unit-normalized MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return MotionIOResult<MotionUnitNormalizationResult>::Failure(MotionIOErrorCode::InvalidMotionClip, msg, out.Clip.Name);
        }
        return MotionIOResult<MotionUnitNormalizationResult>::Success(std::move(out));
    }

    MotionIOResult<MotionBodyScaleResult> NormalizeMotionBodyScale(
        const MotionClip& clip,
        const MotionBodyScaleOptions& options)
    {
        MotionBodyScaleResult out;
        out.Clip = clip;

        if (clip.Units.BodyScaleApplied && options.RejectAlreadyApplied)
        {
            out.WasAlreadyApplied = true;
            out.Warnings.push_back("Body scale already applied; operation not applied.");
            return MotionIOResult<MotionBodyScaleResult>::Success(std::move(out));
        }

        double src = 0.0;
        double tgt = 0.0;
        if (options.Mode == MotionBodyScaleMode::KnownHeight)
        {
            src = options.SourceHeight;
            tgt = options.TargetHeight;
        }
        else if (options.Mode == MotionBodyScaleMode::SegmentLength)
        {
            src = options.SourceLength;
            tgt = options.TargetLength;
        }
        else
        {
            return MotionIOResult<MotionBodyScaleResult>::Failure(MotionIOErrorCode::InvalidInput, "Unsupported body scale mode");
        }

        if (!(src > 0.0) || !std::isfinite(src))
            return MotionIOResult<MotionBodyScaleResult>::Failure(MotionIOErrorCode::InvalidInput, "Source dimension must be finite and > 0");
        if (!(tgt > 0.0) || !std::isfinite(tgt))
            return MotionIOResult<MotionBodyScaleResult>::Failure(MotionIOErrorCode::InvalidInput, "Target dimension must be finite and > 0");

        const double scale = tgt / src;
        if (!(scale > 0.0) || !std::isfinite(scale))
            return MotionIOResult<MotionBodyScaleResult>::Failure(MotionIOErrorCode::InvalidInput, "Computed body scale factor is invalid");

        out.AppliedScale = scale;
        if (std::abs(scale - 1.0) > 1e-15)
        {
            ScaleClipPositions(out.Clip, scale);
            out.ScaleApplied = true;
        }
        else
        {
            out.Warnings.push_back("Body scale factor is 1.0; positions unchanged.");
        }

        out.Clip.Units.BodyScaleApplied = true;
        out.Clip.Units.ScaleProvenance = MetadataProvenance::ExplicitUser;
        out.Clip.Capabilities.HasUnitMetadata = HasKnownUnitMetadata(out.Clip.Units) || out.Clip.Units.NormalizedToMeters || out.Clip.Units.BodyScaleApplied;

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors())
        {
            std::string msg = "Body-scaled MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return MotionIOResult<MotionBodyScaleResult>::Failure(MotionIOErrorCode::InvalidMotionClip, msg, out.Clip.Name);
        }
        return MotionIOResult<MotionBodyScaleResult>::Success(std::move(out));
    }

    namespace
    {
        struct SampleRef
        {
            const MotionFrame* Frame = nullptr;
            std::size_t Index = 0;
        };

        const MotionJointSample* FindJoint(const MotionFrame& f, const MotionJointId& id)
        {
            for (const auto& j : f.Joints)
                if (j.Joint == id) return &j;
            return nullptr;
        }

        glm::quat SlerpSafe(const glm::quat& a, const glm::quat& b, float t)
        {
            glm::quat qa = glm::normalize(a);
            glm::quat qb = glm::normalize(b);
            if (glm::dot(qa, qb) < 0.0f) qb = -qb;
            glm::quat q = glm::slerp(qa, qb, glm::clamp(t, 0.0f, 1.0f));
            if (glm::length(q) <= 1e-8f || !IsFinite(q)) q = qa;
            return glm::normalize(q);
        }
    }

    MotionIOResult<MotionResampleResult> ResampleMotionClip(
        const MotionClip& clip,
        const MotionResampleOptions& options)
    {
        MotionResampleResult out;
        out.Clip = clip;
        out.InputFrameCount = clip.Frames.size();

        if (!(options.TargetFramesPerSecond > 0.0) || !std::isfinite(options.TargetFramesPerSecond))
            return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "TargetFramesPerSecond must be finite and > 0");
        if (clip.Frames.empty())
            return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "Cannot resample empty clip");

        // Validate timestamps and strict monotonicity
        for (std::size_t i = 0; i < clip.Frames.size(); ++i)
        {
            const double ts = clip.Frames[i].TimestampSeconds;
            if (!std::isfinite(ts))
                return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "Non-finite timestamp in input clip", "frames[" + std::to_string(i) + "]");
            if (i > 0)
            {
                const double prev = clip.Frames[i - 1].TimestampSeconds;
                if (ts == prev)
                    return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "Duplicate timestamps are not allowed for resampling", "frames[" + std::to_string(i) + "]");
                if (ts < prev)
                    return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "Timestamps must be strictly increasing for resampling", "frames[" + std::to_string(i) + "]");
            }
        }

        const double t0 = clip.Frames.front().TimestampSeconds;
        const double t1 = clip.Frames.back().TimestampSeconds;
        if (!(t1 >= t0))
            return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid clip duration");
        out.InputDurationSeconds = t1 - t0;

        const double fps = options.TargetFramesPerSecond;
        const double dt = 1.0 / fps;
        std::size_t outCount = 1;
        if (out.InputDurationSeconds > 0.0)
        {
            // Explicit frame-count policy: include start and end interval, preserving duration within +/-1 frame.
            // N = floor(duration * fps + 1e-9) + 1, then ensure last sample >= t1 - dt/2 by adding one if needed.
            outCount = static_cast<std::size_t>(std::floor(out.InputDurationSeconds * fps + 1e-9)) + 1;
            if (outCount < 1) outCount = 1;
            const double lastTs = t0 + static_cast<double>(outCount - 1) * dt;
            if (lastTs + dt * 0.5 < t1) ++outCount;
        }
        out.OutputFrameCount = outCount;

        // Build output timeline
        std::vector<double> outTimes;
        outTimes.reserve(outCount);
        for (std::size_t i = 0; i < outCount; ++i)
        {
            double ts = t0 + static_cast<double>(i) * dt;
            if (ts > t1) ts = t1; // no extrapolation
            if (!outTimes.empty() && !(ts > outTimes.back()))
            {
                // guarantee strict increase for validation; clamp to t1
                ts = std::min(t1, std::nextafter(outTimes.back(), std::numeric_limits<double>::infinity()));
            }
            outTimes.push_back(ts);
        }
        if (!outTimes.empty()) outTimes.back() = t1; // preserve end of clip exactly
        for (std::size_t i = 1; i < outTimes.size(); ++i)
        {
            if (!(outTimes[i] > outTimes[i - 1]))
                outTimes[i] = std::min(t1, std::nextafter(outTimes[i - 1], std::numeric_limits<double>::infinity()));
        }
        // If we could not make strictly increasing up to t1 (degenerate dt), fail clearly.
        for (std::size_t i = 1; i < outTimes.size(); ++i)
            if (!(outTimes[i] > outTimes[i - 1]))
                return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidInput, "Cannot generate strictly increasing resample timeline with requested FPS/duration");

        out.OutputDurationSeconds = outTimes.back() - outTimes.front();
        if (std::abs(out.OutputDurationSeconds - out.InputDurationSeconds) > (dt + 1e-6))
        {
            // Should not happen with policy above, but be explicit.
            return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InternalError, "Resample duration deviates by more than one frame");
        }

        // Collect all joint IDs seen in clip (capabilities/global presence, not fabricated per-frame)
        std::vector<MotionJointId> jointIds;
        for (const auto& f : clip.Frames)
        {
            for (const auto& j : f.Joints)
            {
                if (std::find(jointIds.begin(), jointIds.end(), j.Joint) == jointIds.end())
                    jointIds.push_back(j.Joint);
            }
        }

        out.Clip.Frames.clear();
        out.Clip.Frames.reserve(outTimes.size());

        std::size_t srcIdx = 0;
        for (double ts : outTimes)
        {
            while (srcIdx + 1 < clip.Frames.size() && clip.Frames[srcIdx + 1].TimestampSeconds < ts - 1e-12)
                ++srcIdx;
            std::size_t i0 = srcIdx;
            std::size_t i1 = std::min(srcIdx + 1, clip.Frames.size() - 1);
            if (ts + 1e-12 >= clip.Frames[i1].TimestampSeconds) { i0 = i1; }
            // ensure surrounding bracket
            if (clip.Frames[i0].TimestampSeconds > ts && i0 > 0) i0--;
            if (clip.Frames[i1].TimestampSeconds < ts && i1 + 1 < clip.Frames.size()) i1++;
            // proper bracket search around ts
            // find i1 as first >= ts
            std::size_t hi = 0;
            while (hi < clip.Frames.size() && clip.Frames[hi].TimestampSeconds < ts - 1e-12) ++hi;
            if (hi == 0) { i0 = 0; i1 = 0; }
            else if (hi >= clip.Frames.size()) { i0 = clip.Frames.size() - 1; i1 = i0; }
            else if (std::abs(clip.Frames[hi].TimestampSeconds - ts) <= 1e-12) { i0 = hi; i1 = hi; }
            else { i1 = hi; i0 = hi - 1; }

            const MotionFrame& f0 = clip.Frames[i0];
            const MotionFrame& f1 = clip.Frames[i1];
            const double tA = f0.TimestampSeconds;
            const double tB = f1.TimestampSeconds;
            float alpha = 0.0f;
            if (i1 != i0 && tB > tA)
            {
                alpha = static_cast<float>((ts - tA) / (tB - tA));
                alpha = std::clamp(alpha, 0.0f, 1.0f);
            }

            MotionFrame of;
            of.TimestampSeconds = ts;

            // Root
            const bool rootPresent0 = f0.Root.has_value();
            const bool rootPresent1 = f1.Root.has_value();
            if (rootPresent0 || rootPresent1)
            {
                const MotionRootSample* r0 = rootPresent0 ? &(*f0.Root) : nullptr;
                const MotionRootSample* r1 = rootPresent1 ? &(*f1.Root) : nullptr;
                MotionRootSample rr;
                bool any = false;
                // position
                if (r0 && r1 && r0->Position.has_value() && r1->Position.has_value())
                {
                    rr.Position = glm::mix(*r0->Position, *r1->Position, alpha);
                    any = true;
                    if (i0 != i1) ++out.InterpolatedSampleCount;
                }
                else if (r0 && r0->Position.has_value() && (i0 == i1 || ts <= tA + 1e-12))
                {
                    rr.Position = *r0->Position; any = true;
                }
                else if (r1 && r1->Position.has_value() && (i0 == i1))
                {
                    rr.Position = *r1->Position; any = true;
                }
                else if ((r0 && r0->Position.has_value()) || (r1 && r1->Position.has_value()))
                {
                    // missing on one side - conservative: do not fabricate
                    ++out.MissingSampleCount;
                }
                // rotation
                if (r0 && r1 && r0->Rotation.has_value() && r1->Rotation.has_value())
                {
                    rr.Rotation = SlerpSafe(*r0->Rotation, *r1->Rotation, alpha);
                    any = true;
                    if (i0 != i1) ++out.InterpolatedSampleCount;
                }
                else if (r0 && r0->Rotation.has_value() && (i0 == i1 || ts <= tA + 1e-12))
                {
                    rr.Rotation = glm::normalize(*r0->Rotation); any = true;
                }
                else if (r1 && r1->Rotation.has_value() && (i0 == i1))
                {
                    rr.Rotation = glm::normalize(*r1->Rotation); any = true;
                }
                else if ((r0 && r0->Rotation.has_value()) || (r1 && r1->Rotation.has_value()))
                {
                    ++out.MissingSampleCount;
                }
                if (any) of.Root = rr;
            }

            // Joints: only preserve IDs that exist in source clip; no fabrication.
            for (const auto& jid : jointIds)
            {
                const MotionJointSample* j0 = FindJoint(f0, jid);
                const MotionJointSample* j1s = FindJoint(f1, jid);
                if (!j0 && !j1s) continue; // absent in both surrounding frames

                MotionJointSample oj;
                oj.Joint = jid;
                bool any = false;

                auto handlePos = [&](void){
                    const bool p0 = j0 && j0->Position.has_value();
                    const bool p1 = j1s && j1s->Position.has_value();
                    if (p0 && p1) { oj.Position = glm::mix(*j0->Position, *j1s->Position, alpha); any = true; if (i0!=i1) ++out.InterpolatedSampleCount; }
                    else if (p0 && (i0==i1 || ts <= tA + 1e-12)) { oj.Position = *j0->Position; any = true; }
                    else if (p1 && i0==i1) { oj.Position = *j1s->Position; any = true; }
                    else if (p0 || p1) { ++out.MissingSampleCount; }
                };
                auto handleRot = [&](void){
                    const bool r0p = j0 && j0->Rotation.has_value();
                    const bool r1p = j1s && j1s->Rotation.has_value();
                    if (r0p && r1p) { oj.Rotation = SlerpSafe(*j0->Rotation, *j1s->Rotation, alpha); any = true; if (i0!=i1) ++out.InterpolatedSampleCount; }
                    else if (r0p && (i0==i1 || ts <= tA + 1e-12)) { oj.Rotation = glm::normalize(*j0->Rotation); any = true; }
                    else if (r1p && i0==i1) { oj.Rotation = glm::normalize(*j1s->Rotation); any = true; }
                    else if (r0p || r1p) { ++out.MissingSampleCount; }
                };
                auto handleConf = [&](void){
                    const bool c0p = j0 && j0->Confidence.has_value();
                    const bool c1p = j1s && j1s->Confidence.has_value();
                    if (c0p && c1p) {
                        float cv = (*j0->Confidence) * (1.0f - alpha) + (*j1s->Confidence) * alpha;
                        cv = std::clamp(cv, 0.0f, 1.0f);
                        oj.Confidence = cv; any = true; if (i0!=i1) ++out.InterpolatedSampleCount;
                    }
                    else if (c0p && (i0==i1 || ts <= tA + 1e-12)) { oj.Confidence = std::clamp(*j0->Confidence, 0.0f, 1.0f); any = true; }
                    else if (c1p && i0==i1) { oj.Confidence = std::clamp(*j1s->Confidence, 0.0f, 1.0f); any = true; }
                    else if (c0p || c1p) { ++out.MissingSampleCount; }
                };
                handlePos();
                handleRot();
                handleConf();

                if (any) of.Joints.push_back(std::move(oj));
            }

            out.Clip.Frames.push_back(std::move(of));
        }

        out.Clip.Capabilities.HasTimestamps = !out.Clip.Frames.empty();
        // Recompute capabilities from actual output (preserve "no fabrication" and real presence)
        bool hasJP=false,hasJR=false,hasRP=false,hasRR=false,hasC=false;
        for (const auto& f : out.Clip.Frames) {
            if (f.Root.has_value()) { if (f.Root->Position.has_value()) hasRP=true; if (f.Root->Rotation.has_value()) hasRR=true; }
            for (const auto& j : f.Joints) { if (j.Position.has_value()) hasJP=true; if (j.Rotation.has_value()) hasJR=true; if (j.Confidence.has_value()) hasC=true; }
        }
        out.Clip.Capabilities.HasJointPositions = hasJP;
        out.Clip.Capabilities.HasJointRotations = hasJR;
        out.Clip.Capabilities.HasRootPosition = hasRP;
        out.Clip.Capabilities.HasRootRotation = hasRR;
        out.Clip.Capabilities.HasConfidence = hasC;

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors())
        {
            std::string msg = "Resampled MotionClip invalid: " + vr.Errors.front().Message;
            if (!vr.Errors.front().Path.empty()) msg += " @ " + vr.Errors.front().Path;
            return MotionIOResult<MotionResampleResult>::Failure(MotionIOErrorCode::InvalidMotionClip, msg, out.Clip.Name);
        }

        out.Resampled = true;
        out.Warnings.push_back("Resampling policy: linear positions/confidence (clamped), SLERP rotations, no extrapolation, missing channels preserved as absent when not present in both surrounding keyframes.");
        return MotionIOResult<MotionResampleResult>::Success(std::move(out));
    }

    // ---------------------------------------------------------------------
    // 08-147 helpers
    // ---------------------------------------------------------------------
    namespace
    {
        bool JointSelected(const std::vector<MotionJointId>& sel, const MotionJointId& id)
        {
            if (sel.empty()) return true;
            return std::find(sel.begin(), sel.end(), id) != sel.end();
        }

        struct Vec3TrackSample { std::size_t Frame; double T; glm::vec3 V; float Confidence = 1.0f; bool HasConfidence = false; };
        struct QuatTrackSample { std::size_t Frame; double T; glm::quat Q; float Confidence = 1.0f; bool HasConfidence = false; };

        std::vector<Vec3TrackSample> CollectJointPos(const MotionClip& clip, const MotionJointId& id)
        {
            std::vector<Vec3TrackSample> out;
            for (std::size_t i=0;i<clip.Frames.size();++i) {
                const MotionJointSample* j = FindJoint(clip.Frames[i], id);
                if (!j || !j->Position.has_value()) continue;
                Vec3TrackSample s; s.Frame=i; s.T=clip.Frames[i].TimestampSeconds; s.V=*j->Position;
                if (j->Confidence.has_value()) { s.HasConfidence=true; s.Confidence=*j->Confidence; }
                out.push_back(s);
            }
            return out;
        }
        std::vector<QuatTrackSample> CollectJointRot(const MotionClip& clip, const MotionJointId& id)
        {
            std::vector<QuatTrackSample> out;
            for (std::size_t i=0;i<clip.Frames.size();++i) {
                const MotionJointSample* j = FindJoint(clip.Frames[i], id);
                if (!j || !j->Rotation.has_value()) continue;
                QuatTrackSample s; s.Frame=i; s.T=clip.Frames[i].TimestampSeconds; s.Q=glm::normalize(*j->Rotation);
                if (j->Confidence.has_value()) { s.HasConfidence=true; s.Confidence=*j->Confidence; }
                out.push_back(s);
            }
            return out;
        }

        double Median(std::vector<double> v)
        {
            if (v.empty()) return 0.0;
            std::sort(v.begin(), v.end());
            size_t m=v.size()/2;
            if (v.size()%2==1) return v[m];
            return 0.5*(v[m-1]+v[m]);
        }

        double StdDev(const std::vector<double>& v)
        {
            if (v.empty()) return 0.0;
            double mean=0; for(double x:v) mean+=x; mean/=double(v.size());
            double acc=0; for(double x:v){ double d=x-mean; acc+=d*d; }
            return std::sqrt(acc / double(v.size()));
        }

        bool IsUniform(const MotionClip& clip, double& medianDt, double maxRelRatio)
        {
            if (clip.Frames.size() < 2) { medianDt = 0.0; return true; }
            std::vector<double> dts; dts.reserve(clip.Frames.size()-1);
            for (size_t i=1;i<clip.Frames.size();++i) dts.push_back(clip.Frames[i].TimestampSeconds - clip.Frames[i-1].TimestampSeconds);
            medianDt = Median(dts);
            if (!(medianDt > 1e-9)) return false;
            for (double dt: dts) if (std::abs(dt-medianDt) > medianDt*maxRelRatio) return false;
            return true;
        }

        class OneEuroScalar
        {
        public:
            OneEuroScalar(double minCutoff, double beta, double dCutoff) : m_minCutoff(minCutoff), m_beta(beta), m_dCutoff(dCutoff) {}
            double filter(double x, double dt)
            {
                dt = std::max(dt, 1e-6);
                double dx = m_hasPrev ? (x - m_prev) / dt : 0.0;
                double edx = lowpass(dx, m_prevDx, alpha(dt, m_dCutoff), m_hasPrevDx);
                m_prevDx = edx; m_hasPrevDx = true;
                double cutoff = m_minCutoff + m_beta * std::abs(edx);
                double ex = lowpass(x, m_prev, alpha(dt, cutoff), m_hasPrev);
                m_prev = ex; m_hasPrev = true;
                return ex;
            }
        private:
            static double alpha(double dt, double cutoff)
            {
                double tau = 1.0 / (2.0 * 3.14159265358979323846 * std::max(cutoff, 1e-6));
                return 1.0 / (1.0 + tau / std::max(dt, 1e-9));
            }
            static double lowpass(double x, double prev, double a, bool hasPrev)
            {
                if (!hasPrev) return x;
                return a * x + (1.0 - a) * prev;
            }
            double m_minCutoff, m_beta, m_dCutoff;
            double m_prev=0, m_prevDx=0;
            bool m_hasPrev=false, m_hasPrevDx=false;
        };

        struct Biquad
        {
            double b0=1,b1=0,b2=0,a1=0,a2=0;
            double z1=0,z2=0; bool initialized=false;
            double process(double x)
            {
                if (!initialized) { z1=x*(1-b0); z2=x*(b2-a2); initialized=true; }
                double y = b0*x + z1;
                z1 = b1*x - a1*y + z2;
                z2 = b2*x - a2*y;
                return y;
            }
        };

        Biquad MakeLowPass2(double fs, double fc)
        {
            // Butterworth 2nd order bilinear transform
            const double pi = 3.14159265358979323846;
            double fcn = std::clamp(fc / std::max(fs, 1e-6), 1e-6, 0.499);
            double K = std::tan(pi * fcn);
            double K2 = K*K;
            double sqrt2 = std::sqrt(2.0);
            double norm = 1.0 / (1.0 + sqrt2*K + K2);
            Biquad b;
            b.b0 = K2 * norm;
            b.b1 = 2.0 * b.b0;
            b.b2 = b.b0;
            b.a1 = 2.0 * (K2 - 1.0) * norm;
            b.a2 = (1.0 - sqrt2*K + K2) * norm;
            return b;
        }

        std::vector<double> Butterworth2ForwardBackward(const std::vector<double>& x, double fs, double fc)
        {
            if (x.empty()) return {};
            Biquad fwd = MakeLowPass2(fs, fc);
            std::vector<double> y(x.size());
            for (size_t i=0;i<x.size();++i) y[i]=fwd.process(x[i]);
            Biquad bwd = MakeLowPass2(fs, fc);
            std::vector<double> z(x.size());
            for (size_t i=x.size(); i-->0;) z[i]=bwd.process(y[i]);
            return z;
        }

        glm::quat NormalizeQuatSafe(const glm::quat& q, const glm::quat& fallback)
        {
            if (!IsFinite(q)) return fallback;
            float len = glm::length(q);
            if (len <= 1e-8f) return fallback;
            return glm::normalize(q);
        }
    }

    MotionIOResult<MotionSmoothResult> SmoothMotionClip(
        const MotionClip& clip,
        const MotionSmoothOptions& options)
    {
        MotionSmoothResult out; out.Clip = clip;
        if (clip.Frames.empty()) return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidInput, "Cannot smooth empty clip");
        if (options.Filter == MotionSmoothFilter::ButterworthLowPass2)
        {
            if (!(options.CutoffHz > 0.0) || !std::isfinite(options.CutoffHz)) return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidInput, "Butterworth CutoffHz must be finite and > 0");
            double medianDt=0.0; bool uniform = IsUniform(clip, medianDt, options.MaxIrregularDtRatio);
            double fs = options.SampleRateHz;
            if (!(fs > 0.0)) fs = (medianDt > 1e-9) ? (1.0/medianDt) : 0.0;
            if (!(fs > 0.0) || !std::isfinite(fs)) return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidInput, "Butterworth requires SampleRateHz or inferable uniform timestamps");
            if (!uniform) return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidInput, "Butterworth requires uniform timestamps or prior resampling (irregular dt detected)");
            if (options.CutoffHz >= fs*0.5) return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidInput, "Butterworth CutoffHz must be < SampleRateHz/2");
            // apply Butterworth to selected tracks
            std::vector<MotionJointId> ids;
            for (auto& f: clip.Frames) for (auto& j: f.Joints) if (JointSelected(options.SelectedJoints, j.Joint) && std::find(ids.begin(),ids.end(),j.Joint)==ids.end()) ids.push_back(j.Joint);
            auto smoothVec3Track = [&](bool isRoot, const MotionJointId* jid){
                std::vector<std::size_t> frames; std::vector<double> xs,ys,zs; std::vector<glm::vec3> orig;
                for (size_t i=0;i<clip.Frames.size();++i) {
                    const glm::vec3* pv = nullptr;
                    if (isRoot) { if (clip.Frames[i].Root && clip.Frames[i].Root->Position) pv=&*clip.Frames[i].Root->Position; }
                    else { const MotionJointSample* js=FindJoint(clip.Frames[i], *jid); if (js && js->Position) pv=&*js->Position; }
                    if (!pv) continue;
                    frames.push_back(i); xs.push_back(pv->x); ys.push_back(pv->y); zs.push_back(pv->z); orig.push_back(*pv);
                }
                if (frames.size() < 3) return;
                auto fx=Butterworth2ForwardBackward(xs,fs,options.CutoffHz);
                auto fy=Butterworth2ForwardBackward(ys,fs,options.CutoffHz);
                auto fz=Butterworth2ForwardBackward(zs,fs,options.CutoffHz);
                for (size_t k=0;k<frames.size();++k) {
                    glm::vec3 nv((float)fx[k],(float)fy[k],(float)fz[k]);
                    if (!IsFinite(nv)) continue;
                    if (isRoot) out.Clip.Frames[frames[k]].Root->Position = nv;
                    else { for (auto& j: out.Clip.Frames[frames[k]].Joints) if (j.Joint==*jid && j.Position) { j.Position = nv; break; } }
                    ++out.FilteredSamples;
                }
            };
            auto smoothQuatTrack = [&](bool isRoot, const MotionJointId* jid){
                std::vector<std::size_t> frames; std::vector<double> qw,qx,qy,qz; std::vector<glm::quat> orig;
                glm::quat prev(1,0,0,0); bool hasPrev=false;
                for (size_t i=0;i<clip.Frames.size();++i) {
                    const glm::quat* pq = nullptr;
                    if (isRoot) { if (clip.Frames[i].Root && clip.Frames[i].Root->Rotation) pq=&*clip.Frames[i].Root->Rotation; }
                    else { const MotionJointSample* js=FindJoint(clip.Frames[i], *jid); if (js && js->Rotation) pq=&*js->Rotation; }
                    if (!pq) continue;
                    glm::quat q = glm::normalize(*pq);
                    if (hasPrev && glm::dot(prev,q) < 0.0f) q = -q;
                    prev=q; hasPrev=true;
                    frames.push_back(i); qw.push_back(q.w); qx.push_back(q.x); qy.push_back(q.y); qz.push_back(q.z); orig.push_back(q);
                }
                if (frames.size() < 3) return;
                auto fw=Butterworth2ForwardBackward(qw,fs,options.CutoffHz);
                auto fx=Butterworth2ForwardBackward(qx,fs,options.CutoffHz);
                auto fy=Butterworth2ForwardBackward(qy,fs,options.CutoffHz);
                auto fz=Butterworth2ForwardBackward(qz,fs,options.CutoffHz);
                for (size_t k=0;k<frames.size();++k) {
                    glm::quat nq((float)fw[k],(float)fx[k],(float)fy[k],(float)fz[k]);
                    nq = NormalizeQuatSafe(nq, orig[k]);
                    if (isRoot) out.Clip.Frames[frames[k]].Root->Rotation = nq;
                    else { for (auto& j: out.Clip.Frames[frames[k]].Joints) if (j.Joint==*jid && j.Rotation) { j.Rotation = nq; break; } }
                    ++out.FilteredSamples;
                }
            };
            if (options.SmoothRootPosition) smoothVec3Track(true, nullptr);
            if (options.SmoothRootRotation) smoothQuatTrack(true, nullptr);
            if (options.SmoothPositions) for (auto& id: ids) smoothVec3Track(false, &id);
            if (options.SmoothRotations) for (auto& id: ids) smoothQuatTrack(false, &id);
            out.Smoothed = true;
        }
        else // One Euro
        {
            if (!(options.MinCutoff > 0.0) || !(options.DerivativeCutoff > 0.0) || !(options.Beta >= 0.0))
                return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidInput, "Invalid One Euro parameters");
            std::vector<MotionJointId> ids;
            for (auto& f: clip.Frames) for (auto& j: f.Joints) if (JointSelected(options.SelectedJoints, j.Joint) && std::find(ids.begin(),ids.end(),j.Joint)==ids.end()) ids.push_back(j.Joint);
            auto smoothVec3Track = [&](bool isRoot, const MotionJointId* jid){
                OneEuroScalar fx(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                OneEuroScalar fy(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                OneEuroScalar fz(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                bool hasPrev=false; double prevT=0; glm::vec3 prevV(0);
                for (size_t i=0;i<clip.Frames.size();++i) {
                    glm::vec3* pv = nullptr; float conf=1.0f; bool hasConf=false;
                    if (isRoot) { if (out.Clip.Frames[i].Root && out.Clip.Frames[i].Root->Position) pv=&*out.Clip.Frames[i].Root->Position; }
                    else { for (auto& j: out.Clip.Frames[i].Joints) if (j.Joint==*jid && j.Position) { pv=&*j.Position; if(j.Confidence){conf=*j.Confidence;hasConf=true;} break; } }
                    if (!pv) continue;
                    double t = clip.Frames[i].TimestampSeconds;
                    double dt = hasPrev ? std::max(1e-6, t-prevT) : (options.NominalFrequencyHz>0.0?1.0/options.NominalFrequencyHz:1.0/30.0);
                    if (hasConf && conf < options.MinConfidence) { prevV=*pv; prevT=t; hasPrev=true; ++out.SkippedLowConfidenceSamples; continue; }
                    glm::vec3 nv((float)fx.filter(pv->x,dt),(float)fy.filter(pv->y,dt),(float)fz.filter(pv->z,dt));
                    if (IsFinite(nv)) { *pv = nv; ++out.FilteredSamples; }
                    prevV=*pv; prevT=t; hasPrev=true;
                }
            };
            auto smoothQuatTrack = [&](bool isRoot, const MotionJointId* jid){
                OneEuroScalar fw(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                OneEuroScalar fx(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                OneEuroScalar fy(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                OneEuroScalar fz(options.MinCutoff, options.Beta, options.DerivativeCutoff);
                bool hasPrev=false; double prevT=0; glm::quat prevQ(1,0,0,0);
                for (size_t i=0;i<clip.Frames.size();++i) {
                    glm::quat* pq = nullptr; float conf=1.0f; bool hasConf=false;
                    if (isRoot) { if (out.Clip.Frames[i].Root && out.Clip.Frames[i].Root->Rotation) pq=&*out.Clip.Frames[i].Root->Rotation; }
                    else { for (auto& j: out.Clip.Frames[i].Joints) if (j.Joint==*jid && j.Rotation) { pq=&*j.Rotation; if(j.Confidence){conf=*j.Confidence;hasConf=true;} break; } }
                    if (!pq) continue;
                    double t = clip.Frames[i].TimestampSeconds;
                    double dt = hasPrev ? std::max(1e-6, t-prevT) : (options.NominalFrequencyHz>0.0?1.0/options.NominalFrequencyHz:1.0/30.0);
                    glm::quat q = glm::normalize(*pq);
                    if (hasPrev && glm::dot(prevQ,q) < 0.0f) q = -q;
                    if (hasConf && conf < options.MinConfidence) { prevQ=q; prevT=t; hasPrev=true; ++out.SkippedLowConfidenceSamples; continue; }
                    glm::quat nq((float)fw.filter(q.w,dt),(float)fx.filter(q.x,dt),(float)fy.filter(q.y,dt),(float)fz.filter(q.z,dt));
                    nq = NormalizeQuatSafe(nq, q);
                    if (hasPrev && glm::dot(prevQ,nq) < 0.0f) nq = -nq;
                    nq = glm::normalize(nq);
                    *pq = nq; ++out.FilteredSamples;
                    prevQ=nq; prevT=t; hasPrev=true;
                }
            };
            if (options.SmoothRootPosition) smoothVec3Track(true,nullptr);
            if (options.SmoothRootRotation) smoothQuatTrack(true,nullptr);
            if (options.SmoothPositions) for (auto& id: ids) smoothVec3Track(false,&id);
            if (options.SmoothRotations) for (auto& id: ids) smoothQuatTrack(false,&id);
            out.Smoothed = true;
        }

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) return MotionIOResult<MotionSmoothResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Smoothed clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);
        return MotionIOResult<MotionSmoothResult>::Success(std::move(out));
    }

    MotionIOResult<MotionGapFillResult> FillLowConfidenceGaps(
        const MotionClip& clip,
        const MotionGapFillOptions& options)
    {
        MotionGapFillResult out; out.Clip = clip;
        if (clip.Frames.empty()) return MotionIOResult<MotionGapFillResult>::Failure(MotionIOErrorCode::InvalidInput, "Cannot fill gaps in empty clip");
        if (!(options.MinConfidence >= 0.0f && options.MinConfidence <= 1.0f)) return MotionIOResult<MotionGapFillResult>::Failure(MotionIOErrorCode::InvalidInput, "MinConfidence must be within [0,1]");
        if (!(options.MaxGapDurationSeconds >= 0.0) || !std::isfinite(options.MaxGapDurationSeconds)) return MotionIOResult<MotionGapFillResult>::Failure(MotionIOErrorCode::InvalidInput, "MaxGapDurationSeconds must be finite and >= 0");

        std::vector<MotionJointId> ids;
        for (auto& f: clip.Frames) for (auto& j: f.Joints) if (JointSelected(options.SelectedJoints, j.Joint) && std::find(ids.begin(),ids.end(),j.Joint)==ids.end()) ids.push_back(j.Joint);

        auto isValid = [&](const MotionJointSample* j)->bool{
            if (!j) return false;
            bool any = j->Position.has_value() || j->Rotation.has_value();
            if (!any) return false;
            if (j->Confidence.has_value() && *j->Confidence < (float)options.MinConfidence) return false;
            return true;
        };

        for (const auto& jid : ids)
        {
            // build validity per frame
            std::vector<int> valid(clip.Frames.size(), 0);
            for (size_t i=0;i<clip.Frames.size();++i) valid[i] = isValid(FindJoint(clip.Frames[i], jid)) ? 1 : 0;
            size_t i=0;
            while (i < clip.Frames.size())
            {
                if (valid[i]) { ++i; continue; }
                size_t start=i; while (i<clip.Frames.size() && !valid[i]) ++i; size_t end=i-1; // inclusive gap
                bool hasLeft = start > 0;
                bool hasRight = end + 1 < clip.Frames.size();
                bool atStart = !hasLeft;
                bool atEnd = !hasRight;
                if ((atStart && !options.FillStartGaps) || (atEnd && !options.FillEndGaps) || !hasLeft || !hasRight) { ++out.UnfilledGaps; continue; }
                size_t left = start-1; size_t right = end+1;
                double gapDur = clip.Frames[right].TimestampSeconds - clip.Frames[left].TimestampSeconds;
                if (gapDur > options.MaxGapDurationSeconds) { ++out.UnfilledGaps; continue; }
                const MotionJointSample* jl = FindJoint(clip.Frames[left], jid);
                const MotionJointSample* jr = FindJoint(clip.Frames[right], jid);
                if (!jl || !jr) { ++out.UnfilledGaps; continue; }
                for (size_t k=start;k<=end;++k)
                {
                    double t = clip.Frames[k].TimestampSeconds;
                    double denom = clip.Frames[right].TimestampSeconds - clip.Frames[left].TimestampSeconds;
                    float alpha = denom > 1e-12 ? (float)((t - clip.Frames[left].TimestampSeconds)/denom) : 0.0f;
                    alpha = std::clamp(alpha, 0.0f, 1.0f);
                    MotionJointSample nj; nj.Joint = jid;
                    bool any=false;
                    if (options.FillPositions && jl->Position.has_value() && jr->Position.has_value()) { nj.Position = glm::mix(*jl->Position, *jr->Position, alpha); any=true; }
                    if (options.FillRotations && jl->Rotation.has_value() && jr->Rotation.has_value()) { nj.Rotation = SlerpSafe(*jl->Rotation, *jr->Rotation, alpha); any=true; }
                    if (jl->Confidence.has_value() && jr->Confidence.has_value()) {
                        float cval = std::clamp((*jl->Confidence)*(1.0f-alpha) + (*jr->Confidence)*alpha, 0.0f, 1.0f);
                        nj.Confidence = cval; // interpolated; reported in stats
                    }
                    if (!any) continue;
                    // insert or replace
                    MotionFrame& f = out.Clip.Frames[k];
                    MotionJointSample* existing = nullptr;
                    for (auto& jj: f.Joints) if (jj.Joint==jid) { existing=&jj; break; }
                    if (existing) {
                        if (nj.Position.has_value()) existing->Position = nj.Position;
                        if (nj.Rotation.has_value()) existing->Rotation = nj.Rotation;
                        if (nj.Confidence.has_value()) existing->Confidence = nj.Confidence;
                    } else {
                        f.Joints.push_back(nj);
                    }
                    ++out.ReconstructedSamples;
                }
                out.Filled = true;
            }
        }

        // Recompute capabilities conservatively (no fabrication of channel types)
        bool hasJP=false,hasJR=false,hasRP=false,hasRR=false,hasC=false;
        for (const auto& f : out.Clip.Frames) {
            if (f.Root.has_value()) { if (f.Root->Position.has_value()) hasRP=true; if (f.Root->Rotation.has_value()) hasRR=true; }
            for (const auto& j : f.Joints) { if (j.Position.has_value()) hasJP=true; if (j.Rotation.has_value()) hasJR=true; if (j.Confidence.has_value()) hasC=true; }
        }
        out.Clip.Capabilities.HasJointPositions = hasJP || out.Clip.Capabilities.HasJointPositions;
        out.Clip.Capabilities.HasJointRotations = hasJR || out.Clip.Capabilities.HasJointRotations;
        out.Clip.Capabilities.HasConfidence = hasC || out.Clip.Capabilities.HasConfidence;
        out.Clip.Capabilities.HasRootPosition = hasRP || out.Clip.Capabilities.HasRootPosition;
        out.Clip.Capabilities.HasRootRotation = hasRR || out.Clip.Capabilities.HasRootRotation;

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) return MotionIOResult<MotionGapFillResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Gap-filled clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);
        return MotionIOResult<MotionGapFillResult>::Success(std::move(out));
    }

    MotionIOResult<MotionOutlierResult> RejectMotionOutliers(
        const MotionClip& clip,
        const MotionOutlierOptions& options)
    {
        MotionOutlierResult out; out.Clip = clip;
        if (clip.Frames.empty()) return MotionIOResult<MotionOutlierResult>::Failure(MotionIOErrorCode::InvalidInput, "Cannot reject outliers in empty clip");
        std::vector<MotionJointId> ids;
        for (auto& f: clip.Frames) for (auto& j: f.Joints) if (JointSelected(options.SelectedJoints, j.Joint) && std::find(ids.begin(),ids.end(),j.Joint)==ids.end()) ids.push_back(j.Joint);

        auto markOrFixPos = [&](MotionJointId jid){
            // collect samples
            std::vector<size_t> frames; std::vector<glm::vec3> vals; std::vector<double> times;
            for (size_t i=0;i<clip.Frames.size();++i){ const MotionJointSample* j=FindJoint(clip.Frames[i], jid); if (j && j->Position) { frames.push_back(i); vals.push_back(*j->Position); times.push_back(clip.Frames[i].TimestampSeconds); } }
            if (vals.size()<3) return;
            std::vector<bool> outlier(vals.size(), false);
            // velocity/acceleration
            for (size_t k=1;k<vals.size();++k) {
                double dt = std::max(1e-9, times[k]-times[k-1]);
                double vel = glm::length(vals[k]-vals[k-1]) / dt;
                if (options.MaxPositionVelocity>0 && vel>options.MaxPositionVelocity) outlier[k]=true;
                if (k>=2) {
                    double dt2 = std::max(1e-9, times[k]-times[k-2]);
                    glm::vec3 v1 = (vals[k-1]-vals[k-2]) / (float)std::max(1e-9, times[k-1]-times[k-2]);
                    glm::vec3 v2 = (vals[k]-vals[k-1]) / (float)dt;
                    double acc = glm::length(v2-v1) / (dt2*0.5);
                    if (options.MaxPositionAcceleration>0 && acc>options.MaxPositionAcceleration) outlier[k-1]=outlier[k-1]||true;
                }
            }
            // local window distance
            if (options.MaxLocalPositionDistance>0) {
                for (size_t k=0;k<vals.size();++k) {
                    glm::vec3 mean(0); size_t n=0;
                    for (size_t j= (k>options.LocalWindow? k-options.LocalWindow:0); j<=std::min(vals.size()-1,k+options.LocalWindow); ++j) { if (j==k) continue; mean+=vals[j]; ++n; }
                    if (n>0) { mean/=float(n); if (glm::length(vals[k]-mean) > options.MaxLocalPositionDistance) outlier[k]=true; }
                }
            }
            // MAD
            if (options.RobustMadThreshold>0) {
                std::vector<double> mags; mags.reserve(vals.size()); glm::vec3 medPos(0);
                // median by component
                std::vector<double> xs,ys,zs; for (auto& v: vals){xs.push_back(v.x);ys.push_back(v.y);zs.push_back(v.z);} medPos = glm::vec3((float)Median(xs),(float)Median(ys),(float)Median(zs));
                std::vector<double> dists; for (auto& v: vals) dists.push_back(glm::length(v-medPos));
                double med = Median(dists); std::vector<double> absdev; for (double d:dists) absdev.push_back(std::abs(d-med)); double mad = Median(absdev);
                double denom = mad > 1e-9 ? mad : 1e-9;
                for (size_t k=0;k<vals.size();++k) if ((dists[k]-med)/denom > options.RobustMadThreshold) outlier[k]=true;
            }
            for (size_t k=0;k<vals.size();++k) {
                if (!outlier[k]) continue;
                ++out.OutliersDetected; out.Detected = true;
                if (options.Policy == MotionOutlierPolicy::DetectOnly) continue;
                // find neighbors for interpolation
                size_t l=k; while (l>0 && outlier[l-1]) --l; bool hasL = l>0;
                size_t r=k; while (r+1<vals.size() && outlier[r+1]) ++r; bool hasR = r+1<vals.size();
                if (options.Policy == MotionOutlierPolicy::InterpolateIfPossible && hasL && hasR) {
                    size_t li=l-1, ri=r+1;
                    double t0=times[li], t1=times[ri], tk=times[k]; float a = t1>t0 ? (float)((tk-t0)/(t1-t0)) : 0.0f;
                    glm::vec3 nv = glm::mix(vals[li], vals[ri], std::clamp(a,0.0f,1.0f));
                    for (auto& j: out.Clip.Frames[frames[k]].Joints) if (j.Joint==jid && j.Position) { j.Position = nv; ++out.OutliersTreated; break; }
                } else if (options.Policy == MotionOutlierPolicy::MarkInvalid) {
                    // conservative: remove position sample, keep other channels if present
                    for (auto& j: out.Clip.Frames[frames[k]].Joints) if (j.Joint==jid) { j.Position.reset(); ++out.OutliersTreated; break; }
                }
            }
        };
        auto markOrFixRot = [&](MotionJointId jid){
            std::vector<size_t> frames; std::vector<glm::quat> vals; std::vector<double> times;
            for (size_t i=0;i<clip.Frames.size();++i){ const MotionJointSample* j=FindJoint(clip.Frames[i], jid); if (j && j->Rotation) { glm::quat q=glm::normalize(*j->Rotation); if(!frames.empty() && glm::dot(vals.back(),q)<0.0f) q=-q; frames.push_back(i); vals.push_back(q); times.push_back(clip.Frames[i].TimestampSeconds); } }
            if (vals.size()<3) return;
            std::vector<bool> outlier(vals.size(), false);
            if (options.MaxAngularVelocityRadPerSec > 0.0) {
                for (size_t k=1;k<vals.size();++k) {
                    double dt = std::max(1e-9, times[k]-times[k-1]);
                    float dot = std::clamp(std::abs(glm::dot(vals[k-1], vals[k])), 0.0f, 1.0f);
                    double ang = 2.0 * std::acos((double)dot);
                    double w = ang / dt;
                    if (w > options.MaxAngularVelocityRadPerSec) outlier[k]=true;
                }
            }
            for (size_t k=0;k<vals.size();++k) {
                if (!outlier[k]) continue;
                ++out.OutliersDetected; out.Detected = true;
                if (options.Policy == MotionOutlierPolicy::DetectOnly) continue;
                size_t l=k; while (l>0 && outlier[l-1]) --l; bool hasL = l>0;
                size_t r=k; while (r+1<vals.size() && outlier[r+1]) ++r; bool hasR = r+1<vals.size();
                if (options.Policy == MotionOutlierPolicy::InterpolateIfPossible && hasL && hasR) {
                    size_t li=l-1, ri=r+1;
                    double t0=times[li], t1=times[ri], tk=times[k]; float a = t1>t0 ? (float)((tk-t0)/(t1-t0)) : 0.0f;
                    glm::quat nq = SlerpSafe(vals[li], vals[ri], std::clamp(a,0.0f,1.0f));
                    for (auto& j: out.Clip.Frames[frames[k]].Joints) if (j.Joint==jid && j.Rotation) { j.Rotation = nq; ++out.OutliersTreated; break; }
                } else if (options.Policy == MotionOutlierPolicy::MarkInvalid) {
                    for (auto& j: out.Clip.Frames[frames[k]].Joints) if (j.Joint==jid) { j.Rotation.reset(); ++out.OutliersTreated; break; }
                }
            }
        };
        for (auto& jid : ids) markOrFixPos(jid);
        for (auto& jid : ids) markOrFixRot(jid);

        auto vr = ValidateMotionClip(out.Clip);
        if (vr.HasErrors()) return MotionIOResult<MotionOutlierResult>::Failure(MotionIOErrorCode::InvalidMotionClip, "Outlier-processed clip invalid: "+vr.Errors.front().Message, vr.Errors.front().Path);
        return MotionIOResult<MotionOutlierResult>::Success(std::move(out));
    }

    MotionQualityMetrics ComputeMotionQualityMetrics(const MotionClip& clip, const MotionClip* reference)
    {
        MotionQualityMetrics m;
        std::vector<double> accMags;
        // jitter: std dev of acceleration magnitude over valid joint/root position tracks
        auto addTrack = [&](const std::vector<Vec3TrackSample>& s){
            if (s.size() < 3) return;
            for (size_t i=2;i<s.size();++i) {
                double dt1 = std::max(1e-9, s[i-1].T - s[i-2].T);
                double dt2 = std::max(1e-9, s[i].T - s[i-1].T);
                glm::vec3 v1 = (s[i-1].V - s[i-2].V) / (float)dt1;
                glm::vec3 v2 = (s[i].V - s[i-1].V) / (float)dt2;
                double dtm = 0.5*(dt1+dt2);
                double amag = glm::length((v2-v1) / (float)dtm);
                if (std::isfinite(amag)) accMags.push_back(amag);
                ++m.OriginalValidSamples;
            }
        };
        // collect ids
        std::vector<MotionJointId> ids;
        for (auto& f: clip.Frames) for (auto& j: f.Joints) if (j.Position && std::find(ids.begin(),ids.end(),j.Joint)==ids.end()) ids.push_back(j.Joint);
        for (auto& id: ids) addTrack(CollectJointPos(clip, id));
        // root
        { std::vector<Vec3TrackSample> rs; for(size_t i=0;i<clip.Frames.size();++i) if (clip.Frames[i].Root && clip.Frames[i].Root->Position) rs.push_back({i,clip.Frames[i].TimestampSeconds,*clip.Frames[i].Root->Position,1.0f,false}); addTrack(rs); }
        if (!accMags.empty()) {
            double mean=0; for(double v:accMags) mean+=v; mean/=accMags.size();
            m.MeanAcceleration = mean;
            m.AccelerationStdDev = StdDev(accMags);
        }
        if (reference)
        {
            double sumSq=0; size_t n=0;
            for (size_t i=0;i<clip.Frames.size() && i<reference->Frames.size(); ++i) {
                const auto& f = clip.Frames[i]; const auto& rf = reference->Frames[i];
                if (f.Root && f.Root->Position && rf.Root && rf.Root->Position) { double d=glm::length(*f.Root->Position-*rf.Root->Position); m.MaxDisplacement=std::max(m.MaxDisplacement,d); sumSq+=d*d; ++n; }
                for (const auto& j : f.Joints) if (j.Position) {
                    const MotionJointSample* rj = FindJoint(rf, j.Joint);
                    if (rj && rj->Position) { double d=glm::length(*j.Position-*rj->Position); m.MaxDisplacement=std::max(m.MaxDisplacement,d); sumSq+=d*d; ++n; }
                }
            }
            m.RmsDisplacement = n? std::sqrt(sumSq / n) : 0.0;
        }
        return m;
    }
}
