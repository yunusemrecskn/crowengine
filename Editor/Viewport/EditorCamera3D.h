#pragma once
// ══════════════════════════════════════════════════════════════════════════════
//  EditorCamera3D — Sahne sekmesinin 3D görünümündeki serbest kamera
//
//  Bir pivot noktası etrafında döner (yörünge): yaw dünya Y ekseni, pitch
//  kameranın X ekseni etrafında; distance pivota uzaklık. Serbest bakışta
//  (sağ tuş) kamera yerinde döner, pivot önünde aynı uzaklıkta kalır.
//  Ortografik görünümde görünen yükseklik uzaklıkla büyür (yakınlaştırma
//  ikisinde de tekerlektir).
// ══════════════════════════════════════════════════════════════════════════════
#include "Renderer3D/Renderer3D.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

struct EditorCamera3D {
    glm::vec3 pivot{ 0.f, 0.f, 0.f };
    float yaw = 35.f;         // derece; 0: -Z'ye bakar
    float pitch = -28.f;      // derece; eksi aşağı bakar
    float distance = 12.f;
    float fov = 60.f;
    bool  orthographic = false;
    float nearPlane = 0.05f;
    float farPlane = 4000.f;

    glm::vec3 forward() const {
        const float y = glm::radians(yaw), p = glm::radians(pitch);
        return { -std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p) };
    }
    glm::vec3 right() const {
        const float y = glm::radians(yaw);
        return { std::cos(y), 0.f, -std::sin(y) };
    }
    glm::vec3 up() const { return glm::cross(right(), forward()); }
    glm::vec3 position() const { return pivot - forward() * distance; }
    float orthoHeight() const { return 2.f * distance * std::tan(glm::radians(fov) * 0.5f); }

    glm::mat4 world() const {
        glm::mat4 m(1.f);
        m[0] = glm::vec4(right(), 0.f);
        m[1] = glm::vec4(up(), 0.f);
        m[2] = glm::vec4(-forward(), 0.f);
        m[3] = glm::vec4(position(), 1.f);
        return m;
    }

    Renderer3D::View view(float aspect) const {
        Renderer3D::View v;
        v.view = glm::inverse(world());
        const float a = aspect > 1e-6f ? aspect : 1.f;
        const float n = orthographic ? -farPlane * 0.5f : nearPlane;   // ortografikte arkası da görünür
        if (orthographic) {
            const float h = orthoHeight() * 0.5f;
            v.projection = glm::ortho(-h * a, h * a, -h, h, n, farPlane);
        } else {
            v.projection = glm::perspective(glm::radians(fov), a, nearPlane, farPlane);
        }
        v.position = position();
        v.nearPlane = orthographic ? 0.f : nearPlane;
        v.farPlane = farPlane;
        v.orthographic = orthographic;
        v.fovY = glm::radians(fov);
        v.orthoHeight = orthoHeight();
        return v;
    }

    // Yörünge: fare piksel kayması → açı.
    void orbit(float dxPixels, float dyPixels) {
        yaw -= dxPixels * 0.3f;
        pitch = std::clamp(pitch - dyPixels * 0.3f, -89.5f, 89.5f);
        yaw = std::fmod(yaw, 360.f);
    }
    // Serbest bakış: kamera yerinde döner, pivot önüne taşınır.
    void look(float dxPixels, float dyPixels) {
        const glm::vec3 eye = position();
        orbit(dxPixels * 0.6f, dyPixels * 0.6f);
        pivot = eye + forward() * distance;
    }
    // Kaydırma: imleç altındaki nokta imleçle gider (görüntü yüksekliği px).
    void pan(float dxPixels, float dyPixels, float viewportHeight) {
        const float worldPerPixel = orthoHeight() / std::max(viewportHeight, 1.f);
        pivot += (-right() * dxPixels + up() * dyPixels) * worldPerPixel;
    }
    // Tekerlek: pivota yaklaş / uzaklaş.
    void zoom(float wheel) {
        distance = std::clamp(distance * std::pow(0.88f, wheel), 0.05f, 5000.f);
    }
    // Pivotu ve uzaklığı bir küreye sığdır.
    void frame(const glm::vec3& center, float radius) {
        pivot = center;
        const float r = std::max(radius, 0.05f);
        distance = std::clamp(r / std::sin(glm::radians(fov) * 0.5f) * 1.1f, 0.3f, 5000.f);
    }
};
