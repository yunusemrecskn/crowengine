#include "Physics/PhysicsWorld3D.h"
#include "Physics/PhysicsWorld.h"
#include "Scene/Scene.h"
#include "Scene/Hierarchy.h"
#include "Scene/RenderChanges.h"
#include "Scene/Transform3D.h"
#include "Scene/Components/Components.h"
#include "Renderer3D/MeshLibrary.h"
#include "Renderer3D/ModelPose.h"
#include "Core/Log.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/ConeConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>

#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace {

constexpr float kFixedDt = 1.f / 60.f;   // 2D ile aynı (PhysicsWorld::FIXED_TIMESTEP)
constexpr int   kMaxStepsPerFrame = 5;
constexpr std::size_t kMaxLayers = 4096;

// ── Jolt'un süreç genelindeki kurulumu (bir kez; süreç boyunca yaşar) ──────
void joltTrace(const char* fmt, ...) {
    char buffer[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    LOG_WARN("3D fizik (Jolt): " << buffer);
}

#ifdef JPH_ENABLE_ASSERTS
// Jolt'un Debug denetimleri. "No jobs available!" hata değildir: kuyruktaki iş,
// bir işçi onu alana dek tutulur; işlemci çok yüklüyken (işçiler uzun süre
// çalışamazken) havuz geçici olarak dolar ve Jolt kısa bekleyip yeniden dener.
// Bu yüzden durdurmaz, bir kez uyarı yazar. Diğer denetimler durdurur.
bool joltAssert(const char* expression, const char* message, const char* file, JPH::uint line) {
    if (message && std::strcmp(message, "No jobs available!") == 0) {
        static std::atomic<bool> warned{ false };
        if (!warned.exchange(true))
            LOG_WARN("3D fizik (Jolt): iş havuzu geçici olarak doldu (işlemci çok yüklü); işçiler bekleniyor");
        return false;
    }
    LOG_ERROR("3D fizik (Jolt) denetimi: " << expression << (message ? " — " : "") << (message ? message : "")
              << " (" << file << ":" << line << ")");
    return true;
}
#endif

struct JoltRuntime {
    JPH::TempAllocatorImplWithMallocFallback temp{ 8u * 1024u * 1024u };
    JPH::JobSystemThreadPool jobs;
    explicit JoltRuntime(int threads) : jobs(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads) {}
};

// İş parçacıkları süreç sonuna dek bekler; çıkışta yok edilmez (statik yok
// etme sırası sahnelerden önce gelebilir).
JoltRuntime& jolt() {
    static JoltRuntime* runtime = [] {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = &joltTrace;
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = &joltAssert;
#endif
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        const int hw = static_cast<int>(std::thread::hardware_concurrency());
        return new JoltRuntime(std::clamp(hw - 1, 1, 4));
    }();
    return *runtime;
}

// ── Dönüşümler ──────────────────────────────────────────────────────────
inline JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
inline glm::vec3 toG(JPH::Vec3Arg v) { return { v.GetX(), v.GetY(), v.GetZ() }; }
inline JPH::Quat toJ(const glm::quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
inline glm::quat toG(JPH::QuatArg q) { return glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()); }

inline std::uint64_t entityData(entt::entity e) { return static_cast<std::uint64_t>(entt::to_integral(e)); }
inline entt::entity dataEntity(std::uint64_t d) { return static_cast<entt::entity>(static_cast<std::uint32_t>(d)); }

inline std::uint64_t pairKey(std::uint32_t a, std::uint32_t b) {
    if (a > b) std::swap(a, b);
    return (static_cast<std::uint64_t>(a) << 32) | b;
}

// Dünya matrisi → konum, dönüş, ölçek (kayma yok sayılır).
void decomposeWorld(const glm::mat4& m, glm::vec3& position, glm::quat& rotation, glm::vec3& scale) {
    position = glm::vec3(m[3]);
    glm::vec3 c0(m[0]), c1(m[1]), c2(m[2]);
    scale = { glm::length(c0), glm::length(c1), glm::length(c2) };
    if (glm::dot(glm::cross(c0, c1), c2) < 0.f) scale.x = -scale.x;
    const glm::mat3 r(scale.x != 0.f ? c0 / scale.x : glm::vec3(1, 0, 0), scale.y != 0.f ? c1 / scale.y : glm::vec3(0, 1, 0),
                      scale.z != 0.f ? c2 / scale.z : glm::vec3(0, 0, 1));
    rotation = glm::normalize(glm::quat_cast(r));
}

// Dönen gövdenin matrisinden okunan ölçekte kayan nokta gürültüsü olur: şeklin
// kurulduğu ölçeğe yeterince yakınsa o ölçek sürer (şekil boşuna yenilenmesin).
glm::vec3 stableScale(const glm::vec3& read, const glm::vec3& used) {
    const glm::vec3 tolerance = glm::max(glm::abs(used), glm::vec3(1.f)) * 1e-4f;
    return glm::all(glm::lessThanEqual(glm::abs(read - used), tolerance)) ? used : read;
}

bool samePose(const glm::mat4& a, const glm::mat4& b) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::abs(a[c][r] - b[c][r]) > 1e-6f) return false;
    return true;
}

// Değişiklik özeti (FNV-1a).
struct Hasher {
    std::uint64_t h = 1469598103934665603ull;
    void bytes(const void* p, std::size_t n) {
        const auto* b = static_cast<const unsigned char*>(p);
        for (std::size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    }
    template<class T> Hasher& operator<<(const T& v) { bytes(&v, sizeof(T)); return *this; }
    Hasher& operator<<(const std::string& s) { bytes(s.data(), s.size()); return *this << s.size(); }
};

// ── Mesh geometrisi (nesnenin yerel uzayında; MeshQuery ile aynı düğüm kuralı) ──
const ModelData* meshData(const MeshRendererComponent& mr, std::shared_ptr<const ModelData>& keep) {
    if (mr.source == MeshSource::Primitive) return &MeshLibrary::primitiveData(mr.primitive);
    if (mr.modelPath.empty()) return nullptr;
    keep = MeshLibrary::modelData(mr.modelPath);
    return keep.get();
}

template<class Fn>
bool forEachMeshPart(const MeshRendererComponent& mr, Fn&& fn) {
    std::shared_ptr<const ModelData> keep;
    const ModelData* data = meshData(mr, keep);
    if (!data) return false;
    bool any = false;
    auto emit = [&](const glm::mat4& m, int index) {
        if (index < 0 || static_cast<std::size_t>(index) >= data->meshes.size()) return;
        any = true;
        fn(*data, data->meshes[static_cast<std::size_t>(index)], m);
    };
    if (mr.source == MeshSource::Model && mr.meshIndex < 0) {
        for (const ModelNode& node : data->nodes)
            if (node.mesh >= 0) emit(ModelPose::meshMatrix(node, node.world), node.mesh);
    } else {
        emit(glm::mat4(1.f), mr.source == MeshSource::Model ? mr.meshIndex : 0);
    }
    return any;
}

Bounds3D localMeshBounds(const MeshRendererComponent& mr) {
    Bounds3D out = Bounds3D::empty();
    forEachMeshPart(mr, [&](const ModelData&, const ModelMesh& mesh, const glm::mat4& m) {
        const Bounds3D b = mesh.bounds.transformed(m);
        if (b.valid()) { out.expand(b.min); out.expand(b.max); }
    });
    return out;
}

// ── Katmanlar: (kategori, maske, hareketli mi) üçlüleri sıra numarası alır ──
struct LayerTable {
    struct Entry { std::uint16_t category = 1, mask = 0xFFFF; bool moving = false; };
    std::vector<Entry> entries;
    std::unordered_map<std::uint64_t, JPH::ObjectLayer> lookup;
    bool warned = false;
    LayerTable() {
        entries.reserve(kMaxLayers);
        get(CollisionLayer::Default, CollisionLayer::All, false);
        get(CollisionLayer::Default, CollisionLayer::All, true);
    }
    // Yalnız ana iş parçacığında, adım dışında çağrılır (dizi yeniden ayrılmaz).
    JPH::ObjectLayer get(std::uint16_t category, std::uint16_t mask, bool moving) {
        const std::uint64_t key = category | (static_cast<std::uint64_t>(mask) << 16) | (moving ? 1ull << 32 : 0ull);
        if (auto it = lookup.find(key); it != lookup.end()) return it->second;
        if (entries.size() >= kMaxLayers) {
            if (!warned) LOG_WARN("3D fizik: çok fazla katman/maske birleşimi; varsayılan katman kullanılıyor.");
            warned = true;
            return moving ? 1 : 0;
        }
        const auto layer = static_cast<JPH::ObjectLayer>(entries.size());
        entries.push_back({ category, mask, moving });
        lookup.emplace(key, layer);
        return layer;
    }
};

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    explicit BroadPhaseLayers(const LayerTable& t) : m_table(t) {}
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return JPH::BroadPhaseLayer(m_table.entries[layer].moving ? 1 : 0);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer.GetValue() == 1 ? "MOVING" : "NON_MOVING";
    }
#endif
private:
    const LayerTable& m_table;
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    explicit ObjectVsBroadPhase(const LayerTable& t) : m_table(t) {}
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer bp) const override {
        return m_table.entries[layer].moving || bp.GetValue() == 1;
    }
private:
    const LayerTable& m_table;
};

class LayerPairs final : public JPH::ObjectLayerPairFilter {
public:
    explicit LayerPairs(const LayerTable& t) : m_table(t) {}
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        const auto& A = m_table.entries[a];
        const auto& B = m_table.entries[b];
        if (!A.moving && !B.moving) return false;
        return (A.category & B.mask) != 0 && (B.category & A.mask) != 0;
    }
private:
    const LayerTable& m_table;
};

// Sorgu filtresi: katman maskesi (kategori & maske).
class MaskFilter final : public JPH::ObjectLayerFilter {
public:
    MaskFilter(const LayerTable& t, std::uint16_t mask) : m_table(t), m_mask(mask) {}
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return (m_table.entries[layer].category & m_mask) != 0; }
private:
    const LayerTable& m_table;
    std::uint16_t     m_mask;
};

class QueryBodies final : public JPH::BodyFilter {
public:
    QueryBodies(JPH::BodyID a, JPH::BodyID b, bool triggers) : m_a(a), m_b(b), m_triggers(triggers) {}
    bool ShouldCollide(const JPH::BodyID& id) const override { return id != m_a && id != m_b; }
    bool ShouldCollideLocked(const JPH::Body& body) const override { return m_triggers || !body.IsSensor(); }
private:
    JPH::BodyID m_a, m_b;
    bool        m_triggers;
};

// ─── Koni sınırlı bilye kısıtı ───────────────────────────────────────────────
//  Jolt'un ConeConstraint'i yerine. Jolt'unki iki sorunla sınırı taşırır (30°'lik
//  koni hızlı sarkaçta 40-60°'ye açılır):
//   1. Açı sınırı ancak aşıldıktan sonra devreye girer. Burada sınır her adım
//      "öngörülü"dür (temaslardaki speculative contact gibi): açılma hızı en çok
//      kalan aralık / dt olabilir; gövde sınıra varır ve orada durur.
//   2. Nokta bağı ile açı sınırı sırayla çözülür. Uzun kollu küçük bir gövdede
//      açı sınırı yalnız gövdenin kendi dönüşünü değiştirir, nokta bağı ise onu
//      eski hızına geri çeker; yinelemeler birbirini bozar. Burada ikisi tek bir
//      4×4 blok olarak birlikte çözülür (Schur tümleyeniyle), itme ikisine de uyar.
//  Jacobian (v1, w1, v2, w2 sırasıyla): nokta [-E, r1x, E, -r2x] (bağ noktalarının
//  göreli hızı), açı [0, -a, 0, a] (a: kapanma ekseni; a·(w2 - w1) kapanma hızı).
// Jolt'un ConeConstraintSettings'i `final`: aynı alanlarla kendi ayarı (hep dünya uzayında).
class ConeLimitSettings final : public JPH::TwoBodyConstraintSettings {
public:
    JPH::TwoBodyConstraint* Create(JPH::Body& b1, JPH::Body& b2) const override;
    JPH::RVec3 mPoint1 = JPH::RVec3::sZero(), mPoint2 = JPH::RVec3::sZero();
    JPH::Vec3  mTwistAxis1 = JPH::Vec3::sAxisX(), mTwistAxis2 = JPH::Vec3::sAxisX();
    float      mHalfConeAngle = 0.f;
};

class ConeLimitConstraint final : public JPH::TwoBodyConstraint {
    using Vec3 = JPH::Vec3;
    using Vec3Arg = JPH::Vec3Arg;
    using Mat44 = JPH::Mat44;
public:
    ConeLimitConstraint(JPH::Body& b1, JPH::Body& b2, const ConeLimitSettings& s)
        : TwoBodyConstraint(b1, b2, s), m_halfCone(std::clamp(s.mHalfConeAngle, 0.f, JPH::JPH_PI)) {
        const JPH::RMat44 inv1 = b1.GetInverseCenterOfMassTransform();
        const JPH::RMat44 inv2 = b2.GetInverseCenterOfMassTransform();
        m_local1 = Vec3(inv1 * s.mPoint1);
        m_local2 = Vec3(inv2 * s.mPoint2);
        m_twist1 = inv1.Multiply3x3(s.mTwistAxis1).Normalized();
        m_twist2 = inv2.Multiply3x3(s.mTwistAxis2).Normalized();
        m_axis = s.mTwistAxis1.GetNormalizedPerpendicular();
    }

    JPH::EConstraintSubType GetSubType() const override { return JPH::EConstraintSubType::User1; }
    void NotifyShapeChanged(const JPH::BodyID& id, JPH::Vec3Arg deltaCOM) override {
        if (mBody1->GetID() == id) m_local1 -= deltaCOM;
        else if (mBody2->GetID() == id) m_local2 -= deltaCOM;
    }

    void SetupVelocityConstraint(float dt) override {
        if (!prepare()) {
            ResetWarmStart();
            return;
        }
        const float gap = m_halfCone - m_theta;
        m_bias = std::max(gap, 0.f) / dt;
        // Sınıra değmiyorsa geçen adımın açı itmesi taşınmaz (gövde sınırdan dönüyor olabilir).
        if (gap > 1e-3f || !m_angleRow) m_lambdaA = 0.f;
    }
    void ResetWarmStart() override {
        m_lambdaP = Vec3::sZero();
        m_lambdaA = 0.f;
    }
    void WarmStartVelocityConstraint(float ratio) override {
        if (!m_valid) return;
        m_lambdaP *= ratio;
        m_lambdaA *= ratio;
        applyVelocity(m_lambdaP, m_lambdaA);
    }
    bool SolveVelocityConstraint(float) override {
        if (!m_valid) return false;
        const Vec3 v1 = mBody1->GetLinearVelocity(), w1 = mBody1->GetAngularVelocity();
        const Vec3 v2 = mBody2->GetLinearVelocity(), w2 = mBody2->GetAngularVelocity();
        const Vec3 rhsP = -(v2 + w2.Cross(m_r2) - v1 - w1.Cross(m_r1));
        const float rhsA = -m_bias - m_axis.Dot(w2 - w1);   // hedef: kapanma hızı ≥ -bias
        Vec3 dP;
        float dA = 0.f;
        solveBlock(rhsP, rhsA, m_angleRow, m_lambdaA, dP, dA);
        m_lambdaP += dP;
        m_lambdaA += dA;
        return applyVelocity(dP, dA);
    }
    bool SolvePositionConstraint(float, float baumgarte) override {
        if (!prepare()) return false;
        const Vec3 separation = Vec3(mBody2->GetCenterOfMassPosition() - mBody1->GetCenterOfMassPosition()) + m_r2 - m_r1;
        const float over = m_theta - m_halfCone;
        if (separation.IsNearZero(1e-12f) && over <= 0.f) return false;
        Vec3 dP;
        float dA = 0.f;
        // Açı yalnız sınır aşılmışsa düzeltilir (kapanma yönünde, itme ≥ 0).
        solveBlock(-baumgarte * separation, baumgarte * over, m_angleRow && over > 0.f, 0.f, dP, dA);
        if (mBody1->IsDynamic()) {
            mBody1->SubPositionStep(m_im1 * dP);
            mBody1->SubRotationStep(m_invI1.Multiply3x3(m_r1.Cross(dP) + dA * m_axis));
        }
        if (mBody2->IsDynamic()) {
            mBody2->AddPositionStep(m_im2 * dP);
            mBody2->AddRotationStep(m_invI2.Multiply3x3(m_r2.Cross(dP) + dA * m_axis));
        }
        return true;
    }
#ifdef JPH_DEBUG_RENDERER
    void DrawConstraint(JPH::DebugRenderer*) const override {}
#endif
    JPH::Ref<JPH::ConstraintSettings> GetConstraintSettings() const override {
        auto* settings = new JPH::ConeConstraintSettings;
        ToConstraintSettings(*settings);
        settings->mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
        settings->mPoint1 = JPH::RVec3(m_local1);
        settings->mTwistAxis1 = m_twist1;
        settings->mPoint2 = JPH::RVec3(m_local2);
        settings->mTwistAxis2 = m_twist2;
        settings->mHalfConeAngle = m_halfCone;
        return settings;
    }
    Mat44 GetConstraintToBody1Matrix() const override { return frame(m_twist1, m_local1); }
    Mat44 GetConstraintToBody2Matrix() const override { return frame(m_twist2, m_local2); }

    Vec3  GetTotalLambdaPosition() const { return m_lambdaP; }
    float GetTotalLambdaRotation() const { return m_lambdaA; }

private:
    // Şimdiki duruşa göre kollar, açı, eksen ve blok kütle matrisi K = J M⁻¹ Jᵀ:
    // K = [A b; bᵀ c] (A 3×3 nokta, c açı). Nokta bloğu tekilse kısıt bu adım çözülmez.
    bool prepare() {
        const Mat44 rot1 = Mat44::sRotation(mBody1->GetRotation());
        const Mat44 rot2 = Mat44::sRotation(mBody2->GetRotation());
        m_r1 = rot1.Multiply3x3(m_local1);
        m_r2 = rot2.Multiply3x3(m_local2);
        const Vec3 t1 = rot1.Multiply3x3(m_twist1), t2 = rot2.Multiply3x3(m_twist2);
        const Vec3 axis = t2.Cross(t1);
        const float len = axis.Length();
        if (len > 1e-6f) m_axis = axis / len;   // eksenler çakışıksa geçen adımınki
        m_theta = JPH::ACos(JPH::Clamp(t1.Dot(t2), -1.f, 1.f));

        m_im1 = m_im2 = 0.f;
        m_invI1 = m_invI2 = Mat44::sZero();
        if (mBody1->IsDynamic()) {
            const JPH::MotionProperties* mp = mBody1->GetMotionProperties();
            m_im1 = mp->GetInverseMass();
            m_invI1 = mp->GetInverseInertiaForRotation(rot1);
        }
        if (mBody2->IsDynamic()) {
            const JPH::MotionProperties* mp = mBody2->GetMotionProperties();
            m_im2 = mp->GetInverseMass();
            m_invI2 = mp->GetInverseInertiaForRotation(rot2);
        }
        const Mat44 r1x = Mat44::sCrossProduct(m_r1), r2x = Mat44::sCrossProduct(m_r2);
        Mat44 A = r1x.Multiply3x3(m_invI1).Multiply3x3RightTransposed(r1x)
                + r2x.Multiply3x3(m_invI2).Multiply3x3RightTransposed(r2x);
        A += Mat44::sScale(m_im1 + m_im2);
        m_valid = m_invA.SetInversed3x3(A);
        if (!m_valid) return false;
        const Vec3 i1a = m_invI1.Multiply3x3(m_axis), i2a = m_invI2.Multiply3x3(m_axis);
        m_b = -(m_r1.Cross(i1a) + m_r2.Cross(i2a));
        const float c = m_axis.Dot(i1a) + m_axis.Dot(i2a);
        m_invAb = m_invA.Multiply3x3(m_b);
        m_schur = c - m_b.Dot(m_invAb);
        m_angleRow = m_schur > 1e-9f * std::max(c, 1e-9f);
        return true;
    }
    // K [dP; dA] = [rhsP; rhsA], toplam açı itmesi (total + dA) ≥ 0 kalacak biçimde.
    // Açı satırı yoksa ya da itme eksiye düşecekse açı itmesi sıfıra çekilir ve
    // nokta bağı o itmeyle yeniden çözülür (tek değişkenli LCP'nin tam çözümü).
    void solveBlock(Vec3Arg rhsP, float rhsA, bool angle, float total, Vec3& dP, float& dA) const {
        const Vec3 y = m_invA.Multiply3x3(rhsP);
        dA = angle ? (rhsA - m_b.Dot(y)) / m_schur : -total;
        if (total + dA < 0.f) dA = -total;
        dP = y - m_invAb * dA;
    }
    bool applyVelocity(Vec3Arg dP, float dA) {
        if (dP == Vec3::sZero() && dA == 0.f) return false;
        if (mBody1->IsDynamic()) {
            JPH::MotionProperties* mp = mBody1->GetMotionProperties();
            mp->SubLinearVelocityStep(m_im1 * dP);
            mp->SubAngularVelocityStep(m_invI1.Multiply3x3(m_r1.Cross(dP) + dA * m_axis));
        }
        if (mBody2->IsDynamic()) {
            JPH::MotionProperties* mp = mBody2->GetMotionProperties();
            mp->AddLinearVelocityStep(m_im2 * dP);
            mp->AddAngularVelocityStep(m_invI2.Multiply3x3(m_r2.Cross(dP) + dA * m_axis));
        }
        return true;
    }
    static Mat44 frame(Vec3Arg twist, Vec3Arg at) {
        const Vec3 perp = twist.GetNormalizedPerpendicular();
        return Mat44(JPH::Vec4(twist, 0), JPH::Vec4(perp, 0), JPH::Vec4(twist.Cross(perp), 0), JPH::Vec4(at, 1));
    }
    float m_halfCone;
    Vec3  m_local1, m_local2, m_twist1, m_twist2, m_axis;
    // prepare() çıktıları
    Vec3  m_r1, m_r2, m_b, m_invAb;
    Mat44 m_invI1, m_invI2, m_invA;
    float m_im1 = 0.f, m_im2 = 0.f, m_theta = 0.f, m_schur = 0.f, m_bias = 0.f;
    bool  m_valid = false, m_angleRow = false;
    // Birikmiş itmeler (sıcak başlangıç ve kopma kuvveti için)
    Vec3  m_lambdaP = Vec3::sZero();
    float m_lambdaA = 0.f;
};

JPH::TwoBodyConstraint* ConeLimitSettings::Create(JPH::Body& b1, JPH::Body& b2) const {
    return new ConeLimitConstraint(b1, b2, *this);
}

// Ham temas (Jolt'un iş parçacıklarından; adımdan sonra ana iş parçacığında işlenir).
struct RawContact {
    JPH::BodyID a, b;
    entt::entity ea = entt::null, eb = entt::null;
    bool began = true;
};

class ContactCollector final : public JPH::ContactListener {
public:
    JPH::ValidateResult OnContactValidate(const JPH::Body& b1, const JPH::Body& b2, JPH::RVec3Arg,
                                          const JPH::CollideShapeResult&) override {
        // Eklemle bağlı, birbirine çarpmayacak çift (liste adımlar arasında yazılır).
        if (!m_ignored.empty() &&
            m_ignored.count(pairKey(b1.GetID().GetIndexAndSequenceNumber(), b2.GetID().GetIndexAndSequenceNumber())))
            return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
        // Tetik alanı statik zemini ya da başka bir tetiği "algılamaz".
        if (b1.IsSensor() && (b2.IsSensor() || b2.IsStatic())) return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
        if (b2.IsSensor() && b1.IsStatic()) return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
        return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
    }
    void OnContactAdded(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold&, JPH::ContactSettings&) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_events.push_back({ b1.GetID(), b2.GetID(), dataEntity(b1.GetUserData()), dataEntity(b2.GetUserData()), true });
    }
    void OnContactRemoved(const JPH::SubShapeIDPair& pair) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_events.push_back({ pair.GetBody1ID(), pair.GetBody2ID(), entt::null, entt::null, false });
    }
    void ignorePair(JPH::BodyID a, JPH::BodyID b, bool on) {
        const std::uint64_t key = pairKey(a.GetIndexAndSequenceNumber(), b.GetIndexAndSequenceNumber());
        if (on) ++m_ignored[key];
        else if (auto it = m_ignored.find(key); it != m_ignored.end() && --it->second <= 0) m_ignored.erase(it);
    }
    void take(std::vector<RawContact>& out) {
        std::lock_guard<std::mutex> lock(m_mutex);
        out.swap(m_events);
        m_events.clear();
    }
private:
    std::mutex              m_mutex;
    std::vector<RawContact> m_events;
    std::unordered_map<std::uint64_t, int> m_ignored;   // gövde çifti → eklem sayısı
};

struct BodyRecord {
    JPH::BodyID     id;
    JPH::EMotionType motion = JPH::EMotionType::Static;
    std::uint64_t   shapeKey = 0, configKey = 0;
    glm::vec3       scale{ 1.f };             // şeklin kurulduğu ölçek (bkz. stableScale)
    glm::mat4       syncedWorld{ 1.f };       // Transform'un son eşitlenen dünya matrisi
    bool            syncedValid = false;
    glm::vec3       prevPos{ 0.f }, currPos{ 0.f };
    glm::quat       prevRot{ 1.f, 0.f, 0.f, 0.f }, currRot{ 1.f, 0.f, 0.f, 0.f };
    std::uint32_t   movedStep = 0;
    // Kinematik sürüş: bu karenin adımlarında from → to.
    bool            drive = false, drove = false;
    glm::vec3       driveFromPos{ 0.f }, driveToPos{ 0.f };
    glm::quat       driveFromRot{ 1.f, 0.f, 0.f, 0.f }, driveToRot{ 1.f, 0.f, 0.f, 0.f };
    // Karelik kuvvet her adımda uygulanır. onFixedUpdate doğrudan Jolt'a yazar.
    glm::vec3       pendingForce{ 0.f }, pendingTorque{ 0.f };
    bool            forceStale = false;
};

using EntityPair = std::pair<entt::entity, entt::entity>;

struct CharacterRecord {
    JPH::Ref<JPH::CharacterVirtual> ch;
    std::uint64_t shapeKey = 0, configKey = 0;
    glm::vec3     scale{ 1.f };
    glm::mat4     syncedWorld{ 1.f };
    bool          syncedValid = false;
    JPH::ObjectLayer layer = 1;
    float         pushStrength = 0.f;
    std::vector<EntityPair> carried;          // yeniden kurulmadan önceki temasları (bkz. carryContacts)
};

struct Report { entt::entity a, b; bool began; };

// Karakterin süpürmesi: kendi iç gövdesi ve öteki karakterlerin iç gövdeleri
// sayılmaz (karakter-karakter teması CharacterVsCharacterCollision'dan gelir).
class CharacterBodies final : public JPH::BodyFilter {
public:
    explicit CharacterBodies(const std::unordered_map<std::uint32_t, entt::entity>& inner) : m_inner(inner) {}
    bool ShouldCollide(const JPH::BodyID& id) const override { return !m_inner.count(id.GetIndexAndSequenceNumber()); }
private:
    const std::unordered_map<std::uint32_t, entt::entity>& m_inner;
};

}  // namespace

// ══════════════════════════════════════════════════════════════════════════════
struct PhysicsWorld3D::Impl : public JPH::CharacterContactListener {
    // Jolt'un ayırıcısı ve türleri, aşağıdaki Jolt üyeleri kurulmadan önce.
    struct JoltInit { JoltInit() { jolt(); } } joltInit;
    Scene*             scene = nullptr;
    LayerTable         layers;
    BroadPhaseLayers   bpLayers{ layers };
    ObjectVsBroadPhase objVsBp{ layers };
    LayerPairs         layerPairs{ layers };
    JPH::PhysicsSystem system;
    ContactCollector   contacts;
    JPH::CharacterVsCharacterCollisionSimple charVsChar;

    std::unordered_map<entt::entity, BodyRecord>      bodies;
    std::unordered_map<entt::entity, CharacterRecord> characters;
    std::unordered_map<std::uint32_t, entt::entity>   innerBodies;   // karakterlerin iç gövdeleri
    // Temas durumu. Jolt temasları alt şekil çiftine göre ve gövde uyuyunca
    // "bitti" diye bildirir: gövde çiftinin durumu adımdan sonra sorulur
    // (WereBodiesInContact), ikisi de uyuyorsa önceki durum korunur.
    struct BodyPair {
        int          count = 0;          // karakter temasları: alt şekil sayacı
        bool         touching = false;   // gövde çifti: şu an temasta mı
        entt::entity a = entt::null, b = entt::null;
        JPH::BodyID  ia, ib;
    };
    std::unordered_map<std::uint64_t, BodyPair> bodyPairs;     // Jolt gövde çifti
    std::unordered_map<std::uint64_t, BodyPair> characterPairs;  // (karakter, gövde)
    std::unordered_map<std::uint64_t, int>      entityPairs;   // nesne çifti
    std::vector<Report> reports;
    // Yeniden kurulan gövdelerin eski temasları: yeni gövdenin ilk adımından
    // sonra bırakılır, süren temas bitip yeniden başlamış görünmez.
    std::vector<EntityPair> carried;
    std::unordered_map<std::uint64_t, JPH::RefConst<JPH::Shape>> shapeCache;
    std::size_t shapeCacheLimit = 256;

    glm::vec3     gravity{ 0.f, -9.81f, 0.f };
    glm::vec3     settingsGravity{ 0.f, -9.81f, 0.f };   // sahne ayarının son görülen değeri
    float         accumulator = 0.f;
    float         ownAlpha = 0.f;
    std::uint32_t stepCounter = 0;
    float         lastStepMs = 0.f;
    struct Saved { entt::entity e; glm::vec3 position, rotation; };
    std::vector<Saved> renderSaved;

    Impl() {
        system.Init(65536, 0, 65536, 20480, bpLayers, objVsBp, layerPairs);
        system.SetContactListener(&contacts);
        system.SetGravity(toJ(gravity));
    }
    ~Impl() override {
        for (auto& [e, j] : joints) system.RemoveConstraint(j.constraint);   // gövdelerden önce
        joints.clear();
        for (auto& [e, c] : characters) charVsChar.Remove(c.ch.GetPtr());
        characters.clear();   // karakterler iç gövdelerini kaldırır
        JPH::BodyInterface& bi = system.GetBodyInterfaceNoLock();
        for (auto& [e, r] : bodies) {
            bi.RemoveBody(r.id);
            bi.DestroyBody(r.id);
        }
        bodies.clear();
    }

    entt::registry& reg() { return scene->getRegistry(); }
    JPH::BodyInterface& bi() { return system.GetBodyInterfaceNoLock(); }

    // ── Hangi nesnenin gövdesi olur ──────────────────────────────────────
    static bool ancestorOwnsBody(const entt::registry& r, entt::entity e) {
        for (entt::entity p = Hierarchy::parent(r, e); p != entt::null; p = Hierarchy::parent(r, p))
            if (r.any_of<RigidBody3DComponent, CharacterBody3DComponent>(p)) return true;
        return false;
    }
    // Gövdenin parçaları: kendi çarpıştırıcısı + kendi gövdesi olmayan alt nesnelerinkiler.
    static void gatherParts(const entt::registry& r, entt::entity root, std::vector<entt::entity>& out) {
        if (r.all_of<Collider3DComponent>(root)) out.push_back(root);
        if (!r.all_of<RigidBody3DComponent>(root)) return;
        std::vector<entt::entity> stack(Hierarchy::children(r, root).rbegin(), Hierarchy::children(r, root).rend());
        while (!stack.empty()) {
            const entt::entity c = stack.back();
            stack.pop_back();
            if (!r.valid(c) || r.all_of<DisabledTag>(c) || r.any_of<RigidBody3DComponent, CharacterBody3DComponent>(c)) continue;
            if (r.all_of<Collider3DComponent>(c)) out.push_back(c);
            const auto& kids = Hierarchy::children(r, c);
            stack.insert(stack.end(), kids.rbegin(), kids.rend());
        }
    }
    bool wantsBody(entt::entity e) {
        auto& r = reg();
        if (!r.valid(e) || r.all_of<DisabledTag>(e) || r.all_of<CharacterBody3DComponent>(e)) return false;
        if (r.all_of<RigidBody3DComponent>(e)) {
            std::vector<entt::entity> parts;
            gatherParts(r, e, parts);
            return !parts.empty();
        }
        return r.all_of<Collider3DComponent>(e) && !ancestorOwnsBody(r, e);
    }
    bool wantsCharacter(entt::entity e) {
        auto& r = reg();
        return r.valid(e) && !r.all_of<DisabledTag>(e) && r.all_of<CharacterBody3DComponent>(e);
    }

    // ── Şekiller ─────────────────────────────────────────────────────────
    // Tek çarpıştırıcının şekli (ölçek ve merkez kaydırması dahil).
    JPH::RefConst<JPH::Shape> colliderShape(entt::entity e, const Collider3DComponent& c, const glm::vec3& rawScale,
                                            bool movable, std::uint64_t& keyOut) {
        auto& r = reg();
        using S = Collider3DComponent::Shape;
        // Ölçek 1/10000'e yuvarlanır: neredeyse aynı ölçekli nesneler şekli paylaşsın.
        // İşaret korunur: aynalı nesnenin köşeleri ve merkez kaydırması da aynalıdır.
        const glm::vec3 s = glm::max(glm::round(glm::abs(rawScale) * 1e4f) / 1e4f, glm::vec3(1e-4f));
        const glm::vec3 scale(rawScale.x < 0.f ? -s.x : s.x, rawScale.y < 0.f ? -s.y : s.y,
                              rawScale.z < 0.f ? -s.z : s.z);
        S shape = c.shape;
        if (shape == S::Mesh && movable) shape = S::ConvexHull;   // dinamik gövde mesh'le çarpışamaz
        Hasher h;
        h << shape << scale << c.offset;
        const MeshRendererComponent* mr = nullptr;
        if (shape == S::Mesh || shape == S::ConvexHull) {
            mr = r.try_get<MeshRendererComponent>(e);
            if (mr) h << mr->source << mr->primitive << mr->modelPath << mr->meshIndex;
        } else {
            h << c.size << c.radius << c.height;
        }
        keyOut = h.h;
        if (auto it = shapeCache.find(h.h); it != shapeCache.end()) return it->second;

        JPH::RefConst<JPH::Shape> out;
        auto box = [&](const glm::vec3& half) -> JPH::RefConst<JPH::Shape> {
            const glm::vec3 hh = glm::max(half, glm::vec3(0.005f));
            const float cr = std::min(JPH::cDefaultConvexRadius, std::min(hh.x, std::min(hh.y, hh.z)) * 0.5f);
            return new JPH::BoxShape(toJ(hh), cr);
        };
        switch (shape) {
        case S::Box:
            out = box(c.size * s * 0.5f);
            break;
        case S::Sphere:
            out = new JPH::SphereShape(std::max(c.radius * std::max(s.x, std::max(s.y, s.z)), 0.005f));
            break;
        case S::Capsule: {
            const float radius = std::max(c.radius * std::max(s.x, s.z), 0.005f);
            const float half = c.height * s.y * 0.5f - radius;
            if (half > 1e-3f) out = new JPH::CapsuleShape(half, radius);
            else out = new JPH::SphereShape(radius);
            break;
        }
        case S::Cylinder: {
            const float radius = std::max(c.radius * std::max(s.x, s.z), 0.005f);
            const float half = std::max(c.height * s.y * 0.5f, 0.005f);
            out = new JPH::CylinderShape(half, radius, std::min(JPH::cDefaultConvexRadius, std::min(half, radius) * 0.5f));
            break;
        }
        case S::ConvexHull:
        case S::Mesh: {
            JPH::Array<JPH::Vec3> points;
            JPH::VertexList vertices;
            JPH::IndexedTriangleList triangles;
            if (mr) {
                forEachMeshPart(*mr, [&](const ModelData& data, const ModelMesh& mesh, const glm::mat4& m) {
                    // Aynalama üçgenin yönünü çevirir; mesh çarpıştırıcısı tek yüzlüdür.
                    const bool mirrored = glm::determinant(glm::mat3(m)) * scale.x * scale.y * scale.z < 0.f;
                    for (const ModelPrimitive& prim : mesh.primitives) {
                        const std::uint32_t end = prim.firstIndex + prim.indexCount;
                        for (std::uint32_t i = prim.firstIndex; i + 3 <= end && i + 2 < data.indices.size(); i += 3) {
                            std::uint32_t idx[3];
                            bool ok = true;
                            for (int k = 0; k < 3; ++k) {
                                const std::uint32_t vi = data.indices[i + k];
                                if (vi >= data.vertices.size()) { ok = false; break; }
                                const glm::vec3 p = glm::vec3(m * glm::vec4(data.vertices[vi].position, 1.f)) * scale;
                                if (shape == S::ConvexHull) points.push_back(toJ(p));
                                else {
                                    idx[k] = static_cast<std::uint32_t>(vertices.size());
                                    vertices.push_back(JPH::Float3(p.x, p.y, p.z));
                                }
                            }
                            if (ok && shape == S::Mesh)
                                triangles.push_back(mirrored ? JPH::IndexedTriangle(idx[0], idx[2], idx[1])
                                                             : JPH::IndexedTriangle(idx[0], idx[1], idx[2]));
                        }
                    }
                });
            }
            if (shape == S::ConvexHull && points.size() >= 4) {
                // Çok köşeli mesh'te kabuk hesabı için köşe sayısını sınırla (seyreltme).
                if (points.size() > 4096) {
                    JPH::Array<JPH::Vec3> thin;
                    const std::size_t stride = points.size() / 4096 + 1;
                    for (std::size_t i = 0; i < points.size(); i += stride) thin.push_back(points[i]);
                    points.swap(thin);
                }
                JPH::ConvexHullShapeSettings settings(points, JPH::cDefaultConvexRadius);
                JPH::ShapeSettings::ShapeResult result = settings.Create();
                if (result.IsValid()) out = result.Get();
                else LOG_WARN("3D fizik: dışbükey kabuk kurulamadı (" << result.GetError().c_str() << "), kutu kullanılıyor.");
            } else if (shape == S::Mesh && !triangles.empty()) {
                JPH::MeshShapeSettings settings(std::move(vertices), std::move(triangles));
                JPH::ShapeSettings::ShapeResult result = settings.Create();
                if (result.IsValid()) out = result.Get();
                else LOG_WARN("3D fizik: mesh çarpıştırıcısı kurulamadı (" << result.GetError().c_str() << "), kutu kullanılıyor.");
            }
            if (!out) {
                // Mesh yok ya da kurulamadı: mesh'in kutusu, o da yoksa birim kutu.
                const Bounds3D b = mr ? localMeshBounds(*mr) : Bounds3D::empty();
                if (b.valid()) {
                    out = new JPH::RotatedTranslatedShape(toJ(b.center() * scale), JPH::Quat::sIdentity(),
                                                          box(b.extent() * s));
                } else {
                    out = box(s * 0.5f);
                }
            }
            break;
        }
        }
        if (glm::length(c.offset) > 1e-6f)
            out = new JPH::RotatedTranslatedShape(toJ(c.offset * scale), JPH::Quat::sIdentity(), out);
        shapeCache.emplace(h.h, out);
        return out;
    }

    // Gövdenin şekli: tek parça ya da bileşik. Parça yoksa boş.
    JPH::RefConst<JPH::Shape> bodyShape(entt::entity root, const std::vector<entt::entity>& parts, const glm::vec3& rootScale,
                                        bool movable, std::uint64_t& keyOut) {
        auto& r = reg();
        if (parts.size() == 1 && parts[0] == root)
            return colliderShape(root, r.get<Collider3DComponent>(root), rootScale, movable, keyOut);
        JPH::StaticCompoundShapeSettings compound;
        Hasher h;
        for (entt::entity p : parts) {
            glm::vec3 pos, scale;
            glm::quat rot;
            if (p == root) {
                pos = glm::vec3(0.f);
                rot = glm::quat(1.f, 0.f, 0.f, 0.f);
                scale = rootScale;
            } else {
                // Parçanın gövdeye göre yeri yerel dönüşümlerden çıkar. Dünya
                // matrisleri üzerinden hesaplanırsa gövde kımıldadıkça son
                // basamakları değişir ve şekil her karede yeniden kurulurdu.
                glm::mat4 local = Transform3D::local(r, p);
                for (entt::entity up = Hierarchy::parent(r, p); up != entt::null && up != root; up = Hierarchy::parent(r, up))
                    local = Transform3D::local(r, up) * local;
                decomposeWorld(glm::scale(glm::mat4(1.f), rootScale) * local, pos, rot, scale);
            }
            std::uint64_t key = 0;
            JPH::RefConst<JPH::Shape> s = colliderShape(p, r.get<Collider3DComponent>(p), scale, movable, key);
            h << key << pos << rot;
            compound.AddShape(toJ(pos), toJ(rot), s);
        }
        keyOut = h.h;
        if (auto it = shapeCache.find(h.h); it != shapeCache.end()) return it->second;
        JPH::ShapeSettings::ShapeResult result = compound.Create();
        if (!result.IsValid()) {
            LOG_WARN("3D fizik: bileşik şekil kurulamadı: " << result.GetError().c_str());
            return nullptr;
        }
        shapeCache.emplace(h.h, result.Get());
        return result.Get();
    }

    // Artık hiçbir gövdenin kullanmadığı şekilleri bırakır (önbellek büyüdükçe).
    void pruneShapes() {
        if (shapeCache.size() <= shapeCacheLimit) return;
        for (bool erased = true; erased;) {   // bileşik şekil gidince parçaları da boşa çıkar
            erased = false;
            for (auto it = shapeCache.begin(); it != shapeCache.end();) {
                const bool unused = it->second->GetRefCount() == 1;
                it = unused ? shapeCache.erase(it) : std::next(it);
                erased |= unused;
            }
        }
        shapeCacheLimit = std::max<std::size_t>(256, shapeCache.size() * 2);
    }

    // Gövdenin ana çarpıştırıcısı (malzeme, tetik, katman): kendisi, yoksa ilk parça.
    static const Collider3DComponent* primaryCollider(const entt::registry& r, entt::entity root,
                                                      const std::vector<entt::entity>& parts) {
        if (const auto* c = r.try_get<Collider3DComponent>(root)) return c;
        return parts.empty() ? nullptr : &r.get<Collider3DComponent>(parts.front());
    }

    std::uint64_t configKey(entt::entity e, const Collider3DComponent& c) {
        Hasher h;
        if (const auto* rb = reg().try_get<RigidBody3DComponent>(e)) {
            h << int(1) << rb->type << rb->mass << rb->gravityScale << rb->linearDamping << rb->angularDamping
              << rb->lockRotationX << rb->lockRotationY << rb->lockRotationZ << rb->continuous << rb->canSleep;
        }
        h << c.friction << c.restitution << c.isTrigger << c.categoryBits << c.maskBits;
        return h.h;
    }

    // ── Gövde kurma / kaldırma ───────────────────────────────────────────
    bool createBody(entt::entity e, const glm::vec3* keepVelocity = nullptr, const glm::vec3* keepAngular = nullptr) {
        auto& r = reg();
        std::vector<entt::entity> parts;
        gatherParts(r, e, parts);
        if (parts.empty()) return false;
        const Collider3DComponent* primary = primaryCollider(r, e, parts);
        const auto* rb = r.try_get<RigidBody3DComponent>(e);
        JPH::EMotionType motion = JPH::EMotionType::Static;
        if (rb) {
            if (rb->type == RigidBody3DComponent::BodyType::Dynamic) motion = JPH::EMotionType::Dynamic;
            else if (rb->type == RigidBody3DComponent::BodyType::Kinematic) motion = JPH::EMotionType::Kinematic;
        }
        // Tetik alanı statik olamaz: kinematik tetik, kinematik ve statik gövdeleri de algılar.
        const bool sensor = primary->isTrigger;
        if (sensor && motion == JPH::EMotionType::Static) motion = JPH::EMotionType::Kinematic;
        const bool movable = motion == JPH::EMotionType::Dynamic;

        const glm::mat4 world = Transform3D::world(r, e);
        glm::vec3 pos, scale;
        glm::quat rot;
        decomposeWorld(world, pos, rot, scale);
        std::uint64_t shapeKey = 0;
        JPH::RefConst<JPH::Shape> shape = bodyShape(e, parts, scale, movable, shapeKey);
        if (!shape) return false;

        const JPH::ObjectLayer layer =
            layers.get(primary->categoryBits, primary->maskBits, motion != JPH::EMotionType::Static);
        JPH::BodyCreationSettings s(shape, toJ(pos), toJ(rot), motion, layer);
        s.mUserData = entityData(e);
        s.mFriction = std::max(primary->friction, 0.f);
        s.mRestitution = std::clamp(primary->restitution, 0.f, 1.f);
        s.mIsSensor = sensor;
        // (Jolt: kinematik gövde tetiği her zaman algılar; statik zemini algılamaz.)
        if (rb) {
            s.mGravityFactor = rb->gravityScale;
            s.mLinearDamping = std::max(rb->linearDamping, 0.f);
            s.mAngularDamping = std::max(rb->angularDamping, 0.f);
            s.mAllowSleeping = rb->canSleep;
            s.mMotionQuality = rb->continuous ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
            if (motion == JPH::EMotionType::Dynamic) {
                s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                s.mMassPropertiesOverride.mMass = std::max(rb->mass, 0.001f);
                auto dofs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;
                if (!rb->lockRotationX) dofs = dofs | JPH::EAllowedDOFs::RotationX;
                if (!rb->lockRotationY) dofs = dofs | JPH::EAllowedDOFs::RotationY;
                if (!rb->lockRotationZ) dofs = dofs | JPH::EAllowedDOFs::RotationZ;
                s.mAllowedDOFs = dofs;
            }
        }
        if (keepVelocity) s.mLinearVelocity = toJ(*keepVelocity);
        if (keepAngular) s.mAngularVelocity = toJ(*keepAngular);
        const JPH::BodyID id = bi().CreateAndAddBody(
            s, motion == JPH::EMotionType::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
        if (id.IsInvalid()) {
            LOG_WARN("3D fizik: gövde kurulamadı (en çok 65536 gövde).");
            return false;
        }
        BodyRecord rec;
        rec.id = id;
        rec.motion = motion;
        rec.shapeKey = shapeKey;
        rec.scale = scale;
        rec.configKey = configKey(e, *primary);
        rec.syncedWorld = world;
        rec.syncedValid = true;
        rec.prevPos = rec.currPos = pos;
        rec.prevRot = rec.currRot = rot;
        bodies[e] = rec;
        return true;
    }

    void wakeContact(const BodyPair& pair, entt::entity e) {
        const JPH::BodyID other = pair.a == e ? pair.ib : pair.ia;
        if (bi().IsAdded(other) && bi().GetMotionType(other) == JPH::EMotionType::Dynamic) bi().ActivateBody(other);
    }

    // Nesnenin gövde çiftlerini siler. Öteki gövde uyuyorsa uyanır: üstünde
    // durduğu gövde kalkınca havada asılı kalmasın, yeni gövdeye yeniden değsin.
    void dropBodyPairs(entt::entity e, std::vector<EntityPair>* out = nullptr) {
        for (auto it = bodyPairs.begin(); it != bodyPairs.end();) {
            const BodyPair& p = it->second;
            if (p.a != e && p.b != e) { ++it; continue; }
            wakeContact(p, e);
            if (out) out->emplace_back(p.a, p.b);
            it = bodyPairs.erase(it);
        }
    }
    static void dropPairsOf(std::vector<EntityPair>& pairs, entt::entity e) {
        pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [&](const EntityPair& p) { return p.first == e || p.second == e; }),
                    pairs.end());
    }
    // Nesnenin gövdesi kalkıyor: süren temasları biter ve bildirilir. (Nesne
    // siliniyorsa bildirim yayınlanırken artık yoktur, 2D'deki gibi atlanır.)
    void endContacts(entt::entity e) {
        dropBodyPairs(e);
        for (auto it = characterPairs.begin(); it != characterPairs.end();)
            it = (it->second.a == e || it->second.b == e) ? characterPairs.erase(it) : std::next(it);
        dropPairsOf(carried, e);
        for (auto& [c, rec] : characters) dropPairsOf(rec.carried, e);
        const auto id = entt::to_integral(e);
        for (auto it = entityPairs.begin(); it != entityPairs.end();) {
            const auto a = static_cast<std::uint32_t>(it->first >> 32), b = static_cast<std::uint32_t>(it->first);
            if (a != id && b != id) { ++it; continue; }
            reports.push_back({ static_cast<entt::entity>(a), static_cast<entt::entity>(b), false });
            it = entityPairs.erase(it);
        }
    }

    // rebuilding: gövde aynı karede yeniden kurulacak, temasları sürüyor sayılır.
    void removeBody(entt::entity e, bool rebuilding = false) {
        auto it = bodies.find(e);
        if (it == bodies.end()) return;
        dropJointsOf(it->second.id);   // eklem gövdeyi gösteriyor: gövdeden önce kalkar
        if (rebuilding) dropBodyPairs(e, &carried);
        else endContacts(e);
        bi().RemoveBody(it->second.id);
        bi().DestroyBody(it->second.id);
        bodies.erase(it);
    }

    void removeCharacter(entt::entity e) {
        auto it = characters.find(e);
        if (it == characters.end()) return;
        endContacts(e);
        dropCharacter(it);
    }
    void dropCharacter(std::unordered_map<entt::entity, CharacterRecord>::iterator it) {
        innerBodies.erase(it->second.ch->GetInnerBodyID().GetIndexAndSequenceNumber());
        charVsChar.Remove(it->second.ch.GetPtr());
        characters.erase(it);
    }
    // Şekli ya da ayarı değişen karakter. Kendi bulduğu temaslar bir sonraki
    // moveAndSlide'ına, iç gövdesininkiler bir sonraki adıma dek sürüyor sayılır.
    void rebuildCharacter(entt::entity e) {
        auto it = characters.find(e);
        if (it == characters.end()) return;
        std::vector<EntityPair> contactsOf = std::move(it->second.carried);
        for (auto p = characterPairs.begin(); p != characterPairs.end();) {
            if (p->second.a != e) { ++p; continue; }
            contactsOf.emplace_back(p->second.a, p->second.b);
            p = characterPairs.erase(p);
        }
        dropBodyPairs(e, &carried);
        dropCharacter(it);
        if (createCharacter(e)) characters[e].carried = std::move(contactsOf);
        else endContacts(e);
    }

    // ── Karakter ─────────────────────────────────────────────────────────
    JPH::RefConst<JPH::Shape> characterShape(entt::entity e, const glm::vec3& scale, std::uint64_t& key) {
        auto& r = reg();
        if (const auto* c = r.try_get<Collider3DComponent>(e)) return colliderShape(e, *c, scale, true, key);
        Collider3DComponent capsule;
        capsule.shape = Collider3DComponent::Shape::Capsule;
        capsule.radius = 0.5f;
        capsule.height = 2.f;
        return colliderShape(e, capsule, scale, true, key);
    }

    bool createCharacter(entt::entity e) {
        auto& r = reg();
        const auto& cb = r.get<CharacterBody3DComponent>(e);
        const glm::mat4 world = Transform3D::world(r, e);
        glm::vec3 pos, scale;
        glm::quat rot;
        decomposeWorld(world, pos, rot, scale);
        std::uint64_t shapeKey = 0;
        JPH::RefConst<JPH::Shape> shape = characterShape(e, scale, shapeKey);
        const auto* col = r.try_get<Collider3DComponent>(e);
        const JPH::ObjectLayer layer = layers.get(col ? col->categoryBits : CollisionLayer::Default,
                                                  col ? col->maskBits : CollisionLayer::All, true);
        JPH::Ref<JPH::CharacterVirtualSettings> s = new JPH::CharacterVirtualSettings();
        s->mShape = shape;
        s->mInnerBodyShape = shape;
        s->mInnerBodyLayer = layer;
        s->mMaxSlopeAngle = glm::radians(std::clamp(cb.floorMaxAngle, 1.f, 89.f));
        s->mMass = std::max(cb.mass, 0.f);
        s->mMaxStrength = std::max(cb.pushForce, 0.f) * 500.f;
        s->mEnhancedInternalEdgeRemoval = true;
        // Alt kısmın değdiği yüzeyler zemindir: şeklin altından yatay yarıçap kadar yukarısı.
        const JPH::AABox local = shape->GetLocalBounds();
        const float footRadius = std::min(local.GetExtent().GetX(), local.GetExtent().GetZ());   // yarı genişlik
        s->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -(local.mMin.GetY() + footRadius));
        CharacterRecord rec;
        rec.ch = new JPH::CharacterVirtual(s, toJ(pos), toJ(rot), entityData(e), &system);
        rec.ch->SetListener(this);
        rec.ch->SetCharacterVsCharacterCollision(&charVsChar);
        charVsChar.Add(rec.ch.GetPtr());
        if (!rec.ch->GetInnerBodyID().IsInvalid()) innerBodies[rec.ch->GetInnerBodyID().GetIndexAndSequenceNumber()] = e;
        rec.shapeKey = shapeKey;
        rec.scale = scale;
        rec.configKey = characterConfigKey(e);
        rec.syncedWorld = world;
        rec.syncedValid = true;
        rec.layer = layer;
        rec.pushStrength = cb.pushForce;
        characters[e] = rec;
        return true;
    }

    std::uint64_t characterConfigKey(entt::entity e) {
        const auto& cb = reg().get<CharacterBody3DComponent>(e);
        Hasher h;
        h << cb.floorMaxAngle << cb.mass << cb.pushForce;
        if (const auto* c = reg().try_get<Collider3DComponent>(e)) h << c->categoryBits << c->maskBits;
        return h.h;
    }

    // Jolt'un karakter temas geri çağrıları (moveAndSlide sırasında, ana iş parçacığı).
    void OnContactAdded(const JPH::CharacterVirtual* ch, const JPH::CharacterContact& contact,
                        JPH::CharacterContactSettings& settings) override {
        const entt::entity self = dataEntity(ch->GetUserData());
        if (auto it = characters.find(self); it != characters.end() && it->second.pushStrength <= 0.f)
            settings.mCanReceiveImpulses = false;
        if (contact.mBodyB.IsInvalid()) return;
        const entt::entity other = dataEntity(contact.mUserData);
        BodyPair& p = characterPairs[(static_cast<std::uint64_t>(entt::to_integral(self)) << 32) |
                                     contact.mBodyB.GetIndexAndSequenceNumber()];
        p.a = self;
        p.b = other;
        if (++p.count == 1) addEntityPair(self, other);
    }
    void OnContactRemoved(const JPH::CharacterVirtual* ch, const JPH::BodyID& body, const JPH::SubShapeID&) override {
        const entt::entity self = dataEntity(ch->GetUserData());
        auto it = characterPairs.find((static_cast<std::uint64_t>(entt::to_integral(self)) << 32) |
                                      body.GetIndexAndSequenceNumber());
        if (it == characterPairs.end()) return;
        if (--it->second.count <= 0) {
            removeEntityPair(it->second.a, it->second.b);
            characterPairs.erase(it);
        }
    }
    void OnCharacterContactAdded(const JPH::CharacterVirtual* ch, const JPH::CharacterContact& contact,
                                 JPH::CharacterContactSettings&) override {
        const entt::entity self = dataEntity(ch->GetUserData()), other = dataEntity(contact.mUserData);
        BodyPair& p = characterPairs[(static_cast<std::uint64_t>(entt::to_integral(self)) << 32) |
                                     (0x80000000u | contact.mCharacterIDB.GetValue())];
        p.a = self;
        p.b = other;
        if (++p.count == 1) addEntityPair(self, other);
    }
    void OnCharacterContactRemoved(const JPH::CharacterVirtual* ch, const JPH::CharacterID& other, const JPH::SubShapeID&) override {
        const entt::entity self = dataEntity(ch->GetUserData());
        auto it = characterPairs.find((static_cast<std::uint64_t>(entt::to_integral(self)) << 32) |
                                      (0x80000000u | other.GetValue()));
        if (it == characterPairs.end()) return;
        if (--it->second.count <= 0) {
            removeEntityPair(it->second.a, it->second.b);
            characterPairs.erase(it);
        }
    }

    // ── Temaslar ─────────────────────────────────────────────────────────
    void addEntityPair(entt::entity a, entt::entity b) {
        if (a == b || a == entt::null || b == entt::null) return;
        if (++entityPairs[pairKey(entt::to_integral(a), entt::to_integral(b))] == 1) reports.push_back({ a, b, true });
    }
    void removeEntityPair(entt::entity a, entt::entity b) {
        if (a == b || a == entt::null || b == entt::null) return;
        auto it = entityPairs.find(pairKey(entt::to_integral(a), entt::to_integral(b)));
        if (it == entityPairs.end()) return;
        if (--it->second <= 0) {
            entityPairs.erase(it);
            reports.push_back({ a, b, false });
        }
    }
    void collectContacts() {
        std::vector<RawContact> events;
        contacts.take(events);
        if (events.empty() && carried.empty()) return;
        std::vector<std::uint64_t> changed;
        for (const RawContact& ev : events) {
            const std::uint64_t key = pairKey(ev.a.GetIndexAndSequenceNumber(), ev.b.GetIndexAndSequenceNumber());
            auto it = bodyPairs.find(key);
            if (it == bodyPairs.end()) {
                if (!ev.began) continue;   // bilinmeyen çiftin bitişi (silinmiş gövde)
                it = bodyPairs.emplace(key, BodyPair{}).first;
            }
            BodyPair& p = it->second;
            if (ev.began) {
                p.a = ev.ea;
                p.b = ev.eb;
                p.ia = ev.a;
                p.ib = ev.b;
            }
            changed.push_back(key);
        }
        std::sort(changed.begin(), changed.end());
        changed.erase(std::unique(changed.begin(), changed.end()), changed.end());
        const JPH::BodyInterface& b = system.GetBodyInterfaceNoLock();
        // Önce başlayanlar: bir nesne çiftinin teması aynı adımda bir gövdeden
        // ötekine geçerse (yeniden kurulan gövde) olay üretmez.
        std::vector<EntityPair> ended;
        for (const std::uint64_t key : changed) {
            auto it = bodyPairs.find(key);
            if (it == bodyPairs.end()) continue;
            BodyPair& p = it->second;
            // Biri uyanıksa Jolt'un temas önbelleği doğrudur; ikisi de uyuyorsa
            // (uykuya geçerken gelen "bitti") temas sürüyor sayılır.
            const bool awake = b.IsActive(p.ia) || b.IsActive(p.ib);
            const bool touching = awake ? system.WereBodiesInContact(p.ia, p.ib) : p.touching;
            if (touching != p.touching) {
                p.touching = touching;
                if (touching) addEntityPair(p.a, p.b);
                else ended.emplace_back(p.a, p.b);
            }
            if (!p.touching) bodyPairs.erase(it);
        }
        for (const EntityPair& p : ended) removeEntityPair(p.first, p.second);
        releaseCarried(carried);
    }
    void releaseCarried(std::vector<EntityPair>& pairs) {
        for (const EntityPair& p : pairs) removeEntityPair(p.first, p.second);
        pairs.clear();
    }
    // Biriken temasları yayınlar (script'ler gövde silebilir: liste önce alınır).
    void flushReports() {
        if (reports.empty()) return;
        std::vector<Report> batch;
        batch.swap(reports);
        auto& r = reg();
        for (const Report& rep : batch)
            if (r.valid(rep.a) && r.valid(rep.b)) scene->reportContact3D(rep.a, rep.b, rep.began);
    }

    // ── Karenin başında ECS → Jolt ───────────────────────────────────────
    void createPending() {
        auto& r = reg();
        std::size_t created = 0;
        auto consider = [&](entt::entity e) {
            if (bodies.count(e) || !wantsBody(e)) return;
            if (createBody(e)) ++created;
        };
        for (entt::entity e : r.view<RigidBody3DComponent>()) consider(e);
        for (entt::entity e : r.view<Collider3DComponent>()) consider(e);
        for (entt::entity e : r.view<CharacterBody3DComponent>())
            if (!characters.count(e) && wantsCharacter(e)) createCharacter(e);
        // Çok sayıda statik gövde eklendiyse geniş evre ağacını toparla.
        if (created >= 64) system.OptimizeBroadPhase();
    }

    void sync(int steps) {
        auto& r = reg();
        // Gövde gerekçesini yitirenler (bileşen kaldırıldı, nesne kapandı...).
        std::vector<entt::entity> drop;
        for (auto& [e, rec] : bodies)
            if (!wantsBody(e)) drop.push_back(e);
        for (entt::entity e : drop) removeBody(e);
        drop.clear();
        for (auto& [e, rec] : characters)
            if (!wantsCharacter(e)) drop.push_back(e);
        for (entt::entity e : drop) removeCharacter(e);
        createPending();

        std::vector<entt::entity> rebuild;
        for (auto& [e, rec] : bodies) {
            const glm::mat4 world = Transform3D::world(r, e);
            std::vector<entt::entity> parts;
            gatherParts(r, e, parts);
            const Collider3DComponent* primary = primaryCollider(r, e, parts);
            if (!primary) continue;
            // Ayarlar değiştiyse gövde yeniden kurulur (hız korunur).
            if (configKey(e, *primary) != rec.configKey) {
                rebuild.push_back(e);
                continue;
            }
            glm::vec3 pos, scale;
            glm::quat rot;
            decomposeWorld(world, pos, rot, scale);
            scale = stableScale(scale, rec.scale);
            std::uint64_t shapeKey = 0;
            JPH::RefConst<JPH::Shape> shape = bodyShape(e, parts, scale, rec.motion == JPH::EMotionType::Dynamic, shapeKey);
            const bool changedShape = shape && shapeKey != rec.shapeKey;
            const bool changedPose = !rec.syncedValid || !samePose(world, rec.syncedWorld);
            if (rec.motion == JPH::EMotionType::Static && (changedPose || changedShape)) {
                // Çiftleri silmeden uyandır: devam eden temas için ikinci bir başlangıç olayı üretme.
                for (const auto& [key, pair] : bodyPairs)
                    if (pair.a == e || pair.b == e) wakeContact(pair, e);
            }
            if (changedShape) {
                // Dinamik gövde yeniden kurulur: Jolt şekil değişince kütleyi
                // yoğunluktan hesaplar, gövdenin kütle ayarı korunmalı.
                if (rec.motion == JPH::EMotionType::Dynamic) {
                    rebuild.push_back(e);
                    continue;
                }
                bi().SetShape(rec.id, shape, false,
                              rec.motion == JPH::EMotionType::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
                rec.shapeKey = shapeKey;
                rec.scale = scale;
            }
            if (!changedPose) {
                // Kinematik gövde artık sürülmüyor: geçen karenin hızıyla kaymasın.
                if (rec.drove) {
                    bi().SetLinearAndAngularVelocity(rec.id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
                    rec.drove = false;
                }
                continue;
            }
            if (rec.motion == JPH::EMotionType::Kinematic) {
                if (steps <= 0) continue;   // adımsız karede bekler; sonraki adımlarda sürülür
                JPH::RVec3 p;
                JPH::Quat q;
                bi().GetPositionAndRotation(rec.id, p, q);
                rec.drive = true;
                rec.driveFromPos = toG(p);
                rec.driveFromRot = toG(q);
                rec.driveToPos = pos;
                rec.driveToRot = rot;
            } else {
                bi().SetPositionAndRotation(rec.id, toJ(pos), toJ(rot),
                                            rec.motion == JPH::EMotionType::Static ? JPH::EActivation::DontActivate
                                                                                   : JPH::EActivation::Activate);
                rec.prevPos = rec.currPos = pos;
                rec.prevRot = rec.currRot = rot;
            }
            rec.syncedWorld = world;
            rec.syncedValid = true;
        }
        for (entt::entity e : rebuild) {
            const BodyRecord old = bodies[e];
            const glm::vec3 v = toG(bi().GetLinearVelocity(old.id)), w = toG(bi().GetAngularVelocity(old.id));
            removeBody(e, /*rebuilding=*/true);
            createBody(e, &v, &w);
            if (auto it = bodies.find(e); it != bodies.end()) {
                it->second.pendingForce = old.pendingForce;
                it->second.pendingTorque = old.pendingTorque;
                it->second.forceStale = old.forceStale;
            } else {
                endContacts(e);   // yeni gövde kurulamadı
            }
        }
        // Karakterler: şekil/ayar değiştiyse yeniden kurulur, oyun kodu taşıdıysa ışınlanır.
        std::vector<entt::entity> rebuildCharacters;
        for (auto& [e, rec] : characters) {
            const glm::mat4 world = Transform3D::world(r, e);
            glm::vec3 pos, scale;
            glm::quat rot;
            decomposeWorld(world, pos, rot, scale);
            std::uint64_t key = 0;
            characterShape(e, stableScale(scale, rec.scale), key);
            if (key != rec.shapeKey || characterConfigKey(e) != rec.configKey) {
                rebuildCharacters.push_back(e);
                continue;
            }
            if (!rec.syncedValid || !samePose(world, rec.syncedWorld)) {
                rec.ch->SetPosition(toJ(pos));
                rec.ch->SetRotation(toJ(rot));
                rec.syncedWorld = world;
                rec.syncedValid = true;
            }
        }
        for (entt::entity e : rebuildCharacters) rebuildCharacter(e);
        syncJoints();
        pruneShapes();
    }

    // ── Adım ─────────────────────────────────────────────────────────────
    void applyStep(int index, int steps) {
        auto& b = bi();
        const float t = static_cast<float>(index + 1) / static_cast<float>(steps);
        for (auto& [e, rec] : bodies) {
            if (rec.drive)
                b.MoveKinematic(rec.id, toJ(glm::mix(rec.driveFromPos, rec.driveToPos, t)),
                                toJ(glm::slerp(rec.driveFromRot, rec.driveToRot, t)), kFixedDt);
            if (rec.motion != JPH::EMotionType::Dynamic) continue;
            if (rec.pendingForce != glm::vec3(0.f)) b.AddForce(rec.id, toJ(rec.pendingForce));
            if (rec.pendingTorque != glm::vec3(0.f)) b.AddTorque(rec.id, toJ(rec.pendingTorque));
        }
    }

    // Jolt'un etkin gövde listesi hiyerarşi sırasını garanti etmez. Kökleri
    // önce yaz, yalnız ebeveynli gövdeleri derinliğe göre sırala. Uyuyan bir
    // çocuğun da üstü hareket ederse dünya pozu değişmemeli.
    std::vector<std::pair<int, entt::entity>> nestedBodies;
    void writeBack() {
        auto& r = reg();
        auto write = [&](entt::entity e, BodyRecord& rec) {
            JPH::RVec3 p;
            JPH::Quat q;
            bi().GetPositionAndRotation(rec.id, p, q);
            rec.prevPos = rec.currPos;
            rec.prevRot = rec.currRot;
            rec.currPos = toG(p);
            rec.currRot = toG(q);
            rec.movedStep = stepCounter;
            Transform3D::setWorldPose(r, e, rec.currPos, rec.currRot);
            rec.syncedWorld = Transform3D::world(r, e);
            rec.syncedValid = true;
        };
        nestedBodies.clear();
        for (auto& [e, rec] : bodies) {
            if (rec.motion == JPH::EMotionType::Static || rec.drive || !r.valid(e)) continue;
            int depth = 0;
            for (auto p = Hierarchy::parent(r, e); p != entt::null && depth < 256; p = Hierarchy::parent(r, p)) ++depth;
            if (depth > 0) nestedBodies.emplace_back(depth, e);
            else if (bi().IsActive(rec.id)) write(e, rec);
        }
        std::sort(nestedBodies.begin(), nestedBodies.end());
        for (const auto& [depth, e] : nestedBodies) {
            auto& rec = bodies.at(e);
            if (bi().IsActive(rec.id) || !samePose(rec.syncedWorld, Transform3D::world(r, e))) write(e, rec);
        }
    }

    void endFrame(int steps) {
        for (auto& [e, rec] : bodies) {
            if (rec.drive) {
                rec.drive = false;
                rec.drove = true;
            }
            if (steps > 0) {
                rec.pendingForce = rec.pendingTorque = glm::vec3(0.f);
                rec.forceStale = false;
            } else if (rec.pendingForce != glm::vec3(0.f) || rec.pendingTorque != glm::vec3(0.f)) {
                rec.forceStale = true;   // adımsız karede bekledi: yeni yazan değiştirir
            }
        }
    }

    JPH::BodyID bodyOf(entt::entity e) const {
        if (auto it = bodies.find(e); it != bodies.end()) return it->second.id;
        if (auto it = characters.find(e); it != characters.end()) return it->second.ch->GetInnerBodyID();
        return JPH::BodyID();
    }
    BodyRecord* dynamicRecord(entt::entity e) {
        auto it = bodies.find(e);
        return it != bodies.end() && it->second.motion == JPH::EMotionType::Dynamic ? &it->second : nullptr;
    }

    // ── Eklemler (Joint3D) ───────────────────────────────────────────────
    //  Gövde 1 bağlanılan nesne (ya da dünya), gövde 2 bu nesne: sınır ve
    //  motor bu nesnenin bağlı olduğu şeye göre hareketini anlatır (2D gibi).
    struct JointRecord {
        JPH::Ref<JPH::TwoBodyConstraint> constraint;
        JPH::BodyID   self, other;             // other geçersiz: dünyaya bağlı
        entt::entity  otherEntity = entt::null;
        std::uint64_t key = 0, motorKey = 0;
        bool          ignoresPair = false;
    };
    std::unordered_map<entt::entity, JointRecord> joints;
    // Eklemin sıfır duruşu: ilk kurulumdaki bağlantı, iki gövdenin kendi
    // uzayında. Gövde yeniden kurulunca (ayarı, boyutu değişti) ya da yalnız
    // sınırlar değişince eklem buradan kurulur; yoksa açı ve konum o anki
    // duruştan yeniden sayılır, sınırlar her seferinde kayardı.
    struct JointFrame {
        std::uint64_t key = 0;
        entt::entity  other = entt::null;
        glm::vec3     point{ 0.f }, axis{ 0.f, 1.f, 0.f }, normal{ 1.f, 0.f, 0.f };   // bağlanılan gövdede (ya da dünyada)
        glm::vec3     selfAxis{ 0.f, 1.f, 0.f }, selfNormal{ 1.f, 0.f, 0.f };         // bu gövdede
    };
    std::unordered_map<entt::entity, JointFrame> jointFrames;

    static std::uint64_t jointKey(const Joint3DComponent& j) {
        Hasher h;
        h << j.type << j.connectedTo << j.anchor << j.connectedAnchor << j.axis << j.collideConnected << j.useLimits
          << j.lower << j.upper << j.length << j.stiffness << j.damping;
        return h.h;
    }
    static std::uint64_t jointFrameKey(const Joint3DComponent& j) {   // değişirse yeni duruş sıfırdır
        Hasher h;
        h << j.type << j.connectedTo << j.anchor << j.connectedAnchor << j.axis;
        return h.h;
    }
    static std::uint64_t jointMotorKey(const Joint3DComponent& j) {
        Hasher h;
        h << j.motor << j.motorSpeed << j.maxMotorForce;
        return h.h;
    }

    void wakeDynamic(JPH::BodyID id) {
        if (id.IsInvalid()) return;
        for (const auto& [e, rec] : bodies)
            if (rec.id == id) {
                if (rec.motion == JPH::EMotionType::Dynamic) bi().ActivateBody(id);
                return;
            }
    }

    std::unordered_map<entt::entity, JointRecord>::iterator removeJoint(std::unordered_map<entt::entity, JointRecord>::iterator it) {
        JointRecord& j = it->second;
        system.RemoveConstraint(j.constraint);
        if (j.ignoresPair) contacts.ignorePair(j.self, j.other, false);
        // Kopan/kalkan eklemin gövdeleri havada uyuyakalmasın.
        wakeDynamic(j.self);
        wakeDynamic(j.other);
        return joints.erase(it);
    }
    void dropJointsOf(JPH::BodyID id) {
        for (auto it = joints.begin(); it != joints.end();)
            it = (it->second.self == id || it->second.other == id) ? removeJoint(it) : std::next(it);
    }

    static void applyMotor(JPH::TwoBodyConstraint& c, const Joint3DComponent& j) {
        const float limit = std::max(0.f, j.maxMotorForce);
        if (c.GetSubType() == JPH::EConstraintSubType::Hinge) {
            auto& h = static_cast<JPH::HingeConstraint&>(c);
            h.GetMotorSettings().SetTorqueLimit(limit);
            h.SetTargetAngularVelocity(glm::radians(j.motorSpeed));
            h.SetMotorState(j.motor ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
        } else if (c.GetSubType() == JPH::EConstraintSubType::Slider) {
            auto& sl = static_cast<JPH::SliderConstraint&>(c);
            sl.GetMotorSettings().SetForceLimit(limit);
            sl.SetTargetVelocity(j.motorSpeed);
            sl.SetMotorState(j.motor ? JPH::EMotorState::Velocity : JPH::EMotorState::Off);
        }
    }

    bool createJoint(entt::entity e, Joint3DComponent& j) {
        auto& r = reg();
        auto selfIt = bodies.find(e);
        if (selfIt == bodies.end()) return false;
        entt::entity other = entt::null;
        JPH::BodyID otherId;
        bool otherDynamic = false;
        if (!j.connectedTo.empty()) {
            // Bağlanılan nesne ilk bulunuşta hatırlanır: gövdesi yeniden kurulunca
            // aynı nesneye bağlanır, silinirse aynı adlı başkasına bağlanmaz.
            if (!j.runtimeConnectedResolved) {
                other = scene->findByTagOrGroup(j.connectedTo);
                if (other == entt::null || other == e) return false;
                j.runtimeConnected = other;
                j.runtimeConnectedResolved = true;
            }
            other = j.runtimeConnected;
            if (other == e || !r.valid(other)) return false;
            auto it = bodies.find(other);
            if (it == bodies.end()) return false;   // gövdesi henüz yok: sonra
            otherId = it->second.id;
            otherDynamic = it->second.motion == JPH::EMotionType::Dynamic;
        }
        const BodyRecord& self = selfIt->second;
        if (self.motion != JPH::EMotionType::Dynamic && !otherDynamic) return false;   // kımıldayan yok

        struct Pose {
            glm::vec3 pos{ 0.f };
            glm::quat rot{ 1.f, 0.f, 0.f, 0.f };
            glm::vec3 point(const glm::vec3& local) const { return pos + rot * local; }
            glm::vec3 toLocal(const glm::vec3& at) const { return glm::inverse(rot) * (at - pos); }
        };
        const glm::mat4 world = Transform3D::world(r, e);
        const glm::mat4 otherWorld = other != entt::null ? Transform3D::world(r, other) : glm::mat4(1.f);
        Pose selfPose, otherPose;   // Transform'daki duruş: eklemin geometrisi ondan okunur
        glm::vec3 scale;
        decomposeWorld(world, selfPose.pos, selfPose.rot, scale);
        if (other != entt::null) decomposeWorld(otherWorld, otherPose.pos, otherPose.rot, scale);
        const glm::vec3 anchor = glm::vec3(world * glm::vec4(j.anchor, 1.f));

        JointFrame& frame = jointFrames[e];
        if (const std::uint64_t key = jointFrameKey(j); frame.key != key || frame.other != other) {
            glm::vec3 axis = selfPose.rot * j.axis;
            axis = glm::dot(axis, axis) > 1e-10f ? glm::normalize(axis) : glm::vec3(0.f, 1.f, 0.f);
            const glm::vec3 helper = std::abs(axis.y) < 0.9f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f);
            const glm::vec3 normal = glm::normalize(glm::cross(axis, helper));
            const glm::quat toSelf = glm::inverse(selfPose.rot), toOther = glm::inverse(otherPose.rot);
            frame = { key, other, otherPose.toLocal(anchor), toOther * axis, toOther * normal, toSelf * axis, toSelf * normal };
        }
        // Jolt noktaları gövdelerin o anki pozuna göre okur; kinematik gövde bu
        // karenin hedefine henüz varmamış olabilir: gövdenin kendi pozu kullanılır.
        auto bodyPose = [&](JPH::BodyID id) {
            JPH::RVec3 p;
            JPH::Quat q;
            bi().GetPositionAndRotation(id, p, q);
            return Pose{ toG(p), toG(q) };
        };
        const Pose selfBody = bodyPose(self.id);
        const Pose otherBody = otherId.IsInvalid() ? Pose{} : bodyPose(otherId);
        const JPH::Vec3 point1 = toJ(otherBody.point(frame.point)), point2 = toJ(selfBody.point(selfPose.toLocal(anchor)));
        const JPH::Vec3 axis1 = toJ(otherBody.rot * frame.axis).Normalized(), axis2 = toJ(selfBody.rot * frame.selfAxis).Normalized();
        const JPH::Vec3 normal1 = toJ(otherBody.rot * frame.normal).Normalized(),
                        normal2 = toJ(selfBody.rot * frame.selfNormal).Normalized();
        const float lo = std::min(j.lower, j.upper), hi = std::max(j.lower, j.upper);

        JPH::Ref<JPH::TwoBodyConstraintSettings> settings;
        switch (j.type) {
        case JointType3D::Hinge: {
            auto* h = new JPH::HingeConstraintSettings();
            h->mPoint1 = point1;
            h->mPoint2 = point2;
            h->mHingeAxis1 = axis1;
            h->mHingeAxis2 = axis2;
            h->mNormalAxis1 = normal1;
            h->mNormalAxis2 = normal2;
            if (j.useLimits) {
                h->mLimitsMin = glm::radians(std::clamp(lo, -180.f, 0.f));
                h->mLimitsMax = glm::radians(std::clamp(hi, 0.f, 180.f));
            }
            settings = h;
            break;
        }
        case JointType3D::Ball:
            if (j.useLimits) {
                auto* c = new ConeLimitSettings();   // Jolt'un ConeConstraint'i sınırı taşırır
                c->mPoint1 = point1;
                c->mPoint2 = point2;
                c->mTwistAxis1 = axis1;
                c->mTwistAxis2 = axis2;
                c->mHalfConeAngle = glm::radians(std::clamp(hi, 0.f, 180.f));
                settings = c;
            } else {
                auto* pc = new JPH::PointConstraintSettings();
                pc->mPoint1 = point1;
                pc->mPoint2 = point2;
                settings = pc;
            }
            break;
        case JointType3D::Slider: {
            auto* sl = new JPH::SliderConstraintSettings();
            sl->mPoint1 = point1;
            sl->mPoint2 = point2;
            sl->mSliderAxis1 = axis1;
            sl->mSliderAxis2 = axis2;
            sl->mNormalAxis1 = normal1;
            sl->mNormalAxis2 = normal2;
            if (j.useLimits) {
                sl->mLimitsMin = std::min(lo, 0.f);
                sl->mLimitsMax = std::max(hi, 0.f);
            }
            settings = sl;
            break;
        }
        case JointType3D::Fixed: {
            auto* f = new JPH::FixedConstraintSettings();
            f->mPoint1 = point1;   // ilk kurulumdaki duruş korunur
            f->mPoint2 = point2;
            f->mAxisX1 = axis1;
            f->mAxisX2 = axis2;
            f->mAxisY1 = normal1;
            f->mAxisY2 = normal2;
            settings = f;
            break;
        }
        case JointType3D::Spring:
        case JointType3D::Rope: {
            // Dünyadaki uç ilk kurulumdaki bağlantı noktasından ölçülür (frame.point).
            const glm::vec3 farEnd = other != entt::null ? glm::vec3(otherWorld * glm::vec4(j.connectedAnchor, 1.f))
                                                         : frame.point + j.connectedAnchor;
            // Boy verilmemişse ilk kurulumdaki uzaklık; yeniden kurulumda da o.
            if (j.length <= 0.f && j.runtimeRestLength < 0.f) j.runtimeRestLength = glm::distance(anchor, farEnd);
            const float rest = std::max(j.length > 0.f ? j.length : j.runtimeRestLength, 0.f);
            auto* d = new JPH::DistanceConstraintSettings();
            d->mPoint1 = toJ(otherBody.point(otherPose.toLocal(farEnd)));
            d->mPoint2 = point2;
            if (j.type == JointType3D::Spring) {
                d->mMinDistance = d->mMaxDistance = rest;
                d->mLimitsSpringSettings.mFrequency = std::max(0.f, j.stiffness);
                d->mLimitsSpringSettings.mDamping = std::max(0.f, j.damping);
            } else {
                d->mMinDistance = 0.f;
                d->mMaxDistance = rest;
            }
            settings = d;
            break;
        }
        }
        // Eklemli adacık daha çok yinelenir: uzun kollu sarkaç, zincir ve koni
        // sınırı varsayılan 10/2 adımda gözle görülür biçimde esner.
        settings->mNumVelocityStepsOverride = 30;
        settings->mNumPositionStepsOverride = 8;
        JPH::TwoBodyConstraint* c = bi().CreateConstraint(settings, otherId, self.id);
        if (!c) return false;
        JointRecord rec;
        rec.constraint = c;
        rec.self = self.id;
        rec.other = otherId;
        rec.otherEntity = other;
        rec.key = jointKey(j);
        rec.motorKey = jointMotorKey(j);
        applyMotor(*c, j);
        system.AddConstraint(c);
        if (!j.collideConnected && !otherId.IsInvalid()) {
            contacts.ignorePair(self.id, otherId, true);
            rec.ignoresPair = true;
        }
        bi().ActivateConstraint(c);
        joints[e] = rec;
        return true;
    }

    void syncJoints() {
        auto& r = reg();
        for (auto it = joints.begin(); it != joints.end();) {
            const entt::entity e = it->first;
            JointRecord& rec = it->second;
            auto* jc = r.valid(e) ? r.try_get<Joint3DComponent>(e) : nullptr;
            bool keep = jc && !jc->broken;
            if (keep) {
                const auto self = bodies.find(e);
                keep = self != bodies.end() && self->second.id == rec.self;
            }
            if (keep && rec.otherEntity != entt::null) {
                const auto o = bodies.find(rec.otherEntity);
                keep = o != bodies.end() && o->second.id == rec.other;
            }
            if (keep && jointKey(*jc) != rec.key) keep = false;
            if (!keep) {
                it = removeJoint(it);
                continue;
            }
            if (const std::uint64_t mk = jointMotorKey(*jc); mk != rec.motorKey) {
                applyMotor(*rec.constraint, *jc);
                rec.motorKey = mk;
                bi().ActivateConstraint(rec.constraint);
            }
            ++it;
        }
        for (auto [e, jc] : r.view<Joint3DComponent>().each()) {
            if (joints.count(e) || jc.broken) continue;
            // Gövde yeniden kurulurken eski eklem daha önce kaldırılmış olabilir.
            // Yalnız açık hedef değişikliği, silinmiş nesnenin kimliğini de unutturur.
            if (jc.runtimeConnectedName != jc.connectedTo) {
                jc.runtimeConnectedName = jc.connectedTo;
                jc.runtimeConnectedResolved = false;
                jc.runtimeConnected = entt::null;
                jc.runtimeRestLength = -1.f;
            }
            // Bağlandığı nesne silindiyse eklem kopuk kalır.
            if (jc.runtimeConnectedResolved && !r.valid(jc.runtimeConnected)) continue;
            createJoint(e, jc);
        }
        // Kalkan eklemin (koptu, nesne kapandı) sıfırı unutulur: yeniden
        // kurulursa o anki duruştan başlar.
        for (auto it = jointFrames.begin(); it != jointFrames.end();)
            it = joints.count(it->first) ? std::next(it) : jointFrames.erase(it);
    }

    // Eklemin son adımda taşıdığı yük: en büyük kuvvet (N) ya da tork (N·m).
    static float jointLoad(const JPH::TwoBodyConstraint& c) {
        const auto len2 = [](const JPH::Vector<2>& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1]); };
        float impulse = 0.f;
        switch (c.GetSubType()) {
        case JPH::EConstraintSubType::Point:
            impulse = static_cast<const JPH::PointConstraint&>(c).GetTotalLambdaPosition().Length();
            break;
        case JPH::EConstraintSubType::User1: {   // ConeLimitConstraint
            const auto& k = static_cast<const ConeLimitConstraint&>(c);
            impulse = std::max(k.GetTotalLambdaPosition().Length(), std::abs(k.GetTotalLambdaRotation()));
            break;
        }
        case JPH::EConstraintSubType::Hinge: {
            const auto& h = static_cast<const JPH::HingeConstraint&>(c);
            impulse = std::max({ h.GetTotalLambdaPosition().Length(), len2(h.GetTotalLambdaRotation()),
                                 std::abs(h.GetTotalLambdaRotationLimits()) });
            break;
        }
        case JPH::EConstraintSubType::Slider: {
            const auto& sl = static_cast<const JPH::SliderConstraint&>(c);
            impulse = std::max({ len2(sl.GetTotalLambdaPosition()), std::abs(sl.GetTotalLambdaPositionLimits()),
                                 sl.GetTotalLambdaRotation().Length() });
            break;
        }
        case JPH::EConstraintSubType::Fixed: {
            const auto& f = static_cast<const JPH::FixedConstraint&>(c);
            impulse = std::max(f.GetTotalLambdaPosition().Length(), f.GetTotalLambdaRotation().Length());
            break;
        }
        case JPH::EConstraintSubType::Distance:
            impulse = std::abs(static_cast<const JPH::DistanceConstraint&>(c).GetTotalLambdaPosition());
            break;
        default:
            break;
        }
        return impulse / kFixedDt;
    }

    // Adımdan sonra: kopma kuvvetini aşan eklemler kalkar.
    void breakJoints() {
        auto& r = reg();
        for (auto it = joints.begin(); it != joints.end();) {
            auto* jc = r.valid(it->first) ? r.try_get<Joint3DComponent>(it->first) : nullptr;
            if (jc && jc->breakForce > 0.f && jointLoad(*it->second.constraint) > jc->breakForce) {
                jc->broken = true;
                it = removeJoint(it);
            } else {
                ++it;
            }
        }
    }
};

// ══════════════════════════════════════════════════════════════════════════════
PhysicsWorld3D::PhysicsWorld3D() : m(std::make_unique<Impl>()) {}
PhysicsWorld3D::~PhysicsWorld3D() = default;

void PhysicsWorld3D::bindScene(Scene* scene) {
    m->scene = scene;
    if (!scene) return;
    m->settingsGravity = scene->settings().gravity3D;
    m->createPending();
    m->system.OptimizeBroadPhase();
}

Scene* PhysicsWorld3D::getScene() const { return m->scene; }

void PhysicsWorld3D::setGravity(const glm::vec3& g) {
    m->gravity = g;
    m->system.SetGravity(toJ(g));
}

glm::vec3 PhysicsWorld3D::gravity() const { return m->gravity; }

void PhysicsWorld3D::createPendingBodies() {
    if (m->scene) m->createPending();
}

void PhysicsWorld3D::destroyBody(entt::entity e) {
    m->removeBody(e);
    m->removeCharacter(e);
}

bool PhysicsWorld3D::hasBody(entt::entity e) const { return m->bodies.count(e) || m->characters.count(e); }
int PhysicsWorld3D::bodyCount() const { return static_cast<int>(m->bodies.size() + m->characters.size()); }
float PhysicsWorld3D::lastStepMs() const { return m->lastStepMs; }

void PhysicsWorld3D::step(float dt) {
    if (!m->scene || m->scene->getPhysicsWorld() || !std::isfinite(dt) || dt <= 0.f) return;
    m->accumulator += std::min(dt, 0.1f);
    int steps = 0;
    for (float pending = m->accumulator; pending >= kFixedDt && steps < kMaxStepsPerFrame; pending -= kFixedDt) ++steps;
    beginFrame(steps);
    for (int i = 0; i < steps; ++i) {
        PhysicsWorld::runSubstepHook(*m->scene, kFixedDt);
        stepFixed(i, steps);
        m->accumulator -= kFixedDt;
    }
    if (m->accumulator >= kFixedDt) m->accumulator = 0.f;
    m->ownAlpha = std::clamp(m->accumulator / kFixedDt, 0.f, 1.f);
}

void PhysicsWorld3D::beginFrame(int steps) {
    // Oyun sırasında sahne ayarındaki yerçekimi değişirse (script) dünya ona uyar;
    // setGravity ile verilen değer ayar yeniden değişene dek kalır.
    if (const glm::vec3 g = m->scene->settings().gravity3D; g != m->settingsGravity) {
        m->settingsGravity = g;
        setGravity(g);
    }
    m->sync(steps);
    if (steps == 0) m->endFrame(0);
    else m->lastStepMs = 0.f;
}

void PhysicsWorld3D::stepFixed(int index, int steps) {
    const auto start = std::chrono::steady_clock::now();
    JoltRuntime& rt = jolt();
    m->applyStep(index, steps);
    ++m->stepCounter;
    m->system.Update(kFixedDt, 1, &rt.temp, &rt.jobs);
    if (!m->joints.empty()) m->breakJoints();
    m->writeBack();
    m->collectContacts();
    m->flushReports();
    if (index + 1 == steps) m->endFrame(steps);
    m->lastStepMs += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

// ── Gövde ───────────────────────────────────────────────────────────────────
glm::vec3 PhysicsWorld3D::linearVelocity(entt::entity e) const {
    if (auto it = m->bodies.find(e); it != m->bodies.end())
        return toG(m->system.GetBodyInterfaceNoLock().GetLinearVelocity(it->second.id));
    if (m->scene)
        if (const auto* cb = m->scene->getRegistry().try_get<CharacterBody3DComponent>(e)) return cb->velocity;
    return glm::vec3(0.f);
}

void PhysicsWorld3D::setLinearVelocity(entt::entity e, const glm::vec3& v) {
    if (auto it = m->bodies.find(e); it != m->bodies.end()) {
        if (it->second.motion == JPH::EMotionType::Static) return;
        m->bi().SetLinearVelocity(it->second.id, toJ(v));
        m->bi().ActivateBody(it->second.id);
        return;
    }
    if (m->scene)
        if (auto* cb = m->scene->getRegistry().try_get<CharacterBody3DComponent>(e)) cb->velocity = v;
}

glm::vec3 PhysicsWorld3D::angularVelocity(entt::entity e) const {
    auto it = m->bodies.find(e);
    if (it == m->bodies.end()) return glm::vec3(0.f);
    return glm::degrees(toG(m->system.GetBodyInterfaceNoLock().GetAngularVelocity(it->second.id)));
}

void PhysicsWorld3D::setAngularVelocity(entt::entity e, const glm::vec3& degreesPerSecond) {
    auto it = m->bodies.find(e);
    if (it == m->bodies.end() || it->second.motion == JPH::EMotionType::Static) return;
    m->bi().SetAngularVelocity(it->second.id, toJ(glm::radians(degreesPerSecond)));
    m->bi().ActivateBody(it->second.id);
}

void PhysicsWorld3D::addForce(entt::entity e, const glm::vec3& force) {
    BodyRecord* rec = m->dynamicRecord(e);
    if (!rec) return;
    if (PhysicsWorld::inFixedStep()) {
        m->bi().AddForce(rec->id, toJ(force));
        return;
    }
    if (rec->forceStale) {
        rec->pendingForce = glm::vec3(0.f);
        rec->pendingTorque = glm::vec3(0.f);
        rec->forceStale = false;
    }
    rec->pendingForce += force;
}

void PhysicsWorld3D::addTorque(entt::entity e, const glm::vec3& torque) {
    BodyRecord* rec = m->dynamicRecord(e);
    if (!rec) return;
    if (PhysicsWorld::inFixedStep()) {
        m->bi().AddTorque(rec->id, toJ(torque));
        return;
    }
    if (rec->forceStale) {
        rec->pendingForce = glm::vec3(0.f);
        rec->pendingTorque = glm::vec3(0.f);
        rec->forceStale = false;
    }
    rec->pendingTorque += torque;
}

void PhysicsWorld3D::addImpulse(entt::entity e, const glm::vec3& impulse) {
    if (BodyRecord* rec = m->dynamicRecord(e)) {
        m->bi().AddImpulse(rec->id, toJ(impulse));
        m->bi().ActivateBody(rec->id);
    }
}

void PhysicsWorld3D::addImpulseAt(entt::entity e, const glm::vec3& impulse, const glm::vec3& worldPoint) {
    if (BodyRecord* rec = m->dynamicRecord(e)) {
        m->bi().AddImpulse(rec->id, toJ(impulse), toJ(worldPoint));
        m->bi().ActivateBody(rec->id);
    }
}

bool PhysicsWorld3D::hasJoint(entt::entity e) const { return m->joints.count(e) != 0; }

float PhysicsWorld3D::jointPosition(entt::entity e) const {
    const auto it = m->joints.find(e);
    if (it == m->joints.end()) return 0.f;
    const JPH::TwoBodyConstraint& c = *it->second.constraint;
    if (c.GetSubType() == JPH::EConstraintSubType::Hinge)
        return glm::degrees(static_cast<const JPH::HingeConstraint&>(c).GetCurrentAngle());
    if (c.GetSubType() == JPH::EConstraintSubType::Slider)
        return static_cast<const JPH::SliderConstraint&>(c).GetCurrentPosition();
    return 0.f;
}

bool PhysicsWorld3D::isSleeping(entt::entity e) const {
    auto it = m->bodies.find(e);
    return it != m->bodies.end() && it->second.motion != JPH::EMotionType::Static &&
           !m->system.GetBodyInterfaceNoLock().IsActive(it->second.id);
}

void PhysicsWorld3D::wake(entt::entity e) {
    auto it = m->bodies.find(e);
    if (it != m->bodies.end() && it->second.motion != JPH::EMotionType::Static) m->bi().ActivateBody(it->second.id);
}

// ── Karakter ────────────────────────────────────────────────────────────────
bool PhysicsWorld3D::moveAndSlide(entt::entity e, float dt) {
    if (!m->scene || !std::isfinite(dt) || dt <= 0.f) return false;
    auto& reg = m->reg();
    auto* cb = reg.try_get<CharacterBody3DComponent>(e);
    if (!cb || !m->wantsCharacter(e)) return false;
    if (!m->characters.count(e)) m->sync(0);   // ilk çağrı: karakter (ve bekleyen gövdeler) kurulur
    auto it = m->characters.find(e);
    if (it == m->characters.end()) return false;
    CharacterRecord& rec = it->second;
    JPH::CharacterVirtual& ch = *rec.ch;

    // Oyun kodu taşıdıysa oradan devam.
    const glm::mat4 world = Transform3D::world(reg, e);
    if (!rec.syncedValid || !samePose(world, rec.syncedWorld)) {
        glm::vec3 pos, scale;
        glm::quat rot;
        decomposeWorld(world, pos, rot, scale);
        ch.SetPosition(toJ(pos));
        ch.SetRotation(toJ(rot));
    }
    rec.pushStrength = cb->pushForce;
    ch.SetMaxStrength(std::max(cb->pushForce, 0.f) * 500.f);
    ch.SetMass(std::max(cb->mass, 0.f));
    ch.SetMaxSlopeAngle(glm::radians(std::clamp(cb->floorMaxAngle, 1.f, 89.f)));

    const glm::vec3 g = m->gravity * cb->gravityScale;
    glm::vec3 v = cb->velocity;
    if (!cb->onFloor) v += g * dt;
    const glm::vec3 carried = cb->onFloor ? cb->platformVelocity : glm::vec3(0.f);
    ch.SetLinearVelocity(toJ(v + carried));

    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mStickToFloorStepDown = JPH::Vec3(0.f, -std::max(cb->floorSnap, 0.f), 0.f);
    settings.mWalkStairsStepUp = JPH::Vec3(0.f, std::max(cb->stepHeight, 0.f), 0.f);
    JPH::DefaultBroadPhaseLayerFilter bpFilter(m->objVsBp, rec.layer);
    JPH::DefaultObjectLayerFilter layerFilter(m->layerPairs, rec.layer);
    CharacterBodies bodyFilter(m->innerBodies);
    JPH::ShapeFilter shapeFilter;
    ch.ExtendedUpdate(dt, toJ(g.y != 0.f || g.x != 0.f || g.z != 0.f ? g : glm::vec3(0.f, -9.81f, 0.f)), settings,
                      bpFilter, layerFilter, bodyFilter, shapeFilter, jolt().temp);

    // Durum: zemin, duvar, tavan.
    const float cosFloor = std::cos(glm::radians(std::clamp(cb->floorMaxAngle, 1.f, 89.f)));
    cb->onFloor = ch.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    cb->floorNormal = cb->onFloor ? toG(ch.GetGroundNormal()) : glm::vec3(0.f, 1.f, 0.f);
    cb->platformVelocity = cb->onFloor ? toG(ch.GetGroundVelocity()) : glm::vec3(0.f);
    cb->onWall = cb->onCeiling = false;
    cb->wallNormal = glm::vec3(0.f);
    bool hit = false;
    for (const JPH::CharacterContact& c : ch.GetActiveContacts()) {
        if (!c.mHadCollision || c.mIsSensorB) continue;
        hit = true;
        const glm::vec3 n = toG(c.mContactNormal);   // karaktere doğru
        if (n.y >= cosFloor) continue;               // zemin
        if (n.y <= -0.7f) cb->onCeiling = true;
        else if (std::abs(n.y) < cosFloor) {
            cb->onWall = true;
            cb->wallNormal = n;
        }
        // Hız yüzey boyunca kayar: yüzeye giren bileşen atılır.
        const float into = glm::dot(v, n);
        if (into < 0.f) v -= into * n;
    }
    if (cb->onFloor && v.y < 0.f) v.y = 0.f;
    if (cb->onCeiling && v.y > 0.f) v.y = 0.f;
    cb->velocity = v;

    Transform3D::setWorldPosition(reg, e, toG(ch.GetPosition()));
    rec.syncedWorld = Transform3D::world(reg, e);
    rec.syncedValid = true;
    m->releaseCarried(rec.carried);
    m->flushReports();
    return hit;
}

// ── Sorgular ────────────────────────────────────────────────────────────────
RayHit3D PhysicsWorld3D::raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                                 std::uint16_t mask, entt::entity ignore, bool triggers) const {
    RayHit3D out;
    const float len = glm::length(direction);
    if (!m->scene || len < 1e-9f || !(maxDistance > 0.f) || !std::isfinite(maxDistance)) return out;
    const glm::vec3 dir = direction / len;
    JPH::RRayCast ray{ toJ(origin), toJ(dir * maxDistance) };
    JPH::RayCastResult result;
    JPH::BodyID ignoreA, ignoreB;
    if (ignore != entt::null) {
        if (auto it = m->bodies.find(ignore); it != m->bodies.end()) ignoreA = it->second.id;
        if (auto it = m->characters.find(ignore); it != m->characters.end()) ignoreB = it->second.ch->GetInnerBodyID();
    }
    MaskFilter layerFilter(m->layers, mask);
    QueryBodies bodyFilter(ignoreA, ignoreB, triggers);
    if (!m->system.GetNarrowPhaseQuery().CastRay(ray, result, {}, layerFilter, bodyFilter)) return out;
    JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), result.mBodyID);
    if (!lock.Succeeded()) return out;
    const JPH::Body& body = lock.GetBody();
    const glm::vec3 point = origin + dir * (maxDistance * result.mFraction);
    out.entity = dataEntity(body.GetUserData());
    out.point = point;
    out.distance = maxDistance * result.mFraction;
    glm::vec3 n = toG(body.GetWorldSpaceSurfaceNormal(result.mSubShapeID2, toJ(point)));
    if (glm::dot(n, dir) > 0.f) n = -n;   // ışına bakan yüz (içeriden atılan ışın)
    out.normal = n;
    return out;
}

std::vector<entt::entity> PhysicsWorld3D::overlapSphere(const glm::vec3& center, float radius, std::uint16_t mask,
                                                        bool triggers) const {
    std::vector<entt::entity> out;
    if (!m->scene || !(radius > 0.f)) return out;
    JPH::Ref<JPH::SphereShape> sphere = new JPH::SphereShape(radius);
    JPH::CollideShapeSettings settings;
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
    MaskFilter layerFilter(m->layers, mask);
    QueryBodies bodyFilter(JPH::BodyID(), JPH::BodyID(), triggers);
    m->system.GetNarrowPhaseQuery().CollideShape(sphere, JPH::Vec3::sReplicate(1.f), JPH::RMat44::sTranslation(toJ(center)),
                                                 settings, JPH::RVec3::sZero(), collector, {}, layerFilter, bodyFilter);
    for (const JPH::CollideShapeResult& hit : collector.mHits) {
        const entt::entity e = dataEntity(m->system.GetBodyInterfaceNoLock().GetUserData(hit.mBodyID2));
        if (std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
    }
    return out;
}

// ── İnterpolasyon ───────────────────────────────────────────────────────────
float PhysicsWorld3D::interpolationAlpha() const {
    if (m->scene)
        if (PhysicsWorld* world2D = m->scene->getPhysicsWorld()) return world2D->interpolationAlpha();
    return m->ownAlpha;
}

bool PhysicsWorld3D::renderPose(entt::entity e, glm::vec3& position) const {
    if (!PhysicsWorld::interpolationEnabled() || !m->scene) return false;
    auto it = m->bodies.find(e);
    if (it == m->bodies.end() || it->second.movedStep != m->stepCounter || it->second.motion != JPH::EMotionType::Dynamic)
        return false;
    if (Hierarchy::hasParent(m->scene->getRegistry(), e)) return false;
    position = glm::mix(it->second.prevPos, it->second.currPos, interpolationAlpha());
    return true;
}

void PhysicsWorld3D::beginRenderInterpolation() {
    m->renderSaved.clear();
    if (!PhysicsWorld::interpolationEnabled() || !m->scene) return;
    auto& reg = m->reg();
    const float alpha = interpolationAlpha();
    for (auto& [e, rec] : m->bodies) {
        if (rec.movedStep != m->stepCounter || rec.motion != JPH::EMotionType::Dynamic) continue;
        if (!reg.valid(e) || Hierarchy::hasParent(reg, e)) continue;
        auto* t = reg.try_get<TransformComponent>(e);
        if (!t) continue;
        m->renderSaved.push_back({ e, t->position, t->rotation });
        Transform3D::setWorldPose(reg, e, glm::mix(rec.prevPos, rec.currPos, alpha),
                                  glm::slerp(rec.prevRot, rec.currRot, alpha));
    }
}

void PhysicsWorld3D::endRenderInterpolation() {
    if (!m->scene) return;
    auto& reg = m->reg();
    for (const Impl::Saved& s : m->renderSaved)
        if (auto* t = reg.try_get<TransformComponent>(s.e)) {
            t->position = s.position;
            t->rotation = s.rotation;
            RenderChanges::mark(reg, s.e, RenderDirty::Transform);
        }
    m->renderSaved.clear();
}

// ══════════════════════════════════════════════════════════════════════════════
//  Çarpıştırıcıyı mesh'e uydurma
// ══════════════════════════════════════════════════════════════════════════════
bool Physics3D::fitToMesh(const entt::registry& reg, entt::entity e, Collider3DComponent& c) {
    const auto* mr = reg.valid(e) ? reg.try_get<MeshRendererComponent>(e) : nullptr;
    if (!mr) return false;
    const Bounds3D b = localMeshBounds(*mr);
    if (!b.valid()) return false;
    glm::vec3 size = b.max - b.min;
    glm::vec3 center = b.center();
    using S = Collider3DComponent::Shape;
    switch (c.shape) {
    case S::Box:
        // İnce yüzey (düzlem): 10 cm kalınlık, üst yüzü mesh'te kalır.
        for (int i = 0; i < 3; ++i)
            if (size[i] < 0.02f) {
                size[i] = 0.1f;
                if (i == 1) center.y -= 0.05f;
            }
        c.size = size;
        c.offset = center;
        break;
    case S::Sphere:
        c.radius = 0.5f * std::max(size.x, std::max(size.y, size.z));
        c.offset = center;
        break;
    case S::Capsule:
    case S::Cylinder:
        c.radius = 0.5f * std::max(size.x, size.z);
        c.height = std::max(size.y, c.shape == S::Capsule ? 2.f * c.radius : 0.02f);
        c.offset = center;
        break;
    case S::ConvexHull:
    case S::Mesh:
        c.offset = glm::vec3(0.f);
        break;
    }
    return true;
}

void Physics3D::autoCollider(const entt::registry& reg, entt::entity e, Collider3DComponent& c) {
    using S = Collider3DComponent::Shape;
    if (!reg.valid(e)) return;
    if (const auto* mr = reg.try_get<MeshRendererComponent>(e)) {
        c.shape = S::Box;
        if (mr->source == MeshSource::Primitive) {
            switch (mr->primitive) {
            case PrimitiveShape::Sphere:   c.shape = S::Sphere; break;
            case PrimitiveShape::Capsule:  c.shape = S::Capsule; break;
            case PrimitiveShape::Cylinder: c.shape = S::Cylinder; break;
            default: break;
            }
        }
        fitToMesh(reg, e, c);
        return;
    }
    const auto* s3 = reg.try_get<Sprite3DComponent>(e);
    const auto* sp = reg.try_get<SpriteComponent>(e);
    if (s3 && sp) {
        const float px = std::max(s3->pixelSize, 1e-6f);
        const glm::vec2 size = glm::abs(sp->size) * px;
        c.shape = S::Box;
        c.size = { std::max(size.x, 0.02f), std::max(size.y, 0.02f), std::max(std::min(size.x, size.y), 0.02f) };
        c.offset = glm::vec3(s3->offset * px, 0.f);
    }
}

// ══════════════════════════════════════════════════════════════════════════════
//  Scene'in 3D fizik üyeleri (Scene.h'da bildirilir; sahne fiziği tanımaz)
// ══════════════════════════════════════════════════════════════════════════════
void Scene::enablePhysics3D(const glm::vec3& gravity) {
    PhysicsWorld3D& world = setService(std::make_unique<PhysicsWorld3D>());
    world.setGravity(gravity);
    world.bindScene(this);
}

PhysicsWorld3D* Scene::getPhysicsWorld3D() const { return findService<PhysicsWorld3D>(); }

void Scene::reportContact3D(entt::entity a, entt::entity b, bool began) {
    const CollisionInfo info{ a, b };
    if (began) {
        if (CollisionHandler handler = m_onBegin) handler(*this, info);
        m_events.emit(CollisionStarted{ a, b });
    } else {
        if (CollisionHandler handler = m_onEnd) handler(*this, info);
        m_events.emit(CollisionEnded{ a, b });
    }
    dispatchCollision(a, b, began);
    dispatchCollision(b, a, began);
}
