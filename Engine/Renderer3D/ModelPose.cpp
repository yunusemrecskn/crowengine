#include "Renderer3D/ModelPose.h"
#include <algorithm>
#include <cmath>

namespace ModelPose {
namespace {

glm::quat toQuat(const glm::vec4& v) { return glm::quat(v.w, v.x, v.y, v.z); }
glm::vec4 fromQuat(const glm::quat& q) { return { q.x, q.y, q.z, q.w }; }

glm::quat safeNormalize(const glm::quat& q) {
    const float len = glm::length(q);
    return len > 1e-8f ? q / len : glm::quat(1.f, 0.f, 0.f, 0.f);
}

// En kısa yoldan küresel ara değer.
glm::quat slerpShortest(glm::quat a, const glm::quat& b, float w) {
    if (glm::dot(a, b) < 0.f) a = -a;
    return safeNormalize(glm::slerp(a, b, w));
}

glm::mat4 compose(const NodePose& p) {
    glm::mat4 m = glm::mat4_cast(p.r);
    m[0] *= p.s.x;
    m[1] *= p.s.y;
    m[2] *= p.s.z;
    m[3] = glm::vec4(p.t, 1.f);
    return m;
}

}  // namespace

void rest(const ModelData& model, std::vector<NodePose>& out) {
    out.resize(model.nodes.size());
    for (size_t i = 0; i < model.nodes.size(); ++i) {
        const ModelNode& n = model.nodes[i];
        out[i] = { n.translation, n.rotation, n.scale };
    }
}

glm::vec4 sampleChannel(const ModelChannel& ch, float t) {
    const size_t keys = ch.times.size();
    if (keys == 0) return glm::vec4(0.f);
    const bool cubic = ch.interp == AnimInterp3D::CubicSpline;
    const bool rotation = ch.path == AnimPath3D::Rotation;
    auto value = [&](size_t k) { return ch.values[cubic ? 3 * k + 1 : k]; };
    auto finish = [&](glm::vec4 v) {
        if (rotation) v = fromQuat(safeNormalize(toQuat(v)));
        return v;
    };
    if (keys == 1 || t <= ch.times.front()) return finish(value(0));
    if (t >= ch.times.back()) return finish(value(keys - 1));
    // t'den büyük ilk anahtar: aralık [k, k+1].
    const size_t next = static_cast<size_t>(std::upper_bound(ch.times.begin(), ch.times.end(), t) - ch.times.begin());
    const size_t k = next - 1;
    const float t0 = ch.times[k], t1 = ch.times[next];
    const float span = t1 - t0;
    const float u = span > 0.f ? (t - t0) / span : 0.f;
    switch (ch.interp) {
    case AnimInterp3D::Step:
        return finish(value(k));
    case AnimInterp3D::Linear:
        if (rotation) return fromQuat(slerpShortest(toQuat(value(k)), toQuat(value(next)), u));
        return value(k) + (value(next) - value(k)) * u;
    case AnimInterp3D::CubicSpline: {
        // glTF: p = (2u³-3u²+1)v0 + (u³-2u²+u)·Δt·b0 + (-2u³+3u²)v1 + (u³-u²)·Δt·a1
        const float u2 = u * u, u3 = u2 * u;
        const glm::vec4 v0 = ch.values[3 * k + 1], b0 = ch.values[3 * k + 2];
        const glm::vec4 a1 = ch.values[3 * next], v1 = ch.values[3 * next + 1];
        const glm::vec4 p = (2.f * u3 - 3.f * u2 + 1.f) * v0 + (u3 - 2.f * u2 + u) * span * b0 +
                            (-2.f * u3 + 3.f * u2) * v1 + (u3 - u2) * span * a1;
        return finish(p);
    }
    }
    return finish(value(k));
}

void sample(const ModelData& model, const ModelAnimation& animation, float t, std::vector<NodePose>& io) {
    if (io.size() != model.nodes.size()) rest(model, io);
    for (const ModelChannel& ch : animation.channels) {
        if (ch.node < 0 || static_cast<size_t>(ch.node) >= io.size() || ch.times.empty()) continue;
        const glm::vec4 v = sampleChannel(ch, t);
        NodePose& p = io[static_cast<size_t>(ch.node)];
        switch (ch.path) {
        case AnimPath3D::Translation: p.t = glm::vec3(v); break;
        case AnimPath3D::Rotation:    p.r = toQuat(v); break;
        case AnimPath3D::Scale:       p.s = glm::vec3(v); break;
        }
    }
}

void blend(std::vector<NodePose>& a, const std::vector<NodePose>& b, float w) {
    w = std::clamp(w, 0.f, 1.f);
    if (w <= 0.f) return;
    const size_t n = std::min(a.size(), b.size());
    if (w >= 1.f) {
        std::copy(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(n), a.begin());
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        a[i].t += (b[i].t - a[i].t) * w;
        a[i].s += (b[i].s - a[i].s) * w;
        a[i].r = slerpShortest(a[i].r, b[i].r, w);
    }
}

void worldMatrices(const ModelData& model, const std::vector<NodePose>& pose, std::vector<glm::mat4>& out) {
    const size_t n = model.nodes.size();
    out.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const glm::mat4 local = i < pose.size() ? compose(pose[i]) : model.nodes[i].local;
        const int parent = model.nodes[i].parent;
        out[i] = parent >= 0 && static_cast<size_t>(parent) < i ? out[static_cast<size_t>(parent)] * local : local;
    }
}

void skin(const ModelData& model, const std::vector<Vertex3D>& source, const std::vector<glm::mat4>& world,
          std::vector<Vertex3D>& out, Bounds3D* bounds) {
    out = model.vertices;
    if (bounds) *bounds = Bounds3D::empty();
    if (source.size() != model.vertices.size() || world.size() != model.nodes.size()) return;
    std::vector<glm::mat4> joints;
    std::vector<char> done(model.meshes.size(), 0);   // bir mesh bir kez bükülür (ilk düğümün derisiyle)
    for (size_t ni = 0; ni < model.nodes.size(); ++ni) {
        const ModelNode& node = model.nodes[ni];
        if (node.skin < 0 || node.mesh < 0 || static_cast<size_t>(node.skin) >= model.skins.size() ||
            static_cast<size_t>(node.mesh) >= model.meshes.size() || done[static_cast<size_t>(node.mesh)])
            continue;
        done[static_cast<size_t>(node.mesh)] = 1;
        const ModelSkin& sk = model.skins[static_cast<size_t>(node.skin)];
        joints.resize(sk.joints.size());
        for (size_t j = 0; j < sk.joints.size(); ++j) {
            const int jn = sk.joints[j];
            const glm::mat4 jw = jn >= 0 && static_cast<size_t>(jn) < world.size() ? world[static_cast<size_t>(jn)]
                                                                                   : glm::mat4(1.f);
            joints[j] = jw * sk.inverseBind[j];
        }
        const glm::mat4& fallback = world[ni];   // ağırlıksız köşe düğümüyle gider
        const ModelMesh& mesh = model.meshes[static_cast<size_t>(node.mesh)];
        const std::uint32_t end = std::min<std::uint32_t>(mesh.firstVertex + mesh.vertexCount,
                                                          static_cast<std::uint32_t>(source.size()));
        for (std::uint32_t v = mesh.firstVertex; v < end; ++v) {
            const Vertex3D& in = source[v];
            glm::mat4 m(0.f);
            float total = 0.f;
            for (int k = 0; k < 4; ++k) {
                const float w = in.weights[k];
                if (w <= 0.f) continue;
                const std::uint32_t j = (in.joints >> (8 * k)) & 0xffu;
                if (j >= joints.size()) continue;
                m += joints[j] * w;
                total += w;
            }
            if (total > 1e-6f) m *= 1.f / total;
            else m = fallback;
            Vertex3D& o = out[v];
            o.position = glm::vec3(m * glm::vec4(in.position, 1.f));
            const glm::mat3 r(m);
            const glm::vec3 nrm = r * in.normal;
            const float nl = glm::length(nrm);
            o.normal = nl > 1e-8f ? nrm / nl : in.normal;
            const glm::vec3 tan = r * glm::vec3(in.tangent);
            const float tl = glm::length(tan);
            o.tangent = glm::vec4(tl > 1e-8f ? tan / tl : glm::vec3(in.tangent), in.tangent.w);
            if (bounds) bounds->expand(o.position);
        }
    }
}

Bounds3D skinnedBounds(const ModelData& model, const std::vector<glm::mat4>& world) {
    Bounds3D b = Bounds3D::empty();
    float reach = 0.f;
    std::vector<char> used(model.skins.size(), 0);
    for (const ModelNode& node : model.nodes)
        if (node.skin >= 0 && node.mesh >= 0 && static_cast<size_t>(node.skin) < used.size())
            used[static_cast<size_t>(node.skin)] = 1;
    for (size_t si = 0; si < model.skins.size(); ++si) {
        if (!used[si]) continue;
        const ModelSkin& sk = model.skins[si];
        for (const int jn : sk.joints)
            if (jn >= 0 && static_cast<size_t>(jn) < world.size()) {
                const glm::mat4& m = world[static_cast<size_t>(jn)];
                b.expand(glm::vec3(m[3]));
                // Eklem ölçeklenmişse pay da büyür.
                const float scale = std::max({ glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])),
                                               glm::length(glm::vec3(m[2])), 1.f });
                reach = std::max(reach, sk.reach * scale);
            }
    }
    if (!b.valid()) return b;
    const glm::vec3 pad(reach * 1.05f + 1e-3f);
    b.min -= pad;
    b.max += pad;
    return b;
}

}  // namespace ModelPose
