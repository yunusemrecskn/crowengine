#include "Editor/App/EditorApp.h"
#include "Editor/UI/EditorLang.h"
#include "Core/FileUtil.h"
#include "Scene/SceneSerializer.h"
#include <filesystem>
#include <utility>
#include "Editor/App/EditorAppInternal.h"

// ════════════════════════════════════════════════════════════════════════════
//  EditorApp — varlık işlemleri (C2.5): Proje panelinde yeniden adlandırılan,
//  taşınan ya da silinen dosyanın açık sahnelere, geri alma geçmişine ve kod
//  editörüne yansıması. Diskteki işi AssetRefactor yapar.
// ════════════════════════════════════════════════════════════════════════════
using namespace EditorAppInternal;

namespace {
// path, target'ın kendisi ya da (klasörse) içinde mi?
bool isUnder(const std::string& path, const std::filesystem::path& target) {
    if (path.empty()) return false;
    std::error_code ec;
    const auto canonicalPath = std::filesystem::weakly_canonical(std::filesystem::u8path(path), ec);
    const auto canonicalTarget = std::filesystem::weakly_canonical(target, ec);
    return FileUtil::isInside(canonicalPath, canonicalTarget);
}
} // namespace

bool EditorApp::canModifyAsset(const std::filesystem::path& path, bool deleting, std::string& reason) {
    if (m_playing) {
        reason = tr("Oyun çalışırken dosyalar taşınamaz ya da silinemez; önce durdurun.");
        return false;
    }
    if (m_translationTable.isOpen() && isUnder(m_translationTable.path(), path)) {
        reason = tr("Bu dosya çeviri tablosunda açık. Önce tabloyu kapatın.");
        return false;
    }
    if (!deleting) return true;
    bool sceneOpen = isUnder(m_scenePath, path);
    for (std::size_t i = 0; i < m_tabs.size(); ++i)
        if (static_cast<int>(i) != m_activeTab && isUnder(m_tabs[i].path, path)) sceneOpen = true;
    if (sceneOpen) {
        reason = tr("Bu dosya bir sahne sekmesinde açık; önce sekmeyi kapatın.");
        return false;
    }
    if (m_code.anyDirtyWhere([&](const std::string& p) { return isUnder(p, path); })) {
        reason = tr("Kod editöründe kaydedilmemiş değişikliği var; önce kaydedin ya da kapatın.");
        return false;
    }
    return true;
}

void EditorApp::afterAssetMove(const AssetRefactor::Move& move, const AssetRefactor::Result& result,
                               bool referencesUpdated) {
    namespace fs = std::filesystem;
    const auto root = fs::u8path(m_projectRoot);
    // Mutlak yolun yeni yeri (yan dosyalar dahil); taşınmadıysa boş.
    const auto remapPath = [&](const std::string& path) -> std::string {
        if (path.empty()) return {};
        const std::string rel = relativeToProject(path);
        for (const auto& [from, to] : result.moved) {
            const AssetRefactor::Move m{ from, to, from == move.from && move.directory };
            if (const std::string now = AssetRefactor::remap(rel, m); !now.empty())
                return (root / fs::u8path(now)).u8string();
        }
        return {};
    };
    const auto rewrite = [&](std::string& text) {
        return referencesUpdated ? AssetRefactor::rewrite(text, move) : 0;
    };
    // Yalnızca bu taşımanın değiştirdiği sürümü tanı. Önceden başka
    // bir programda değiştirilmiş bir belge yine çakışma vermeli.
    const auto updateDigest = [&](const std::string& path, Digest::Sha256& digest, std::size_t* size) {
        const auto it = result.rewritten.find(relativeToProject(path));
        if (it == result.rewritten.end() || digest != it->second.before) return false;
        digest = it->second.after;
        if (size) *size = it->second.size;
        return true;
    };
    // Sahne yeni yoluna geçer; başvurular diskte güncellendiyse bellekteki sahne
    // ve bütün geçmişi de güncellenir (kirli/temiz durumu değişmez: disk de aynı
    // değişikliği aldı). İçerik değiştiyse true (nesne tanıtıcıları yenilendi).
    const auto patchScene = [&](std::shared_ptr<Scene>& scene, EditorHistory& history, std::string& path,
                                SceneSerializer::FileRevision& revision) {
        const std::string oldPath = path;
        if (const std::string now = remapPath(path); !now.empty()) {
            path = now;
            std::error_code ec;
            const auto oldCopy = autosavePath(oldPath);
            const auto newCopy = autosavePath(path);
            std::string copy;
            if (!oldCopy.empty() && !newCopy.empty() && oldCopy != newCopy && FileUtil::readFile(oldCopy, copy)) {
                rewrite(copy);
                fs::create_directories(newCopy.parent_path(), ec);
                if (!ec && newCopy == autosavePath(path) && FileUtil::createFileAtomically(newCopy, copy))
                    fs::remove(oldCopy, ec);
            }
        }
        if (!referencesUpdated || !scene) return false;
        updateDigest(path, revision.digest, &revision.size);
        history.rewriteAll(rewrite);
        std::string json;
        if (!SceneSerializer::serializeToString(*scene, json) || rewrite(json) == 0) return false;
        auto replaced = std::make_shared<Scene>(scene->getName());
        if (!SceneSerializer::deserializeFromString(*replaced, json)) return false;
        scene = std::move(replaced);
        return true;
    };

    m_animation.endPreview(m_editScene.get());
    if (patchScene(m_editScene, m_history, m_scenePath, m_sceneRevision)) {
        m_animation.reset();
        m_selection.clear(m_selected);
    }
    for (std::size_t i = 0; i < m_tabs.size(); ++i) {
        if (static_cast<int>(i) == m_activeTab) continue;   // etkin sekme üyelerde
        SceneTab& t = m_tabs[i];
        if (patchScene(t.scene, t.history, t.path, t.revision)) t.selection.clear(t.selected);
    }

    m_code.applyAssetMove(remapPath, rewrite,
                          [&](const std::string& p, Digest::Sha256& d) { return updateDigest(p, d, nullptr); });
    m_sceneListDirty = true;   // sahne listesi ve başlangıç sahnesi (project.json)
}

void EditorApp::afterAssetDelete(const std::filesystem::path& path) {
    // Kaydedilmemiş belge varsa silme başlamazdı (canModifyAsset); kalanlar temiz.
    m_code.closeWhere([&](const std::string& p) { return isUnder(p, path); });
    m_sceneListDirty = true;
}
